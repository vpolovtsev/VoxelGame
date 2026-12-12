#include "game.hpp"
#include "freight_pose.hpp"
#include "tank_secondary.hpp"
#include <limits>
#include <utility>

namespace vf {
namespace {
// Logistics and mobility remain simulation values. Combat and radio data live in equipment.cpp.
constexpr UnitSpec roster[] = {
 {55,6,86,2.8f,13,.85f,Build::Barracks,false,false},
 {75,8,70,2.6f,13,.72f,Build::Barracks,false,false},
 {132,12,210,3,16,.91f,Build::MotorPool,false,true},
 {124,13,94,2.55f,12,.9f,Build::MotorPool,false,true},
 {49,6,40,6.3f,26,.4f,Build::Airfield,true,false},
 {66,6,48,6.8f,19,.45f,Build::Airfield,true,false},
 {41,4,25,8.2f,12,.3f,Build::Airfield,true,false},
 {162,16,128,8.9f,21,1.15f,Build::Airfield,true,false},
 {119,11,108,5.4f,17,.96f,Build::Airfield,true,false},
 {89,9,82,3.4f,14,.75f,Build::MotorPool,false,false}
};
constexpr BuildSpec fabric[] = {
 {"Command house",0,0,{2.4f,2.1f}}, {"Barracks",92,7,{1.9f,1.5f}},
 {"Motor pool",145,10,{2.1f,1.8f}}, {"Flight deck",165,12,{2.5f,2}},
 {"Sector bunker",65,5,{1.3f,1.05f}}, {"Field trench",32,3,{1.65f,.65f}},
 {"Mine cluster",22,1,{.35f,.35f}}, {"Wire belt",18,2,{1.3f,.3f}},
 {"Tank trap",29,3,{.75f,.55f}}
};
constexpr const char* callsigns[4][10] = {
 {"Rifle section","Anti-armor section","M1A2 SEP","M109A7 Paladin","Recon UAV","Switchblade 600","FPV flight","F-16 Falcon","AH-64 Apache","Signal carrier"},
 {"Rifle section","Anti-armor section","Type 99A","PLZ-05","Recon UAV","CH-901","FPV flight","J-10","Z-10","Signal carrier"},
 {"Rifle section","Anti-armor section","T-90A","2S19 Msta","Recon UAV","Lancet-3","FPV flight","Flanker","Mi-24 Hind","R-330Zh Zhitel"},
 {"Rifle section","Anti-armor section","Karrar","Raad-2","Recon UAV","Meraj-521","FPV flight","F-4 Phantom","AH-1 Cobra","Signal carrier"}
};
constexpr float tick=SimulationStep;
constexpr float fullHP[] = {410,192,235,218,144,85,12,28,50};
constexpr int K=int(Kind::Count), B=int(Build::Count);
static_assert(sizeof(roster)/sizeof(*roster)==K && sizeof(fabric)/sizeof(*fabric)==B);
Faction slotFaction(Faction first,int slot){return Faction((int(first)+slot)%int(Faction::Count));}
bool squad(Kind k){return k==Kind::Rifle || k==Kind::AntiTank;}
bool works(Build b){return b==Build::Barracks || b==Build::MotorPool || b==Build::Airfield;}
bool holds(Build b){return b==Build::Bunker || b==Build::Trench;}
bool armed(Kind k){return k!=Kind::Recon && k!=Kind::Jammer;}
bool disposable(Kind k){return k==Kind::Loiter || k==Kind::FPV;}
bool canLay(Kind k){return squad(k)||k==Kind::Artillery||k==Kind::Plane;}
bool engages(const Game&,const Unit&,Kind target);
float d2(V2 a,V2 b){auto d=a-b;return dot(d,d);}
V2 front(float yaw){return {std::sin(yaw),std::cos(yaw)};}
float bearing(V2 d){return std::atan2(d.x,d.z);}
float turn(float a,float b,float limit){return a+std::clamp(std::remainder(b-a,2*Pi),-limit,limit);}
float altitude(Kind k){return k==Kind::Plane?12.f:k==Kind::Heli?8.f:k==Kind::FPV?5.f:7.f;}
float body(Kind k){return squad(k)?.65f:spec(k).airborne?.34f:.78f;}
V3 center(const Unit& u){return {u.pos.x,u.y+body(u.kind),u.pos.z};}
V2 bounded(const Game& g,V2 p){return {std::clamp(p.x,1.f,g.world.size-1.f),std::clamp(p.z,1.f,g.world.size-1.f)};}
bool inside(const Game& g,V2 p){return p.x>=.5f && p.z>=.5f && p.x<g.world.size-.5f && p.z<g.world.size-.5f;}
bool same(const Game& g,int a,int b){return g.players[a].team==g.players[b].team;}
template<class T> const T* locate(const std::vector<T>& v,Id id){auto it=std::lower_bound(v.begin(),v.end(),id,[](const T& o,Id n){return o.id<n;});return it!=v.end()&&it->id==id?&*it:nullptr;}
bool onFabric(const Building& b,V2 p,float margin=0){auto f=front(b.yaw);V2 r{f.z,-f.x},d=p-b.pos,h=spec(b.kind).half;return std::abs(dot(d,r))<=h.x+margin && std::abs(dot(d,f))<=h.z+margin;}
constexpr float siteGap=.12f;
float opticRange(const Game&,const Unit& u){return spec(u.kind).sight;}
float eyeHeight(const Unit& u){return u.y+(spec(u.kind).airborne?.65f:1.45f);}
float opticRange(Build k){return k==Build::HQ?16.f:k==Build::Bunker?13.f:works(k)||holds(k)?9.f:0.f;}
constexpr float unitClearance(const UnitSpec& u){return std::max(.6f*u.radius,worksiteClearance(u.producer!=Build::Barracks));}
constexpr float widestGroundClearance(){float r=0;for(const auto& u:roster)if(!u.airborne&&unitClearance(u)>r)r=unitClearance(u);return r;}
bool overlapRects(V2 p,V2 half,V2 f,V2 q,V2 extent,V2 g){
 V2 r{f.z,-f.x},s{g.z,-g.x};
 for(V2 axis:{f,r,g,s})if(std::abs(dot(p-q,axis))>std::abs(dot(f,axis))*half.z+std::abs(dot(r,axis))*half.x+std::abs(dot(g,axis))*extent.z+std::abs(dot(s,axis))*extent.x+siteGap)return false;
 return true;
}
bool overlaps(Build k,V2 p,float yaw,const Building& b){return overlapRects(p,spec(k).half,front(yaw),b.pos,spec(b.kind).half,front(b.yaw));}
// Live clearance is information about the whole plot, not just its aim point.
// Check each sight texel touched by this oriented footprint, including its gap.
bool siteObserved(const Game& g,int owner,Build k,V2 p,float yaw){
 if(!std::isfinite(yaw)||!g.visibleTo(owner,p))return false;
 const float pad=blocksOnUnits(k)?std::max(siteGap,widestGroundClearance()):siteGap;
 const auto f=front(yaw),h=spec(k).half+V2{pad,pad};const V2 r{f.z,-f.x};
 float ex=std::abs(r.x)*h.x+std::abs(f.x)*h.z,ez=std::abs(r.z)*h.x+std::abs(f.z)*h.z;
 int n=(g.world.size+2)/3,x0=std::max(0,int((p.x-ex)/3)),x1=std::min(n-1,int((p.x+ex)/3));
 int z0=std::max(0,int((p.z-ez)/3)),z1=std::min(n-1,int((p.z+ez)/3));
 auto bit=1u<<g.players[owner].team;const auto& sight=g.visionMask();
 float projection=1.5f*(std::abs(f.x)+std::abs(f.z));
 for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)if(!(sight[x+n*z]&bit)){
  V2 delta{3*x+1.5f-p.x,3*z+1.5f-p.z};
  if(std::abs(dot(delta,r))<=h.x+projection&&std::abs(dot(delta,f))<=h.z+projection)return false;
 }
 return true;
}
struct WalkingRoute {
 // Recent coarse breadcrumbs belong to the order anchor, not to a render frame.
 // Detours are allocated only for a displaced member cut off from its breadcrumbs.
 std::array<V2,48> trail{};
 std::array<std::vector<V2>,SquadWalk::Capacity> detours;
 std::array<unsigned,SquadWalk::Capacity> passed{};
 struct Failed {uint64_t revision=0,occupancy=0;V2 start{},end{};bool known=false;};
 std::array<Failed,SquadWalk::Capacity> failures{};
 unsigned cursor=0;
 uint64_t idleRevision=0;float idleYaw=0,idleCover=0;int idleCount=-1;bool idleHold=false;
 unsigned count=0,head=0,serial=1,nextSearch=0;
};
struct RouteSearch;
struct Control {
 Action action=Action::Stop;Id ordered=0,focus=0;V2 point{},navGoal{};float reload=0,scan=0,replan=0,exposure=0,orbit=0;bool escrow=false;std::vector<V2> path;
 std::unique_ptr<RouteSearch> pending;
 Wheelpaths wheelpaths{};
 std::unique_ptr<WalkingRoute> walking;
 bool holdMembers=false;
 struct {Id target=0;unsigned nextScan=0,nextPulse=0;int beat=0;} secondary;
};
struct Contact {V3 point{};float radius=0;bool lane=false;};
struct Flight {V3 velocity{},aim{},offset{};const WeaponSpec* weapon=nullptr;Id target=0;float gravity=0,drag=0,life=0,speed=0,salvo=1,verticalScale=OperationalMetersPerUnit;bool mines=false;V2 drop{};bool launchFrame=true;};
struct SearchNode {float f,g;int cell;bool operator<(const SearchNode& b)const{return f!=b.f?f>b.f:cell>b.cell;}};
struct NavCell {uint32_t search=0;float g=0;int parent=-1;};
// Only a stalled order needs to keep a frontier between ticks. Store its
// visited cells in sparse pages, not another theater grid per controller.
struct RouteSearch {
 static constexpr int side=16;
 struct Page {std::array<NavCell,side*side> cells;unsigned watched=0;};
 struct Watch {V2 center;uint64_t revision;};
 std::vector<Watch> regions;
 std::vector<std::unique_ptr<Page>> pages;
 std::vector<SearchNode> open;
 V2 from;int end,bank,closest;uint32_t tag;uint64_t epoch;
 // Watch the same eight-cell neighborhoods as the shared edge cache.
 // A cut beside an already closed node can change the best route, but a
 // build on the other side of the theater must not starve this search.
 bool stale(const World& w,uint64_t current){
  if(current==epoch)return false;
  for(const auto& r:regions)if(w.walkRevision(r.center)!=r.revision)return true;
  epoch=current;return false;
 }
 NavCell& node(int k,const World& w){
  const int n=w.size,x=k%n,z=k/n;
  auto& page=pages[x/side+(z/side)*((n+side-1)/side)];
  if(!page)page=std::make_unique<Page>();
  unsigned bit=1u<<(((x>>3)&1)+2*((z>>3)&1));
  if(!(page->watched&bit)){
   const V2 center{(x&~7)+4.f,(z&~7)+4.f};
   regions.push_back({center,w.walkRevision(center)});page->watched|=bit;
  }
  return page->cells[x%side+(z%side)*side];
 }
};
}
const UnitSpec& spec(Kind k){return roster[int(k)];}
const BuildSpec& spec(Build b){return fabric[int(b)];}
const char* unitName(Kind k,Faction f){return callsigns[int(f)][int(k)];}
struct Game::Impl {
 Id next=1;uint32_t rng=1;double remainder=0;unsigned frame=0;std::vector<Control> controls;std::vector<Flight> flights;
 int fogN=0;std::vector<uint16_t> fog;std::vector<int8_t> walkCache;std::vector<uint8_t> edgeCache;std::vector<NavCell> nav;std::vector<SearchNode> heap;std::vector<int> frontier;uint32_t search=0;std::vector<unsigned> plans;
 std::vector<const Unit*> walkNeighbours; // swept crowd candidates; reused across sections
 std::vector<NavCell> localWalk; // lazily allocated only for doors missed by the coarse graph
 struct NavRegion {uint64_t epoch=0,local=0,reset=0;};std::vector<NavRegion> navRegions;uint64_t navReset=1;
 unsigned routeFrame=0;int routeSlice=0;
 uint32_t random(){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
 float noise(){return float(random()>>8)*(1.f/16777216);}
 Unit* unit(Game& g,Id id){return const_cast<Unit*>(g.unit(id));} Building* building(Game& g,Id id){return const_cast<Building*>(g.building(id));}
 void sound(Game& g,Cue cue,V2 p,float gain=1){g.sounds.push_back({cue,p,gain});}
 void battleSound(Game& g,Cue cue,V2 p,float gain=1){if(g.visibleTo(0,p))sound(g,cue,p,gain);}
 void flash(Game& g,FxKind k,Mat m,V3 p,float power,V3 velocity={}){g.world.effects.push_back({k,m,p,velocity,power,random()});}
 bool space(const Game&,Build,V2,float)const;bool reach(const Game&,int,V2)const;void invalidate();
 struct Deployment { V2 center;std::array<V2,SquadWalk::Capacity> stations; };
 Building& erect(Game&,int,Build,V2,float,bool);Unit* spawn(Game&,const Building&,Kind);bool exit(Game&,const Building&,Kind,Deployment&);
 void resetOrder(Game&,Unit&,Control&);void intel(Game&);bool signal(const Game&,const Unit&)const;
 bool swept(const Game&,V2,V2,bool,bool crushWire=false)const;void route(Game&,Unit&,Control&,V2);void drive(Game&,Unit&,Control&,V2,bool);
 void findRoute(Game&,Kind,V2 from,V2& goal,std::vector<V2>&,Control* order=nullptr);
 bool finePassage(const Game&,V2 from,V2 goal,std::vector<V2>&);
 void prepareMembers(const Game&,Unit&,Control&,const std::array<V2,SquadWalk::Capacity>* stations=nullptr);
 void walkMembers(Game&,Unit&,Control&);
 bool aim(const Game&,Id,V3&,float&)const;bool observe(const Game&,const Unit&,Id,Contact&)const;Id acquire(Game&,const Unit&,const Control&,Contact&);
 void tankSecondary(Game&,Unit&,Control&,Id primary);
 void fire(Game&,Unit&,Control&,V3,Id,bool);void fight(Game&,size_t);void fly(Game&);void explosion(Game&,V3,V3,int,const WeaponSpec&,float,Id,float contact=0.f);void hurt(Game&,Unit&,const WeaponSpec&,float,float,V2,bool,bool,float contact=0.f);void deliver(Game&,int,V2);
 void sectorStep(Game&);void industry(Game&);void clean(Game&);void ai(Game&,int);void advance(Game&);
};
Game::Game():impl(std::make_unique<Impl>()){} Game::~Game()=default;
const Unit* Game::unit(Id id)const{return locate(units,id);} const Building* Game::building(Id id)const{return locate(buildings,id);}
#include "surface_marks.inl"
namespace {
constexpr float driveFollow=tick/(.17f+tick),riseRate=7.f,sinkRate=4.f;

// Solve the same damped spring at a tick boundary and at any interior sample.
// Implicit midpoint gives a mean velocity; integrating the linear velocity
// through the interval keeps both the pose and its rate continuous at t=1.
// The next snapshot carries that endpoint, including while off screen.
template<class T>void followLoad(T position,T rate,T target,float w,float t,T& value,T& derivative){
 const T mean=(rate+(target-position)*(.5f*w*w))*(1.f/(1.f+w*(.72f+.25f*w)));
 const T change=(mean-rate)*t;
 value=position+(rate+change)*t;derivative=rate+change*2.f;
}
VehicleFlex vehicleFlex(const Unit& u,float t,unsigned frame){
 const auto& p=u.previous;const auto& start=p.flex;
 if(squad(u.kind)||t==0)return start;
 const auto& s=spec(u.kind);
 // Rounding the accepted world position can lengthen a legal diagonal by
 // a fraction of a coordinate ULP on each axis, especially on large maps.
 const float scale=std::max({1.f,std::abs(p.pos.x),std::abs(p.pos.z)});
 const float stride=tick*s.speed+2.f*std::numeric_limits<float>::epsilon()*scale,dy=u.y-p.y;
 const float lift=tick*(dy>0?riseRate:sinkRate);
 // A fresh spawn or a relocated actor isn't a stride or an abrupt climb.
 if(d2(u.pos,p.pos)>stride*stride||(s.airborne&&std::abs(dy)>lift+.0001f))return {};
 const float rise=u.changedFootprint()?u.groundStride.rise:0.f;
 const V3 target{u.turnBlend*u.driveBlend,
                 s.airborne?dy/lift:std::clamp(rise/Pitch,-1.f,1.f),
                 (u.driveBlend-p.driveBlend)/driveFollow};
 VehicleFlex sample;
 const float w=tick*(s.airborne?11.f:s.tracked?13.f:15.f);
 if(dot(target,target)>0||dot(start.load,start.load)+dot(start.rate,start.rate)>=1.e-8f)
  followLoad(start.load,start.rate,target,w,t,sample.load,sample.rate);
 const V2 step=u.pos-p.pos;
 if(step.x||step.z||dot(start.velocity,start.velocity)+dot(start.acceleration,start.acceleration)>=1.e-8f)
  followLoad(start.velocity,start.acceleration,step*(1.f/(tick*s.speed)),w,t,sample.velocity,sample.acceleration);
 if(frame&&s.airborne&&u.kind!=Kind::Plane&&
    (u.driveBlend<.999f||std::abs(start.heave)+std::abs(start.heaveRate)>.0001f)){
  // A hovering craft makes small, irregular height corrections. Change the
  // pressure on the spring, never the pose itself, at staggered fixed ticks.
  // The setpoint fades on departure; a passing camera cannot restart it.
  const unsigned interval=u.kind==Kind::FPV?4u:u.kind==Kind::Heli?8u:11u;
  uint32_t n=(frame+u.id%interval)/interval+u.id*0x9e3779b9u;
  n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
  const float rest=1-u.driveBlend;
  const float hold=rest*rest*float(n>>8)*(1.f/16777216.f);
  followLoad(start.heave,start.heaveRate,hold,3.6f/interval,t,sample.heave,sample.heaveRate);
 }
 return sample;
}
// The centre traverses a chord while its local forward rotates uniformly.
// Integrate only rolling motion, then add each fitted rail's signed turn arc.
// Bias is measured relative to the chassis odometer, which includes side slip.
V2 treadBiasStep(Kind k,Faction f,V2 chord,float distance,float yaw,float sweep){
 const float half=.5f*sweep;
 const float sinc=std::abs(half)<.01f?1.f-half*half/6.f:std::sin(half)/half;
 const float slip=dot(chord,front(yaw+half))*sinc-distance;
 const auto& rail=(k==Kind::Tank?tankPatch:k==Kind::Jammer?tirePatch:artilleryPatch)[int(f)];
 return {slip-rail.left*sweep,slip-rail.right*sweep};
}
Pose snapshot(const Unit& u,unsigned frame=0){return {u.pos,u.y,u.yaw,u.turret,u.travelPhase,u.cover,u.driveBlend,u.turnBlend,u.secondaryYaw,u.secondaryPitch,u.treadBias,u.discDrive,vehicleFlex(u,1.f,frame),u.steerBias(1.f)};}
}
const std::vector<uint16_t>& Game::visionMask()const{return impl->fog;}
float Game::presentationTime()const{
 // Poses blend from the preceding completed tick, never beyond the current state.
 return impl->frame?time-tick+std::clamp(float(impl->remainder),0.f,tick):0.f;
}
Pose Game::pose(const Unit& u)const {
 const float t=sat(float(impl->remainder/tick));
 const auto& p=u.previous;
 auto sweep=[](float a,float b){float d=b-a;return std::abs(d)>Pi?std::remainder(d,2*Pi):d;};
 auto angle=[&](float a,float b){return a+t*sweep(a,b);};
 const V2 chord=u.pos-p.pos;const float dy=sweep(p.yaw,u.yaw);
 V2 bias=t==1?u.treadBias:p.treadBias+(u.treadBias-p.treadBias)*t;
 if(t>0&&t<1&&dy!=0&&(chord.x!=0||chord.z!=0)&&(spec(u.kind).tracked||u.kind==Kind::Jammer)){
  // Straight travel and pure pivots are linear. In a translating turn the
  // instantaneous forward projection changes *within* the displayed tick.
  bias=p.treadBias+treadBiasStep(u.kind,players[u.owner].faction,chord*t,len(chord)*t,p.yaw,dy*t);
 }
 return {p.pos+chord*t,p.y+(u.y-p.y)*t,p.yaw+t*dy,angle(p.turret,u.turret),
         p.travelPhase+(u.travelPhase-p.travelPhase)*t,p.cover+(u.cover-p.cover)*t,
         p.driveBlend+(u.driveBlend-p.driveBlend)*t,p.turnBlend+(u.turnBlend-p.turnBlend)*t,angle(p.secondaryYaw,u.secondaryYaw),
         p.secondaryPitch+(u.secondaryPitch-p.secondaryPitch)*t,
         bias,p.discDrive+(u.discDrive-p.discDrive)*t,vehicleFlex(u,t,impl->frame),u.steerBias(t)};
}
bool Game::presentVisible(int viewer,const Unit& u,const Pose& display)const{
 return players[u.owner].team==players[viewer].team || (visibleTo(viewer,u.pos) && visibleTo(viewer,display.pos));
}
#include "squad_walk.inl"
bool Game::Impl::space(const Game& g,Build k,V2 p,float yaw)const {
 if(!inside(g,p)||!std::isfinite(yaw))return false;
 for(auto& b:g.buildings)if(b.health>0 && overlaps(k,p,yaw,b))return false;
 if(g.orbit.phase!=LaunchPhase::Idle&&g.orbit.phase!=LaunchPhase::Ascent){
  const auto& o=g.orbit;auto axis=norm(g.map.launchPad-g.map.satelliteWorks),f=front(yaw),half=spec(k).half;V2 side{axis.z,-axis.x};
  auto intersects=[&](V2 center,const FreightEnvelope& hull){return overlapRects(p,half,f,center+axis*((hull.front-hull.rear)*.5f),{hull.halfWidth,(hull.front+hull.rear)*.5f},axis);};
  if(o.phase<LaunchPhase::Loading){if(intersects(o.cargo,FreightDolly))return false;}
  else{
   float t=o.duration>0?sat(o.elapsed/o.duration):0;V2 deck=o.cargo;
   if(o.phase==LaunchPhase::Loading){
    deck=deck+side*freight::sidingOffset(t);
    V2 dolly=o.cargo-axis*(2.65f*freight::ease(.36f,.78f,t));if(intersects(dolly,FreightDolly))return false;
   }
   if(intersects(deck,FreightLauncher))return false;
   auto body=freight::current(g);float along=std::abs(body.up.y)*body.half.z+std::abs(body.along.y)*body.half.y;
   if(overlapRects(p,half,f,xz(body.center),{body.half.x,along},axis))return false;
  }
 }
 if(blocksOnUnits(k)){auto f=front(yaw);V2 r{f.z,-f.x};auto h=spec(k).half;
  auto occupied=[&](V2 q,float margin){auto d=q-p;return std::abs(dot(d,r))<h.x+margin&&std::abs(dot(d,f))<h.z+margin;};
  for(const auto& u:g.units)if(u.hp>0&&!spec(u.kind).airborne){
   if(occupied(u.pos,unitClearance(spec(u.kind))))return false;
   if(squad(u.kind))for(int i=0;i<u.members;++i)if(occupied(memberNow(g,u,i).pos,worksiteClearance(false)))return false;
  }}
 return g.world.canPlace(k,p,yaw);
}
bool Game::Impl::reach(const Game& g,int owner,V2 p)const {for(auto& b:g.buildings)if(b.owner==owner&&b.health>0&&b.progress>=1){float r=b.kind==Build::HQ?16.f:(holds(b.kind)||works(b.kind)?9.f:0.f);if(r&&d2(b.pos,p)<=r*r)return true;}for(auto& u:g.units)if(u.owner==owner&&u.hp>0&&squad(u.kind)&&u.linked&&d2(u.pos,p)<=36)return true;return false;}
bool Game::canBuild(int owner,Build k,V2 p,float yaw)const{return status==Status::Running&&owner>=0&&owner<int(players.size())&&players[owner].alive&&int(k)<B&&k!=Build::HQ&&players[owner].credits>=spec(k).cost&&impl->reach(*this,owner,p)&&siteObserved(*this,owner,k,p,yaw)&&impl->space(*this,k,p,yaw);}
void Game::Impl::invalidate(){++navReset;}
Building& Game::Impl::erect(Game& g,int owner,Build kind,V2 p,float yaw,bool ready){Building b;b.id=next++;b.owner=owner;b.kind=kind;b.pos=p;b.yaw=yaw;b.rally=bounded(g,p+front(yaw)*(spec(kind).half.z+2.8f));b.progress=ready?1.f:0.f;b.stamp=g.world.stamp(kind,p,yaw,owner,ready);g.buildings.push_back(std::move(b));invalidate();return g.buildings.back();}
#include "squad_spawn.inl"
void Game::setClimate(Climate c){config.climate=c;bool rain=c==Climate::Rain||(c==Climate::Local&&config.biome==Biome::Forest);bool snow=c==Climate::Snow||(c==Climate::Local&&config.biome==Biome::Tundra);air.weather=snow?Weather::Snow:rain?Weather::Rain:Weather::Clear;air.temperature=snow?-7.f:rain?9.f:config.biome==Biome::Desert?31.f:17.f;air.intensity=rain?.88f:snow?.81f:0;air.wind={rain?1.6f:.95f,snow?.9f:.48f};}
void Game::start(const Config& requested){
 Config cfg=requested;cfg.side=std::clamp(cfg.side,1,5);
 deploy(cfg,generate(world,cfg));
}
void Game::deploy(const Config& cfg,MapInfo terrain){
 config=cfg;config.side=std::clamp(cfg.side,1,5);map=std::move(terrain);impl=std::make_unique<Impl>();auto& s=*impl;
 s.rng=cfg.seed?cfg.seed:0xa53f91d3u;time=0;status=Status::Running;units.clear();buildings.clear();players.clear();sectors.clear();shots.clear();sounds.clear();setClimate(config.climate);
 int n=2*config.side;s.plans.resize(n);s.fogN=(world.size+2)/3;s.fog.resize(s.fogN*s.fogN);s.nav.resize(world.size*world.size);s.walkCache.assign(3*s.nav.size(),-1);s.edgeCache.resize(s.walkCache.size());players.resize(n);
 for(int i=0;i<n;i++){auto& p=players[i];p.team=config.mode==Mode::Teams?i/config.side:i;p.faction=slotFaction(cfg.faction,i);p.credits=290;}
 for(V2 p:map.nodes)sectors.push_back({p,4.8f,-1,-1,0});
 surfaceMarks={};
 grenades.clear();casualties.clear();resetOrbit(*this);
 for(int i=0;i<n;i++){V2 p=map.starts[i],to=norm(V2{world.size*.5f,world.size*.5f}-p);float yaw=bearing(to);s.erect(*this,i,Build::HQ,p,yaw,true);V2 flank{to.z,-to.x};for(int j=0;j<24;j++){auto q=p+front(bearing(flank)+j*Pi/12)*5.6f;if(s.space(*this,Build::Barracks,q,yaw)){s.erect(*this,i,Build::Barracks,q,yaw,true);break;}}
  const Building& h=*std::find_if(buildings.begin(),buildings.end(),[i](const Building& b){return b.owner==i&&b.kind==Build::HQ;});s.spawn(*this,h,Kind::Rifle);s.spawn(*this,h,Kind::Tank);
 }
 s.intel(*this);
}
void Game::applyBriefing(const Config& draft){
 config.startHour=draft.startHour;
 if(config.climate!=draft.climate)setClimate(draft.climate);
 if(config.faction!=draft.faction){
  config.faction=draft.faction;
  for(int i=0;i<int(players.size());++i)players[i].faction=slotFaction(config.faction,i);
  // Unit kinds, poses and stamps are unchanged. Radio reach follows the new
  // equipment set; publish its links and visibility before the first order.
  impl->intel(*this);
 }
}
void Game::step(float dt){
 if(players.empty()||status!=Status::Running||!(dt>0)||!std::isfinite(dt))return;
 // Subtract the period at accumulator precision. Repeatedly subtracting
 // .1f costs a whole update by the eighth second of exact 125 ms frames.
 impl->remainder+=dt;
 while(impl->remainder+1.e-7>=SimulationPeriod&&status==Status::Running){
  impl->remainder-=SimulationPeriod;
  for(size_t i=0;i<units.size();++i){auto& u=units[i];u.previous=snapshot(u,impl->frame);if(squad(u.kind))impl->prepareMembers(*this,u,impl->controls[i]);}
  impl->advance(*this);
 }
}
#include "game_orders.inl"
#include "game_motion.inl"
#include "game_combat.inl"
#include "game_economy.inl"
} // namespace vf
