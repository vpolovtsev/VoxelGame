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
    float3 t=(dx*gy.y-dy*gx.y)*sign(det);
    t-=n*dot(n,t);
    t*=rsqrt(max(1.e-24,dot(t,t))); // constant-UV swatches have no tangent
    float3 b=cross(n,t)*sign(det*dot(n,cross(dx,dy)));
    return normalize(n*normalZ+t*bump.x+b*bump.y);
}
// Cut around the brow in head space, not in atlas coordinates. This keeps
// both halves of a seam together across the four independently packed kits.
float2 portraitFinish(inout float3 base,inout float rough,float2 q,float2 footprint,uint key){
    uint cover=key&3,stubble=(key>>2)&3,coating=(key>>4)&3;
    float edge=max(.018,footprint.y*.65);
    float brow=q.y-.245+.078*q.x*q.x;
    float crown=smoothstep(-edge,edge,brow);
    float band=1-smoothstep(.071-edge,.071+edge,abs(brow-.148));
    float web=1-smoothstep(.042-edge,.042+edge,abs(abs(q.x)-.35));
    float trim=1-smoothstep(.019-edge,.019+edge,abs(abs(brow-.148)-.059));
    float3 shell=cover==0?float3(.64,.67,.69):cover==1?float3(1.26,1.17,1.07):1;
    if(cover!=3)shell*=lerp(1,(cover==2?1.55:.38)+trim*.22,band);
    if(cover==1)shell*=1-.48*web;
    base*=lerp(1,shell,crown);
    // Painted skin between the collar and the smoke lenses. Preserve the
    // artist's lip shadow, fold shading and reflected light in the cheeks.
    float skin=saturate((base.r-base.g*1.29)*23)*(1-crown);
    float cheeks=saturate((.04-q.y)*7)*skin;
    float jaw=-.32+.37*abs(q.x)-.075*cos(q.x*16);
    float beard=(1-smoothstep(jaw-edge,jaw+edge,q.y))*cheeks;
    base*=lerp(1,(key&64)?float3(.65,.54,.48):float3(1.10,1.07,1.01),cheeks);
    base*=1-beard*(stubble==3?.81:stubble*.22);
    float lens=saturate((.42-rough)*8);
    float3 tint=coating==0?float3(2.1,1.3,.56):coating==1?float3(.57,1.16,1.38):float3(.72,.78,.8);
    base*=lerp(1,tint,lens);
    rough=lerp(rough,coating==2?.31:.19,lens);
    return float2(skin*(1-lens)*(1-.72*beard),lens);
}
ModelCoat modelCoat(ModelPixel input){
    const uint tile=input.finish>>16,finish=input.finish&65535u;bool glass=finish==3,rubber=finish==1,metal=finish==2,cloth=finish==4,skin=finish==5,blade=finish==7,marking=finish==6;
    float3 base=input.dye.rgb,N0=normalize(input.n);
    float2 uv=input.uv,ux=ddx(uv),uy=ddy(uv);
    float2 chart=input.chart*2,gx=ddx(chart),gy=ddy(chart);bool imported=(tile&0x8000u)!=0;
    float rough,relief,metalness;float4 detail;
    float2 portrait=float2(skin?1:0,0);
    [branch] if(imported){
        float3 coord=float3(input.chart,(tile&0x3fffu)-1);
        float2 paintDx=.5*gx,paintDy=.5*gy;
        if(tile&0x4000u){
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
        [branch] if(input.dye.a!=0)portrait=portraitFinish(base,rough,uv,abs(ux)+abs(uy),(uint)input.dye.a);
        if(finish==8u){
            // Char retains the donor's relief and paint wear, not its bright livery or clearcoat.
            float ash=.008+.13*dot(paint.rgb,float3(.2126,.7152,.0722));
            base=ash*float3(1,.91,.82);rough=max(.8,rough);metalness*=.16;
        }
    }else{
        float3 scan=photoBase.SampleGrad(photoSampler,float3(uv,9),ux,uy).rgb;
        detail=photoDetail.SampleGrad(photoSampler,float3(uv,9),ux,uy);
        float stock=smoothstep(.035,.5,dot(scan,float3(.2126,.7152,.0722)));
        base*=lerp(.84,1.12,stock);
        rough=glass?.145:metal?.34:rubber?.84:cloth?.91:skin?.69:blade?.45:marking?.53:.57;
        relief=glass?.012:skin?.025:cloth?.05:rubber?.07:metal?.21:.115;
        rough+=((detail.b-.55)*.24+(stock-.5)*.12)*(glass?.22:1);
        metalness=metal?.84:blade?.31:0;
        if(tile!=0){
            uint2 quadrant=min((uint2)max(chart,0),1u);uint layer=(tile-1)*4+quadrant.x+2*quadrant.y;
            float4 art=unitLivery.SampleGrad(chartSampler,float3(chart-quadrant,layer),gx,gy);
            base*=art.rgb/pigmentLinear(.67.xxx);rough=art.a;
        }
    }
    if(!imported && rubber)base=lerp(base,float3(.027,.025,.022),.22);
    if(!imported && glass)base=lerp(base*.16,float3(.014,.021,.023),.56);
    if(!imported && cloth){
        float2 freq=uv*65,band=saturate(1-fwidth(freq)*1.4);
        float weave=dot(cos(freq*6.283)*band,float2(.5,.5));base*=1+.046*weave;
    }
    // A shared head chart contains cloth, lenses and exposed skin. Do not
    // give the glass a fabric nap or let a wet weave become polished metal.
    float fibre=cloth?smoothstep(.46,.79,rough)*(1-metalness)*saturate(1-portrait.x-portrait.y):0;
    float damp=(windWeather.w==1?windWeather.z:0)*saturate(.44+.56*N0.y);
    [branch] if(damp>0){
        // Water collects along recessed joints and drains down panels. Stay
        // in the part's frame across atlas seams, turns and mirror views.
        float2 run=input.local.xz+input.local.y*float2(.18,-.23);
        float runoff=noise2(run*8.4);
        float wet=smoothstep(.17,.94,.69*damp+.46*runoff+.54*(1-detail.a));
        damp*=.46+.54*wet;
        float absorb=max(fibre,rubber?.58:0);
        base*=1-damp*lerp(.08,.39,absorb);
        rough-=damp*lerp(.24,.065,absorb);
    }
    rough=clamp(rough,.085,.98);
    float2 bump=(detail.rg*2-1)*relief;
    float normalZ=imported?sqrt(max(.001,1-dot(bump,bump))):1;
    float3 n=modelNormal(input.world,N0,gx,gy,bump,normalZ);
    // Broaden the lobe where a pixel spans changing paint normals as well
    // as curved geometry. Both views use the footprint of their own raster.
    float3 nx=ddx(n),ny=ddy(n);
    ModelCoat c;c.base=base;c.normal=n;c.metalness=metalness;
    c.rough=sqrt(saturate(rough*rough+min(.18,.38*(dot(nx,nx)+dot(ny,ny)))));
    c.ao=lerp(.34,1,saturate(input.ao))*(imported?detail.a:lerp(.90,1,detail.a));
    c.skin=portrait.x;
    c.fibre=fibre*(1-.81*damp);
    float dielectric=lerp(glass?.046:.039,.027,c.skin);
    c.f0=lerp(lerp(dielectric.xxx,float3(.047,.052,.058),portrait.y),base,metalness);
    return c;
}
#endif
