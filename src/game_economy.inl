namespace {
// A squad's order marker can lead its file through a choke point.
bool occupiesSector(const Game& g,const Unit& u,const Sector& s,float anchorDistance2){
 const float radius2=s.radius*s.radius;
 if(anchorDistance2>radius2)return false;
 if(!squad(u.kind))return true;
 for(int j=0;j<u.members;++j)if(d2(memberNow(g,u,j).pos,s.pos)<=radius2)return true;
 return false;
}
}
void Game::Impl::sectorStep(Game& g){
 int alive[10]={};for(auto& p:g.players){p.income=0;if(p.alive)++alive[p.team];}
 for(auto& s:g.sectors){float weight[10]={};
 for(const auto& u:g.units)if(u.hp>0&&g.players[u.owner].alive&&!spec(u.kind).airborne&&occupiesSector(g,u,s,d2(u.pos,s.pos))){
  weight[g.players[u.owner].team]+=squad(u.kind)?1.3f:1.f;
 }
 for(auto& b:g.buildings)if(b.health>0&&g.players[b.owner].alive&&b.progress>=1&&holds(b.kind)&&d2(b.pos,s.pos)<=s.radius*s.radius)weight[g.players[b.owner].team]+=b.kind==Build::Bunker?2.8f:1.8f;
 int present=-1;for(int t=0;t<10;++t)if(weight[t]>0){if(present!=-1){present=-2;break;}present=t;}
 s.present=present;
 if(present==-2)continue; // contested flags neither advance nor pay
 if(present==-1){s.progress=std::max(0.f,s.progress-.14f*tick);if(s.progress==0){s.team=s.claim=-1;}continue;}
 if(s.claim!=present){s.claim=present;s.progress=s.team==present?1.f:0.f;}s.progress=std::min(1.f,s.progress+tick*(.23f+std::min(.22f,.065f*weight[present])));if(s.progress>=1)s.team=present;
 if(s.team==present){float share=6.f/alive[present];for(auto& p:g.players)if(p.alive&&p.team==present)p.income+=share;}}
 for(auto& p:g.players)p.credits+=p.income*tick;
}
void Game::Impl::industry(Game& g){
 bool changed=false;
 for(auto& b:g.buildings){
 if(b.health<=0)continue;
 if(b.progress<1||(frame+b.id)%8==0){
    float intact=g.world.integrity(b.stamp);b.health=std::min(b.health,std::max(0.f,(intact-.19f)/.81f));
    if(b.health<=0)continue;
 }
 if(b.progress<1){
    b.progress=std::min(1.f,b.progress+tick/spec(b.kind).seconds);
    changed|=g.world.buildTo(b.stamp,b.progress);continue;
 }
 if(b.kind==Build::Mine){for(auto& u:g.units)if(u.hp>0&&!same(g,u.owner,b.owner)&&!spec(u.kind).airborne&&d2(u.pos,b.pos)<1.28f*1.28f){V3 p{b.pos.x,g.world.ground(b.pos)+.3f,b.pos.z};const auto& mine=mineWeaponSpec();hurt(g,u,mine,directDamage(mine,0),0,b.pos,true,false);explosion(g,p,{0,-1,0},b.owner,mine,1,u.id);g.world.impact(p,{0,-1,0},impactPower(mine,0),Blow::Blast,random());g.world.ruin(b.stamp);battleSound(g,Cue::Explosion,b.pos);b.health=0;break;}}
 if(!b.queue.empty()){Job& j=b.queue.front();j.elapsed=std::min(j.total,j.elapsed+tick);if(j.elapsed+.0001f>=j.total){auto* u=spawn(g,b,j.kind);if(!u)continue;auto& c=controls.back();c.action=Action::AttackMove;c.point=u->goal=b.rally;u->moving=true;if(b.owner==0)sound(g,Cue::Train,u->pos,.78f);b.queue.pop_front();}}
 }
 if(changed)invalidate();
}
void Game::Impl::clean(Game& g){for(auto& b:g.buildings)if(b.kind==Build::HQ&&b.health<=0)g.players[b.owner].alive=false;
 size_t n=0;for(size_t i=0;i<g.units.size();i++){auto& u=g.units[i];if(u.hp<=0||!g.players[u.owner].alive){auto& c=controls[i];if(c.escrow)g.players[u.owner].credits+=spec(Build::Mine).cost;retireCasualty(g,u);continue;}if(n!=i){g.units[n]=u;controls[n]=std::move(controls[i]);}++n;}g.units.resize(n);controls.resize(n);
 // Retire the command record, not its voxels. An abandoned factory is still cover.
 n=0;for(size_t i=0;i<g.buildings.size();i++){auto& b=g.buildings[i];bool passive=b.progress>=1&&(b.kind==Build::Wire||b.kind==Build::TankTrap||b.kind==Build::Mine);
  if(b.health<=0||(!g.players[b.owner].alive&&!passive)){g.world.retire(b.stamp);continue;}
  if(n!=i)g.buildings[n]=std::move(b);++n;}
 if(n!=g.buildings.size()){g.buildings.resize(n);invalidate();}
 bool friendAlive=false,enemyAlive=false;for(auto& p:g.players)if(p.alive){if(p.team==g.players[0].team)friendAlive=true;else enemyAlive=true;}if(!friendAlive||!enemyAlive){g.status=friendAlive?Status::Victory:Status::Defeat;groundFinalCasualties(g);sound(g,friendAlive?Cue::Victory:Cue::Defeat,g.map.starts[0]);}
}
namespace {
// One post per team, not one per AI commander. Garrison with a stationary
// ground crew in the flag first; use an idle unarmed carrier before armor.
struct SpaceportGuard { Id id=0; bool atPost=false; };
SpaceportGuard spaceportGuard(const Game& g, const Sector& port, int team) {
 const auto& line=g.orbit;
 if(line.phase==LaunchPhase::Idle){
  if((line.recon[team]&&line.comms[team]) || (port.team!=team && port.present!=team))return {};
 }else if(line.phase==LaunchPhase::Ascent || g.players[line.owner].team!=team)return {};
 float radius2=port.radius*port.radius;
 for(const auto& b:g.buildings)
  if(b.health>0 && b.progress>=1 && holds(b.kind) && g.players[b.owner].alive &&
     g.players[b.owner].team==team && d2(b.pos,port.pos)<=radius2)return {};
 SpaceportGuard best;int rank=5;float nearest=0;
 for(const auto& u:g.units){
  if(!u.owner || u.hp<=0 || !g.players[u.owner].alive || g.players[u.owner].team!=team || spec(u.kind).airborne)continue;
  float dist=d2(u.pos,port.pos);
  bool atPost=occupiesSector(g,u,port,dist);
  if(!u.linked && (u.moving || !atPost))continue; // cannot recall this crew by command
  int priority=atPost ? (u.moving?2:0)+(armed(u.kind)?1:0) : 4;
  if(priority<rank || (priority==4 && rank==4 && dist<nearest)){rank=priority;nearest=dist;best={u.id,atPost};}
 }
 return best;
}
}
void Game::Impl::ai(Game& g,int owner){if(!g.players[owner].alive)return;unsigned phase=plans[owner]++;auto& player=g.players[owner];auto base=g.map.starts[owner];V2 enemy=base;float near=1.e9f;int foes=0,owned=0,ground=0;std::array<int,K> counts{};std::array<Id,B> facilities{};for(auto& u:g.units)if(u.owner==owner){++owned;++counts[int(u.kind)];if(!spec(u.kind).airborne)++ground;}for(auto& b:g.buildings){if(b.owner==owner)facilities[int(b.kind)]=b.id;else if(b.kind==Build::HQ&&!same(g,b.owner,owner)){++foes;float score=d2(base,b.pos);if(score<near){enemy=b.pos;near=score;}}}if(!foes)return;
 auto train=[&](Kind k){for(const auto& b:g.buildings)if(b.owner==owner&&b.kind==spec(k).producer&&b.progress>=1&&b.queue.empty()){
    Order o;o.action=Action::Train;o.building=b.id;o.kind=k;return g.issue(owner,o).ok;
 }return false;};
 auto construct=[&](Build k,V2 p,float minR,float maxR){if(player.credits<spec(k).cost)return false;float yaw=bearing(enemy-base),angle=yaw+float(owner)*.37f;for(float r=minR;r<=maxR;r+=1.85f)for(int j=0;j<16;j++){V2 q=p+front(angle+Pi*j/8.f)*r;if(obstructsFreightLane(g,k,q,yaw))continue;Order o;o.action=Action::Build;o.build=k;o.point=q;o.yaw=yaw;if(g.canBuild(owner,k,q,o.yaw)&&g.issue(owner,o).ok)return true;}return false;};
 // Reserve across planning turns, including the whole construction/queue
 // interval. A half-built producer cannot recruit the unit that will pay for it.
 bool recovery=!ground&&player.income==0;
 if(recovery){
    bool paid=false;
    for(const auto& b:g.buildings)if(b.owner==owner)for(const auto& job:b.queue)if(!spec(job.kind).airborne)paid=true;
    if(!paid&&!train(Kind::Rifle)&&!train(Kind::Jammer)&&!facilities[int(Build::Barracks)]&&!facilities[int(Build::MotorPool)]&&
       player.credits>=spec(Build::Barracks).cost+spec(Kind::Rifle).cost)
        construct(Build::Barracks,base,5,12);
 }
 bool reserve=recovery||planOrbitAI(g,owner);
 if(!reserve){
 if(!facilities[int(Build::Barracks)])construct(Build::Barracks,base,5,12);else if(!facilities[int(Build::MotorPool)])construct(Build::MotorPool,base,5,13);else if(!facilities[int(Build::Airfield)]&&g.time>28)construct(Build::Airfield,base,6,14);
 // Fortify an occupied flag and free its guards for the next wave.
 if(phase%4==2&&g.time>14&&player.credits>95)for(auto& node:g.sectors){if(node.team!=player.team)continue;bool guarded=false;for(auto& b:g.buildings)if(holds(b.kind)&&same(g,b.owner,owner)&&d2(b.pos,node.pos)<node.radius*node.radius){guarded=true;break;}if(!guarded&&construct((phase/4)%2?Build::Bunker:Build::Trench,node.pos,1.6f,3.7f))break;}
 bool saveForAir=player.income>0&&!facilities[int(Build::Airfield)]&&g.time>21&&owned>=4&&player.credits<spec(Build::Airfield).cost;if(owned<18&&!saveForAir){constexpr Kind airRoster[]={Kind::Recon,Kind::Heli,Kind::FPV,Kind::Plane,Kind::Loiter};bool booked=false;if(phase%3==1&&facilities[int(Build::Airfield)])booked=train(airRoster[(phase/3+owner)%5]);if(!booked&&phase%3!=0){auto k=!counts[int(Kind::Artillery)]?Kind::Artillery:(!counts[int(Kind::Jammer)]&&phase%2?Kind::Jammer:Kind::Tank);booked=train(k);}if(!booked&&(counts[int(Kind::Rifle)]+counts[int(Kind::AntiTank)]<5||phase%3==0))train(phase%4==2?Kind::AntiTank:Kind::Rifle);}
 }
 const Sector* port=spaceportSector(g);
 const auto guard=port?spaceportGuard(g,*port,player.team):SpaceportGuard{};
 bool seekPort=port && !guard.id && spaceportTeam(g)!=player.team && owned>=5 && g.time>45.f &&
               (!g.orbit.recon[player.team] || !g.orbit.comms[player.team]);
 size_t ordinal=0;for(size_t i=0;i<g.units.size();++i){auto& u=g.units[i];if(u.owner!=owner||u.hp<=0)continue;auto& c=controls[i];++ordinal;
  if(!u.linked){if(!reserve&&squad(u.kind)&&!u.radio&&player.credits>70){Order o;o.action=Action::Upgrade;o.upgrade=Upgrade::Radio;o.units={u.id};g.issue(owner,o);}continue;}
  if(u.id==guard.id){
   Action action=guard.atPost?Action::Stop:Action::Move;
   if(c.action!=action || (!guard.atPost && d2(c.point,port->pos)>.01f)){
    Order hold;hold.action=action;hold.units={u.id};hold.point=port->pos;g.issue(owner,hold);
   }
   continue;
  }
  if(!reserve&&squad(u.kind)&&!u.weapon&&player.credits>180&&phase%4==0){Order o;o.action=Action::Upgrade;o.units={u.id};g.issue(owner,o);}
  if(!reserve){
  if(c.action==Action::DeployMines)continue;if(u.kind==Kind::Artillery&&phase%13==9&&player.credits>80){auto* delivery=groundWeaponSpec(u.kind,player.faction,u.weapon!=0);float range=delivery?weaponRangeWorld(*delivery):0;for(auto& v:g.units)if(u.hp>0&&v.hp>0&&!same(g,owner,v.owner)&&!spec(v.kind).airborne&&g.visibleTo(owner,v.pos)&&d2(u.pos,v.pos)<range*range){Order o;o.action=Action::DeployMines;o.units={u.id};o.point=bounded(g,v.pos+front(v.yaw));if(g.issue(owner,o).ok)break;}if(c.action==Action::DeployMines)continue;}
  }else if(c.action==Action::DeployMines)continue;
  V2 dest=enemy;bool capture=!spec(u.kind).airborne&&(g.time<15||(ground==1&&player.income==0)||(squad(u.kind)&&(ordinal%3!=0||owned<4)));if(capture){float best=1.e9f;for(auto& node:g.sectors){bool held=false;for(auto& b:g.buildings)if(b.health>0&&b.progress>=1&&holds(b.kind)&&same(g,owner,b.owner)&&d2(b.pos,node.pos)<node.radius*node.radius){held=true;break;}if(held)continue;float effort=len(u.pos-node.pos)+len(base-node.pos)*.32f;for(size_t j=0;j<i;j++)if(g.units[j].owner==owner&&d2(controls[j].point,node.pos)<16)effort+=18;if(node.team==player.team&&d2(u.pos,node.pos)>node.radius*node.radius)effort+=15;if(effort<best){best=effort;dest=node.pos;}}}
  if(seekPort && !spec(u.kind).airborne && ordinal%5==0)dest=port->pos;
  if(u.kind==Kind::Jammer||u.kind==Kind::Recon){for(auto& v:g.units)if(v.owner==owner&&spec(v.kind).tracked){dest=bounded(g,v.pos+norm(enemy-v.pos)*(u.kind==Kind::Recon?5.f:2.2f));break;}}
  if(d2(c.point,dest)<2.25f&&(c.action==Action::AttackMove||d2(u.pos,dest)<3.f))continue;Order o;o.action=Action::AttackMove;o.units={u.id};o.point=dest;g.issue(owner,o);
 }
}
void Game::Impl::advance(Game& g){
 const WorldEffectTick fxTick{g.world, g.time};
 ++frame;g.time=float(double(frame)*tick);g.world.step(tick,g.air);
 g.surfaceMarks.step(tick,g.air);
 settleCasualties(g,tick);
 if(frame%6==1)intel(g);else for(auto& u:g.units)u.linked=signal(g,u);
 if(frame%42==0)invalidate();industry(g);for(size_t i=0;i<g.units.size();i++)fight(g,i);fly(g);clean(g);
 if(g.status!=Status::Running)return;
 bool airbornePayload=g.orbit.phase==LaunchPhase::Ascent;sectorStep(g);stepOrbit(g,tick);
 if(airbornePayload&&g.orbit.phase==LaunchPhase::Idle)intel(g);
 for(int owner=1;owner<int(g.players.size());owner++)if(frame>=28&&((frame+owner*7)%31)==0)ai(g,owner);
}
