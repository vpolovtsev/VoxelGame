#ifndef FIELD_MIRROR_VIEW
#define FIELD_MIRROR_VIEW
// A second orthographic view of this frame's posed meshes, seen from *under*
// horizontal receivers. Unlike player-screen reflections it includes undersides
// and offscreen senders. RGB is linear radiance; A is signed world-space depth
// along the reflected view ray. A cleared texel is at infinity, not black paint.
Texture2D<float4> mirrorAtlas : register(t46);
cbuffer MirrorView : register(b5) {float4 mirrorField;} // reciprocal spans, atlas dimensions (zero if inactive)
float3 mirrorForward(){return cameraBack.xyz*float3(-1,1,-1);}
float3 mirrorUp(){return cameraUp.xyz*float3(-1,1,-1);}
float2 mirrorPlane(float3 v){return float2(dot(v,cameraRight.xyz),-dot(v,mirrorUp()))*mirrorField.xy;}
float4 mirrorTexel(int2 q){
    if(any(q<0)||any(q>=int2(mirrorField.zw)))return float4(0,0,0,65504);
    return mirrorAtlas.Load(int3(q,0));
}
struct MirrorFootprint {float2 start,drift,q,sub,span,units;float z0,dt,fit;};
MirrorFootprint mirrorFootprint(float3 origin,float3 ray,float maxTravel,float rough){
    MirrorFootprint f=(MirrorFootprint)0;
    if(mirrorField.z==0 || maxTravel<=.02)return f;
    float3 forward=mirrorForward();float cosine=dot(ray,forward);
    // The atlas is a directional layer, not an omnidirectional probe: leave
    // steeply tilted surfaces to the volumetric trace, rather than stretching
    // a reflected tank across a wall or drawing its inaccessible far side.
    if(cosine<.944)return f;
    float2 dims=mirrorField.zw, unitsPerTexel=rcp(dims*mirrorField.xy);
    float fit=smoothstep(.944,.992,cosine)*(1-smoothstep(.14,.28,unitsPerTexel.y));
    if(fit<=0)return f;
    float2 start=(.5+mirrorPlane(origin-centerSpan.xyz))*dims,drift=mirrorPlane(ray)*dims;
    float z0=dot(origin-centerSpan.xyz,forward),dt=rcp(cosine);
    float t=(mirrorTexel(int2(floor(start))).w-z0)*dt;
    // A ripple perturbs the ray. Reproject at the measured mesh depth, and
    // acquire a second possible silhouette along the ray on a first miss.
    if((t<=0||t>=maxTravel) && dot(drift,drift)*maxTravel*maxTravel>1){
        t=(mirrorTexel(int2(floor(start+drift*(.38*maxTravel)))).w-z0)*dt;
    }
    t=(t>0 && t<maxTravel)?t:min(1.0,maxTravel);
    f.start=start;f.drift=drift;f.q=start+drift*t;f.sub=frac(f.q-.5);
    f.span=max(1,min(8,rough*rough*t*.32/unitsPerTexel));f.units=unitsPerTexel;
    f.z0=z0;f.dt=dt;f.fit=fit;return f;
}
float4 mirrorCandidate(MirrorFootprint f,int k,float reach,out float3 toTexel){
    toTexel=0;
    float2 delta=float2(k&1,k>>1)-f.sub;int2 px=int2(floor(f.q+delta*f.span));
    float4 s=mirrorTexel(px);float dz=s.w-f.z0,travel=dz*f.dt;
    if(travel<=.008 || dz>=reach)return 0;
    float2 residual=abs(px+.5-(f.start+f.drift*travel))/f.span;
    float w=(1-abs(delta.x))*(1-abs(delta.y))*saturate(1.5-max(residual.x,residual.y))*f.fit;
    float2 lateral=(px+.5-f.start)*f.units;
    toTexel=cameraRight.xyz*lateral.x-mirrorUp()*lateral.y+mirrorForward()*dz;
    return w*float4(s.rgb,1);
}
#endif
