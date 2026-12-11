namespace {
bool engages(const Game& g,const Unit& u,Kind target){
 return weaponSpec(u.kind,g.players[u.owner].faction,u.weapon!=0,target)!=nullptr;
}
float ellipsoidHit(V3 p,V3 d,float r,float h){p={p.x/r,p.y/h,p.z/r};d={d.x/r,d.y/h,d.z/r};float aa=dot(d,d),bb=dot(p,d),cc=dot(p,p)-1;if(cc<=0)return 0;if(aa<1.e-8f||bb>=0)return 2;float disc=bb*bb-aa*cc;if(disc<0)return 2;return (-bb-std::sqrt(disc))/aa;}
float nearestHit(V3 a,V3 d,const Unit& u){return ellipsoidHit(a-center(u),d,spec(u.kind).radius+.12f,body(u.kind)+.18f);}
float kineticEnergyKj(const WeaponSpec& w,float speed){return .5f*w.projectileMassKg*w.projectiles*speed*speed/1000.f;}
float directDamage(const WeaponSpec& w,float speed){return std::clamp(4.f*std::sqrt(std::max(0.f,kineticEnergyKj(w,speed)))+8.f*w.explosiveKgTnt,.5f,300.f);}
float blastDamage(const WeaponSpec& w){return std::clamp(8.f*w.explosiveKgTnt+1.5f*w.projectileMassKg,0.f,300.f);}
float impactPower(const WeaponSpec& w,float speed){float energy=kineticEnergyKj(w,speed);return std::clamp(.3f+.75f*std::cbrt(std::max(0.f,w.explosiveKgTnt))+.07f*std::sqrt(std::sqrt(std::max(0.f,energy))),.35f,3.4f);}
float physicalDrag(const WeaponSpec& w){
 if(w.velocityRetention>=.999f||w.velocityRetention<=0||w.muzzleVelocityMps<=0||w.effectiveRangeMeters<=0)return 0;
 float average=w.muzzleVelocityMps*(1.f+w.velocityRetention)*.5f;
 return -std::log(w.velocityRetention)/(w.effectiveRangeMeters/average);
}
float trajectoryHeight(float velocity,float drag,float range,float angle){
 constexpr float gravity=9.80665f;float c=std::cos(angle);
 if(c<=.01f)return -1.e20f;
 if(drag<=1.e-6f)return range*std::tan(angle)-gravity*range*range/(2.f*velocity*velocity*c*c);
 float q=1.f-range*drag/(velocity*c);if(q<=0)return -1.e20f;
 float time=-std::log(q)/drag,decay=1.f-std::exp(-drag*time);
 return (velocity*std::sin(angle)+gravity/drag)*decay/drag-gravity*time/drag;
}
struct Ballistic {V3 velocity{};float gravity=0,drag=0,life=0,verticalScale=BallisticVerticalMetersPerUnit;};
Ballistic launchBallistic(V3 from,V3 to,const WeaponSpec& w){
 V2 delta=xz(to)-xz(from);float worldRange=len(delta),range=worldRange*OperationalMetersPerUnit;
 float scale=w.effectiveRangeMeters>=8000.f?BallisticVerticalMetersPerUnit:2.f;
 float vertical=(to.y-from.y)*scale,drag=physicalDrag(w),velocity=std::max(1.f,w.muzzleVelocityMps);
 float low=-.7f,high=1.35f,previous=trajectoryHeight(velocity,drag,range,low)-vertical,angle=std::atan2(vertical,std::max(1.f,range));bool found=false;
 for(int i=1;i<=96;i++){float candidate=low+(high-low)*i/96.f;float value=trajectoryHeight(velocity,drag,range,candidate)-vertical;
  if(previous<=0&&value>=0){float a=candidate-(high-low)/96.f,b=candidate;for(int n=0;n<24;n++){float m=(a+b)*.5f;if(trajectoryHeight(velocity,drag,range,m)-vertical>=0)b=m;else a=m;}angle=(a+b)*.5f;found=true;break;}previous=value;}
 if(!found)angle=std::atan2(vertical,std::max(1.f,range));
 float c=std::max(.01f,std::cos(angle)),time;
 if(drag>1.e-6f){float q=std::clamp(1.f-range*drag/(velocity*c),1.e-5f,1.f);time=-std::log(q)/drag;}
 else time=range/(velocity*c);
 V2 heading=worldRange>.0001f?delta*(1.f/worldRange):V2{};
 float horizontal=velocity*c*ProjectileTimeScale/OperationalMetersPerUnit;
 return {{heading.x*horizontal,velocity*std::sin(angle)*ProjectileTimeScale/scale,heading.z*horizontal},
         9.80665f*ProjectileTimeScale*ProjectileTimeScale/scale,drag*ProjectileTimeScale,time/ProjectileTimeScale+.04f,scale};
}
float impactSpeed(const Flight& f){float horizontal=len(xz(f.velocity))*OperationalMetersPerUnit/ProjectileTimeScale;float vertical=std::abs(f.velocity.y)*f.verticalScale/ProjectileTimeScale;return std::sqrt(horizontal*horizontal+vertical*vertical);}
bool steepImpact(const Flight& f){float horizontal=len(xz(f.velocity))*OperationalMetersPerUnit;float vertical=f.velocity.y*f.verticalScale;return vertical<-.7f*horizontal;}
float protection(const ArmorSpec& a,bool kinetic,float facing,bool top){
 if(top)return kinetic?a.topKe:a.topCe;
 if(facing>.52f)return kinetic?a.frontKe:a.frontCe;
 if(facing<-.38f)return kinetic?a.rearKe:a.rearCe;
 return kinetic?a.sideKe:a.sideCe;
}
bool openRay(const Game& g,V3 from,Id target,V3 to){
 auto d=to-from;float length=len(d);if(length<.24f)return true;
 auto h=g.world.cast({from,d*(1.f/length)},length-.17f);if(!h.hit)return true;
 if(auto* b=g.building(target))return g.world.belongs(b->stamp,h.cellCenter);
 return false;
}
}
#include "aftermath_events.inl"
#include "squad_actions.inl"
#include "tank_secondary.inl"
bool Game::Impl::aim(const Game& g,Id id,V3& p,float& radius)const {
 if(id==PayloadId&&cargoExposed(g.orbit)){auto load=freight::current(g);p=load.center;radius=load.half.x;return true;}
 if(auto* u=g.unit(id);u&&u->hp>0){p=center(*u);radius=spec(u->kind).radius;return true;}
 if(auto* b=g.building(id);b&&b->health>0){
  // Pick surviving surfaces rather than the empty room behind an already breached wall.
  auto h=spec(b->kind).half;auto f=front(b->yaw);V2 r{f.z,-f.x};radius=std::min(h.x,h.z);
  float high=-1;for(unsigned i=0;i<9;++i){unsigned j=(frame/11+id+i*5)%9;auto q=b->pos+r*((int(j%3)-1)*h.x*.76f)+f*((int(j/3)-1)*h.z*.76f);float top=g.world.height(q);
   if(top>high){high=top;p={q.x,top-.055f,q.z};}if(top>g.world.ground(q)+.24f){p={q.x,top-.055f,q.z};break;}}
  return true;
 }
 return false;
}
bool Game::Impl::observe(const Game& g,const Unit& u,Id id,Contact& contact)const{
 if(id==PayloadId&&(g.orbit.owner<0||same(g,u.owner,g.orbit.owner)))return false;
 if(!aim(g,id,contact.point,contact.radius))return false;
 const auto p=xz(contact.point);auto within=[&](V2 at,float optic){float r=optic+contact.radius;return d2(at,p)<=r*r;};
 bool local=within(u.pos,opticRange(g,u)*(u.linked?1.f:.69f));
 bool relay=u.linked&&g.visibleTo(u.owner,p);
 if(!local&&!relay)return false;
 V3 muzzle=center(u);muzzle.y+=.22f;
 bool direct=(local||u.kind!=Kind::Artillery)&&openRay(g,muzzle,id,contact.point);
 contact.lane=direct||u.kind==Kind::Artillery;
 if(local&&direct)return true;
 if(!relay)return false;
 if(g.orbit.recon[g.players[u.owner].team])return true; // a confirmed location, never a free direct firing lane
 // The published map is sampled less frequently than combat. A cached sight
 // texel alone cannot update a moving target after its spotter leaves or is lost.
 for(const auto& v:g.units)if(v.hp>0&&v.linked&&same(g,u.owner,v.owner)&&within(v.pos,opticRange(g,v))){
  V3 eye{v.pos.x,eyeHeight(v),v.pos.z};
  if(openRay(g,eye,id,contact.point))return true;
 }
 for(const auto& b:g.buildings)if(b.health>0&&b.progress>=1&&same(g,u.owner,b.owner)){
  float range=opticRange(b.kind);
  if(range>0&&within(b.pos,range)&&openRay(g,{b.pos.x,g.world.height(b.pos)+1.f,b.pos.z},id,contact.point))return true;
 }
 return false;
}
namespace {
bool roofAssignment(const Unit& tank,const Unit& other){
 return tank.kind==Kind::Tank&&squad(other.kind)&&d2(other.pos,tank.pos)<=secondaryRange2;
}
}
Id Game::Impl::acquire(Game& g,const Unit& u,const Control& c,Contact& chosen){if(!armed(u.kind))return 0;Id best=0;float score=-1.e8f;auto faction=g.players[u.owner].faction;
 auto evaluate=[&](Id id,V2 p,float radius,float value,const WeaponSpec* weapon){if(!weapon)return;float dist=len(p-u.pos)-radius,range=weaponRangeWorld(*weapon);float detection=u.linked?std::max(range+2,spec(u.kind).sight):spec(u.kind).sight*.69f;if(dist>detection)return;float q=value-1.35f*dist+(dist<=range?8.f:0.f)+(id==c.focus?3.f:0.f);if(q<=score)return;Contact seen;if(!observe(g,u,id,seen)||(!seen.lane&&c.action!=Action::AttackMove))return;best=id;score=q;chosen=seen;};
 for(const auto& v:g.units)if(v.hp>0&&!same(g,u.owner,v.owner)){
  // Nearby sections are the roof mount's automatic assignment. An explicit
  // Attack still belongs to the player's primary order, including an infantry mark.
  if(roofAssignment(u,v))continue;
  auto* w=weaponSpec(u.kind,faction,u.weapon!=0,v.kind);float priority=18.f+(v.kind==Kind::Jammer?7.f:0.f)+(v.kind==Kind::Tank?4.f:0.f)+5.f*(1.f-v.hp/spec(v.kind).hp);evaluate(v.id,v.pos,spec(v.kind).radius,priority,w);}
 auto* ground=groundWeaponSpec(u.kind,faction,u.weapon!=0);for(const auto& b:g.buildings)if(b.health>0&&!same(g,u.owner,b.owner)&&b.kind!=Build::Mine&&b.kind!=Build::Wire&&b.kind!=Build::TankTrap&&b.kind!=Build::Trench)evaluate(b.id,b.pos,std::min(spec(b.kind).half.x,spec(b.kind).half.z),b.kind==Build::HQ?20.f:10.f,ground);
 if(cargoExposed(g.orbit)&&!same(g,u.owner,g.orbit.owner))evaluate(PayloadId,g.orbit.cargo,.75f,23.f,ground);
 return best;
}
void Game::Impl::hurt(Game& g,Unit& u,const WeaponSpec& weapon,float damage,float speed,V2 from,bool top,bool splash,float contact){
 const auto& a=equipment(u.kind,g.players[u.owner].faction).armor;bool kinetic=weapon.penetrator==Penetrator::Kinetic;float facing=dot(front(u.yaw),norm(from-u.pos));float plate=protection(a,kinetic,facing,top);
 if(plate>0){float penetration=splash?12.f*std::cbrt(std::max(0.f,weapon.explosiveKgTnt)):weapon.penetrationMmRha;if(kinetic&&weapon.muzzleVelocityMps>0)penetration*=std::clamp(speed/(weapon.muzzleVelocityMps*std::max(.25f,weapon.velocityRetention)),.65f,1.2f);float ratio=penetration/plate;
  if(ratio>=1){float mission=spec(u.kind).hp*std::clamp(.58f+.25f*(ratio-1.f),.58f,.99f);damage=std::max(damage*.35f,mission);}
  else{float shock=splash?std::min(.12f,weapon.explosiveKgTnt/100.f):std::min(.06f,weapon.explosiveKgTnt/150.f);damage*=.015f*ratio*ratio+shock;}}
 if(squad(u.kind)){for(auto& b:g.buildings)if(b.health>0&&b.progress>=1&&same(g,u.owner,b.owner)&&holds(b.kind)&&onFabric(b,u.pos,.85f)){damage*=b.kind==Build::Bunker?.55f:.67f;break;}}
 applyUnitLoss(g,u,damage,contact);
}
void Game::Impl::explosion(Game& g,V3 p,V3 dir,int owner,const WeaponSpec& weapon,float salvo,Id direct,float contact){if(weapon.casualtyRadiusMeters<=0||weapon.explosiveKgTnt<=0)return;auto origin=p-norm(dir)*.22f;origin.y+=.26f;float damage=blastDamage(weapon);
 if(direct!=PayloadId&&cargoExposed(g.orbit)&&!same(g,owner,g.orbit.owner)){
  auto load=freight::current(g);V3 to=load.center-origin;float range=len(to);
  if(range<2.4f&&(range<.2f||!g.world.cast({origin,to*(1.f/range)},range-.2f).hit))damageOrbit(g,owner,32.f*(1-range/2.4f));
 }
 for(auto& u:g.units)if(u.id!=direct&&u.hp>0&&!same(g,owner,u.owner)){V3 d=center(u)-origin;float meters=std::max(0.f,len(d)-spec(u.kind).radius*.45f)*EffectMetersPerUnit;if(meters>=weapon.casualtyRadiusMeters)continue;float x=meters/weapon.casualtyRadiusMeters,occluded=g.world.cast({origin,norm(d)},std::max(0.f,len(d)-.4f)).hit?.22f:1.f;hurt(g,u,weapon,damage*salvo*occluded/(1.f+9.f*x*x),0,xz(origin),false,true,contact);}
 for(auto& b:g.buildings)if(b.id!=direct&&b.health>0&&!same(g,owner,b.owner)){auto h=spec(b.kind).half;float meters=std::max(0.f,len(xz(p)-b.pos)-std::max(h.x,h.z))*EffectMetersPerUnit;if(meters>=weapon.casualtyRadiusMeters)continue;float x=meters/weapon.casualtyRadiusMeters;b.health-=damage*salvo/(1.f+9.f*x*x)/fullHP[int(b.kind)];}
}
void Game::Impl::deliver(Game& g,int owner,V2 p){if(g.players[owner].alive&&space(g,Build::Mine,p,0)){erect(g,owner,Build::Mine,p,0,true);if(owner==0)sound(g,Cue::Build,p,.52f);}else{g.players[owner].credits+=spec(Build::Mine).cost;if(owner==0)sound(g,Cue::Alert,p,.7f);}}
void Game::Impl::fire(Game& g,Unit& u,Control& c,V3 to,Id target,bool mines){auto faction=g.players[u.owner].faction;const Unit* victim=target?g.unit(target):nullptr;const WeaponSpec* weapon=!mines&&victim?weaponSpec(u.kind,faction,u.weapon!=0,victim->kind):groundWeaponSpec(u.kind,faction,u.weapon!=0);if(!weapon)return;
 MountCue mountCue=u.kind==Kind::Tank&&weapon==equipment(u.kind,faction).antiAir?MountCue::Cupola:
  u.kind==Kind::Plane&&mines?MountCue::Drop:weapon->guided?MountCue::Guided:MountCue::Main;
 const bool roof=mountCue==MountCue::Cupola;const V3 release=shotSocket(u,mountCue,faction,g.world);
 V3 a=roof?release:center(u)+V3{0,.22f,0};
 if(victim)to=leadContact(to,roof?u.previous.pos:u.pos,*victim,*weapon);
 V3 original=to;
 float rangeMeters=len(xz(to)-u.pos)*OperationalMetersPerUnit,cep=std::max(weapon->cepMeters,rangeMeters*weapon->dispersionMrad/1000.f);if(cep>0){float sigma=cep/1.17741f,r=std::min(3.f*cep,sigma*std::sqrt(-2.f*std::log(std::max(1.e-6f,noise())))),angle=noise()*2*Pi;to.x+=std::cos(angle)*r/EffectMetersPerUnit;to.z+=std::sin(angle)*r/EffectMetersPerUnit;}
 Flight f;f.weapon=weapon;f.target=target;f.aim=to;f.offset=to-original;f.salvo=squad(u.kind)?float(u.members)/(u.kind==Kind::Rifle?5.f:3.f):1.f;f.mines=mines;f.drop=xz(to);
 if(weapon->guided){f.speed=weapon->muzzleVelocityMps*ProjectileTimeScale/OperationalMetersPerUnit;V3 first=to;float horizontal=len(xz(to)-xz(a));if(weapon->topAttack)first.y+=std::min(.9f,.12f*horizontal);f.velocity=norm(first-a)*f.speed;f.life=std::max(.12f,len(first-a)/std::max(.1f,f.speed)*1.8f+.4f);}
 else{auto b=launchBallistic(a,to,*weapon);f.velocity=b.velocity;f.gravity=b.gravity;f.drag=b.drag;f.life=b.life;f.verticalScale=b.verticalScale;}
 V3 displayRelease=release;V2 soundAt=roof?xz(release):u.pos;bool audible=!roof||g.presentVisible(0,u,u.previous);
 if(squad(u.kind)){audible=false;displayRelease=a;
  if(g.presentVisible(0,u,u.previous))for(int i=0;i<std::min(u.members,u.kind==Kind::Rifle?2:1);++i){
   const auto& m=u.squadState.walk.members[i].previous;if(g.presentMemberVisible(0,u,i,m)){
    V3 socket=i?squadSocket(u,i):release;
    if(localHandoff(g.world,a,socket))displayRelease=socket;
    soundAt=m.pos;audible=true;break;}}
 }
 flights.push_back(f);g.shots.push_back({a,displayRelease,u.owner,u.kind,roof});c.reload=weapon->reloadSeconds;c.escrow=false;
 if(roof){u.secondaryFiredAt=actionTime(g);c.secondary.nextPulse=frame+secondaryRecover;}
 else u.firedAt=actionTime(g);
 if(squad(u.kind))--u.squadState.volleys;
 Cue cue=u.kind==Kind::Rifle||mountCue==MountCue::Cupola?Cue::Rifle:u.kind==Kind::Artillery?Cue::Artillery:u.kind==Kind::Plane?Cue::Jet:u.kind==Kind::Heli?Cue::Rotor:disposable(u.kind)?Cue::Drone:Cue::Cannon;
 if(audible)battleSound(g,cue,soundAt,roof?.4f:cue==Cue::Rifle?.65f:.87f);
 discharge(g,u,release,to,mountCue,random());
 if(weapon->consumed)u.hp=0;
}
void Game::Impl::fight(Game& g,size_t i){auto& u=g.units[i];auto& c=controls[i];if(u.hp<=0)return;c.reload=std::max(0.f,c.reload-tick);c.scan-=tick;
 const bool foot=squad(u.kind);
 const float now=actionTime(g);
 if(foot)serviceMagazine(u,now);
 const V2 before=u.pos;
 auto stride=[&](V2 dest,bool travel){
  drive(g,u,c,dest,travel);
  if(foot)walkMembers(g,u,c);
  if(u.pos.x!=before.x||u.pos.z!=before.z)u.travelPhase+=len(u.pos-before);
  if(c.action==Action::Move||c.action==Action::AttackMove||c.action==Action::Attack||c.action==Action::DeployMines)u.goal=c.point;
 };
 if(c.action==Action::DeployMines){
  if(foot){cancelWindup(u,now);u.cover=std::max(0.f,u.cover-.4f);}
  auto* delivery=groundWeaponSpec(u.kind,g.players[u.owner].faction,u.weapon!=0);float r=foot?1.45f:delivery?weaponRangeWorld(*delivery):0;if(d2(u.pos,c.point)>r*r){stride(c.point,true);return;}stride(c.point,false);if(c.reload>0)return;if(foot){c.escrow=false;deliver(g,u.owner,c.point);}else{fire(g,u,c,{c.point.x,g.world.ground(c.point)+.16f,c.point.z},0,true);}resetOrder(g,u,c);return;}
 Id target=0;Contact solution;bool has=false,manual=c.action==Action::FireGround;
 if(c.action==Action::Attack){
  if(observe(g,u,c.ordered,solution)){c.point=xz(solution.point);has=true;target=c.ordered;}
  else{c.ordered=0;c.action=Action::AttackMove;} // Continue to the last observed point, not the hidden actor.
 }
 if(manual){solution={{c.point.x,g.world.ground(c.point)+.1f,c.point.z},0,true};has=true;}
 if(!has&&armed(u.kind)){
  if(u.kind==Kind::Tank&&c.scan>0&&c.focus){
   if(const auto* v=g.unit(c.focus);v&&roofAssignment(u,*v)){c.focus=0;c.scan=0;}
  }
  if(c.scan<=0){c.focus=acquire(g,u,c,solution);c.scan=.46f+.034f*(u.id%6);has=c.focus!=0;}
  else if(c.focus){has=observe(g,u,c.focus,solution);if(!has)c.focus=0;}
  target=c.focus;
 }
 const auto to=solution.point;const WeaponSpec* weapon=nullptr;if(has){if(auto* v=g.unit(target))weapon=weaponSpec(u.kind,g.players[u.owner].faction,u.weapon!=0,v->kind);else weapon=groundWeaponSpec(u.kind,g.players[u.owner].faction,u.weapon!=0);}
 bool mountReady=true;
 if(u.kind==Kind::Tank){
  if(weapon&&weapon==equipment(u.kind,g.players[u.owner].faction).antiAir)
   mountReady=trackRoofAir(g,u,c,*g.unit(target),*weapon,frame,walkNeighbours);
  else tankSecondary(g,u,c,target);
 }
 bool fireLane=has&&solution.lane;float distance=has?len(u.pos-xz(to))-solution.radius:0,range=weapon?weaponRangeWorld(*weapon):0;
 bool inRange=has&&weapon&&distance<=range;V2 dest=c.point;bool travel=c.action==Action::Move||c.action==Action::AttackMove||c.action==Action::Attack||manual;
 if(has&&c.action!=Action::Move){if(inRange&&fireLane)travel=false;else if(c.action!=Action::Stop){travel=true;dest=xz(to);}}
 if(c.action==Action::AttackMove&&!armed(u.kind))travel=true;
 if(travel&&d2(dest,u.pos)<.18f&&(!foot||footSegment(g,u.pos,dest,true))){travel=false;if((c.action==Action::Move||c.action==Action::AttackMove)&&d2(c.point,u.pos)<.18f){c.action=Action::Stop;c.point=u.pos;}}
 bool handlingThrow=false;
 if(foot){
  const Unit* seen=has&&target&&fireLane?g.unit(target):nullptr;
  handlingThrow=squadThrow(g,u,seen,!manual&&c.action!=Action::Move&&c.reload<=0,now);
  if(handlingThrow&&c.action!=Action::Move)travel=false;
  useShelter(g,u,c,frame,(!manual&&fireLane)||u.squadState.volleys==0,dest,travel,[&](V2 q){return swept(g,u.pos,q,false);});
 }
 stride(dest,travel);
 if(has){
  u.turret=turn(u.turret,bearing(xz(to)-u.pos),tick*5.8f);
  if(inRange&&fireLane&&mountReady&&c.reload<=0&&(!foot||(u.squadState.volleys>0&&!handlingThrow))){
   if(!manual&&d2(before,u.pos)>0){u.linked=signal(g,u);if(!observe(g,u,target,solution)||!solution.lane||len(u.pos-xz(solution.point))-solution.radius>range)return;}
   fire(g,u,c,solution.point,target,false);if(manual&&!disposable(u.kind))resetOrder(g,u,c);
  }
 }else u.turret=turn(u.turret,u.yaw,tick*3.7f);
}
void Game::Impl::fly(Game& g){advanceGrenades(g,frame);size_t keep=0;for(size_t i=0;i<g.shots.size();++i){auto shot=g.shots[i];auto f=flights[i];float dt=std::min(tick,f.life);
 if(f.target==PayloadId&&f.weapon&&f.weapon->guided&&cargoExposed(g.orbit)&&!same(g,shot.owner,g.orbit.owner)){
  auto body=freight::current(g);
  if(g.visibleTo(shot.owner,g.orbit.cargo)&&g.visibleTo(shot.owner,xz(body.center)))f.aim=body.center+f.offset;
 }
 if(f.weapon&&f.weapon->guided){V3 desired=f.aim;if(auto* target=g.unit(f.target);target&&target->hp>0)desired=center(*target)+f.offset;float horizontal=len(xz(desired)-xz(shot.pos));if(f.weapon->topAttack)desired.y+=std::min(.9f,.12f*horizontal);float remaining=len(desired-shot.pos);if(remaining>1.e-5f){f.velocity=norm(desired-shot.pos)*f.speed;if(remaining<f.speed*dt){dt=remaining/f.speed;f.life=dt;}}}
 // The rendered endpoints are still fixed-tick poses. Sweep the intervening game
 // path in smaller chords only when a single chord could deviate by half a voxel.
 int slices=1;while(f.gravity*dt*dt>4*Pitch*slices*slices)slices*=2;
 const float slice=dt/slices,decay=f.drag>1.e-6f?std::exp(-f.drag*slice):1.f;
 float contact=dt/tick;V3 axis{};Hit h{};Unit* struck=nullptr;bool hit=false,hitFreight=false;
 if(!f.launchFrame)shot.prev=shot.pos;f.launchFrame=false;
 for(int j=0;j<slices;++j){
  V3 d;
  if(f.drag>1.e-6f){d.x=f.velocity.x*(1-decay)/f.drag;d.z=f.velocity.z*(1-decay)/f.drag;float terminal=f.gravity/f.drag;d.y=(f.velocity.y+terminal)*(1-decay)/f.drag-terminal*slice;f.velocity={f.velocity.x*decay,(f.velocity.y+terminal)*decay-terminal,f.velocity.z*decay};}
  else{d=f.velocity*slice;d.y-=.5f*f.gravity*slice*slice;f.velocity.y-=f.gravity*slice;}
  // A paid field marker lands at its chosen plot, but still checks earlier solid cover.
  if(f.mines){V2 step=xz(d);float span=dot(step,step),along=dot(f.drop-xz(shot.pos),step);
   if(span>0&&along<=span){d=d*sat(along/span);f.life=slice;}}
  float dist=len(d);axis=norm(d);
  h=shot.roof?roofTerrain(g,shot.pos,shot.pos+d):g.world.castRelief({shot.pos,axis},dist);float frac=h.hit&&dist>.00001f?std::clamp(h.distance/dist,0.f,1.f):1.00001f;
  if(!f.mines)for(auto& u:g.units)if(u.hp>0&&!same(g,u.owner,shot.owner)){float t=nearestHit(shot.pos,d,u);if(t<=1&&t<frac){frac=t;struck=&u;}}
  if(!f.mines&&cargoExposed(g.orbit)&&!same(g,shot.owner,g.orbit.owner)){
   float t=freight::current(g).intersect(shot.pos,d);
   if(t<=1&&t<frac){frac=t;struck=nullptr;hitFreight=true;}
  }
  hit=frac<=1;shot.pos=shot.pos+d*std::min(1.f,frac);f.life-=slice;
  if(hit||f.life<=.0001f){contact=sat((j+std::min(1.f,frac))*slice/tick);break;}
 }
 if(!hit&&f.life>.0001f){
  // Thin, wind-bent whorls belong to the released motor, not to the parent
  // aircraft; cargo and electric drone flights never draw a combustion trail.
  if(f.weapon->guided&&!f.mines&&!afx::drone(shot.source)&&((frame+i)&1u)==0u){
   StageFX fx{g,cueSeed(frame,unsigned(i))};fx.put(FxKind::Smoke,Mat::Air,shot.pos,axis*-.62f,shot.source==Kind::Plane?.26f:.16f);
  }
  g.shots[keep]=shot;flights[keep++]=f;continue;
 }
 const bool droneContact=afx::drone(shot.source);const auto first=g.world.effects.size();
 if(droneContact)loseHull(g,shot.source,g.players[shot.owner].faction,shot.pos,bearing(xz(axis)),cueSeed(frame,unsigned(i)),true,&shot.prev,contact);
 else g.world.effects.push_back({FxKind::Tracer,Mat::Air,shot.pos,shot.prev-shot.pos,shotStrength(shot),frame});
 if(f.mines){deliver(g,shot.owner,hit?xz(shot.pos):f.drop);continue;}
 if(!f.weapon||(!hit&&f.weapon->casualtyRadiusMeters<=0))continue;Id direct=0;float speed=impactSpeed(f),damage=directDamage(*f.weapon,speed)*f.salvo;
 if(hitFreight){
  direct=PayloadId;damageOrbit(g,shot.owner,squad(shot.source)?12.f:55.f);
  flash(g,cargoExposed(g.orbit)?FxKind::Sparks:FxKind::Blast,Mat::Steel,shot.pos,1.15f,axis);
 }else
 if(struck){direct=struck->id;int before=struck->members;hurt(g,*struck,*f.weapon,damage,speed,xz(shot.pos-axis*2.f),f.weapon->topAttack||steepImpact(f),false,contact);
  if(squad(struck->kind)){
   // The gameplay hit volume remains the squad's. Place its small cloth puff
   // on the lost figure, or on the nearest standing member for a glancing hit.
   const auto& members=struck->squadState.walk.members;int member=struck->members;
   auto atContact=[&](int i){return afx::memberAt(members[i].previous,members[i].current,contact);};
   if(member==before){member=0;float nearest=d2(xz(shot.pos),atContact(0).pos);
    for(int i=1;i<before;++i){float dist=d2(xz(shot.pos),atContact(i).pos);if(dist<nearest){nearest=dist;member=i;}}}
   const auto m=atContact(member);const auto& stride=members[member];
   const V2 anchor=struck->previous.pos+(struck->pos-struck->previous.pos)*contact;
   bool witnessed=same(g,0,struck->owner)||(g.presentVisible(0,*struck,struck->previous)&&g.visibleTo(0,anchor)&&
        g.visibleTo(0,stride.previous.pos)&&g.visibleTo(0,stride.current.pos)&&g.visibleTo(0,m.pos));
   StageFX fx{g,random(),{struck->id,m.pos,witnessed,struck->squadState.walk.identity(member)}};
   fx.put(FxKind::Dust,Mat::Fabric,{m.pos.x,m.y+.38f,m.pos.z},axis*.46f,.24f);
   g.world.effects.back().born=actionTime(g)+contact*tick;
  }else flash(g,FxKind::Sparks,Mat::Steel,shot.pos,.8f,axis);}
 else if(h.hit){for(auto& b:g.buildings)if(b.health>0&&!same(g,b.owner,shot.owner)&&g.world.belongs(b.stamp,h.cellCenter)){b.health-=damage/fullHP[int(b.kind)];direct=b.id;break;}}
 explosion(g,shot.pos,axis,shot.owner,*f.weapon,f.salvo,direct,contact);float power=impactPower(*f.weapon,speed);auto blow=f.weapon->explosiveKgTnt<=0?Blow::Kinetic:shot.source==Kind::Plane?Blow::Incendiary:Blow::Blast;g.world.impact(shot.pos,axis,power,blow,random());battleSound(g,f.weapon->explosiveKgTnt>0?Cue::Explosion:Cue::Impact,xz(shot.pos),f.weapon->explosiveKgTnt>0?.78f:.42f);
 if(droneContact)for(size_t j=first;j<g.world.effects.size();++j)g.world.effects[j].born=g.time-tick+contact*tick;
 }g.shots.resize(keep);flights.resize(keep);}
