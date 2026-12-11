#include "landscape_volume.hlsli"
// Fractional linear irradiance from the same flashes/flames seen by the particle pass.
// No world lookup unless a receiver is both inside a light's sphere and faces it.
float3 activityIrradiance(float3 samplePos,float3 normal){
    float3 light=0;
    [loop] for(uint i=0;i<4;++i){
        float4 lamp=activityPos[i];if(lamp.w<=0)break;
        float3 origin=samplePos+normal*.044,offset=lamp.xyz-origin;
        float d2=dot(offset,offset),edge=1-d2*lamp.w;if(edge<=0 || d2<.0001)continue;
        float lengthToLamp=sqrt(d2);float3 incoming=offset/lengthToLamp;
        float facing=dot(normal,incoming);if(facing<=0)continue;
        float maxDistance=lengthToLamp-.045;
        [branch] if(maxDistance>0 && smoothTraceWorld(origin,incoming,maxDistance,false).mat!=0)continue;
        float falloff=edge*edge/(.30+d2);
        light+=activityColor[i].rgb*(activityColor[i].w*facing*falloff);
    }
    return light;
}
