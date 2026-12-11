// Included in game.cpp; all contact positions are made by the fixed simulation.
namespace {
struct RunningPatch {float left,right,axle,halfWidth,spacing;};
// Fitted belt centrelines / last loaded road wheel or rear tyre axle, in body
// rest space (+Z forward). A single tread rectangle carries several grouser
// repeats. These are physical model dimensions, independent of atlas/D3D load.
constexpr RunningPatch tankPatch[]={
    {-.353f,.350f,-.556f,.073f,.175f},{-.426f,.428f,-.540f,.098f,.183f},
    {-.357f,.347f,-.403f,.070f,.166f},{-.413f,.415f,-.553f,.090f,.192f}};
constexpr RunningPatch artilleryPatch[]={
    {-.462f,.446f,-.748f,.090f,.204f},{-.377f,.381f,-.583f,.079f,.196f},
    {-.377f,.381f,-.583f,.079f,.196f},{-.462f,.446f,-.748f,.090f,.204f}};
constexpr RunningPatch tirePatch[]={
    {-.353f,.250f,-.504f,.055f,.174f},{-.300f,.301f,-.470f,.067f,.186f},
    {-.253f,.253f,-.640f,.048f,.154f},{-.264f,.264f,-.474f,.049f,.158f}};
V2 atPatch(V2 p,V2 forward,float x,float z){return p+V2{forward.z,-forward.x}*x+forward*z;}
}

void SurfaceMarks::step(float dt,const Atmos& air){
    // Snow gradually covers relief; rain rounds its edges. Returning to clear
    // cannot reveal a print that has already filled in. No per-mark tick work.
    float weather=air.weather==Weather::Snow?9.f:air.weather==Weather::Rain?3.f:0.f;
    exposure+=dt*(1.f+weather*sat(air.intensity));
    if(exposure<nextSweep)return;
    nextSweep=exposure+8.f;
    for(auto i=bins.begin();i!=bins.end();){auto& b=i->second;
        // Linearize only a full, overwritten bin before pruning old elements.
        if(b.oldest&&std::any_of(b.marks.begin(),b.marks.end(),[&](const SurfaceMark& m){return m.expires<=exposure;})){
            std::rotate(b.marks.begin(),b.marks.begin()+b.oldest,b.marks.end());b.oldest=0;
        }
        b.marks.erase(std::remove_if(b.marks.begin(),b.marks.end(),[&](const SurfaceMark& m){return m.expires<=exposure;}),b.marks.end());
        if(b.marks.empty())i=bins.erase(i);else ++i;
    }
}

bool SurfaceMarks::press(World& w,ContactKind kind,V2 p,float yaw,float halfWidth,float halfLength,float loadY,float born){
    if(p.x<0||p.z<0||p.x>=w.size||p.z>=w.size)return false;
    const float ground=w.ground(p);
    const int x=int(p.x*BrickEdge),z=int(p.z*BrickEdge),base=int(ground*BrickEdge);
    if(!base)return false;
    const Mat bed=w.get(x,base-1,z);
    // Don't paint across open water, down a cut or onto the soil underneath a
    // stair/deck. A roof clear overhead, by itself, is not a false floor.
    const bool vehicle=kind==ContactKind::Tread||kind==ContactKind::Tire;
    if(bed==Mat::Air||bed==Mat::Water)return false;
    if(w.height(p)>ground&&(w.get(x,base,z)!=Mat::Air||w.stepHeight(p)>ground))return false;
    if(std::abs(w.terrainSupport(p)-loadY)>(vehicle?.46f:.23f))return false;
    const auto s=w.conditions(p);
    const bool earth=bed==Mat::Grass||bed==Mat::Clay||bed==Mat::Soil||bed==Mat::Sand||bed==Mat::Aggregate;
    const float imprint=std::max(.90f*s.snow,earth?.65f+.35f*s.wet:(vehicle?.26f:.12f)+.28f*s.wet);
    w.pressContact(p,yaw,halfWidth,halfLength,vehicle);
    if(source!=&w||generation!=w.generation){bins.clear();source=&w;generation=w.generation;}
    SurfaceMark m{p,w.terrainSupport(p),yaw,halfWidth,halfLength,born,exposure+lifetime(kind),w.witnessSubstrate(),kind,uint8_t(255.f*imprint+.5f)};
    auto& b=bins[key(int(p.x)/BinEdge,int(p.z)/BinEdge)];
    constexpr unsigned capacity=1024; // revisiting a busy crossing replaces the oldest local relief only
    if(b.marks.size()<capacity)b.marks.push_back(m);
    else {b.marks[b.oldest]=m;b.oldest=(b.oldest+1)%capacity;}
    return true;
}

