#ifndef FIELD_MODEL_SURFACE
#define FIELD_MODEL_SURFACE
Texture2DArray<float4> unitLivery : register(t11);
Texture2DArray<float4> importedPaint : register(t22);
Texture2DArray<float4> importedDetail : register(t23);
SamplerState chartSampler : register(s2);

struct Vertex {float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD;float ao:OCCLUSION;};
struct Model {float4 a:AX;float4 b:AY;float4 c:AZ;float3 inverseScale2:INVSCALE;uint rgb:TINT;uint finish:FINISH;};
struct ModelPixel {
    float4 sv:SV_Position;float3 world:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;float2 chart:TEXCOORD1;float ao:OCCLUSION;
    float3 local:TEXCOORD2; // metres in the articulated part, before animation
    nointerpolation float4 dye:COLOR;nointerpolation uint finish:FINISH;
};
float3 modelPoint(float3 v,Model m){return float3(m.a.w,m.b.w,m.c.w)+m.a.xyz*v.x+m.b.xyz*v.y+m.c.xyz*v.z;}
ModelPixel modelVS(Vertex v,Model m){
    ModelPixel r;r.world=modelPoint(v.pos,m);r.sv=project(r.world);
    // A=R*S; the normal matrix is R/S = A*(1/S^2), including on curved
    // mesh surfaces stretched into thin doors, windscreens and rotor blades.
    float3 k=v.n*m.inverseScale2;r.n=normalize(m.a.xyz*k.x+m.b.xyz*k.y+m.c.xyz*k.z);
    float3 scale=rsqrt(m.inverseScale2);
    float longAxis=max(scale.x,max(scale.y,scale.z));
    r.local=v.pos*scale*3.25;
    // Imported meshes sample their chart verbatim. On fitted heads carry
    // local coordinates instead of a second, tiled copy of those UVs.
    uint key=m.rgb>>24;
    r.uv=key!=0?v.pos.xy:v.uv*max(.12,longAxis*1.65);
    r.chart=v.uv;r.ao=v.ao;r.dye=float4(pigmentLinear(rgb24(m.rgb)),key);r.finish=m.finish;return r;
}
struct ModelCoat {float3 base,normal,f0;float rough,metalness,ao,skin,fibre;};
float3 modelNormal(float3 world,float3 n,float2 gx,float2 gy,float2 bump,float normalZ){
    // The cooked glTF maps use unit dP/dU and its handed perpendicular,
    // not the gradients of U and V. Those differ on skewed or stretched
    // charts. Recover the frame without dividing by a tiny UV determinant.
    float3 dx=ddx(world),dy=ddy(world);
    float det=gx.x*gy.y-gx.y*gy.x;
    // A flat RG8 swatch encodes zero as 127 or 128. Don't turn its half
    // code of bias into a rotating highlight or build a frame for it.
    [branch] if(det==0 || dot(bump,bump)<=2.01/(255.*255.))return n;
    float3 t=(dx*gy.y-dy*gx.y)*sign(det);
    t-=n*dot(n,t);
    t*=rsqrt(max(1.e-24,dot(t,t)));
    float3 b=cross(n,t)*sign(det*dot(n,cross(dx,dy)));
    return normalize(n*normalZ+t*bump.x+b*bump.y);
}
// Cut around the brow in head space, not in atlas coordinates. This keeps
// both halves of a seam together across the four independently packed kits.
float2 portraitFinish(inout float3 base,inout float rough,float2 q,float2 footprint,uint key){
    uint cover=key&3,stubble=(key>>2)&3,coating=(key>>4)&3;
    float edge=max(.018,.65*(footprint.y+.156*abs(q.x)*footprint.x));
    float brow=q.y-.245+.078*q.x*q.x;
    float crown=smoothstep(-edge,edge,brow);
    float band=1-smoothstep(.071-edge,.071+edge,abs(brow-.148));
    float across=max(.018,.65*footprint.x);
    float web=1-smoothstep(.042-across,.042+across,abs(abs(q.x)-.35));
    float trim=1-smoothstep(.019-edge,.019+edge,abs(abs(brow-.148)-.059));
    float3 shell=cover==0?float3(.64,.67,.69):cover==1?float3(1.26,1.17,1.07):1;
    if(cover!=3)shell*=lerp(1,(cover==2?1.55:.38)+trim*.22,band);
    if(cover==1)shell*=1-.48*web;
    base*=lerp(1,shell,crown);
    // The lens, its rubber surround and the warm chin strap share this
    // draw. Separate them before conditioning the flesh, not after rain.
    float lens=1-smoothstep(.26,.42,rough);
    float skin=saturate((base.r-base.g*1.43)*22)*(1-crown)*(1-lens)*saturate((.84-rough)*11);
    float jaw=-.39+.45*abs(q.x);
    float feather=.055+edge+.25*footprint.x;
    float beard=(1-smoothstep(jaw-feather,jaw+feather,q.y))*skin*(stubble*.19);
    // Keep the painted mouth and cheek relief visible through a shaded
    // beard. Pigment varies by wearer, not by the direction of the light.
    float3 tone=(key&64)?float3(.77,.72,.67):float3(1.08,1.09,1.08);
    float value=dot(base,float3(.2126,.7152,.0722));
    base=lerp(base,lerp(base,value.xxx,.16)*tone,skin);
    base*=1-beard*float3(1,.92,.78);
    rough=lerp(rough,.57+.22*beard,.44*skin);
    float3 tint=coating==0?float3(1.82,1.25,.64):coating==1?float3(.63,1.12,1.29):float3(.72,.78,.8);
    base*=lerp(1,tint,lens);
    rough=lerp(rough,coating==2?.29:.21,lens);
    return float2(skin*(1-beard),lens);
}

