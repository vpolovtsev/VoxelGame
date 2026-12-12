// Presentation geometry shared in intent with trace.hlsli::leafCluster/lamina
// and scene.hlsli::noise2. Physical casts never visit these functions.
struct FoliageView {
    V2 wind; // wind / sqrt(1 + length squared), as in the renderer
    Biome biome;
    float time;
};

float leafFrac(float v) { return v-std::floor(v); }
float leafBlend(float a,float b,float t) { return a+t*(b-a); }
float leafEase(float v) { return v*v*(3.f-2.f*v); }
float leafHash(float x,float z) {
    V3 q{leafFrac(x*.1031f),leafFrac(z*.1030f),leafFrac(x*.0973f)};
    float offset=dot(q,{q.y+33.33f,q.z+33.33f,q.x+33.33f});
    return leafFrac(((q.x+offset)+(q.y+offset))*(q.z+offset));
}
float leafNoise(float x,float z) {
    float i=std::floor(x),j=std::floor(z),u=leafEase(x-i),v=leafEase(z-j);
    return leafBlend(leafBlend(leafHash(i,j),leafHash(i+1,j),u),
                     leafBlend(leafHash(i,j+1),leafHash(i+1,j+1),u),v);
}

bool laminaHit(V3 local,V3 rayDir,float t,float end,V3 u,V3 v,V3 w,V3 radius,bool broad,Hit& hit) {
    V3 scale{1.f/radius.x,1.f/radius.y,1.f/radius.z};
    auto project=[&](V3 a){return V3{dot(a,u)*scale.x,dot(a,v)*scale.y,dot(a,w)*scale.z};};
    V3 q=project(local),d=project(rayDir);
    float a=dot(d,d),b=dot(q,d),c=dot(q,q)-1.f,disc=b*b-a*c;
    if(disc<0 || (b>=0 && c>=0))return false;
    // Match trace.hlsli: X² + Y²/8 + 7|Y|/8 + Z² = 1. Use the enclosing
    // ellipsoid to choose the wing, then solve that wing's quadratic.
    float rib=0;
    if(broad){
        rib=(q.y*a+d.y*std::max(0.f,-b-std::sqrt(disc))<0)?-.4375f:.4375f;
        a-=.875f*d.y*d.y;
        b+=d.y*(rib-.875f*q.y);
        c+=q.y*(2*rib-.875f*q.y);
        disc=b*b-a*c;
        if(disc<0 || (b>=0 && c>=0))return false;
    }
    float dt=std::max(0.f,c/(std::sqrt(std::max(0.f,disc))-b+1.e-9f));
    if(t+dt>=end)return false;
    V3 grad=q+d*dt;
    if(grad.y*rib<0)return false;
    if(broad)grad.y=.125f*grad.y+rib;
    V3 normal=u*(grad.x*scale.x)+v*(grad.y*scale.y)+w*(grad.z*scale.z);
    hit.distance=t+dt;
    hit.normal=normal*(1.f/std::sqrt(std::max(1.e-9f,dot(normal,normal))));
    return true;
}

bool foliageHit(const FoliageView& frame,Ray ray,const int cell[3],float t,float end,Hit& hit) {
    uint32_t key=mix(uint32_t(cell[0])*1597334677u^uint32_t(cell[1])*3812015801u^uint32_t(cell[2])*2798796415u);
    V3 r{float(key&1023u)*(1.f/1023.f),float((key>>10)&1023u)*(1.f/1023.f),float(key>>20)*(1.f/4095.f)};
    V3 center{(cell[0]+.5f)*Pitch,(cell[1]+.5f)*Pitch,(cell[2]+.5f)*Pitch};
    if(r.y<.035f)return false;
    if(r.y<.33f){
        float cluster=leafNoise(center.x*1.23f+center.y*.52f,center.z*1.23f-center.y*.36f);
        if(r.y<leafBlend(.035f,.33f,leafEase(sat((cluster-.40f)/(.78f-.40f)))))return false;
    }
    float gust=std::sin(dot(center,{.84f,.52f,.65f})+frame.time*1.61f)
              +.34f*std::sin(center.z*2.37f-frame.time*2.08f);
    V2 bend=frame.wind*gust;
    float angle=6.283f*r.x;
    V3 stem=norm(V3{std::cos(angle)+.48f*bend.x,r.y*.96f-.38f,std::sin(angle)+.48f*bend.z});
    V3 side=norm(cross({0,1,0},stem)),up=cross(stem,side);
    float twist=(r.z-.5f)*1.9f+.39f*gust,s=std::sin(twist),c=std::cos(twist);
    V3 v=side*c+up*s,w=up*c-side*s;
    bool needles=frame.biome==Biome::Tundra||((key>>4)&7u)==0;
    V3 radii=(needles?V3{.047f,.012f,.009f}:V3{.052f,.029f,.012f})*(.87f+.13f*r.y);
    auto room=[&](float uAxis,float vAxis,float wAxis){
        if(needles)return .009f;
        V3 extent{uAxis*radii.x,vAxis*radii.y,wAxis*radii.z};
        return std::max(0.f,.0622f-len(extent));
    };
    V3 ctr=center+V3{room(stem.x,v.x,w.x)*((2*r.x-1)*.78f+bend.x*.14f),
                     room(stem.y,v.y,w.y)*((2*r.y-1)*.78f),
                     room(stem.z,v.z,w.z)*((2*r.z-1)*.78f+bend.z*.14f)};
    V3 local{std::fma(ray.dir.x,t,ray.origin.x)-ctr.x,std::fma(ray.dir.y,t,ray.origin.y)-ctr.y,
             std::fma(ray.dir.z,t,ray.origin.z)-ctr.z};
    bool found=laminaHit(local,ray.dir,t,end,stem,v,w,radii,!needles,hit);
    if(needles){
        V3 tip=stem*.8f+v*.6f,wing=v*.8f-stem*.6f;
        if(laminaHit(local-wing*.010f,ray.dir,t,found?hit.distance:end,tip,wing,w,{.042f,.009f,.007f},false,hit))found=true;
    }
    if(found){hit.hit=true;hit.point=ray.origin+ray.dir*hit.distance;hit.material=Mat::Leaf;hit.cellCenter=center;}
    return found;
}