void SurfaceMarks::memberStep(World& w,Id actor,Kind kind,int identity,const MemberPose& a,const MemberPose& b,float start,float dt){
    if(b.travelPhase<=a.travelPhase||(a.pos.x==b.pos.x&&a.pos.z==b.pos.z))return;
    const bool loaded=kind==Kind::AntiTank&&identity==0;
    const float stride=gait::stride(identity,loaded),seed=gait::memberOffset(gait::actorOffset(actor),identity);
    // Exactly the same half-cycle boundaries as the two fitted heels, not
    // timer-based steps. Crossing a boundary is (start,end], including on a
    // fractional final stride; Stop or a blocked member cannot replant it.
    const double first=2*(double(a.travelPhase)/stride+seed),last=2*(double(b.travelPhase)/stride+seed);
    for(int beat=int(std::floor(first))+1;beat<=last;++beat){
        const float t=float((beat-first)/(last-first)),yaw=a.yaw+t*std::remainder(b.yaw-a.yaw,2*Pi);
        const V2 f=front(yaw),root=a.pos+(b.pos-a.pos)*t;const bool left=beat%2!=0;
        const float x=left?-.064f:.067f,reach=.5f*stride*gait::stance(loaded);
        const auto foot=left?ContactKind::LeftBoot:ContactKind::RightBoot;
        const float halfWidth=left?.023f:.0245f,halfLength=left?.057f:.0585f,load=a.y+(b.y-a.y)*t;
        if(!press(w,foot,atPatch(root,f,x,reach),yaw,halfWidth,halfLength,load,start+t*dt))
            press(w,foot,atPatch(root,f,x,0),yaw,halfWidth,halfLength,load,start+t*dt);
    }
}

void SurfaceMarks::vehicleStep(World& w,Kind k,Faction faction,Wheelpaths& carry,V2 a,V2 b,float ay,float by,float start,float dt){
    if(a.x==b.x&&a.z==b.z)return;
    const RunningPatch* row=k==Kind::Tank?tankPatch:k==Kind::Artillery?artilleryPatch:k==Kind::Jammer?tirePatch:nullptr;
    if(!row)return;
    const auto& r=row[int(faction)];const auto kind=k==Kind::Jammer?ContactKind::Tire:ContactKind::Tread;
    const V2 fa=front(ay),fb=front(by);const float ha=w.terrainSupport(a),hb=w.terrainSupport(b);
    for(int i=0;i<2;++i){const float x=i?r.right:r.left;
        const V2 begin=atPatch(a,fa,x,r.axle),end=atPatch(b,fb,x,r.axle),d=end-begin;
        const float distance=len(d);if(distance==0)continue;
        // Integrate the two chords independently: the outside run goes farther
        // on a turn. Stamp the path tangent, including a sideways slip; the
        // residual survives Stop, a bog or a new order without bridging it.
        const float yaw=bearing(d);float next=r.spacing-carry[i];
        for(;next<=distance;next+=r.spacing){const float t=next/distance;
            press(w,kind,begin+d*t,yaw,r.halfWidth,r.spacing*.52f,ha+(hb-ha)*t,start+dt*t);
        }
        carry[i]=r.spacing-(next-distance);
    }
}
