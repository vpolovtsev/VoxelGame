void Game::Impl::resetOrder(Game& g,Unit& u,Control& c){
 if(c.escrow)g.players[u.owner].credits+=spec(Build::Mine).cost;
 c.escrow=false;c.ordered=c.focus=0;c.action=Action::Stop;c.point=u.goal=u.pos;c.path.clear();c.pending.reset();c.replan=0;c.scan=0;u.moving=false;
 if(c.walking){
  for(auto& detour:c.walking->detours)detour.clear();
  c.walking->failures={};
  for(auto& member:u.squadState.walk.members)member.pauseEnd=0;
 }
}
Reply Game::issue(int owner,const Order& o){
 auto fail=[](const char* s)->Reply{return {false,s};};auto done=[&](const char* text,Cue cue,V2 p)->Reply{if(owner==0)impl->sound(*this,cue,p);return {true,text};};
 if(status!=Status::Running)return fail("The operation has ended");if(owner<0||owner>=int(players.size())||!players[owner].alive)return fail("No active command authority");auto& bank=players[owner].credits;
 if(o.action==Action::Build){if(int(o.build)>=B||o.build==Build::HQ)return fail("That blueprint is unavailable");if(bank<spec(o.build).cost)return fail("Insufficient credits");if(!impl->reach(*this,owner,o.point))return fail("Build near a base, outpost or linked squad");if(!siteObserved(*this,owner,o.build,o.point,o.yaw))return fail("Scout the construction footprint first");if(!impl->space(*this,o.build,o.point,o.yaw))return fail("Footprint obstructed");bank-=spec(o.build).cost;impl->erect(*this,owner,o.build,o.point,std::remainder(o.yaw,2*Pi),false);return done("Construction started",Cue::Build,o.point);}
 if(o.action==Action::Train||o.action==Action::Rally){auto* b=impl->building(*this,o.building);if(!b||b->owner!=owner||b->health<=0||!works(b->kind))return fail("Select an owned production building");if(b->progress<1)return fail("Construction in progress");if(o.action==Action::Rally){if(!inside(*this,o.point))return fail("Rally point outside the field");b->rally=o.point;return done("Rally point set",Cue::Order,o.point);}if(int(o.kind)>=K||spec(o.kind).producer!=b->kind)return fail("Unit requires another producer");if(b->queue.size()>=5)return fail("Production queue full");if(bank<spec(o.kind).cost)return fail("Insufficient credits");bank-=spec(o.kind).cost;float pace=1.f;b->queue.push_back({o.kind,0,spec(o.kind).seconds*pace});return done("Production reserved",Cue::Train,b->pos);}
 if(o.units.empty())return fail("Select a unit");if(o.action!=Action::Stop&&o.action!=Action::Upgrade&&o.action!=Action::Attack&&o.action!=Action::Move&&o.action!=Action::AttackMove&&o.action!=Action::FireGround&&o.action!=Action::DeployMines)return fail("Unknown command");if(o.action==Action::Upgrade&&o.upgrade!=Upgrade::Radio&&o.upgrade!=Upgrade::Weapon)return fail("Unknown refit");
 V2 goal=o.point;if(o.action==Action::Attack){int targetOwner=-1;
  if(auto* u=unit(o.target);u&&u->hp>0){goal=u->pos;targetOwner=u->owner;}
  else if(auto* b=building(o.target);b&&b->health>0){goal=b->pos;targetOwner=b->owner;}
  else if(o.target==PayloadId&&cargoExposed(orbit)){goal=orbit.cargo;targetOwner=orbit.owner;}
  if(targetOwner<0||same(*this,owner,targetOwner)||!visibleTo(owner,goal))return fail("No hostile contact at that position");
 }else if(o.action!=Action::Stop&&o.action!=Action::Upgrade&&!inside(*this,goal))return fail("Point outside the field");
 if(o.action==Action::DeployMines&&siteObserved(*this,owner,Build::Mine,goal,0)&&!impl->space(*this,Build::Mine,goal,0))return fail("Mine site obstructed");
 size_t dropper=units.size();float best=std::numeric_limits<float>::max();int acted=0,owned=0,denied=0;bool tooPoor=false,lostContact=false;V2 where=goal;
 for(size_t i=0;i<units.size();++i){auto& u=units[i];if(u.owner!=owner||u.hp<=0||std::find(o.units.begin(),o.units.end(),u.id)==o.units.end())continue;++owned;auto& c=impl->controls[i];if(!u.linked&&!(o.action==Action::Upgrade&&o.upgrade==Upgrade::Radio)){++denied;continue;}
  if(o.action==Action::Upgrade){if(!squad(u.kind))continue;int& level=o.upgrade==Upgrade::Radio?u.radio:u.weapon;if(level)continue;float price=o.upgrade==Upgrade::Radio?35.f:45.f;if(bank<price){tooPoor=true;continue;}bank-=price;level=1;u.linked=impl->signal(*this,u);++acted;where=u.pos;continue;}
  if((o.action==Action::Attack||o.action==Action::FireGround)&&!armed(u.kind))continue;
  if(o.action==Action::Attack){auto* v=unit(o.target);if(v&&!engages(*this,u,v->kind))continue;Contact contact;if(!impl->observe(*this,u,o.target,contact)){lostContact=true;continue;}goal=xz(contact.point);}
  if(o.action==Action::DeployMines){if(!canLay(u.kind))continue;if(bank+(c.escrow?spec(Build::Mine).cost:0)<spec(Build::Mine).cost){tooPoor=true;continue;}auto* delivery=groundWeaponSpec(u.kind,players[u.owner].faction,u.weapon!=0);float reach=squad(u.kind)?1.45f:delivery?weaponRangeWorld(*delivery):0;float t=std::max(0.f,len(u.pos-goal)-reach)/spec(u.kind).speed;if(t<best){best=t;dropper=i;}continue;}
  c.holdMembers=o.action==Action::Stop;
  impl->resetOrder(*this,u,c);c.action=o.action;if(o.action==Action::Attack)c.ordered=o.target;if(o.action!=Action::Stop){V2 dest=goal;if((o.action==Action::Move||o.action==Action::AttackMove)&&o.units.size()>1){float a=2.39996f*acted;float r=.88f*std::sqrt(float(acted));dest=bounded(*this,dest+front(a)*std::min(r,3.5f));}u.goal=c.point=dest;u.moving=true;}where=u.pos;++acted;
 }
 if(dropper<units.size()){auto& u=units[dropper];auto& c=impl->controls[dropper];impl->resetOrder(*this,u,c);bank-=spec(Build::Mine).cost;c.escrow=true;c.action=Action::DeployMines;c.point=u.goal=goal;u.moving=true;return done("Mine delivery tasked",Cue::Order,u.pos);}
 if(!acted){if(!owned)return fail("Selection is not under your command");if(owned==denied)return fail("Datalink denied — last order retained");if(tooPoor)return fail("Insufficient credits");if(lostContact)return fail("No hostile contact at that position");return fail(o.action==Action::Upgrade?"No eligible squad refit":"Selection cannot execute that order");}
 return done(o.action==Action::Upgrade?"Squad refitted":denied?"Linked units acknowledged":"Order acknowledged",o.action==Action::Upgrade?Cue::Train:Cue::Order,where);
}
