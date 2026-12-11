#include "scene.hlsli"
#include "trace.hlsli"
#include "model_surface.hlsli"
#include "mirror_view.hlsli"
ModelPixel mirrorVS(Vertex v,Model m){
    ModelPixel r=modelVS(v,m);float3 d=r.world-centerSpan.xyz;
    float2 uv=mirrorPlane(d);float depth=dot(d,mirrorForward());
    r.sv=float4(2*uv*float2(1,-1),.5+depth/fieldDepthSpan(centerSpan.w,cameraBack.y),1);return r;
}
float4 mirrorPS(ModelPixel p):SV_Target {
    // A visible formation may straddle a visibility boundary. Suppress the
    // unknown fragment as well as whole unknown actors culled at submission.
    int2 column=(int2)floor(p.world.xz);
    if(any(column<0)||any(column>=(int)bounds.x)||!columnKnown(column))discard;
    ModelCoat coat=modelCoat(p);float3 n=normalize(p.n),v=-mirrorForward();
    float noL=saturate(dot(n,sun.xyz)),visibility=1;
    [branch] if(sun.w!=0 && noL>0){
        float3 start=p.world+n*.015+sun.xyz*.002;
        Contact h=traceMaterialVolume(start,sun.xyz,sunRayReach(start),false,false);
        visibility=h.mat!=0?.08:modelLight(start);
    }
    float3 f0=lerp(.04.xxx,coat.base,coat.metalness);
    float3 f=f0+(1-f0)*pow(1-saturate(dot(n,v)),5);
    float ao=lerp(.34,1,saturate(p.ao));
    float3 diffuse=(1-coat.metalness)*coat.base*(1-f)*(max(0,diffuseSky(n))*ao+keyIrradiance()*noL*visibility);
    float3 sky=solarEnvironment(reflect(-v,n),coat.rough)*f*ao;
    return float4(diffuse+sky,dot(p.world-centerSpan.xyz,mirrorForward()));
}
