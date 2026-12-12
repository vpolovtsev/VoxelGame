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

// Common fitted leather bounds (FGR2, all outfits). Keep fixed-tick
// contacts independent of when or whether a renderer loads an atlas.
constexpr gait::Shoe boots[]={
    {{-.06586f,.0407433f,-.02146f},{-.0638341f,.0287433f,.0009764f},{.0231702f,.02828f,.0569689f},-.02828f},
    {{ .06586f,.0407433f,-.02146f},{ .06664145f,.02852545f,-.00051795f},{.02453915f,.02849785f,.05842515f},-.02849785f}
};

// A wall can return the same step height as the street. Check all cells
// touching the projected shoe, excluding the floor and overhead courses.
bool bootInSolid(const World& w,V3 station,V2 forward,const gait::Shoe& shoe,const gait::Footing& boot){
    const V3 local=boot.ankle+boot.dir(shoe.center-shoe.pivot),half=shoe.half;
    const V2 centre=atPatch(xz(station),forward,local.x,local.z);
    const float cy=station.y+local.y;
    const float hy=std::abs(boot.x.y)*half.x+std::abs(boot.y.y)*half.y+std::abs(boot.z.y)*half.z;
    auto horiz=[&](V3 v){return V2{forward.z*v.x+forward.x*v.z,forward.z*v.z-forward.x*v.x};};
    const V2 x=horiz(boot.x)*half.x,y=horiz(boot.y)*half.y,z=horiz(boot.z)*half.z;
    const float hx=std::abs(x.x)+std::abs(y.x)+std::abs(z.x),hz=std::abs(x.z)+std::abs(y.z)+std::abs(z.z);
    const int x1=int((centre.x+hx)*BrickEdge),z1=int((centre.z+hz)*BrickEdge);
    const int y0=int((cy-hy+.0001f)*BrickEdge),y1=int((cy+hy)*BrickEdge);
    for(int iz=int((centre.z-hz)*BrickEdge);iz<=z1;++iz)for(int ix=int((centre.x-hx)*BrickEdge);ix<=x1;++ix){
        const V2 cell{(ix+.5f)*Pitch,(iz+.5f)*Pitch};
        const int top=int(w.height(cell)*BrickEdge);
        if(top<=y0||top<=int(w.ground(cell)*BrickEdge))continue;
        // An AABB alone folds a free boot under the hip just for passing
        // a diagonal jamb. Test the normals of all three projected edges.
        const V2 delta=cell-centre;
        auto apart=[&](V2 side){V2 n{-side.z,side.x};
            return std::abs(dot(n,delta))>std::abs(dot(n,x))+std::abs(dot(n,y))+std::abs(dot(n,z))+.5f*Pitch*(std::abs(n.x)+std::abs(n.z));};
        if(apart(x)||apart(y)||apart(z))continue;
        const int floor=int(w.stepHeight(cell)*BrickEdge);
        // A two-course tread is walkable from ABOVE, but its riser
        // still blocks a rolling toe that is entirely below the top.
        if(floor*Pitch>cy+hy)return true;
        for(int iy=std::max(y0,floor);iy<=std::min(y1,top-1);++iy){
            const Mat m=w.get(ix,iy,iz);
            if(m!=Mat::Air&&m!=Mat::Fabric&&m!=Mat::Leaf&&m!=Mat::Water)return true;
        }
    }
    return false;
}
}

