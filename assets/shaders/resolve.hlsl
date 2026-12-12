#include "camera_depth.hlsli"
// The scene RTV contains display-encoded values. Its *sRGB* SRV decodes samples before
// reconstruction. This keeps thin rotors and foliage from acquiring black gamma-filtered edges.
Texture2D<float4> fieldColor:register(t0);
Texture2D<float> sceneDepth:register(t1);
Texture2D<float2> contactMask:register(t2);
Texture2D<float4> priorColor:register(t3);
Texture2D<float> priorDepth:register(t4);
SamplerState sampleField:register(s1);
cbuffer Framing:register(b0){float4 centerSpan,viewRight,viewUp,viewBack,solarKey;}
cbuffer History:register(b2){float4 lattice,oldCenter,oldRight,oldUp,oldBack;uint4 rejectedTiles[16];float4 changedLamp[8];}
cbuffer Resolve:register(b1){float4 resolveSize;} // client dimensions and reciprocals
cbuffer Graphics : register(b6) { uint highLight,contactShade; uint2 graphicsPad; }
float3 at(float2 p,float2 inset){return fieldColor.SampleLevel(sampleField,clamp(p,inset,1-inset),0).rgb;}
float luma(float3 rgb){return dot(rgb,float3(.22,.69,.09));}
float depthSpan(){return fieldDepthSpan(centerSpan.w,viewBack.y);}
// Depth decreases down the raster on a level field. Account for this
// projection before deciding that two rows straddle a silhouette.
float rowDrop(float lines){return centerSpan.w*viewUp.y/(lines*viewBack.y*depthSpan());}
float cameraZ(int2 p,int2 end){return sceneDepth.Load(int3(clamp(p,0,end),0))*depthSpan();}
float gentler(float left,float right){return abs(left)<abs(right)?left:right;}
float contactLight(int2 pix,int2 extent){
    // Two local horizon rings in world units. Subtract the receiver's tangent plane so
    // a continuous sloping hillside stays lit, while a curb, skirt or wall foot gathers shade.
    int2 end=extent-1,ex=int2(1,0),ey=int2(0,1);float z=cameraZ(pix,end);
    float2 sx=float2(z-cameraZ(pix-ex,end),cameraZ(pix+ex,end)-z);
    float2 sy=float2(z-cameraZ(pix-ey,end),cameraZ(pix+ey,end)-z);
    float dx=pix.x==0?sx.y:pix.x==end.x?sx.x:gentler(sx.x,sx.y);
    float dy=pix.y==0?sy.y:pix.y==end.y?sy.x:gentler(sy.x,sy.y);
    // Resolve a foot or wheel contact up close, not just the much wider
    // wall-foot scale. Grow to several pixels at tactical zoom, then cap
    // in world space so distant objects cannot acquire screen-space halos.
    float pitch=centerSpan.w/extent.y,occ=0;
    float2 radii=clamp(float2(2.5,5)*pitch,float2(.075,.35),float2(.3,.7));
    // Stagger the two rings. Four sparse directions per ring left isolated
    // dark copies beside tyres, doorposts and the thin feet of scaffolding.
    static const float2 offsets[16]={
        float2(.99,.14),float2(.60,.80),float2(-.14,.99),float2(-.80,.60),
        float2(-.99,-.14),float2(-.60,-.80),float2(.14,-.99),float2(.80,-.60),
        float2(.86,.51),float2(.25,.97),float2(-.51,.86),float2(-.97,.25),
        float2(-.86,-.51),float2(-.25,-.97),float2(.51,-.86),float2(.97,-.25)};
    [unroll] for(int i=0;i<16;++i){
        float radius=i<8?radii.x:radii.y;
        int2 k=(int2)round(offsets[i]*(radius/pitch));
        if(any(pix+k<0)||any(pix+k>end))continue;
        float delta=z+dot(float2(dx,dy),float2(k))-cameraZ(pix+k,end);
        float rise=smoothstep(.008+.04*radius,.024+.24*radius,delta);
        occ+=(i<8?.049:.028)*rise*(1-smoothstep(.10+.70*radius,.24+1.45*radius,delta));
    }
    return 1-occ;
}
// One contact estimate per terrain texel but from the completed native depth,
// so units can both cast and receive. The second channel guides the final gather.
float2 contactPS(float4 pixel:SV_Position):SV_Target {
    uint w,h;fieldColor.GetDimensions(w,h);
    int2 p=min(int2(resolveSize.xy)-1,int2(pixel.xy*(resolveSize.xy/float2(w,h))));
    return float2(contactLight(p,int2(resolveSize.xy)),sceneDepth.Load(int3(p,0)));
}
float3 cubicWeights(float f) {
    float f2=f*f,f3=f*f2;
    // A slightly steeper cubic recovers lost contrast from the half-grid
    // reconstruction. The central texels still bound every channel.
    return float3(-.72*f+1.44*f2-.72*f3,1-2.28*f2+1.28*f3,.72*f+1.56*f2-1.28*f3);
}
float3 reconstruct(float2 uv,float2 extent) {
    // Separable interpolating cubic, grouped into nine linear fetches.
    // The four central texels bound each channel at an edge: negative lobes
    // retain photographic detail without introducing a new halo around a rotor.
    float2 coord=uv*extent-.5,base=floor(coord),f=coord-base,step=rcp(extent);
    float3 x=cubicWeights(f.x),y=cubicWeights(f.y);
    float3 wx=float3(x.x,x.y+x.z,1-x.x-x.y-x.z),wy=float3(y.x,y.y+y.z,1-y.x-y.y-y.z);
    float3 u=(base.x+.5+float3(-1,x.z/wx.y,2))*step.x;
    float3 v=(base.y+.5+float3(-1,y.z/wy.y,2))*step.y;
    float3 c=0;
    [unroll] for(int j=0;j<3;++j) {
        [unroll] for(int i=0;i<3;++i)c+=wx[i]*wy[j]*fieldColor.SampleLevel(sampleField,float2(u[i],v[j]),0).rgb;
    }
    float2 middle=(base+1)*step;
    float4 r=fieldColor.GatherRed(sampleField,middle),g=fieldColor.GatherGreen(sampleField,middle),b=fieldColor.GatherBlue(sampleField,middle);
    float3 a=float3(r.x,g.x,b.x),d=float3(r.y,g.y,b.y),e=float3(r.z,g.z,b.z),h=float3(r.w,g.w,b.w);
    return clamp(c,min(min(a,d),min(e,h)),max(max(a,d),max(e,h)));
}
float4 weights(float2 f) {
    // Gather ordering: lower left, lower right, upper right, upper left.
    return float4((1-f.x)*f.y,f.x*f.y,f.x*(1-f.y),(1-f.x)*(1-f.y));
}
struct Rebuilt {float4 color:SV_Target;float depth:SV_Depth;};
float4 raySample(int2 p,int2 extent,out float reusable){
    // Mirror the first/last support instead of clamping onto a missing parity.
    p=extent-1-abs(extent-1-abs(p));int2 q=int2(p.x>>1,p.y);
    float4 color=fieldColor.Load(int3(q,0));reusable=color.a;
    return float4(color.rgb,sceneDepth.Load(int3(q,0)));
}
float supportScore(float4 z,float k,float band){return dot(saturate(1-abs(z-k)/band),1);}
bool reusableReceiver(float2 pixel,float z){
    uint2 tile=min((uint2)(pixel*float2(64,32)/lattice.zw),uint2(63,31));uint word=tile.y*2+(tile.x>>5);
    if(rejectedTiles[word>>2][word&3]&(1u<<(tile.x&31)))return false;
    [branch] if(changedLamp[0].w!=0){
        float2 xy=(pixel/lattice.zw-.5)*centerSpan.w;
        float3 p=centerSpan.xyz+viewRight.xyz*(xy.x*viewRight.w)-viewUp.xyz*xy.y+viewBack.xyz*((.5-z)*depthSpan());
        float pad=.16+2*centerSpan.w/lattice.w;
        [loop] for(int i=0;i<8;++i){
            float4 lamp=changedLamp[i];if(lamp.w==0)break;
            float3 delta=p-lamp.xyz;float radius=rsqrt(lamp.w)+pad;
            if(dot(delta,delta)<=radius*radius)return false;
        }
    }
    return true;
}
Rebuilt prepareTerrainPS(float4 pixel:SV_Position) {
    int2 p=int2(pixel.xy),extent=int2(lattice.zw),end=int2(extent.x>>1,extent.y)-1;int phase=int(lattice.x)-1;
    float4 value;float4 reuse;
    if(((p.x+p.y+phase)&1)==0)value=raySample(p,extent,reuse.x);
    else {
        float4 a=raySample(p-int2(1,0),extent,reuse.x),b=raySample(p+int2(1,0),extent,reuse.y);
        float4 c=raySample(p-int2(0,1),extent,reuse.z),d=raySample(p+int2(0,1),extent,reuse.w);
        float band=max(.075,2*centerSpan.w/extent.y)/depthSpan();
        // Current-frame fallback is edge-directed. Interpolate along, not across,
        // a depth break. Four unrelated depths cannot describe a continuous plane.
        float4 horizontal=(a+b)*.5,vertical=(c+d)*.5;
        float drop=rowDrop(extent.y),dv=c.w-d.w;
        // Only remove the expected grade if the two pairs also agree at
        // their common midpoint. A lone depth step is not a sloping sheet.
        float tilt=abs(horizontal.w-vertical.w)<=band && abs(dv-2*drop)<abs(dv)?drop:0;
        float h=abs(a.w-b.w),v=abs(dv-2*tilt);
        float wh=rcp(.12+min(32,h/band)+3*abs(luma(a.rgb)-luma(b.rgb)));
        float wv=rcp(.12+min(32,v/band)+3*abs(luma(c.rgb)-luma(d.rgb)));
        if(h<=band && v<=band){
            // A one-texel rail crossing sky has two individually consistent
            // pairs. Only blend pairs that represent the same depth layer.
            value=abs(horizontal.w-vertical.w)<=band?(horizontal*wh+vertical*wv)/(wh+wv):(horizontal.w<vertical.w?horizontal:vertical);
        }else if(h<=band || v<=band)value=h<=band?horizontal:vertical;
        else{
            // At a corner prefer the layer with most actual ray support. Ties
            // favor foreground coverage. Carry its color and depth together.
            float4 z=float4(a.w,b.w,c.w,d.w);
            float4 scores=float4(supportScore(z,a.w,band),supportScore(z,b.w,band),supportScore(z,c.w,band),supportScore(z,d.w,band));
            float best=max(max(scores.x,scores.y),max(scores.z,scores.w));
            value=a;float chosen=scores.x==best?a.w:2;
            if(scores.y==best&&b.w<chosen){value=b;chosen=b.w;}
            if(scores.z==best&&c.w<chosen){value=c;chosen=c.w;}
            if(scores.w==best&&d.w<chosen)value=d;
        }
        // A reflection depends on the sender as well as the first hit. A
        // moving unit or off-camera breach need not change the receiver depth.
        // Reconstruct that layer from this exposure, never yesterday's light.
        [branch] if(lattice.y!=0 && all(reuse>.5) && reusableReceiver(pixel.xy,value.w)){
            float2 xy=(pixel.xy/lattice.zw-.5)*centerSpan.w;
            float3 oldRelative=centerSpan.xyz-oldCenter.xyz+viewRight.xyz*(xy.x*viewRight.w)-viewUp.xyz*xy.y+viewBack.xyz*((.5-value.w)*depthSpan());
            float2 old=(.5+float2(dot(oldRelative,oldRight.xyz)/oldRight.w,-dot(oldRelative,oldUp.xyz))/oldCenter.w)*lattice.zw-.5;
            float oldSpan=fieldDepthSpan(oldCenter.w,oldBack.y),ratio=oldSpan/depthSpan();
            float expected=.5-dot(oldRelative,oldBack.xyz)/oldSpan;float4 sum=0;float total=0;
            // Only the previous traced samples, never recursively accumulated
            // pixels. Disocclusion, map edits and intel changes cannot leave trails.
            [unroll] for(int j=0;j<2;++j){
                int y=(int)floor(old.y)+j;float x=(old.x-((y+1-phase)&1))*.5;
                [unroll] for(int i=0;i<2;++i){
                    int2 q=int2(int(floor(x))+i,y);if(any(q<0)||any(q>end))continue;
                    float z=priorDepth.Load(int3(q,0));
                    float w=(1-abs(x-q.x))*(1-abs(old.y-y))*(1-smoothstep(band*.35,band,abs(z-expected)*ratio));
                    float4 oldColor=priorColor.Load(int3(q,0));w*=oldColor.a;
                    sum+=w*float4(oldColor.rgb,value.w+(z-expected)*ratio*dot(oldBack.xyz,viewBack.xyz));total+=w;
                }
            }
            float4 previous=sum/max(.00001,total);
            float3 lo=value.rgb,hi=value.rgb;
            if(abs(a.w-value.w)<=band){lo=min(lo,a.rgb);hi=max(hi,a.rgb);}
            if(abs(b.w-value.w)<=band){lo=min(lo,b.rgb);hi=max(hi,b.rgb);}
            if(abs(c.w-tilt-value.w)<=band){lo=min(lo,c.rgb);hi=max(hi,c.rgb);}
            if(abs(d.w+tilt-value.w)<=band){lo=min(lo,d.rgb);hi=max(hi,d.rgb);}
            // A fixed linear tolerance is huge at night and clips resolved
            // daylight texture. Keep the bound local to this layer's signal.
            float3 slack=.002+.09*value.rgb;
            previous.rgb=clamp(previous.rgb,lo-slack,hi+slack);
            value=lerp(value,previous,saturate(total));
        }
    }
    Rebuilt outp;outp.color=float4(value.rgb,1);outp.depth=saturate(value.w);return outp;
}
float furthest(float4 z,float4 plane){float4 q=abs(z-plane);return max(max(q.x,q.y),max(q.z,q.w));}
Rebuilt terrainResolvePS(float4 pixel:SV_Position) {
    uint w,h;fieldColor.GetDimensions(w,h);float2 extent=float2(w,h),uv=pixel.xy*resolveSize.zw;
    float2 q=uv*extent,quad=(floor(q-.5)+1)/extent;float4 z=sceneDepth.GatherRed(sampleField,quad);
    float nearest=sceneDepth.Load(int3(min((int2)q,int2(w,h)-1),0));
    // Interpolate a continuous depth sheet, not the space between a roof and
    // its distant background. Never re-use last frame's depth after a camera move.
    float band=max(.08,2.4*centerSpan.w/h)/depthSpan();
    float2 sub=frac(q-.5);float drop=rowDrop(h);
    // Require support on BOTH sides before accepting the projected grade.
    float tilt=all(abs(z.wz-z.xy-drop)<min(.5*band,.5*drop))?drop:0;
    float4 plane=nearest+tilt*(step(.5,sub.y)-float4(1,1,0,0));
    float4 weight=weights(sub)*(1-smoothstep(band,2*band,abs(z-plane)));
    weight/=dot(weight,1);Rebuilt r;r.depth=dot(z,weight);
    // Cubic reconstruction has a 4x4 footprint. Check the outer taps too: their
    // negative lobes can otherwise import foreground color onto a flat road.
    float span=max(max(furthest(sceneDepth.GatherRed(sampleField,quad,int2(-1,-1)),plane+tilt),furthest(sceneDepth.GatherRed(sampleField,quad,int2(1,-1)),plane+tilt)),
                   max(furthest(sceneDepth.GatherRed(sampleField,quad,int2(-1,1)),plane-tilt),furthest(sceneDepth.GatherRed(sampleField,quad,int2(1,1)),plane-tilt)));
    [branch] if(span<=band)r.color=float4(reconstruct(uv,extent),1);
    else r.color=float4(dot(weight,fieldColor.GatherRed(sampleField,quad)),dot(weight,fieldColor.GatherGreen(sampleField,quad)),dot(weight,fieldColor.GatherBlue(sampleField,quad)),1);
    return r;
}
// Final world pass only. D2D draws the HUD afterwards on the native target.
// A soft-knee gain lifts moonlit surfaces without clipping bright emissions.
float3 intensify(float3 color,float2 uv,float2 pixel){
    [branch] if(solarKey.w>0){
        float signal=max(0,luma(color))*15;
        float tube=signal/(1+signal);
        float2 radius=2*uv-1;
        float fixedPattern=frac(52.9829189*frac(dot(floor(pixel),float2(.06711056,.00583715))))-.5;
        tube=saturate(tube*(1-.072*dot(radius,radius))*(1+.034*fixedPattern));
        float3 phosphor=tube*lerp(float3(.21,1.02,.43),float3(.79,1,.84),tube*tube);
        color=lerp(color,phosphor,solarKey.w);
    }
    return color;
}
float4 compositePS(float4 pixel:SV_Position):SV_Target {
    if(!contactShade)return float4(intensify(fieldColor.Load(int3(int2(pixel.xy),0)).rgb,pixel.xy*resolveSize.zw,pixel.xy),1);
    uint w,h;contactMask.GetDimensions(w,h);float2 uv=pixel.xy*resolveSize.zw;
    float z=sceneDepth.Load(int3(int2(pixel.xy),0));
    float2 q=uv*float2(w,h),quad=(floor(q-.5)+1)/float2(w,h);
    float4 dz=abs(contactMask.GatherGreen(sampleField,quad)-z)*depthSpan();
    float band=max(.08,2.4*centerSpan.w/h);
    float4 weight=weights(frac(q-.5))*(1-smoothstep(band,2*band,dz));
    float total=dot(weight,1);float occ=dot(1-contactMask.GatherRed(sampleField,quad),weight)/max(.001,total);
    return float4(intensify(fieldColor.Load(int3(int2(pixel.xy),0)).rgb*(1-occ),uv,pixel.xy),1);
}
float4 resolvePS(float4 pixel:SV_Position):SV_Target {
    uint w,h;fieldColor.GetDimensions(w,h);
    float2 src=1/float2(w,h),inset=src*.5,uv=pixel.xy*resolveSize.zw;
    // Native and supersampled presets use the original one-stage world resolve.
    float3 result;
    [branch] if(float(h)>resolveSize.y+.5){
        // Integrate the exact pixel box. At 2x a single bilinear sample is
        // the four equal subpixels; a fractional scale can touch three source
        // texels per axis. Split their overlap between two linear taps.
        [branch] if(all(float2(w,h)==2*resolveSize.xy))result=at(uv,inset);
        else{
            float2 q=uv*float2(w,h),f=frac(q),mid=(floor(q)+.5)*src;
            float2 halfWidth=.5*resolveSize.zw*float2(w,h);
            float2 a=mid-max(0,halfWidth-f)*(src/halfWidth);
            float2 b=mid+max(0,halfWidth+f-1)*(src/halfWidth);
            result=(at(a,inset)+at(float2(b.x,a.y),inset)+at(float2(a.x,b.y),inset)+at(b,inset))*.25;
        }
    }else{
        float3 c=at(uv,inset),wl=at(uv-float2(src.x,0),inset),e=at(uv+float2(src.x,0),inset),n=at(uv-float2(0,src.y),inset),s=at(uv+float2(0,src.y),inset);
        float4 lum=float4(luma(wl),luma(e),luma(n),luma(s));float center=luma(c);
        float hi=max(center,max(max(lum.x,lum.y),max(lum.z,lum.w))),lo=min(center,min(min(lum.x,lum.y),min(lum.z,lum.w)));
        float2 g=float2(lum.y-lum.x,lum.w-lum.z);float gmax=max(abs(g.x),abs(g.y));result=c;
        // Keep fine texture legible through the display transfer. Only use
        // low-contrast detail, never sharpen a silhouette, glint or night sky.
        float detail=center-.25*dot(lum,1);
        float amount=.30*smoothstep(.008,.064,center)*(1-smoothstep(.26,.72,(hi-lo)/max(.04,hi)));
        result*=1+amount*clamp(detail/max(.01,center),-.28,.28);
        [branch] if(hi-lo>=max(.028,.15*hi) && gmax>=.019){
            float diag=min(abs(g.x),abs(g.y))/gmax;float2 axis=float2(-g.y,g.x)*(.64/gmax)*src;
            // A local peak in fine texture can have a diagonal gradient
            // without the two sides of a step edge. Keep that sample sharp.
            float edge=saturate(2*gmax/(hi-lo)-.70);
            result=lerp(c,.5*(at(uv-axis,inset)+at(uv+axis,inset)),.67*diag*edge);
        }
    }
    [branch] if(contactShade)result=saturate(result*contactLight(int2(uv*float2(w,h)),int2(w,h)));
    return float4(intensify(result,uv,pixel.xy),1); // hardware sRGB encode
}
