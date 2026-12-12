// Realtime transport. Visibility and material evaluation stay at client
// resolution. Only ray *complexity* changes with the lighting quality.
// Subpixel occluders use occupied leaf volumes, not thousands of independent
// moving lamina intersections in the shadow of every branch.
float nativeOcclusion(float3 p,bool surveyed){
    uint m=materialAtScene(p,surveyed);
    return m==0?0:m==11?.42:1;
}
float nativeSky(float3 start,float3 n,bool surveyed){
    // A short bent cone for ground contact and the underside of ledges.
    // Survey receivers never query an edited, out-of-view neighbour.
    float3 a=start+n*.26, b=start+n*.59;
    float3 u=normalize(cross(abs(n.x)<.8?float3(1,0,0):float3(0,0,1),n));
    float3 v=cross(n,u),e=.50*u+.22*v,s=-.22*u+.50*v;
    float sky=nativeOcclusion(a+e,surveyed)+nativeOcclusion(a-e,surveyed)+
              nativeOcclusion(a+s,surveyed)+nativeOcclusion(a-s,surveyed);
    return 1-.126*sky-.21*nativeOcclusion(b,surveyed);
}
// Some fitted panels are thinner than their occupied backing. Walk to
// the end of just that contiguous support along the outgoing ray. Do
// not translate the lamp, widen a gap or jump past a different material.
Contact nativeShadow(float3 start,float3 d,float reach,bool surveyed,uint backing){
    float skip;
    Contact hit=glossContact(start,d,reach,surveyed,backing,skip);
    [branch] if(backing && hit.mat==backing && hit.distance==0){
        // A grazing ray along a thin recessed fascia can outlast the
        // normal gloss clearance. Check actual fitted lips along this
        // segment, keeping unrelated opaque material in the voxel march.
        float3 source;uint printed;
        Contact fitted=authoredTrace(start,d,reach,surveyed,source,printed);
        int3 stepDir=int3(sign(d));float3 inv=rcp(d+float3(d==0));
        int3 cell=entryCell(start,d,inv,stepDir,0,.125);
        [loop] for(int i=0;i<64;++i){
            float3 next=nextPlane(cell,.125,start,inv,stepDir);float edge=least(next);
            if(edge>=fitted.distance)return fitted;
            cell+=stepDir*int3(next<=edge);
            uint m=readCell(cell,surveyed);
            if(m==backing)continue;
            if(m)return contact(edge,entryNormal(next,edge,stepDir),m);
            float t=min(fitted.distance,edge+.00016);
            Contact raw=traceMaterialVolume(mad(d,t,start),d,fitted.distance-t,surveyed,false);
            raw.distance+=t;
            if(raw.mat)return raw;
            return fitted;
        }
    }
    return hit;
}
float nativeSun(Receiver r,float3 n,float3 origin,uint backing){
    if(sun.w==0)return 1;
    float light=1;
    [branch] if(dot(n,sun.xyz)>0 || r.mat==11){
        Contact h=nativeShadow(origin,sun.xyz,sunRayReach(origin),r.surveyed,backing);
        if(h.mat==11){
            // Needle and blade masks remain visually porous. The optical
            // path through the next branch, rather than the entry face,
            // differentiates the canopy interior from the last few twigs.
            float3 crown=origin+h.distance*sun.xyz;
            float depth=.58*(materialAtScene(crown+sun.xyz*.46,r.surveyed)==11)+
                        .42*(materialAtScene(crown+sun.xyz*1.07,r.surveyed)==11);
            light=lerp(.43,.105,depth);
        }else if(h.mat!=0)light=.045;
        if(!r.surveyed)light*=modelLight(r.p+n*.005);
    }
    return light;
}
float3 nativeLamps(float3 p,float3 n,uint backing){
    float3 sum=0;
    [loop] for(int i=0;i<4;++i){
        float4 src=activityPos[i];if(src.w<=0)break;
        float3 delta=src.xyz-p;float d2=dot(delta,delta),atten=1-d2*src.w;
        if(atten<=0 || d2<=.0001)continue;
        float distance=sqrt(d2);float3 d=delta/distance;
        float incidence=dot(d,n);if(incidence<=0)continue;
        Contact h=nativeShadow(p,d,distance-.045,false,backing);
        if(h.mat==0)sum+=activityColor[i].rgb*(activityColor[i].w*incidence*atten*atten/(.30+d2));
    }
    return sum;
}
float3 nativeLighting(Receiver r,SurfaceResponse mat,Condition c,float canopy){
    float3 n=r.n;
    float3 origin=r.p+n*(r.mode==3?.012:.095);
    if(r.ground && !r.outside && r.mode==0){
        float h=landHeight(landAt((int2)floor(r.p.xz*8),r.surveyed));
        origin=r.p+n*.012;origin.y=max(r.p.y+.065,floor(h*8+.5)*.125+.003);
    }
    uint backing=0;
    [branch] if(r.mode==3 && materialAtScene(origin,r.surveyed)==r.mat)backing=r.mat;
    float shade=nativeSun(r,n,origin,backing);
    float skyVis=1;
    if(highLight && sun.w!=0 && !r.outside)skyVis=nativeSky(origin,n,r.surveyed);
    if(r.mat==11)skyVis*=lerp(.99,.53,canopy);
    float3 N=normalize(n+mat.bump),V=cameraBack.xyz,L=sun.xyz;
    float dielectric=r.mat==14?.021:r.mat==15?.020:r.mat==13?.046:lerp(.039,.021,c.pool);
    float3 f0=lerp(dielectric.xxx,mat.base,mat.metal);
    float3 indirect=(1-skyVis)*float3(.19,.16,.13)*solarSky.rgb;
    float3 lamps=0;
    [branch] if(!r.surveyed && activityPos[0].w>0)lamps=nativeLamps(origin,n,backing);
    bool evaluated;
    float3 lit=lightSurface(mat.base,mat.metal,f0,mat.rough,mat.ao,N,n,r.p+n*.003,
                            shade,skyVis,indirect,lamps,highLight && !r.outside?c.gloss:0,
                            lightCenter.w,r.surveyed,n.y>.96 && !r.surveyed,r.mat,evaluated);
    if(r.mat==11){
        float back=saturate(.35-.65*dot(n,L)),rim=.32+.68*saturate(dot(-V,L));
        lit+=mat.base*float3(.80,1,.51)*keyIrradiance()*(back*rim*skyVis*shade*.33*(1-canopy));
    }
    return lit+float3(1.25,.25,.022)*c.emissive;
}