gait::Footing gait::constrainedStrike(const World* w,V3 station,V2 forward,const Shoe& shoe,V3 shift,float splay,Roll roll){
    const V3 centre=shoe.center-shoe.pivot;
    const float left=centre.x-shoe.half.x,right=centre.x+shoe.half.x;
    const float heel=centre.z-shoe.half.z,toe=centre.z+shoe.half.z;
    const float flat=-centre.y-shoe.bottom;
    auto fit=[&](V2 offset,float angle,Footing& out){
        const V2 ankle=xz(shoe.pivot)+offset;
        const float c=angle?std::cos(angle):1,s=angle?std::sin(angle):0;
        float level=0,a=0,d=0;
        V3 x{1,0,0},y{0,1,0},z{0,0,1};
        if(w){
            auto sample=[&](float u,float v){
                return figureSupportHeight(*w,atPatch(xz(station),forward,ankle.x+c*u+s*v,ankle.z+c*v-s*u))-station.y;
            };
            const float lh=sample(left,heel),rh=sample(right,heel),lt=sample(left,toe),rt=sample(right,toe);
            if(std::max({std::abs(lh),std::abs(rh),std::abs(lt),std::abs(rt)})>.23f)return false;
            if(lh==lt&&lh==rh&&lh==rt)level=lh;
            else{
                a=std::clamp((rh+rt-lh-lt)/(.00001f+4*shoe.half.x),-.6f,.6f);
                d=std::clamp((lt+rt-lh-rh)/(.00001f+4*shoe.half.z),-.6f,.6f);
                x=norm(V3{1,a,0});y=norm(V3{-a,1,-d});z=cross(x,y);
                // Highest residual supports a convex ridge; planes stay flush.
                level=std::max({lh-a*left-d*heel,rh-a*right-d*heel,lt-a*left-d*toe,rt-a*right-d*toe});
            }
        }
        const float height=level+shift.y+flat*(y.y-a*y.x-d*y.z);
        if(angle){
            auto turn=[&](V3 v){return V3{c*v.x+s*v.z,v.y,c*v.z-s*v.x};};
            x=turn(x);y=turn(y);z=turn(z);
        }
        out={{ankle.x,height,ankle.z},x,y,z,level};
        if(roll.s){
            out.ankle=out.ankle+y*roll.dy+z*roll.dz;
            out.y=y*roll.c+z*roll.s;out.z=z*roll.c-y*roll.s;
        }
        return !w||!bootInSolid(*w,station,forward,shoe,out);
    };
    Footing best;
    if(fit(xz(shift),splay,best))return best;
    // A shortened step must still be supported over the whole sole. At a
    // riser even neutral may straddle two courses; find a station on this
    // side of the lip before extending back towards the requested print.
    V2 start{};
    if(!fit(start,0,best)){
        const float clear=shoe.half.z+.004f;
        bool found=false;
        for(V2 candidate:{V2{0,clear},V2{0,-clear},V2{-shoe.center.x,0},V2{-shoe.center.x,clear},V2{-shoe.center.x,-clear}}){
            if(fit(candidate,0,best)){start=candidate;found=true;break;}
        }
        if(!found){
            // Only an isolated station on broken rubble or an occupied
            // footprint has no clear extent. Seat at the live root itself.
            return {{0,flat+shift.y,0}};
        }
    }
    float clear=0,blocked=1;
    for(int i=0;i<6;++i){
        const float t=(clear+blocked)*.5f;Footing candidate;
        if(fit(start+(xz(shift)-start)*t,splay*t,candidate)){clear=t;best=candidate;}
        else blocked=t;
    }
    return best;
}

namespace {
V2 printCenter(const World& w,SolePlant plant,int side,float reach){
    const auto& shoe=boots[side];
    const V2 f=front(plant.yaw);
    const V3 station{plant.root.x,figureSupportHeight(w,plant.root),plant.root.z};
    const auto contact=gait::constrainedStrike(&w,station,f,shoe,{0,0,reach},0,{});
    const V3 center=contact.ankle+contact.dir(shoe.center-shoe.pivot);
    return atPatch(plant.root,f,center.x,center.z);
}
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

void SurfaceMarks::press(World& w,ContactKind kind,V2 p,float yaw,float halfWidth,float halfLength,float loadY,float born){
    if(p.x<0||p.z<0||p.x>=w.size||p.z>=w.size)return;
    const float ground=w.ground(p);
    const int x=int(p.x*BrickEdge),z=int(p.z*BrickEdge),base=int(ground*BrickEdge);
    if(!base)return;
    const Mat bed=w.get(x,base-1,z);
    // Don't paint across open water, down a cut or onto the soil underneath a
    // stair/deck. A roof clear overhead, by itself, is not a false floor.
    const bool vehicle=kind==ContactKind::Tread||kind==ContactKind::Tire;
    if(bed==Mat::Air||bed==Mat::Water)return;
    if(w.height(p)>ground&&(w.get(x,base,z)!=Mat::Air||w.stepHeight(p)>ground))return;
    if(std::abs(w.terrainSupport(p)-loadY)>(vehicle?.46f:.23f))return;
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
}

void SurfaceMarks::memberStep(World& w,Id actor,Kind kind,int identity,const MemberPose& a,const MemberPose& b,float start,float dt){
    gait::eachHeel(actor,kind,identity,a,b,[&](int side,float t,SolePlant plant,float reach){
        const auto foot=side?ContactKind::RightBoot:ContactKind::LeftBoot;
        const auto half=boots[side].half;
        press(w,foot,printCenter(w,plant,side,reach),plant.yaw,half.x,half.z,a.y+(b.y-a.y)*t,start+t*dt);
    });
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
