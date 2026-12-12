// Local-space scenery is rasterized once into the ordinary editable lattice.
// There are no render-only buildings, baked window masks or collision proxies.
void World::stampBackedPanel(const ShellShape& s,uint8_t frame){
    const viewShell::FrameShape panel(s);
    int lo[3],end[3];const int dim[3]={size*8,ceiling,size*8};
    for(int i=0;i<3;++i){
        float r=std::abs(s.axisXMat[i])+std::abs(s.axisYSurvey[i])+std::abs(s.axisZ[i]);
        lo[i]=std::max(0,cell(s.centerKind[i]-r));
        end[i]=std::min(dim[i],cell(s.centerKind[i]+r)+1);
    }
    // The world AABB only finds candidates. Its lower X face can be the
    // *excluded* canonical +X face on a mirrored fender. Classify the exact
    // cell centre with the same world-space dual basis as visibility/picking.
    for(int z=lo[2];z<end[2];++z)for(int x=lo[0];x<end[0];++x){
        bool used=false;
        for(int y=lo[1];y<end[1];++y){
            if(!panel.inside(viewShell::center({x,y,z})))continue;
            set(x,y,z,panel.mat);used=true;
        }
        if(used&&frame)setColumnFrame(x,z,frame);
    }
    addShellShape(s);
}

namespace {
struct Painter {
    World& w;
    Frame f;
    float floor;
    uint8_t yawCode;
    // An address-stable palette: physical finishes don't change with the
    // building's owner, the camera, or the order in which lifts were poured.
    uint8_t palette=0;
    bool storefront=false;
    void dress(bool shop=false){
        palette=uint8_t(16+(mix(uint32_t(cell(f.c.x))*1597334677u^uint32_t(cell(f.c.z))*3812015801u)&15u));
        storefront=shop;
    }
    // Each installed course owns a disjoint half-open local-space region.
    // Rectangular masonry and timber can be cut exactly on their assembly
    // joints. Compound roof skins and hardware are lifted as complete pieces.
    bool section=false,cap=true;
    float left=0,right=0,bottom=0,top=0;
    Painter(World& world,V2 p,float yaw,bool orient=true):w(world),f(p,yaw),floor(w.ground(p)),
        yawCode(orient?uint8_t(1+(std::lround(yaw*(255.f/(2*Pi)))%255+255)%255):0){}
    void recordColumn(int x,int z) {if(yawCode)w.setColumnFrame(x,z,yawCode);}
#include "scenery_hulls.inl"

