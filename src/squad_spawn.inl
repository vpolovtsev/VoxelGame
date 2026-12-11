namespace {
int deploymentCount(Kind k){return k==Kind::Rifle?5:k==Kind::AntiTank?3:1;}

// Try the ordinary formation first. In a narrow yard use a small local grid,
// whose spacing makes every pair disjoint by construction. No partial result
// is ever used. All accepted soles have a clear connection to the same pad.
template<class Open>
bool reserveStations(Kind k,V2 at,V2 forward,std::array<V2,SquadWalk::Capacity>& stations,Open open){
 const int count=deploymentCount(k);const V2 right{forward.z,-forward.x};
 for(int i=0;i<count;++i){
  const V2 slot=formationSlot(k,count,i),p=at+right*slot.x+forward*slot.z;
  bool distinct=true;for(int j=0;j<i;++j)if(d2(p,stations[j])<personalSpace*personalSpace){distinct=false;break;}
  if(!distinct||!open(p))break;
  stations[i]=p;if(i+1==count)return true;
 }
 int n=1;stations[0]=at; // the caller already cleared the centre
 constexpr float spacing=personalSpace+.03f;
 auto add=[&](int x,int z){V2 p=at+right*(spacing*x)+forward*(spacing*z);
  if(open(p))stations[n++]=p;return n==count;};
 for(int ring=1;ring<count;++ring){
  if(add(0,ring)||add(0,-ring)||add(ring,0)||add(-ring,0))return true;
  if(ring==1&&(add(1,1)||add(-1,1)||add(1,-1)||add(-1,-1)))return true;
 }
 return false;
}
} // namespace

Unit* Game::Impl::spawn(Game& g,const Building& b,Kind k){
 Deployment pad;if(!exit(g,b,k,pad))return nullptr;
 // Do not allocate an id, advance randomness or create a controller until the
 // whole group fits. A completed paid job can retry this transaction next tick.
 Unit u;u.id=next++;u.kind=k;u.pos=u.goal=pad.center;u.owner=b.owner;u.hp=spec(k).hp;u.members=deploymentCount(k);
 u.secondaryYaw=u.turret=u.yaw=b.yaw;u.y=spec(k).airborne?g.world.terrainSupport(u.pos)+altitude(k):figureSupportHeight(g.world,u.pos);
 u.previous=snapshot(u);u.linked=signal(g,u);Control c;c.point=u.pos;c.orbit=noise()*Pi*2;c.scan=noise()*.35f;
 if(squad(k))prepareMembers(g,u,c,&pad.stations);
 g.units.push_back(std::move(u));controls.push_back(std::move(c));return &g.units.back();
}

