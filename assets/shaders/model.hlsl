#include "scene.hlsli"
#include "trace.hlsli"
#include "activity_light.hlsli"
#include "landscape.hlsli"
#include "solar_transport.hlsli"
#include "pbr.hlsli"
#include "model_surface.hlsli"
float4 castVS(Vertex v,Model m):SV_Position{return sunProject(modelPoint(v.pos,m));}
float4 modelPS(ModelPixel input):SV_Target {
    uint finish=input.finish&65535u;bool skin=finish==5,glass=finish==3,imported=(input.finish&0x80000000u)!=0;
    ModelCoat coat=modelCoat(input);
    float3 base=coat.base,N0=normalize(input.n),L=sun.xyz;
    float rough=coat.rough,metalness=coat.metalness;
    float2 ux=ddx(input.uv),uy=ddy(input.uv);
    float3 dx=ddx(input.world),dy=ddy(input.world);
    float3 dualX=cross(dy,N0),dualY=cross(N0,dx);
    float3 tx=dualX*ux.x+dualY*uy.x,ty=dualX*ux.y+dualY*uy.y;
    // Divide the dual frame by the sign of its oriented area before
    // normalizing. Screen +Y points down; increasing mirrored U or V
    // independently reverses its cotangent through ux/uy, not both axes.
    float invFrame=sign(dot(dx,dualX))*rsqrt(max(1.e-12,max(dot(tx,tx),dot(ty,ty))));
    float2 bump=(coat.detail.rg*2-1)*coat.relief;
    float normalZ=imported?sqrt(max(.001,1-dot(bump,bump))):1;
    float3 N=normalize(N0*normalZ+invFrame*(tx*bump.x+ty*bump.y));
    // Filter the lobe at sub-pixel-sized details; this avoids sparkling white
    // pixels on distant wheel hubs and canopies without changing silhouettes.
    float3 dn0=ddx(N0),dn1=ddy(N0);rough=sqrt(saturate(rough*rough+min(.18,.38*(dot(dn0,dn0)+dot(dn1,dn1)))));
    float NoL=saturate(dot(N,L)),direct=1;
    bool surveyed=!columnKnown(clamp((int2)floor(input.world.xz),0,(int)bounds.x-1));
    [branch] if(sun.w!=0 && NoL>0){
        float3 start=input.world+N0*.012+L*.001;Contact blocker=smoothTraceWorld(start,L,sunRayReach(start),surveyed);
        direct=(blocker.mat!=0?.08:1)*(surveyed?1:modelLight(input.world+N0*.012));
    }
    float ambientOcclusion=lerp(.34,1,saturate(input.ao))*(imported?coat.detail.a:lerp(.90,1,coat.detail.a));
    float3 F0=lerp((glass?.046:skin?.027:.039).xxx,base,metalness);
    LocalIrradiance local=localIrradiance(input.world,N0,surveyed);
    float3 lamps=0;if(!surveyed)lamps=activityIrradiance(input.world,N0);
    // The actual coat roughness (including its pixel footprint) gates painted
    // bodywork, bare metal, blades and glazing. No scene rays on a uniform,
    // skin, tyre, scorched wreck coat, or marking. Never query actors here.
    bool glossy=finish==0 || finish==2 || glass || finish==7;
    bool evaluated;
    float3 radiance=lightSurface(base,metalness,F0,rough,ambientOcclusion,N,N0,input.world+N0*.004,direct,
                                local.openSky,local.bounced,lamps,glossy?1:0,lightCenter.w,surveyed,false,0u,evaluated);
    if(skin)radiance+=base*(1-metalness)*float3(.075,.024,.014)*solarSky.rgb*saturate(.5-.5*dot(N,L));
    return float4(displayColor(fieldRadiance(radiance,input.world)),1);
}
