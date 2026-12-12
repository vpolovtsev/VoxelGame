// Calibrated open-sky HDR photographs. Mips are preconvolved GGX lobes, not box-filtered radiance.
TextureCubeArray<float3> skyProbes : register(t10);
// SolarLight's green sky multiplier rises from .29 at twilight to 1 in
// daylight. Keep the low-light response independent of the daylight exposure.
float daylight(){return saturate((solarSky.g-.29)/.71);}
float3 fieldSky(float3 direction,float roughness) {
    float level=saturate(roughness)*7;
    float3 result=skyProbes.SampleLevel(photoSampler,float4(direction,0),level);
    [branch] if(windWeather.z>.002)
        result=lerp(result,skyProbes.SampleLevel(photoSampler,float4(direction,1),level),saturate(windWeather.z));
    // The probes have unit hemispherical luminance. Recover the actual
    // illumination from the same upward cosine integral as diffuse surfaces;
    // the clear-sky specular lobe must not fill shadows with a white veil.
    // The baked lower hemisphere is Earth return, not open sky. Soften its
    // horizon by the width of the sampled GGX lobe.
    const float3 Y=float3(.2126,.7152,.0722);
    float3 up=skyDome[0].rgb+skyDome[1].rgb+skyDome[3].rgb;
    float exposure=dot(up,Y)/dot(solarSky.rgb,Y);
    float width=.70*roughness*roughness;
    float sky=smoothstep(-.13-width,.03+width,direction.y);
    return result*lerp(1,exposure,daylight()*sky);
}