bool Game::Impl::exit(Game& g,const Building& b,Kind k,Deployment& out){
 const auto& s=spec(k);const auto half=spec(b.kind).half;const auto f=front(b.yaw);const V2 r{f.z,-f.x};
 // Aircraft lift over their own deck, not on a distant free tile beyond an obstacle.
 if(s.airborne){for(int i=0;i<9;i++){
  V2 q=i?b.pos+r*(half.x*.74f*std::cos(i*Pi/4))+f*(half.z*.74f*std::sin(i*Pi/4)):b.pos;
  if(!inside(g,q)||g.world.height(q)>=g.world.ground(q)+altitude(k))continue;
  bool occupied=false;for(const auto& u:g.units)if(u.hp>0&&spec(u.kind).airborne&&d2(q,u.pos)<1.5f){occupied=true;break;}
  if(!occupied){out.center=q;return true;}
 }return false;}
 const bool heavy=!squad(k);const float pad=std::max(half.x,half.z)+1.25f,rim=pad+3.75f;
 // Collect once per attempt, not once per probe. A straggler near this producer
 // counts even when the rest of the section has long since left the search area.
 walkNeighbours.clear();
 for(const auto& u:g.units)if(u.hp>0&&!spec(u.kind).airborne){
  const float range=rim+(SquadWalk::Capacity-1)*(personalSpace+.03f)+s.radius+spec(u.kind).radius;
  bool near=d2(u.pos,b.pos)<=range*range;
  if(!near&&squad(u.kind)&&liveMembers(u))for(int i=0;i<u.members;++i)
   if(d2(u.squadState.walk.members[i].current.pos,b.pos)<=range*range){near=true;break;}
  if(near)walkNeighbours.push_back(&u);
 }
 auto crowdClear=[&](V2 from,V2 to){
  const V2 d=to-from;const float l2=dot(d,d);
  auto clear=[&](V2 p,float margin){const float t=l2?sat(dot(p-from,d)/l2):0;
   return d2(from+d*t,p)>=margin*margin;};
  for(const Unit* v:walkNeighbours){
   if(squad(v->kind)){
    const float margin=heavy?s.radius+footRadius:personalSpace;
    for(int i=0;i<v->members;++i)if(!clear(memberNow(g,*v,i).pos,margin))return false;
   }else if(heavy?d2(to,v->pos)<1.5f:!clear(v->pos,footRadius+spec(v->kind).radius))return false;
  }
  return true;
 };
 auto passage=[&](V2 a,V2 z){return heavy?swept(g,a,z,true):crowdClear(a,z)&&footSegment(g,a,z);};
 // Walkers can cross unfinished wire, mines and trenches, but a new station
 // must not be planted on the kit about to appear. Solid worksites already
 // participate in footOpen along the entire path.
 auto looseSite=[](const Building& site){return site.health>0&&site.progress<1&&!blocksOnUnits(site.kind);};
 const bool kits=!heavy&&std::any_of(g.buildings.begin(),g.buildings.end(),looseSite);
 auto stationPlot=[&](V2 p){
  if(onFabric(b,p,footRadius))return false;
  if(kits)for(const auto& site:g.buildings)if(looseSite(site)&&onFabric(site,p,worksiteClearance(false)))return false;
  return true;
 };
 auto accept=[&](V2 q){
  if(heavy){if(!crowdClear(q,q))return false;}
  else{
   if(!stationPlot(q))return false;
   auto open=[&](V2 p){return stationPlot(p)&&crowdClear(q,p)&&footSegment(g,q,p);};
   if(!reserveStations(k,q,f,out.stations,open))return false;
  }
  out.center=q;return true;
 };
 const float a=bearing(b.rally-b.pos);std::array<V2,16> gates;int gateCount=0;
 for(int i=0;i<16;i++){
  int side=(i+1)/2*(i%2?-1:1);V2 dir=front(a+side*Pi/8);float x=dot(dir,r)/half.x,z=dot(dir,f)/half.z;
  V2 normal=std::abs(x)>std::abs(z)?r*(x<0?-1.f:1.f):f*(z<0?-1.f:1.f);
  V2 gate=b.pos+dir*(1.f/std::max(std::abs(x),std::abs(z)))+normal*((heavy?.43f:footRadius)+.5f*Pitch);
  if(heavy?!g.world.passable(gate,true):(!footOpen(g,gate)||!crowdClear(gate,gate)))continue;
  gates[gateCount++]=gate;V2 previous=gate;
  for(int j=0;j<=3;j++){V2 q=b.pos+dir*(pad+1.25f*j);
   if(!passage(previous,q))break;
   if(accept(q))return true;
   previous=q;
  }
 }
 // Curved exits: only consider pads connected to one of the producer's gates.
 // The existing short rim bounds both the flood and the neighbourhood probes.
 if(!gateCount)return false;
 const int n=g.world.size;++search;frontier.clear();
 auto point=[n](int key){return V2{key%n+.5f,key/n+.5f};};
 for(int i=0;i<gateCount;++i)for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
  int x=int(gates[i].x)+dx,z=int(gates[i].z)+dz;if(x<0||z<0||x>=n||z>=n)continue;int key=x+n*z;
  if(nav[key].search!=search&&passage(gates[i],point(key))){nav[key]={search,0,-1};frontier.push_back(key);}
 }
 for(size_t head=0;head<frontier.size();++head){int key=frontier[head];V2 q=point(key);float dist2=d2(q,b.pos);
  if(dist2>=pad*pad&&dist2<=rim*rim&&accept(q))return true;
  if(dist2>=rim*rim)continue;
  for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){int x=key%n+dx,z=key/n+dz;if(x<0||z<0||x>=n||z>=n)continue;int child=x+n*z;
   if(nav[child].search==search||!passage(q,point(child)))continue;
   nav[child]={search,0,key};frontier.push_back(child);
  }
 }
 return false;
}
