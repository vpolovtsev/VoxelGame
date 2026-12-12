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
    ModelCoat coat=modelCoat(p);float3 n=coat.normal,v=-mirrorForward();
    float noL=saturate(dot(n,sun.xyz)),visibility=1;
    [branch] if(sun.w!=0 && noL>0){
        float3 start=p.world+normalize(p.n)*.015+sun.xyz*.002;
        visibility=modelLight(start);
        [branch] if(visibility>0){
            Contact h=traceMaterialVolume(start,sun.xyz,sunRayReach(start),false,false);
            visibility*=h.mat==0?1:h.mat==11?.32:.045;
        }
    }
    // Same GGX directional albedo fit as specularWeight in the primary
    // pass, without pulling the scene-reflection tracer into its own donor.
    float nv=max(.001,saturate(dot(n,v))),r=coat.rough;
    float a=1.04*(min((1-r)*(1-r),exp2(-9.28*nv))*(1-r)+.0425-.0275*r);
    float3 f=saturate(coat.f0*(1.04-.572*r-a)+(.022*r-.04+a));
    float3 ambient=max(0,diffuseSky(n)),direct=keyIrradiance()*noL*visibility;
    float3 diffuse=(1-coat.metalness)*coat.base*((1-f)*ambient*coat.ao+(1-coat.f0)*direct);
    [branch] if(coat.skin+coat.fibre>0)diffuse+=modelScatter(coat,v,ambient,direct,noL);
    float3 sky=solarEnvironment(reflect(-v,n),coat.rough)*f*lerp(.60,1,coat.ao);
    return float4(diffuse+sky,dot(p.world-centerSpan.xyz,mirrorForward()));
}
