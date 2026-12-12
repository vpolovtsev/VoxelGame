#include "scene.hlsli"
#include "trace.hlsli"
#include "activity_light.hlsli"
#include "solar_transport.hlsli"
#include "landscape.hlsli"
#include "relief_trace.hlsli"
#include "road_paint.hlsli"
#include "pbr.hlsli"
#include "architectural_finish.hlsli"
#include "civic_ink.hlsli"
#include "surface_marks.hlsli"
cbuffer SamplePattern:register(b2){float4 lattice;} // unbound (zero) for ordinary full raster

float4 screenVS(uint id:SV_VertexID):SV_Position {
    return float4(id==1?3:-1,id==2?3:-1,0,1);
}
struct Traced {float4 color:SV_Target;float depth:SV_Depth;};
// At RTS distance one pixel integrates many leaf normals. Recover the local
// outward direction from surviving crown material instead of lighting each
// wind-bent leaflet as a separate glossy pebble. No change to depth or picking.
float4 canopyLight(float3 p,float3 leaf,bool surveyed){
    const float spacing=.61;float3 g=p/spacing-.5,b=floor(g),f=frac(g);
    float3 t=f*f*(3-2*f);float4 a,c;
    [unroll] for(int j=0;j<4;++j){
        float3 q=(b+.5+float3(j&1,j>>1,0))*spacing;
        a[j]=materialAtScene(q,surveyed)==11;c[j]=materialAtScene(q+float3(0,0,spacing),surveyed)==11;
    }
    float4 xy=lerp(a,c,t.z),dz=c-a;
    float density=lerp(lerp(xy.x,xy.y,t.x),lerp(xy.z,xy.w,t.x),t.y);
    float3 deriv=float3(lerp(xy.y-xy.x,xy.w-xy.z,t.y),lerp(xy.z-xy.x,xy.w-xy.y,t.x),
                        lerp(lerp(dz.x,dz.y,t.x),lerp(dz.z,dz.w,t.x),t.y))*(6*f*(1-f));
    float weight=lerp(.37,.15,smoothstep(.008,.038,lightCenter.w));
    return float4(normalize(float3(0,.47,0)-deriv+weight*leaf),density);
}
bool barkSurface(float3 p,float3 n,bool surveyed){
    if(abs(n.y)>.7)return false;
    float3 c=(floor((p-n*.002)*8)+.5)*.125,t=float3(n.z,0,-n.x)*.40;
    return materialAtScene(c+t,surveyed)!=10 && materialAtScene(c-t,surveyed)!=10;
}
// Out-of-bounds relief uses the immutable edge survey, not a cutaway or a map
// chart. Only a boundary hit in the terrain-connected run is the artificial
// domain wall; real cliff faces and holes inside the domain remain primary hits.
bool outerCut(float3 p,float3 n){
    if(abs(n.y)>.001)return false;
    bool edge=(abs(n.x)>.99 && min(abs(p.x),abs(bounds.x-p.x))<.0003)
           || (abs(n.z)>.99 && min(abs(p.z),abs(bounds.x-p.z))<.0003);
    if(!edge)return false;
    return p.y<=landHeight(landAt((int2)floor((p-n*.0015).xz*8),true))+.065;
}
// Recover a local stem section from the actual solid run in each direction.
// Unlike foliage, there is no cutout, animated coverage or synthetic depth.
float stemReach(float3 c,float3 step,bool surveyed){
    float reach=0;
    [loop] for(int i=1;i<=3;++i){
        if(materialAtScene(c+step*i,surveyed)!=23)break;
        reach=i;
    }
    return reach;
}
float3 stemNormal(float3 p,float3 face,bool surveyed,out float3 axis){
    float3 c=(floor((p-face*.0015)*8)+.5)*.125,lo,hi;
    [unroll] for(int i=0;i<3;++i){
        float3 step=0;step[i]=.125;
        lo[i]=stemReach(c,-step,surveyed);hi[i]=stemReach(c,step,surveyed);
    }
    float3 span=lo+hi;
    axis=span.y>=max(span.x,span.z)-.5?float3(0,1,0):(span.x>span.z?float3(1,0,0):float3(0,0,1));
    float3 toSkin=(p-c)*8-(hi-lo)*.5;
    float3 radial=toSkin-axis*dot(toSkin,axis);
    float end=saturate(1-min(dot(lo,axis),dot(hi,axis)));
    float3 smoothN=radial+axis*dot(toSkin,axis)*end+.24*face;
    return normalize(smoothN*rsqrt(max(.01,dot(smoothN,smoothN)))+.15*face);
}
Cover apronCover(Apron a,float macro,float var){
    Cover edge=(Cover)0;
    [branch] if(a.blend<1)edge=landCover(a.surveyXZ,landPatch(a.surveyXZ,true),true);
    // Keep the two dominant surveyed border materials (usually just one).
    // Outside the short shared border, the settlement gives way to its biome.
    float2 weights=0;uint2 ids=4;
    [loop] for(int i=0;i<8;++i){
        uint m=i<4?edge.mat[i&3]:edge.fine[i&3];if(!m)continue;
        float w=extractWeight(edge,m);
        if(w>weights.x){weights.y=weights.x;ids.y=ids.x;weights.x=w;ids.x=m;}
        else if(w>weights.y){weights.y=w;ids.y=m;}
    }
    float patch=smoothstep(.38,.73,macro+.16*(var-.5));uint2 countryside=uint2(4,3);
    if(bounds.z==1)countryside=uint2(5,6);
    if(bounds.z==2)countryside=uint2(4,2);
    if(bounds.z==3)countryside=uint2(3,2);
    Cover c=(Cover)0;c.mat=uint4(ids,countryside);c.weight=float4(weights/max(.0001,weights.x+weights.y)*(1-a.blend),(1-patch)*a.blend,patch*a.blend);
    return c;
}
Traced terrainPS(float4 sv:SV_Position){
    float2 pixel=sv.xy;if(lattice.x!=0)pixel.x=2*floor(pixel.x)+.5+((uint(pixel.y)+uint(lattice.x)-1)&1u);
    float3 o=rayOrigin(pixel),d=-cameraBack.xyz,src;uint mode,printed;Contact h=smoothTraceWorld(o,d,CameraDepthRange,false,src,mode,printed);
    float3 p=o+d*h.distance,n=h.n,shadowP=p,shadowN=n;uint m=h.mat;
    bool outside=m==0 || outerCut(p,n),surveyed=true,ground=false,pitched=false,bark=false;
    LandPatch l=(LandPatch)0;
    if(!outside){
        surveyed=!columnKnown(clamp((int2)floor(src.xz),0,(int)bounds.x-1)) || !columnKnown(clamp((int2)floor(p.xz),0,(int)bounds.x-1));
        if(mode==0)ground=refineLand(d,m,surveyed,p,n,l);
    }
    bool frozen;Contact relief=firstRelief(o,d,ground?min(h.distance,dot(p-o,d)):h.distance,frozen);
    if(relief.mat!=0){
        p=mad(d,relief.distance,o);surveyed=frozen;l=landPatch(p.xz,surveyed);
        float2 g=smoothSlope(p.xz,l,surveyed);n=normalize(float3(-g.x,1,-g.y));
        outside=false;ground=true;m=relief.mat;mode=0;printed=0;
    }
    float3 stemAxis=float3(0,1,0);float2 right=float2(1,0);bool ridgeAlongF=false;
    float canopy=0;
    float fog=0,farHaze=0;Cover cover=singleCover(m);Apron a=(Apron)0;
    if(outside){
        // The orthographic camera looks down at a rolled continuation of the
        // actual boundary relief. Never fill an excavated hole *inside* the map.
        float t=(3-o.y)/min(-.001,d.y);
        [loop] for(int it=0;it<5;++it){p=o+d*t;a=apron(p.xz);float residual=p.y-a.h;if(abs(residual)<.002)break;t-=residual/min(-.001,d.y);}
        if(t<=0 || t>=CameraDepthRange || (m==0 && all(p.xz>=0) && all(p.xz<bounds.x))){
            Traced sky;sky.depth=1;sky.color=float4(displayColor(solarEnvironment(d,.75)),1);return sky;
        }
        float2 step=float2(.16,0);float2 slope=float2(apron(p.xz+step).h-apron(p.xz-step).h,apron(p.xz+step.yx).h-apron(p.xz-step.yx).h)/.32;
        n=normalize(float3(-slope.x,1,-slope.y));ground=true;shadowP=p+float3(0,.06,0);shadowN=n;
        fog=observation(a.surveyXZ)*(1-smoothstep(0,7,a.distance));farHaze=smoothstep(3,52,a.distance);
    }else{
        if(ground){
            cover=landCover(p.xz,l,surveyed);
            // Sun rays trace the real edited world. Lift from the *physical*
            // support just enough to clear quantization without dark terraces.
            float packedH=landHeight(landAt((int2)floor(p.xz*8),surveyed));
            shadowP=p;shadowP.y=max(p.y+.0625,floor(packedH*8+.5)*.125+.002);shadowN=n;
        }else if(mode==2){
            // The edited volume supplied this section; its distant top sheet
            // must not replace the crater cut's own material or depth.
            ground=true;
        }else if(m!=11 && m!=27 && rigidID(m)){
            uint code=landAt((int2)floor(src.xz*8),surveyed)>>24;right=frameRight(code);
            shadowP=p;shadowN=h.n;
            if(m==23){
                float3 radial=stemNormal(src,h.n,surveyed,stemAxis);
                if(mode!=3)n=normalize(.88*n+.12*radial);
            }else if(mode==3){
                if(m==10)bark=barkSurface(src,h.n,surveyed);
                pitched=m==25 || m==26 || (m==18 && n.y>.6);
                ridgeAlongF=abs(dot(n.xz,right))>abs(dot(n.xz,float2(-right.y,right.x)));
            }else {
                if(m==10)bark=barkSurface(src,h.n,surveyed);
                if(!bark)n=structuralNormal(n,src,right,code,m,surveyed,pitched,ridgeAlongF);
            }
        }else if(m==11){
            float4 field=canopyLight(p,n,surveyed);n=field.xyz;canopy=field.w;
        }
        fog=observation(p.xz);
    }
    float macro=.68*noise2(p.xz*.105+p.y*.024)+.32*noise2(p.xz*.247+float2(5,13));
    float var=noise2(p.xz*.331+float2(.23,-.36)*p.y+float2(3,9));
    if(outside){cover=apronCover(a,macro,var);m=cover.mat[cover.weight.x+cover.weight.y>cover.weight.z+cover.weight.w?0:2]&127u;}
    Footprint f=pixelFootprint(n);f.right=right;f.ridgeAlongF=ridgeAlongF;f.land=ground;
    ShellShape stamp=(ShellShape)0;bool marked=printed!=0 && !outside;
    [branch] if(marked)stamp=shellShapes[printed-1];
    // Burned sheetwork is its own photographed stock, not a layer of ink on
    // building steel. Skip its unrelated base/normal pair and projection.
    SurfaceResponse r=(SurfaceResponse)0;r.ao=1;
    [branch] if((uint)round(frac(stamp.axisXMat.w)*8)!=4u)r=coverResponse(cover,p,n,f,macro,var,pitched,bark,stemAxis);
    float roomLight=0;
    [branch] if(marked){
        uint stock=(uint)round(frac(stamp.axisXMat.w)*4096);
        if(stock==12u || stock==13u)coachGlass(r,stamp,p,n,f,stock==13u);
        else if(stock>=128u && stock<256u)roomLight=sash(r,stamp,p,n,f,stock);
        else if(stock>=16u && stock<32u)masonry(r,stamp,p,n,f,stock,surveyed);
        else civicInk(r,stamp,p,n,f);
    }
    if(pitched && m==18){r.base=lerp(r.base,r.base*float3(.60,.63,.54),.79);r.rough=max(.80,r.rough);}
    Skin deposit=surfaceDeposit(p.xz,surveyed,staticSnow(m));
    [branch] if(ground && !surveyed && !outside && m!=14 && (mode==0 || mode==2) && imprintSize.x!=0)contactRelief(r,deposit,p,n,f,mode,src);
    float pavement=0;
    if(ground && mode==0 && !outside && (m==7 || m==9)){
        uint cap=landAt((int2)floor(p.xz*8),surveyed),id=landMat(cap);
        if(id==m){
            float original=dot(cover.weight,(float4)(cover.mat==id))+dot(cover.detail,(float4)(cover.fine==id));
            pavement=cover.exposed?0:original;
            float2 marks=.70*original*streetPaint(p,cap,surveyed,deposit.tread.w);
            r.base=lerp(lerp(r.base,float3(.60,.58,.51),marks.x),float3(.52,.35,.09),marks.y);
            r.rough=lerp(r.rough,.82,max(marks.x,marks.y));
        }
    }
    Condition c=weatherSurface(p,n,m,f,macro,var,deposit,ground,pavement,surveyed,r);
    LocalIrradiance local;local.bounced=0;local.openSky=1;
    if(!outside || a.distance<2.8)local=localIrradiance(shadowP,shadowN,surveyed);
    float shade=1,skyVis=local.openSky*(m==11?lerp(.99,.53,canopy):1);
    // A tree or building at the survey boundary may cast onto the apron.
    // Exterior receivers never consult live directory or instance shadows.
    bool nearField=!outside || a.distance<(bounds.y-p.y)*length(sun.xz)/max(.01,sun.y);
    float sunward=dot(n,sun.xyz);
    if(sun.w!=0 && nearField && (sunward>0 || m==11)){
        float3 start=shadowP+shadowN*(sunward>0?.012:-.012)+sun.xyz*.001;
        Contact blocker=smoothTraceWorld(start,sun.xyz,sunRayReach(start),surveyed);
        if(blocker.mat==11){
            float3 leaf=shadowP+sun.xyz*blocker.distance;
            float mass=.58*(materialAtScene(leaf+.46*sun.xyz,surveyed)==11)+.42*(materialAtScene(leaf+1.07*sun.xyz,surveyed)==11);
            shade=lerp(.43,.105,mass);
        }else if(blocker.mat!=0)shade=.045;
        if(!surveyed)shade*=modelLight(p+n*(sunward>0?.005:-.005));
    }
    // Gloss does not reuse opposite-parity history. The nearest independent
    // samples in a checker exposure are diagonal, not one grid cell apart.
    float coverage=outside?0:c.gloss,pixelWidth=(lattice.x!=0?1.41421356:1.)*centerSpan.w/cameraUp.w;
    float3 launch=p+n*.003;
    float3 N=normalize(n+r.bump),f0=lerp((m==14?.021:m==15?.020:m==13?.046:lerp(.039,.021,c.pool)).xxx,r.base,r.metal);
    float3 lamps=0;if(!outside && !surveyed)lamps=activityIrradiance(shadowP,n);
    bool evaluated;
    float3 lit=lightSurface(r.base,r.metal,f0,r.rough,r.ao,N,n,launch,shade,skyVis,local.bounced,lamps,
                            coverage,pixelWidth,surveyed,n.y>.96 && !outside && !surveyed,m,evaluated)+float3(1.25,.25,.022)*c.emissive;
    // Light through the underside of a thin leaf is diffuse and green, not
    // an unshadowed duplicate specular highlight. Dense interiors stay dark.
    if(m==11){
        float back=saturate(.35-.65*dot(n,sun.xyz));
        float rim=.32+.68*saturate(dot(-cameraBack.xyz,sun.xyz));
        lit+=r.base*float3(.80,1,.51)*keyIrradiance()*(back*rim*skyVis*shade*.33*(1-canopy));
    }
    lit+=float3(1.0,.61,.29)*roomLight;
    // Includes a miss: an actor or an off-camera facade can enter this
    // reflection without changing the receiver's primary depth.
    Traced result;result.depth=saturate(depthOf(p));result.color=float4(surveyAir(displayColor(fieldRadiance(lit,p)),fog,farHaze),evaluated?0:1);return result;
}
