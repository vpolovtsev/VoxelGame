// Calibrated open-sky HDR photographs. Mips are preconvolved GGX lobes, not box-filtered radiance.
TextureCubeArray<float3> skyProbes : register(t10);
float3 fieldSky(float3 direction,float roughness) {
    float level=saturate(roughness)*7;
    float3 result=skyProbes.SampleLevel(photoSampler,float4(direction,0),level);
    [branch] if(windWeather.z>.002)
        result=lerp(result,skyProbes.SampleLevel(photoSampler,float4(direction,1),level),saturate(windWeather.z));
    return result;
}