    template<class Brush> void columns(float x0,float z0,float x1,float z1,Brush brush) {
        auto r=bounds(f,x0,z0,x1,z1);
        int endX=std::min(w.size*8,r.x1),endZ=std::min(w.size*8,r.z1);
        for(int z=std::max(0,r.z0);z<endZ;++z)for(int x=std::max(0,r.x0);x<endX;++x) {
            V2 q=f.point((x+.5f)*Pitch,(z+.5f)*Pitch);
            if(q.x>=x0 && q.x<x1 && q.z>=z0 && q.z<z1)brush(x,z,q.x,q.z);
        }
    }
    // Use half-open, centre-sampled spans on all three axes, including the
    // shared boundary between an opening and its lintel or glazing.
    int firstY(float y) const {return int(std::ceil((floor+y)*BrickEdge-.5f));}
    void span(int x,int z,float y0,float y1,Mat m) {
        int lo=std::max(0,firstY(y0)),hi=std::min(ceiling,firstY(y1));
        if(lo<hi && m!=Mat::Air)recordColumn(x,z);
        for(int y=lo;y<hi;++y)w.set(x,y,z,m);
    }
    template<class Brush> void volume(V3 a,V3 b,Brush brush) {
        int lo=std::max(0,firstY(a.y)),hi=std::min(ceiling,firstY(b.y));
        columns(a.x,a.z,b.x,b.z,[&](int x,int z,float u,float v){
            bool used=false;
            for(int y=lo;y<hi;++y){
                Mat m=brush(u,(y+.5f)*Pitch-floor,v);
                if(m!=Mat::Air){w.set(x,y,z,m);used=true;}
            }
            if(used)recordColumn(x,z);
        });
    }
    void box(float x0,float y0,float z0,float x1,float y1,float z1,Mat m,Ink ink=Ink::None) {
        const float l=x0,r=x1,b=y0,t=y1;
        if(section){
            x0=std::max(x0,left);x1=std::min(x1,right);
            if(x0>=x1||y0>=top||y1<=bottom)return;
            // A cap may overhang its last control by a fraction of one cell.
            // Keep that authored face with the course carrying the control.
            if(y0<bottom&&firstY(y0)<firstY(bottom))y0=bottom;
            if(y1>top&&firstY(y1)>firstY(top))y1=top;
        }
        int lo=std::max(0,firstY(y0)),hi=std::min(ceiling,firstY(y1));
        if(section && lo>=hi)return; // no controls in this slice to carry an analytic face
        if(lo<hi)columns(x0,z0,x1,z1,[&](int x,int z,float,float){
            if(m!=Mat::Air)recordColumn(x,z);
            for(int y=lo;y<hi;++y)w.set(x,y,z,m);
        });
        if(m==Mat::Glass && palette && ink==Ink::None && std::max(r-l,z1-z0)>.24f && t-b>.2f) {
            // A lift splits at the centre of the plot and on horizontal
            // courses. Keep the *original* window frame across those seams.
            // Kind 0 (box) has 24 free fractional bits: X trim + side, then
            // omitted lower and upper margins, all in 1/128 map units.
            bool side=z1-z0>r-l;
            auto margin=[](float a){return unsigned(std::lround(a*128));};
            unsigned end=side?0u:(x0>l?std::min(127u,margin(x0-l)):r>x1?128u+std::min(127u,margin(r-x1)):0u);
            unsigned trim=end|(std::min(255u,margin(y0-b))<<8)|(std::min(255u,margin(t-y1))<<16);
            // Hash the unsliced bay. Reconstructing an address on the GPU
            // from rounded trim can select two rooms inside the same pane.
            const unsigned room=mix(uint32_t(cell(l+r))*1597334677u ^ uint32_t(cell(b+t))*3812015801u ^
                                    uint32_t(cell(z0+z1))*2798796415u ^ palette)&15u;
            const uint8_t stock=uint8_t(128u|((palette&6u)<<4)|(side?16u:0u)|room);
            boxHull(x0,y0,z0,x1,y1,z1,m,ink,stock,trim/16777216.f);
        }else boxHull(x0,y0,z0,x1,y1,z1,m,ink);
    }
    void ellipse(V3 p,V3 r,Mat m,Ink ink=Ink::None) {
        volume(p-r,p+r,[=](float x,float y,float z){
            float a=(x-p.x)/r.x,b=(y-p.y)/r.y,c=(z-p.z)/r.z;
            return a*a+b*b+c*c<=1?m:Mat::Air;
        });
        hull(1,p,{r.x,0,0},{0,r.y,0},{0,0,r.z},m,ink);
    }
    void pole(V3 a,V3 b,float r,Mat m,Ink ink=Ink::None) {
        V3 v=b-a;float inv=1.f/std::max(.000001f,dot(v,v));
        volume({std::min(a.x,b.x)-r,std::min(a.y,b.y)-r,std::min(a.z,b.z)-r},
               {std::max(a.x,b.x)+r,std::max(a.y,b.y)+r,std::max(a.z,b.z)+r},
               [=](float x,float y,float z){
                   V3 q=V3{x,y,z}-a,d=q-v*sat(dot(q,v)*inv);
                   return dot(d,d)<=r*r?m:Mat::Air;
               });
        capsuleHull(a,b,r,m,ink);
    }
};
}
#include "scenery_buildings.inl"
#include "scenery_streets.inl"
#include "scenery_facilities.inl"
#include "scenery_props.inl"
#include "scenery_spaceport.inl"

