// Low-frequency diffuse transport uses the editable two-level voxel DDA, not
// the camera depth buffer. A sender can be off screen or behind the viewer.
// Direct silhouettes use the more precise authored/smoothed surface walker.
struct LocalIrradiance {float3 bounced; float openSky;};
LocalIrradiance localIrradiance(float3 p,float3 normal,bool surveyed){
    LocalIrradiance result;result.bounced=0;result.openSky=1;
    const float reach=2.8;
    if(sun.w==0 || p.y>bounds.y+reach)return result;
    // Continuous orthonormal frame except at the downward pole. Keep rays
    // world-locked (no temporal glitter, camera-dependent bounce or history).
    float3 n=normalize(normal);float a=rcp(max(.0001,1+n.y)),b=-n.x*n.z*a;
    float3 u=float3(1-n.x*n.x*a,-n.x,b),v=float3(b,-n.z,1-n.z*n.z*a);
    if(n.y<-.9999){u=float3(1,0,0);v=float3(0,0,-1);}
    float3 origin=p+n*.096;
    uint count=(uint)solarSky.w;
    [loop] for(uint i=0;i<count;++i){
        float2 disk=i==0?float2(.98,.199):(count==2?float2(-.98,-.199):(i==1?float2(-.662,.750):float2(-.318,-.948)));
        float3 ray=.90*(disk.x*u+disk.y*v)+.43589*n;
        // The diffuse footprint covers many leaflets. Gather real occupied
        // leaf voxels with fractional coverage rather than intersecting the
        // sub-voxel wind-bent lamina individually on both transport legs.
        Contact h=traceMaterialVolume(origin,ray,reach,surveyed,false);
        if(!h.mat)continue;
        float w=(1-smoothstep(.025,reach,h.distance))*(.55+.45*saturate(dot(h.n,-ray)))/count;
        if(h.mat==11)w*=.42;
        result.openSky-=.78*w;
        float3 hit=origin+h.distance*ray;
        // Trace the incident leg only when this face is turned into the light.
        // Once in unmapped ground, even the sender's illumination is survey-only.
        bool historic=surveyed || !columnKnown(clamp((int2)floor((hit-h.n*.002).xz),0,(int)bounds.x-1));
        float incidence=saturate(dot(h.n,sun.xyz));
        [branch] if(incidence>0){
            float3 start=hit+h.n*.019+sun.xyz*.001;
            Contact caster=traceMaterialVolume(start,sun.xyz,sunRayReach(start),historic,false);
            incidence*=caster.mat==0?1:caster.mat==11?.32:0;
            if(!historic)incidence*=modelLight(start);
        }
        float3 albedo=pigment(h.mat);albedo*=albedo; // diffuse mean in linear light
        result.bounced+=w*albedo*(diffuseSky(h.n)+keyIrradiance()*incidence);
    }
    return result;
}
