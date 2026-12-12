bool Game::Impl::signal(const Game& g,const Unit& u)const {
 if(g.orbit.comms[g.players[u.owner].team])return true;
 const auto faction=g.players[u.owner].faction;
 const float reach=commandRangeWorld(u.kind,faction,u.radio!=0);
 constexpr float blocked=.55f;
 auto clear=[&](V2 p,float y){V3 from{u.pos.x,eyeHeight(u),u.pos.z},ray=V3{p.x,y,p.z}-from;float distance=len(ray);
  return distance<.25f || !g.world.cast({from,ray*(1.f/distance)},distance-.2f).hit;};
 // Only trace an interferer if even its unobstructed signal could raise the threshold.
 const float protection=(1.f+.03f*std::min(100.f,radioSpec(faction).hopsPerSecond))*(u.radio?4.f:1.f);
 float threshold=protection;
 for(const auto& j:g.units)if(j.hp>0&&j.kind==Kind::Jammer&&!same(g,j.owner,u.owner)){
  float radius=radioSpec(g.players[j.owner].faction).jammerRangeMeters/OperationalMetersPerUnit;
  float ceiling=radius*radius/std::max(.0625f,d2(u.pos,j.pos));
  if(ceiling>threshold)threshold=std::max(threshold,clear(j.pos,eyeHeight(j))?ceiling:ceiling*blocked*blocked);
 }
 // Any single winning link is enough. Avoid a voxel walk when even an obstructed path works.
 const float radius2=reach*reach*(protection/threshold);
 auto receives=[&](V2 p,float y){float rr=std::max(.0625f,d2(u.pos,p));return rr<=radius2 && (rr<=radius2*blocked*blocked || clear(p,y));};
 for(const auto& b:g.buildings)if(b.health>0&&b.progress>=1&&b.kind==Build::HQ&&same(g,b.owner,u.owner)&&receives(b.pos,g.world.height(b.pos)+1.2f))return true;
 for(const auto& r:g.units)if(r.id!=u.id&&r.hp>0&&r.kind==Kind::Jammer&&same(g,r.owner,u.owner)&&receives(r.pos,eyeHeight(r)))return true;
 return false;
}
void Game::Impl::intel(Game& g){
 uint16_t orbitalMask=0;for(size_t t=0;t<g.orbit.recon.size();++t)if(g.orbit.recon[t])orbitalMask|=uint16_t(1u<<t);
 std::fill(fog.begin(),fog.end(),orbitalMask);
 auto mark=[&](int owner,V2 p,float y,float radius){
  uint16_t bit=uint16_t(1u<<g.players[owner].team);if(orbitalMask&bit)return;
  auto middle=[size=g.world.size](int i){int lo=3*i;return lo+.5f*std::min(3,size-lo);};
  int x0=std::max(0,int((p.x-radius)/3)),z0=std::max(0,int((p.z-radius)/3)),x1=std::min(fogN-1,int((p.x+radius)/3)),z1=std::min(fogN-1,int((p.z+radius)/3));
  for(int z=z0;z<=z1;z++)for(int x=x0;x<=x1;x++){
   auto& mask=fog[x+z*fogN];if(mask&bit)continue;
   V2 q={middle(x),middle(z)};float rr=d2(p,q);if(rr>radius*radius)continue;
   if(rr>12){V3 origin{p.x,y,p.z},dest{q.x,std::max(g.world.ground(q)+.9f,g.world.height(q)+.2f),q.z};auto d=dest-origin;if(g.world.cast({origin,norm(d)},std::max(.01f,len(d)-.95f)).hit)continue;}
   mask|=bit;
  }
 };
 for(auto& u:g.units)if(u.hp>0){u.linked=signal(g,u);if(u.linked)mark(u.owner,u.pos,eyeHeight(u),opticRange(g,u));}
 for(auto& b:g.buildings)if(b.progress>=1&&b.health>0){float r=opticRange(b.kind);if(r>0)mark(b.owner,b.pos,g.world.height(b.pos)+1.f,r);}
 ++g.visionRevision;
}
bool Game::visibleTo(int owner,V2 p)const {if(owner<0||owner>=int(players.size())||!(p.x>=0&&p.z>=0&&p.x<world.size&&p.z<world.size))return false;return (impl->fog[int(p.x/3)+impl->fogN*int(p.z/3)]&(1u<<players[owner].team))!=0;}
bool Game::Impl::swept(const Game& g,V2 a,V2 b,bool heavy,bool crushWire)const {
 if(!heavy)return footSegment(g,a,b);
 if(!inside(g,b))return false;V2 delta=b-a;int steps=std::max(1,int(std::ceil(len(delta)/(2*Pitch))));
 for(int i=1;i<steps;i++)if(!g.world.passable(a+delta*(float(i)/steps),heavy,crushWire))return false;
 return g.world.passable(b,heavy,crushWire);
}
void Game::Impl::route(Game& g,Unit& u,Control& c,V2 goal){
 V2 resolved=goal;findRoute(g,u.kind,u.pos,resolved,c.path,&c);
 c.navGoal=goal;c.replan=c.pending&&!c.pending->open.empty()?tick:.95f+.04f*(u.id%7);
 if(d2(goal,resolved)>0&&d2(c.point,goal)<.2f&&(c.action==Action::Move||(c.action==Action::AttackMove&&!c.focus)))
  c.point=u.goal=c.navGoal=resolved;
}
void Game::Impl::findRoute(Game& g,Kind kind,V2 from,V2& goal,std::vector<V2>& path,Control* order){
 const int n=g.world.size,plane=n*n,regions=(n+7)/8;const bool heavy=!squad(kind),crush=spec(kind).tracked;
 const int bank=(crush?2:heavy?1:0)*plane;const auto epoch=g.world.walkEpoch();
 if(navRegions.empty())navRegions.resize(size_t(regions)*regions);
 auto cell=[n](V2 p){return int(p.x)+int(p.z)*n;};auto point=[n](int k){return V2{k%n+.5f,k/n+.5f};};
 auto traversable=[&](int x,int z){
  if(x<1||z<1||x>=n-1||z>=n-1)return false;
  int rx=x>>3,rz=z>>3;auto& patch=navRegions[rx+regions*rz];
  if(patch.epoch!=epoch||patch.reset!=navReset){
   // walkRevision includes the adjacent regions and reservation footprints:
   // a swept edge at a shared boundary expires from either side of the edit.
   int l=rx*8,b=rz*8;auto local=g.world.walkRevision({l+4.f,b+4.f});
   if(patch.reset&&(patch.reset!=navReset||patch.local!=local)){
    int length=std::min(8,n-l);for(int row=b;row<std::min(b+8,n);++row)for(int k=0;k<3;++k){
     int offset=k*plane+row*n+l;std::fill_n(walkCache.begin()+offset,length,int8_t(-1));std::fill_n(edgeCache.begin()+offset,length,uint8_t(0));}
   }
   patch={epoch,local,navReset};
  }
  int index=x+z*n;auto& cached=walkCache[index+bank];if(cached<0)cached=int8_t(heavy?g.world.passable(point(index),true,crush):footOpen(g,point(index)));return cached!=0;
 };
 path.clear();int start=cell(from),end=cell(bounded(g,goal));
 const bool exact=heavy?g.world.passable(goal,true,crush):footOpen(g,goal);
 // A clear centre does not prove that the requested footprint fits, or
 // that the last leg reaches it. In the starting cell there is no graph
 // edge: test the leg from the actual position, not from the centre.
 auto landing=[&](int k){
  if(k==start)return swept(g,from,exact?goal:point(k),heavy,crush);
  return !exact||swept(g,point(k),goal,heavy,crush);
 };
 if(!traversable(end%n,end/n)||!landing(end)){
  float best=1.e9f;int replacement=-1;
  for(int dz=-4;dz<=4;dz++)for(int dx=-4;dx<=4;dx++){
   int x=end%n+dx,z=end/n+dz;if(!traversable(x,z))continue;
   int k=x+n*z;auto q=point(k);float score=d2(q,goal)+.002f*d2(q,from);
   if(score<best&&landing(k)){best=score;replacement=k;}
  }
  if(replacement<0){if(order)order->pending.reset();if(!heavy&&exact)finePassage(g,from,goal,path);return;}
  end=replacement;
 }
 if(!exact)goal=point(end);
 if(start==end){if(order)order->pending.reset();return;}
 // Endpoints may straddle a single fine-voxel wall. Cache four undirected edges
 // per cell and footprint; the first edge starts at the actor, not the cell center.
 auto edge=[&](int a,int to){if(a==start)return swept(g,from,point(to),heavy,crush);int lo=std::min(a,to),hi=std::max(a,to),delta=hi-lo;
  unsigned bit=1u<<(delta==1?0:delta==n-1?1:delta==n?2:3);auto& state=edgeCache[lo+bank];
  if(!(state&bit)){state|=uint8_t(bit);if(swept(g,point(lo),point(hi),heavy,crush))state|=uint8_t(bit<<4);}
  return (state&(bit<<4))!=0;
 };
 auto h=[&](int k){int x=std::abs(k%n-end%n),z=std::abs(k/n-end/n);return float(std::max(x,z))+.4142f*std::min(x,z);};
 auto* saved=order?order->pending.get():nullptr;
 if(saved&&(saved->bank!=bank||saved->end!=end||d2(saved->from,from)>0||saved->stale(g.world,epoch))){
  order->pending.reset();saved=nullptr;
 }
 if(saved&&saved->open.empty())return; // Exhausted this component; retry on a walk edit.
 const uint32_t tag=saved?saved->tag:++search;
 auto& open=saved?saved->open:heap;
 auto node=[&](int k)->NavCell&{return saved?saved->node(k,g.world):nav[k];};
 int closest=saved?saved->closest:start;float bestH=h(closest);
 int budget=1650;
 if(saved){
  // Share one extra slice per tick across all waiting orders. Actual
  // strides are still swept even if a waypoint has already been queued.
  if(routeFrame!=frame){
   routeFrame=frame;int waiting=0;
   for(const auto& c:controls)if(c.pending&&!c.pending->open.empty())++waiting;
   routeSlice=std::max(1,1024/waiting);
  }
  budget=routeSlice;
 }else{
  open.clear();nav[start]={tag,0,-1};open.push_back({bestH,0,start});
  if(order){frontier.clear();frontier.push_back(start);}
 }
 while(!open.empty()&&budget-->0){
  std::pop_heap(open.begin(),open.end());auto a=open.back();open.pop_back();
  if(a.g>node(a.cell).g)continue;
  float heur=h(a.cell);if(heur<bestH){bestH=heur;closest=a.cell;}if(a.cell==end)break;
  int x=a.cell%n,z=a.cell/n;
  for(int dz=-1;dz<=1;dz++)for(int dx=-1;dx<=1;dx++)if((dx||dz)&&traversable(x+dx,z+dz)){
   if(dx&&dz&&(!traversable(x+dx,z)||!traversable(x,z+dz)))continue;
   int k=x+dx+(z+dz)*n;float cost=a.g+(dx&&dz?1.41422f:1.f);auto& b=node(k);
   if((b.search==tag&&b.g<=cost)||!edge(a.cell,k))continue;
   if(order&&!saved&&b.search!=tag)frontier.push_back(k);
   b={tag,cost,a.cell};open.push_back({cost+h(k),cost,k});std::push_heap(open.begin(),open.end());
  }
 }
 // A partial route is useful on an ordinary long trip. At a barrier the
 // nearest visited point may instead be the very same starting square.
 // Keep the search, including parents behind the start, rather than looping.
 if(order&&closest!=end&&!open.empty()&&(saved||bestH>h(start)-1.f)){
  if(!saved){
   auto& next=order->pending=std::make_unique<RouteSearch>();
   int cols=(n+RouteSearch::side-1)/RouteSearch::side;
   next->pages.resize(size_t(cols)*cols);next->from=from;next->end=end;next->bank=bank;next->tag=tag;next->epoch=epoch;
   for(int k:frontier)next->node(k,g.world)=nav[k];
   next->open.swap(open);
   if(!heavy&&finePassage(g,from,goal,path)){next.reset();return;}
  }
  order->pending->closest=closest;
  return;
 }
 if(!heavy&&closest!=end&&!saved&&finePassage(g,from,goal,path))return;
 for(int k=closest;k!=start;k=node(k).parent)path.push_back(point(k)); // back() is the next waypoint
 if(saved){
  if(closest==start){saved->pages.clear();saved->open.shrink_to_fit();}
  else order->pending.reset();
 }
}
void Game::Impl::drive(Game& g,Unit& u,Control& c,V2 dest,bool travel){const auto& s=spec(u.kind);bool air=s.airborne;u.moving=travel;u.goal=travel?dest:u.pos;u.motion=0;c.replan=std::max(0.f,c.replan-tick);
 // Decay on every stride, including a stop, blocked route or bog. Add only motion actually made.
 u.driveBlend=u.driveBlend<.001f?0.f:u.driveBlend*(1.f-driveFollow);
 u.turnBlend=std::abs(u.turnBlend)<.001f?0.f:u.turnBlend*(1.f-driveFollow);
 // Carry actual translation in world space while the nose slews across it.
 // The disc leads the cabin; the smaller quad tips its whole frame instead.
 // A rejected stride supplies no input, including at a blocked departure.
 const bool rotorcraft=u.kind==Kind::Heli||u.kind==Kind::FPV;
 constexpr float headFollow=tick/(.066f+tick);
 if(rotorcraft)u.discDrive=dot(u.discDrive,u.discDrive)<1.e-6f?V2{}:u.discDrive*(1-headFollow);
 if(u.bog>0){u.bog=std::max(0.f,u.bog-tick);return;}
 if(air&&u.kind==Kind::Plane&&!travel){c.orbit+=tick*1.08f;dest=bounded(g,c.point+front(c.orbit)*3.15f);travel=true;}
 // Sweep the whole flight footprint, including thin columns between tick
 // endpoints. Both poses must clear the roof before interpolating across it.
 auto lift=[&](V2 p){
  int x0=int((std::min(u.pos.x,p.x)-s.radius)*BrickEdge),x1=int((std::max(u.pos.x,p.x)+s.radius)*BrickEdge);
  int z0=int((std::min(u.pos.z,p.z)-s.radius)*BrickEdge),z1=int((std::max(u.pos.z,p.z)+s.radius)*BrickEdge);
  float roof=0;
  for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)
   roof=std::max(roof,g.world.height({(x+.5f)*Pitch,(z+.5f)*Pitch}));
  const float level=g.world.terrainSupport(p)+altitude(u.kind);
  // Cruise is a translation target, not a takeoff order. Preserve a low
  // hover over open ground, but still clear raised scenery and settle back
  // from above cruise when the supporting skyline disappears.
  if(!travel&&u.y<=level&&u.y>roof&&roof<=g.world.ground(p))return true;
  const float clearance=roof+1.45f,cruise=std::max(level,clearance);
  bool clear=u.y>=clearance;u.y+=std::clamp(cruise-u.y,-tick*sinkRate,tick*riseRate);return clear;
 };
 V2 delta=dest-u.pos;float distance=len(delta);
 if(!travel||(distance<.33f&&(!squad(u.kind)||footSegment(g,u.pos,dest,true)))){
  c.pending.reset();
  if(air)lift(u.pos);else u.y=figureSupportHeight(g.world,u.pos);
  u.mud=std::max(0.f,u.mud-.003f*tick);u.moving=false;return;
 }
 bool heavy=!squad(u.kind);V2 heading=norm(delta);float speed=s.speed;
 if(!air){auto surf=g.world.conditions(u.pos);float mud=walkingMud(g.world,u.pos,surf);speed*=heavy?(1.f-.55f*mud)*(1.f-.17f*surf.snow):walkingGrip(mud,surf.snow);u.mud=std::clamp(u.mud+tick*(mud>.12f?mud*.17f:-.037f),0.f,1.f);
  if(heavy&&mud>.78f){c.exposure+=tick*(.4f+mud);if(c.exposure>5.f+float(u.id%6)*.48f){u.bog=1.8f+float(u.id%3)*.4f;c.exposure=-6;flash(g,FxKind::Splash,Mat::Clay,center(u),.55f);return;}}else c.exposure=std::max(-6.f,c.exposure-tick);
  if(!s.tracked&&g.world.wireContact(u.pos,u.pos,.40f,false))speed*=squad(u.kind)?.28f:.65f;
  if(!c.path.empty()&&d2(c.navGoal,dest)>6.25f){c.path.clear();c.replan=0;}
  const float waypointReach=heavy?.25f:.0625f;
  while(!c.path.empty()&&d2(c.path.back(),u.pos)<waypointReach*waypointReach)c.path.pop_back();
  // A tracked proposal treats live wire as crushable, but never edits a probe
  // or a rejected route. Other materials still block the complete swept stride.
  auto possible=[&](V2 d,float dist){auto q=bounded(g,u.pos+d*dist);return heavy?swept(g,u.pos,q,true,s.tracked):footSegment(g,u.pos,q,true);};
  if(c.path.empty()){
   float stride=std::min(distance,speed*tick);
   float probe=s.tracked?stride:std::min(distance,std::max(.62f,stride));
   if(!possible(heading,probe)&&c.replan<=0){
    route(g,u,c,dest);
    if(c.pending||(c.path.empty()&&d2(u.goal,dest)>0))return;
   }
  }
  if(!c.path.empty()){delta=c.path.back()-u.pos;distance=len(delta);heading=norm(delta);}
  float stride=std::min(speed*tick,distance);
  // Soft separation does not reserve doors or cells: a column can file through a single opening.
  V2 repel{};for(const auto& v:g.units)if(v.id!=u.id&&v.hp>0&&!spec(v.kind).airborne){V2 d=u.pos-v.pos;float rr=dot(d,d),room=.63f*(s.radius+spec(v.kind).radius);if(rr>.0001f&&rr<room*room){float r=std::sqrt(rr);repel=repel+d*((room-r)/(r*room));}}
  auto steer=norm(heading+repel*.48f);if(dot(steer,heading)>.5f&&possible(steer,stride))heading=steer;else if(!possible(heading,stride)){if(c.replan<=0)route(g,u,c,dest);return;}
 }
 V2 p=bounded(g,u.pos+heading*std::min(speed*tick,distance)),step=p-u.pos;float moved=len(step);
 if(air&&!lift(p))return;
 c.pending.reset();
 if(squad(u.kind)&&u.members){
  // An order marker may lead a file around a beam, not march off without its
  // people when e.g. a parked vehicle plugs a doorway. Always allow closing.
  float before=1.e9f,after=1.e9f;for(int j=0;j<u.members;++j){V2 q=u.squadState.walk.members[j].current.pos;before=std::min(before,d2(u.pos,q));after=std::min(after,d2(p,q));}
  if(after>1.25f*1.25f&&after>=before){u.moving=false;return;}
 }
 if(s.tracked&&moved>0&&g.world.wireContact(u.pos,p,s.radius*.82f,true))
  flash(g,FxKind::Sparks,Mat::Steel,{p.x,u.y+.25f,p.z},.38f);
 float turnBudget=tick*(squad(u.kind)?6.3f:air?4.9f:3.1f),oldYaw=u.yaw;
 u.pos=p;u.yaw=turn(oldYaw,bearing(heading),turnBudget);u.motion=sat(moved/(tick*s.speed));
 u.driveBlend+=driveFollow*u.motion;u.turnBlend+=driveFollow*std::clamp((u.yaw-oldYaw)/turnBudget,-1.f,1.f);
 if(rotorcraft)u.discDrive=u.discDrive+step*(headFollow/(tick*s.speed));
 if((s.tracked||u.kind==Kind::Jammer)&&(moved>0||u.yaw!=oldYaw))
  u.treadBias=u.treadBias+treadBiasStep(u.kind,g.players[u.owner].faction,step,moved,oldYaw,u.yaw-oldYaw);
 if(!air){
  if(heavy&&(moved>0||u.yaw!=oldYaw)){
   const auto faction=g.players[u.owner].faction;
   if(moved>0)g.surfaceMarks.vehicleStep(g.world,u.kind,faction,c.wheelpaths,u.previous.pos,p,oldYaw,u.yaw,g.time-tick,tick);
   u.groundStride=sampleGroundStride(g.world,u,faction,moved);
  }
  u.y=figureSupportHeight(g.world,p);
 }
}