void World::prop(Prop k,V2 center,float yaw,uint32_t seed){
    bool orient=k!=Prop::Pine && k!=Prop::Broadleaf && k!=Prop::Cactus && k!=Prop::Scrub && k!=Prop::Stump &&
                k!=Prop::Boulder && k!=Prop::Hedge && k!=Prop::Heath && k!=Prop::Saltbush;
    Painter p(*this,center,yaw,orient);Dice rng{seed};float s=.87f+.13f*rng.next();
    if(k==Prop::House || k==Prop::Shop || k==Prop::Apartment || k==Prop::Shed || k==Prop::PayloadHall)
        p.dress(k==Prop::Shop);
    switch(k){
    case Prop::Pine:       pine(p,rng,s);break;
    case Prop::Broadleaf:  broadleaf(p,rng,s);break;
    case Prop::Apartment:  urbanResidence(p,rng);break;
    case Prop::Shop:       urbanBusiness(p,rng);break;
    case Prop::House:      villageHome(p,rng);break;
    case Prop::Shed:       shed(p,rng);break;
    case Prop::Tower:      tower(p);break;
    case Prop::Boulder:    boulder(p,rng,s);break;
    case Prop::Wreck:      roadsideCar(p,true,seed);break;
    case Prop::Cactus:     cactus(p,rng,s);break;
    case Prop::StreetLamp: streetLamp(p);break;
    case Prop::ParkedCar:  roadsideCar(p,false,seed);break;
    case Prop::UtilityBox: utilityBox(p);break;
    case Prop::Fence:      fence(p);break;
    case Prop::HayBale:    hayBale(p,s);break;
    case Prop::Stump:      stump(p,rng,s);break;
    case Prop::Scrub:      scrub(p,rng,s);break;
    case Prop::PayloadHall: payloadHall(p);break;
    case Prop::LaunchTower: launchTower(p);break;
    case Prop::BusStop:    busStop(p,seed);break;
    case Prop::Refuse:     refuse(p,rng);break;
    case Prop::Crates:     crateStack(p,rng);break;
    case Prop::Hedge:case Prop::Heath:case Prop::Saltbush: vergeBush(p,rng,k);break;
    case Prop::Count: break;
    }
}
namespace {
constexpr int lastLift=9;
bool kit(Build k){return k==Build::Mine||k==Build::Wire||k==Build::TankTrap;}
void paintFacility(Painter& p,Build k,V2 h,int owner){
 if(k==Build::HQ||k==Build::Barracks||k==Build::MotorPool||k==Build::Airfield||k==Build::Bunker)p.dress();
 float x=h.x,z=h.z;constexpr Mat marks[]={Mat::MarkBlue,Mat::MarkRed,Mat::MarkGold,Mat::MarkGreen};Mat mark=marks[uint32_t(owner)%4],steel=Mat::Steel,wall=Mat::Concrete;
 if(k==Build::HQ)commandHouse(p,x,z,mark);
 else if(k==Build::Barracks)barracks(p,x,z,mark);
 else if(k==Build::MotorPool)motorPool(p,x,z,mark);
 else if(k==Build::Airfield)airfield(p,x,z,mark);
 else if(k==Build::Bunker)bunker(p,x,z,mark);
 else if(k==Build::Trench){p.box(-x,-.53f,-z,x,.24f,z,Mat::Air);p.box(-x,-.58f,-z,x,-.40f,z,Mat::Wood);for(int j:{-1,1}){float q=j*(z-.13f);p.box(-x,-.45f,q-.12f,x,.23f,q+.12f,Mat::Wood);for(int i=-2;i<=2;++i)p.box(i*x*.43f-.095f,-.41f,q-.13f,i*x*.43f+.095f,.34f,q+.13f,Mat::Soil);}p.box(-.23f,.22f,z-.25f,.23f,.35f,z,mark);}
 else if(k==Build::Mine){p.ellipse({0,.10f,0},{x,.18f,z},steel);p.box(-.13f,.24f,-.13f,.13f,.32f,.13f,mark);}
 else if(k==Build::Wire){for(int j=-1;j<=1;++j)p.box(j*(x-.10f)-.09f,-.21f,-.09f,j*(x-.10f)+.09f,.44f,.09f,Mat::Wood);p.pole({-x+.09f,.26f,0},{x-.09f,.26f,0},.085f,steel);V3 prev{-x+.09f,.22f,z-.095f};for(int j=1;j<=42;++j){float f=j/42.f,t=f*12*Pi;V3 point{(2*f-1)*(x-.09f),.22f+.14f*std::sin(t),(z-.095f)*std::cos(t)};p.pole(prev,point,.088f,steel);prev=point;}}
 else if(k==Build::TankTrap){for(int j:{-1,1})p.pole({-x+.13f,.04f,j*(z-.14f)},{x-.13f,.96f,-j*(z-.14f)},.13f,steel);p.pole({x-.13f,.04f,0},{-x+.13f,.96f,0},.14f,steel);p.ellipse({0,.50f,0},{.23f,.19f,.24f},wall);}
}
void installLift(World& w,Fabric& rec,int lift){
 Painter p(w,rec.center,rec.yaw);p.floor=rec.floor;
 if(kit(rec.kind)){
    // Small devices are fitted on the crew's stand and set in one operation.
    if(lift!=lastLift)return;
 }else{
    p.section=true;p.left=p.bottom=-float(WorldHeight);p.right=p.top=float(WorldHeight);
    const float x=rec.half.x;
    p.cap=lift==lastLift;
    if(rec.kind==Build::Trench){
        // Dig, lay duckboards and shore each length before advancing the cut.
        p.left=-x+2*x*lift/(lastLift+1);p.right=-x+2*x*(lift+1)/(lastLift+1);
    }else if(lift<3){
        // The apron/formwork goes down in three pours; not a ready-made floor.
        p.top=.125f;
        if(lift)p.left=-x+2*x*lift/3;
        if(lift<2)p.right=-x+2*x*(lift+1)/3;
    }else if(lift<lastLift){
        constexpr float course[]={.125f,.5f,.875f,1.125f};int row=(lift-3)/2;
        p.bottom=course[row];p.top=course[row+1];
        if((lift-3)%2)p.left=0;else p.right=0;
    }else p.bottom=1.125f;
 }
 paintFacility(p,rec.kind,rec.half,rec.owner);
}
}
Stamp World::stamp(Build k,V2 center,float yaw,int owner,bool ready){
 auto& a=*impl;auto h=spec(k).half;Painter p(*this,center,yaw);
 a.structures.emplace_back();auto& rec=a.structures.back();rec.stamp={size*8,ceiling,size*8,0,0,0,0};
 rec.center=center;rec.half=h;rec.axis={p.f.k,-p.f.s};rec.kind=k;rec.floor=p.floor;rec.yaw=yaw;rec.owner=owner;
 a.author=uint32_t(a.structures.size());rec.stamp.token=(generation<<32)|a.author;
 if(ready||k==Build::HQ){paintFacility(p,k,h,owner);rec.lift=lastLift;}
 else{installLift(*this,rec,0);rec.lift=0;}
 rec.stamp.solids=rec.remaining;
 if(!rec.remaining && rec.lift!=lastLift){
    // No exposed fabric yet (e.g. a carried kit, or a pour on existing concrete).
    int cx=cell(center.x),cz=cell(center.z),cy=cell(p.floor);rec.stamp={cx,cy,cz,cx+1,cy+1,cz+1,0,rec.stamp.token};
 }
 if(rec.remaining||rec.lift!=lastLift){rec.reservation=int(a.reservations.size());a.reservations.push_back(a.author);}
 else{a.dropShells(*this,a.author);rec.stamp={};}
 if(rec.lift!=lastLift&&blocksOnUnits(k)){a.worksites.push_back(a.author);++a.editSerial;}
 if(rec.lift==lastLift&&k==Build::Wire&&rec.remaining)a.wires.push_back(a.author);
 a.author=0;return rec.stamp;
}
bool World::buildTo(Stamp& s,float progress){
 auto& a=*impl;auto id=uint32_t(s.token);
 if(!id||id>a.structures.size())return false;auto& rec=a.structures[id-1];
 if(rec.stamp.token!=s.token||rec.reservation<0||rec.lift==lastLift)return false;
 int to=kit(rec.kind)?(progress>=1?lastLift:0):std::clamp(int(progress*(lastLift+1)),0,lastLift);
 if(to<=rec.lift)return false;
 a.author=id;int before=rec.remaining;
 if(kit(rec.kind))installLift(*this,rec,lastLift);
 else for(int lift=rec.lift+1;lift<=to;++lift)installLift(*this,rec,lift);
 a.author=0;rec.stamp.solids+=rec.remaining-before;rec.lift=to;s=rec.stamp;
 if(to==lastLift){
    if(blocksOnUnits(rec.kind)){a.unlist(a.worksites,id);++a.editSerial;}
    if(rec.kind==Build::Wire&&rec.remaining)a.wires.push_back(id);
 }
 return true;
}
float World::integrity(const Stamp&s)const{auto id=uint32_t(s.token);if(!id||id>impl->structures.size())return 0;auto&b=impl->structures[id-1];if(b.stamp.token!=s.token)return 0;return b.stamp.solids?float(b.remaining)/b.stamp.solids:float(b.reservation>=0&&b.lift<lastLift);}
void World::retire(const Stamp& s){
 auto id=uint32_t(s.token);
 if(id&&id<=impl->structures.size()&&impl->structures[id-1].stamp.token==s.token){
    impl->release(id);if(!impl->structures[id-1].remaining)impl->dropShells(*this,id);
 }
}
bool World::belongs(const Stamp& s, V3 inside) const {
    const auto id = uint32_t(s.token);
    if (!id || id > impl->structures.size()) return false;
    const auto& bounds = impl->structures[id - 1].stamp;
    if (bounds.token != s.token) return false;
    if (!(inside.x >= bounds.x0 * Pitch && inside.x < bounds.x1 * Pitch &&
          inside.y >= bounds.y0 * Pitch && inside.y < bounds.y1 * Pitch &&
          inside.z >= bounds.z0 * Pitch && inside.z < bounds.z1 * Pitch)) return false;
    const int x = cell(inside.x), y = cell(inside.y), z = cell(inside.z);
    return impl->ownerAt(*this,x,y,z)==id;
}
void World::ruin(const Stamp& supplied){
 auto&a=*impl;uint32_t id=uint32_t(supplied.token);if(!id||id>a.structures.size())return;
 const auto& rec=a.structures[id-1];if(rec.stamp.token!=supplied.token)return;
 if(!rec.remaining){a.release(id);a.dropShells(*this,id);return;}
 const Stamp s=rec.stamp;Dice rng{mix(uint32_t(s.x0+53*s.z0))};std::vector<Grain> rubble;
 for(int y=s.y0;y<s.y1;++y)for(int z=s.z0;z<s.z1;++z)for(int x=s.x0;x<s.x1;++x){auto it=a.owners.find(Impl::id(*this,x,y,z));if(it==a.owners.end()||it->second[local(x,y,z)]!=id)continue;Mat m=get(x,y,z);set(x,y,z,Mat::Air);if(rng.next()<.14f)rubble.push_back({x,y,z,m==Mat::Wood?Mat::Wood:Mat::Rubble});}
 for(auto g:rubble){int x=g.x+fi(3*rng.sym()),z=g.z+fi(3*rng.sym());if(!Impl::valid(*this,x,0,z))continue;int y=a.col(*this,x,z).land;while(y<ceiling&&get(x,y,z)!=Mat::Air)++y;if(y<=g.y+2)set(x,y,z,g.m);}
 V2 p{(s.x0+s.x1)*Pitch*.5f,(s.z0+s.z1)*Pitch*.5f};effects.push_back({FxKind::Dust,Mat::Rubble,{p.x,ground(p)+.3f,p.z},{0,1.3f,0},2.4f,rng.key});
}
