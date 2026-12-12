#include "scene.hlsli"
#include "trace.hlsli"
#include "activity_light.hlsli"
#include "landscape.hlsli"
#include "solar_transport.hlsli"
#include "pbr.hlsli"
#include "model_surface.hlsli"
float4 castVS(Vertex v,Model m):SV_Position{return sunProject(modelPoint(v.pos,m));}
float4 modelPS(ModelPixel input):SV_Target {
    uint finish=input.finish&65535u;bool glass=finish==3;
    ModelCoat coat=modelCoat(input);
    float3 N0=normalize(input.n),N=coat.normal,L=sun.xyz;
    float NoL=saturate(dot(N,L)),direct=1;
    bool surveyed=!columnKnown(clamp((int2)floor(input.world.xz),0,(int)bounds.x-1));
    [branch] if(sun.w!=0 && NoL>0){
        float3 start=input.world+N0*.012+L*.001;Contact blocker=smoothTraceWorld(start,L,sunRayReach(start),surveyed);
        direct=(blocker.mat==0?1:blocker.mat==11?.32:.045)*(surveyed?1:modelLight(input.world+N0*.012));
    }
    LocalIrradiance local=localIrradiance(input.world,N0,surveyed);
    float3 lamps=0;if(!surveyed)lamps=activityIrradiance(input.world,N0);
    // The actual coat roughness (including its pixel footprint) gates painted
    // bodywork, bare metal, blades and glazing. No scene rays on a uniform,
    // skin, tyre, scorched wreck coat, or marking. Never query actors here.
    bool glossy=finish==0 || finish==2 || glass || finish==7;
    bool evaluated;
    float3 radiance=lightSurface(coat.base,coat.metalness,coat.f0,coat.rough,coat.ao,N,N0,input.world+N0*.004,direct,
                                local.openSky,local.bounced,lamps,glossy?1:0,lightCenter.w,surveyed,false,0u,evaluated);
    // The front of a face and a fold of woven cloth do not roll off like
    // painted steel. Keep these diffuse lobes under the same sun occlusion.
    [branch] if(coat.skin+coat.fibre>0){
        float facing=saturate(dot(N,cameraBack.xyz));
        float edge=1-facing;edge*=edge;
        float3 illumination=local.openSky*max(0,diffuseSky(N))+local.bounced+
                            direct*keyIrradiance()*NoL;
        float3 nap=lerp(coat.base,sqrt(coat.base),.38);
        radiance+=nap*illumination*(edge*coat.fibre*coat.ao*.28);
        float wrap=saturate(.47-.47*dot(N,L));
        radiance+=coat.base*(1-coat.metalness)*float3(.26,.078,.042)*
                  (solarSky.rgb*local.openSky+direct*keyIrradiance()*NoL)*(coat.skin*wrap*coat.ao);
    }
    return float4(displayColor(fieldRadiance(radiance,input.world)),1);
}