void roadFilm(inout float3 base,inout float rough,inout float metalness,float wash,
              float cavity,float up,float mud,float damp,bool rubber){
    // The cooker already puts scuffs on exposed edges. Let those show
    // through, polishing the high paint and trapping fines in the joints.
    float high=(1-damp)*(1-wash)*(1-cavity)*saturate((rough-.56)*6);
    rough-=high*(rubber?.035:.065);
    base*=1-.17*high;
    float hold=rubber?.12+.31*mud+.15*cavity:.023+.11*up+.16*cavity;
    float dust=hold*(.14+.86*wash)*smoothstep(.39,.64,rough)*(1-.68*damp);
    float3 powder=bounds.z==1?float3(.286,.195,.102):float3(.154,.121,.086);
    base=lerp(base,powder,dust);
    rough=lerp(rough,.86,dust);
    metalness*=1-dust;
}
ModelCoat modelCoat(ModelPixel input){
    const uint tile=input.finish>>16,finish=input.finish&65535u;bool glass=finish==3,rubber=finish==1,metal=finish==2,cloth=finish==4,skin=finish==5,blade=finish==7,marking=finish==6;
    float3 base=input.dye.rgb,N0=normalize(input.n);
    float2 uv=input.uv,ux=ddx(uv),uy=ddy(uv);
    float2 gx=ddx(input.chart),gy=ddy(input.chart);
    bool imported=(tile&0x8000u)!=0,packed=(tile&0x4000u)!=0;
    float rough,relief,metalness;float4 detail;
    float2 portrait=float2(skin?1:0,0);
    [branch] if(imported){
        float3 coord=float3(input.chart,(tile&0x3fffu)-1);
        float2 paintDx=gx,paintDy=gy;
        if(packed){
            // The 512px roster sheets share material charts on an 8px grid.
            // Beyond mip 3 a bilinear tap could read the adjacent uniform or glass.
            const float footprint=8./512.;
            float limit=footprint*rsqrt(max(footprint*footprint,max(dot(paintDx,paintDx),dot(paintDy,paintDy))));
            paintDx*=limit;paintDy*=limit;
        }
        float4 paint=importedPaint.SampleGrad(chartSampler,coord,paintDx,paintDy);
        detail=importedDetail.SampleGrad(chartSampler,coord,paintDx,paintDy);
        base=paint.rgb*lerp(float3(1,1,1),clamp(input.dye.rgb/pigmentLinear(float3(140,140,140)/255),.30,2.),.45);
        rough=paint.a;relief=1;metalness=detail.b;
        // Base kits use separate glass parts. Their smooth dielectric
        // paint isn't a glazing mask; retain variations in the satin coat.
        if(!packed && finish==0)rough+=.68*(1-metalness)*max(.62-rough,0);
        [branch] if(input.dye.a!=0)portrait=portraitFinish(base,rough,uv,abs(ux)+abs(uy),(uint)input.dye.a);
        if(finish==8u){
            // Char retains the donor's relief and paint wear, not its bright livery or clearcoat.
            float ash=.008+.13*dot(paint.rgb,float3(.2126,.7152,.0722));
            base=ash*float3(1,.91,.82);rough=max(.8,rough);metalness*=.16;
        }
    }else{
        // Metal Plate 02's brighter wear is registered to its smoother
        // patches. Use that signal for the undercoat as well as the relief.
        detail=photoDetail.SampleGrad(photoSampler,float3(uv,9),ux,uy);
        float wear=.67-detail.b;
        base*=.845+.25*wear;
        rough=glass?.17:metal?.36:rubber?.81:cloth?.88:skin?.66:blade?.54:marking?.64:finish==8u?.88:.60;
        relief=glass?.012:skin?.025:cloth?.05:rubber?.07:metal?.21:.115;
        rough-=wear*(glass?.04:.22);
        metalness=metal?.84:blade?.31:0;
        [branch] if(tile!=0){
            float2 chart=input.chart*2;
            uint2 quadrant=min((uint2)max(chart,0),1u);uint layer=(tile-1)*4+quadrant.x+2*quadrant.y;
            float4 art=unitLivery.SampleGrad(chartSampler,float3(chart-quadrant,layer),2*gx,2*gy);
            base*=art.rgb/pigmentLinear(.67.xxx);rough=art.a;
        }
        if(rubber)base=lerp(base,float3(.027,.025,.022),.22);
        if(glass)base=lerp(base*.16,float3(.014,.021,.023),.56);
        if(cloth){
            float2 band=saturate(1-130*(abs(ux)+abs(uy)));
            float2 yarn=4*abs(frac(uv*65)-.5)-1;
            base*=1+.023*dot(yarn,band);
        }
    }
    // Work from the dry masks. Packed vehicle bodies use Paint for the
    // whole assembly: smooth dielectric panes share a chart with enamel,
    // exposed alloy and gaskets. The interior pigment is not a metal F0.
    float glazing=glass?1:portrait.y;
    if(packed && finish==0)glazing=(1-smoothstep(.26,.38,rough))*(1-smoothstep(.20,.38,metalness));
    float fibre=cloth?smoothstep(.52,.80,rough)*(1-metalness)*saturate(1-portrait.x-portrait.y):0;
    if(cloth){
        float value=dot(base,float3(.2126,.7152,.0722));
        base=lerp(base,value.xxx,.09*fibre)*(1+fibre*(.12-.28*value));
        rough+=fibre*max(0,.86-rough);
    }
    float damp=(windWeather.w==1?windWeather.z:0)*saturate(.44+.56*N0.y);
    // Below the dust threshold roadFilm has no effect. A clean, dry pane
    // or polished alloy needs neither the wash texture nor the film math.
    bool dusty=imported && (finish==0 || blade || rubber) && rough>.39;
    // One filtered coverage field for fines and water. Project the broken
    // washes of the dirt capture in part space, including on constant-UV
    // swatches. Take derivatives outside the per-material branch.
    float2 run=(input.local.xz+input.local.y*float2(.39,-.31))*.46;
    float2 runDx=ddx(run),runDy=ddy(run);
    float wash=.5;
    [branch] if(dusty || damp>0){
        float dirt=photoBase.SampleGrad(photoSampler,float3(run,19),runDx,runDy).g;
        wash=saturate(.5+(dirt-.125)*7.2);
    }
    [branch] if(dusty){
        // Rolling gear and boots carry the simulation's ochre mud tint.
        float mud=saturate(2*(input.dye.r-input.dye.b));
        roadFilm(base,rough,metalness,wash,saturate(3*(1-detail.a)),saturate(N0.y),mud,damp,rubber);
    }
    metalness*=1-glazing;
    base*=1-.10*glazing;
    [branch] if(damp>0){
        float wet=smoothstep(.17,.94,.69*damp+.46*wash+.54*(1-detail.a));
        damp*=.46+.54*wet;
        float absorb=max(fibre,rubber?.58:0);
        base*=1-damp*lerp(.10,.40,absorb);
        // Cloth absorbs; rain levels rough paint but beads on an already
        // polished pane. Never collapse wet glazing to a pinprick lobe.
        float film=max(.19,rough-lerp(.19,.06,absorb));
        rough=lerp(rough,lerp(film,max(.22,rough),glazing),damp);
        relief*=1-.16*damp*(1-absorb);
    }
    rough=clamp(rough,.16,.98);
    float2 bump=(detail.rg*2-1)*relief;
    float normalZ=imported?sqrt(max(.001,1-dot(bump,bump))):1;
    float3 n=modelNormal(input.world,N0,gx,gy,bump,normalZ);
    // GGX uses alpha = roughness^2. Add footprint variance to alpha^2,
    // not alpha: this filters glints on moving curved panes and on the
    // boundary between two finishes without flattening matte cloth.
    float alpha=rough*rough;
    float4 slope=float4(n,alpha),nx=ddx(slope),ny=ddy(slope);
    ModelCoat c;c.base=base;c.normal=n;c.metalness=metalness;
    c.rough=sqrt(sqrt(saturate(alpha*alpha+min(.05,.16*(dot(nx,nx)+dot(ny,ny))))));
    c.ao=lerp(.34,1,saturate(input.ao))*(imported?detail.a:lerp(.90,1,detail.a));
    c.skin=portrait.x;
    c.fibre=fibre*(1-.81*damp);
    // Painted folds already contain local shade. Scatter a little light
    // back into them without lifting fully occluded or unlit surfaces.
    c.ao+=c.ao*(1-c.ao)*(.37*c.fibre+.63*c.skin);
    // Fibres have their own coloured grazing lobe. Dielectric paint and
    // glazing take the same water film as the ground, not a second clearcoat.
    float dielectric=(rubber || finish==8u?.027:.035)-.014*c.fibre-.009*c.skin;
    float3 coatF0=lerp(dielectric.xxx,float3(.044,.048,.052),glazing);
    c.f0=lerp(lerp(coatF0,.021,damp),base,metalness);
    return c;
}

// Use each view's actual eye and incident light. The diffuse fold sheen
// falls away when soaked; the skin lobe softens the lit terminator without
// admitting a key from behind the surface or through an occluder.
float3 modelScatter(ModelCoat c,float3 eye,float3 ambient,float3 direct,float noL){
    float edge=1-saturate(dot(c.normal,eye));
    float3 nap=(ambient+direct)*(.15*c.fibre*edge*edge);
    float3 tissue=(ambient+direct*(1-noL))*float3(.26,.21,.16)*c.skin;
    return lerp(c.base,sqrt(c.base),.44)*(nap+tissue)*c.ao;
}
#endif
