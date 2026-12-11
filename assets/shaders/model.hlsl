#include "scene.hlsli"
#include "trace.hlsli"
#include "activity_light.hlsli"
#include "landscape_volume.hlsli"
#include "solar_transport.hlsli"
Texture2DArray<float4> unitLivery : register(t11);
Texture2DArray<float4> importedPaint : register(t22);
Texture2DArray<float4> importedDetail : register(t23);
SamplerState chartSampler : register(s2);

struct Vertex {float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD;float ao:OCCLUSION;};
struct Model {float4 a:AX;float4 b:AY;float4 c:AZ;float3 inverseScale2:INVSCALE;uint rgb:TINT;uint finish:FINISH;};
struct ModelPixel {
    float4 sv:SV_Position;float3 world:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;float2 chart:TEXCOORD1;float ao:OCCLUSION;
    nointerpolation float3 dye:COLOR;nointerpolation uint finish:FINISH;
};
float3 modelPoint(float3 v,Model m){return float3(m.a.w,m.b.w,m.c.w)+m.a.xyz*v.x+m.b.xyz*v.y+m.c.xyz*v.z;}
ModelPixel modelVS(Vertex v,Model m){
    ModelPixel r;r.world=modelPoint(v.pos,m);r.sv=project(r.world);
    // A=R*S; the normal matrix is R/S = A*(1/S^2), including on curved
    // mesh surfaces stretched into thin doors, windscreens and rotor blades.
    float3 k=v.n*m.inverseScale2;r.n=normalize(m.a.xyz*k.x+m.b.xyz*k.y+m.c.xyz*k.z);
    float longAxis=rsqrt(min(m.inverseScale2.x,min(m.inverseScale2.y,m.inverseScale2.z)));
    r.uv=v.uv*max(.12,longAxis*1.65);r.chart=v.uv;r.ao=v.ao;r.dye=pigmentLinear(rgb24(m.rgb));r.finish=m.finish;return r;
}
float4 castVS(Vertex v,Model m):SV_Position{return sunProject(modelPoint(v.pos,m));}
float4 modelPS(ModelPixel input):SV_Target {
    const uint tile=input.finish>>16,finish=input.finish&65535u;bool glass=finish==3,rubber=finish==1,metal=finish==2,cloth=finish==4,skin=finish==5,blade=finish==7,marking=finish==6;
    float3 base=input.dye,N0=normalize(input.n),V=cameraBack.xyz,L=sun.xyz;
    float2 uv=input.uv;float2 ux=ddx(uv),uy=ddy(uv);
    float3 dx=ddx(input.world),dy=ddy(input.world);
    float2 chart=input.chart*2,gx=ddx(chart),gy=ddy(chart);bool imported=(tile&0x8000u)!=0;
    float rough,relief,metalness;float4 detail;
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
        base=paint.rgb*lerp(float3(1,1,1),clamp(input.dye/pigmentLinear(.55.xxx),.30,2.),.45);
        rough=paint.a;relief=1;metalness=detail.b;
        if(finish==8u){
            // Char retains the donor's relief and paint wear, not its bright livery or clearcoat.
            float ash=.008+.13*dot(paint.rgb,float3(.2126,.7152,.0722));
            base=ash*float3(1,.91,.82);rough=max(.8,rough);metalness*=.16;
        }
    }else{
        // Tiled photo stock supplies the procedural models' wear and relief.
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
    if(!imported && rubber){base=lerp(base,float3(.027,.025,.022),.22);}
    if(!imported && glass){base=lerp(base*.16,float3(.014,.021,.023),.56);}
    if(!imported && cloth){
        float2 freq=uv*65,band=saturate(1-fwidth(freq)*1.4);
        float weave=dot(cos(freq*6.283)*band,float2(.5,.5));base*=1+.046*weave;
    }
    float damp=(windWeather.w==1?windWeather.z:0)*saturate(.44+.56*N0.y);
    rough=clamp(rough-damp*(cloth?.07:.21),.085,.98);base*=1-damp*(cloth?.21:rubber?.15:.05);
    float3 dualX=cross(dy,N0),dualY=cross(N0,dx);
    float3 tx=dualX*ux.x+dualY*uy.x,ty=dualX*ux.y+dualY*uy.y;
    // Divide the dual frame by the sign of its oriented area before
    // normalizing. Screen +Y points down; increasing mirrored U or V
    // independently reverses its cotangent through ux/uy, not both axes.
    float invFrame=sign(dot(dx,dualX))*rsqrt(max(1.e-12,max(dot(tx,tx),dot(ty,ty))));
    float2 bump=(detail.rg*2-1)*relief;
    float normalZ=imported?sqrt(max(.001,1-dot(bump,bump))):1;
    float3 N=normalize(N0*normalZ+invFrame*(tx*bump.x+ty*bump.y));
    // Filter the lobe at sub-pixel-sized details; this avoids sparkling white
    // pixels on distant wheel hubs and canopies without changing silhouettes.
    float3 dn0=ddx(N0),dn1=ddy(N0);rough=sqrt(saturate(rough*rough+min(.18,.38*(dot(dn0,dn0)+dot(dn1,dn1)))));
    float NoV=max(.035,saturate(dot(N,V))),NoL=saturate(dot(N,L));float3 H=normalize(V+L);
    float NoH=saturate(dot(N,H)),VoH=saturate(dot(V,H));float direct=1;
    bool surveyed=!columnKnown(clamp((int2)floor(input.world.xz),0,(int)bounds.x-1));
    [branch] if(sun.w!=0 && NoL>0){
        float3 start=input.world+N0*.012+L*.001;Contact blocker=smoothTraceWorld(start,L,sunRayReach(start),surveyed);
        direct=(blocker.mat!=0?.08:1)*(surveyed?1:modelLight(input.world+N0*.012));
    }
    float ambientOcclusion=lerp(.34,1,saturate(input.ao))*(imported?detail.a:lerp(.90,1,detail.a));
    float3 F0=lerp((glass?.046:skin?.027:.038).xxx,base,metalness);
    float3 F=F0+(1-F0)*pow(1-VoH,5);
    float alpha=rough*rough,a2=alpha*alpha,den=NoH*NoH*(a2-1)+1;
    float D=a2/max(.00001,3.141593*den*den);
    float G=.5/max(.001,NoL*sqrt(NoV*NoV*(1-a2)+a2)+NoV*sqrt(NoL*NoL*(1-a2)+a2));
    // keyIrradiance and diffuseSky already include the Lambert 1/pi.
    // Use the same diffuse exposure on a jacket, a car panel and the ground.
    float3 diff=base*(1-metalness);
    float3 radiance=keyIrradiance()*NoL*direct*(diff*(1-F)+3.141593*D*G*F);
    LocalIrradiance local=localIrradiance(input.world,N0,surveyed);
    radiance+=diff*(diffuseSky(N)*local.openSky+local.bounced)*ambientOcclusion;
    if(!surveyed)radiance+=diff*activityIrradiance(input.world,N0);
    // The roughness mip contains the convolved photographic environment.
    // Approximate the split-sum BRDF; do not paint a duplicate solar disc.
    float3 env=solarEnvironment(reflect(-V,N),rough);
    float4 split=rough*float4(-1,-.0275,-.572,.022)+float4(1,.0425,1.04,-.04);
    float a004=min(split.x*split.x,exp2(-9.28*NoV))*split.x+split.y;
    float2 brdf=float2(-1.04,1.04)*a004+split.zw;
    radiance+=env*max(0,F0*brdf.x+brdf.y)*local.openSky*lerp(.60,1,ambientOcclusion);
    if(skin)radiance+=diff*float3(.075,.024,.014)*solarSky.rgb*saturate(.5-.5*dot(N,L));
    return float4(displayColor(fieldRadiance(radiance,input.world)),1);
}
