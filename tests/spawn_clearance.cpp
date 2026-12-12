#include "clay_encounter.hpp"
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
void require(bool ok,const std::string& reason){if(!ok)throw std::runtime_error(reason);}
Unit& actor(Game& g,Id id){for(auto& u:g.units)if(u.id==id)return u;throw std::runtime_error("Lost fixture actor");}
Building& barracks(Game& g){for(auto& b:g.buildings)if(!b.owner&&b.kind==Build::Barracks)return b;throw std::runtime_error("Missing starting barracks");}
bool infantry(Kind k){return k==Kind::Rifle||k==Kind::AntiTank;}
void inspect(const Game& g,const Unit& u,bool birth){
 const auto& w=u.squadState.walk;
 require(w.count==u.members&&w.count==(u.kind==Kind::Rifle?5:3),"Incomplete deployed section");
 for(int i=0;i<w.count;++i){const auto& m=w.members[i];const MemberPose& p=birth?m.previous:m.current;
  require(g.world.walkOverlap(p.pos)==0&&std::abs(p.y-figureSupportHeight(g.world,p.pos))<.001f,"Recruited boots not on open standing ground");
  for(const auto& other:g.units)if(other.hp>0&&!spec(other.kind).airborne){
   if(infantry(other.kind)){
    for(int j=0;j<(u.id==other.id?i:other.members);++j){const auto& peer=other.squadState.walk.members[j];
     require(len(p.pos-(birth?peer.previous:peer.current).pos)>=.3199f,"Recruit overlapped a living member");}
   }else require(len(p.pos-(birth?other.previous.pos:other.pos))>=spec(other.kind).radius+.1599f,"Recruit stood inside a parked vehicle");
  }
 }
}

// Give every starting section a short move along an open local lane. This
// checks the people, not just the setup roster or the moving selection anchor.
void starts(std::ostream& out){
 for(int biome=0;biome<int(Biome::Count);++biome){
  Game g;Config cfg;cfg.biome=Biome(biome);if(cfg.biome==Biome::Forest){cfg.side=2;cfg.seed=27419;}
  g.start(cfg);struct Start{Id id;V2 at;std::array<V2,SquadWalk::Capacity> soles;};std::vector<Start> starts;
  for(int owner=0;owner<int(g.players.size());++owner){
   const Unit* section=nullptr;bool armor=false;
   for(const auto& u:g.units)if(u.owner==owner){if(u.kind==Kind::Rifle)section=&u;if(u.kind==Kind::Tank)armor=true;}
   require(section&&armor,std::string(label(cfg.biome))+": setup stranded an initial unit");const Unit& u=*section;inspect(g,u,false);
   Start start{u.id,u.pos,{}};for(int i=0;i<u.members;++i)start.soles[i]=u.squadState.walk.members[i].current.pos;
   bool issued=false;
   for(int side=0;side<16&&!issued;++side){float a=u.yaw+(side%2?-1:1)*((side+1)/2)*Pi/8;V2 d{std::sin(a),std::cos(a)};bool clear=true;
    auto open=[&](V2 p){if(g.world.walkOverlap(p)!=0)return false;
     for(const auto& v:g.units)if(!infantry(v.kind)&&!spec(v.kind).airborne&&len(p-v.pos)<spec(v.kind).radius+.16f)return false;
     return true;};
    for(int n=1;n<=12&&clear;++n){V2 stride=d*(n*.16f);clear=open(u.pos+stride);
     for(int i=0;i<u.members&&clear;++i)clear=open(start.soles[i]+stride);}
    if(clear){Order move;move.action=Action::Move;move.units={u.id};move.point=u.pos+d*1.92f;issued=g.issue(owner,move).ok;}
   }
   require(issued,std::string(label(cfg.biome))+": no open departure for starting soldiers");starts.push_back(start);
  }
  for(int i=0;i<18;++i)g.step(SimulationStep);
  for(const auto& start:starts){const Unit& u=actor(g,start.id);require(len(u.pos-start.at)>.7f,"Ready section could not leave HQ");
   for(int i=0;i<u.members;++i)require(len(u.squadState.walk.members[i].current.pos-start.soles[i])>.24f,std::string(label(cfg.biome))+": starting member could not leave deployment");}
  out<<"  "<<label(cfg.biome)<<", seed "<<cfg.seed<<": "<<starts.size()<<" starting sections left HQ.\n";
 }
}

void pocket(std::ostream& out){
 Game g;Config cfg;deployClayEncounter(g,cfg,{"Deployment pocket",{{10,10},{150,150}}});
 g.players[1].credits=0;g.orbit.comms[0]=true;
 const V2 site{20.f,20.0625f};
 for(auto& b:g.buildings){b.pos=g.map.starts[b.owner];if(b.kind==Build::Barracks)b.pos=b.owner?b.pos-V2{6,0}:site;
  b.yaw=0;b.rally=b.pos+V2{3.15f,0};b.stamp=g.world.stamp(b.kind,b.pos,b.yaw,b.owner);}
 Id old=0,tank=0;
 for(auto& u:g.units){u.pos=g.map.starts[u.owner]+V2{u.kind==Kind::Tank?3.f:-3.f,5};u.goal=u.pos;u.y=2;u.linked=true;
  Order stop;stop.units={u.id};stop.action=Action::Stop;require(g.issue(u.owner,stop).ok,"Could not hold fixture positions");
  if(!u.owner&&u.kind==Kind::Rifle)old=u.id;
  if(!u.owner&&u.kind==Kind::Tank)tank=u.id;
 }
 g.step(SimulationStep);
 // Enclose all producer faces except a three-voxel-wide, dead-ended bay on
 // the east side. The ordinary pad at +3.15 and its gate both stay clear.
 // At most five separated soles fit along its 1.53 units of usable length.
 const V2 half=spec(Build::Barracks).half;
 for(int z=17*8;z<23*8;++z)for(int x=17*8;x<24*8;++x){V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch};
  if(std::abs(p.x-site.x)<=half.x&&std::abs(p.z-site.z)<=half.z)continue;
  if(p.x>site.x&&p.x<23.75f&&std::abs(p.z-site.z)<1.5f*Pitch)continue;
  for(int y=16;y<26;++y)g.world.set(x,y,z,Mat::Brick);
 }
 auto& w=actor(g,old).squadState.walk;const MemberPose home=w.members[4].current;
 // Restored split section: the final, stationary sole is at the far end of
 // the bay, beyond the anchor's route and far from its own command marker.
 const V2 tail{23.56f,site.z};w.members[4].previous=w.members[4].current={tail,2};w.spread=len(tail-w.anchor);
 require(g.world.walkOverlap(tail)==0&&g.world.walkOverlap(site+V2{3.15f,0})==0,"Pocket or trailing sole is not open");
 Order order;order.action=Action::Train;order.kind=Kind::Rifle;order.building=barracks(g).id;
 const float bank=g.players[0].credits;require(g.issue(0,order).ok,"Could not reserve rifle job");
 const float paid=bank-spec(order.kind).cost;require(g.players[0].credits==paid,"Wrong upfront charge");
 auto& queue=barracks(g).queue;queue.front().elapsed=queue.front().total-SimulationStep;const size_t before=g.units.size();
 for(int t=0;t<4;++t){g.step(SimulationStep);
  require(queue.size()==1&&queue.front().elapsed==queue.front().total&&g.units.size()==before&&g.players[0].credits==paid,
          "Narrow exit released a partial/overlapping formation, lost the paid job or charged again");
  require(len(actor(g,old).squadState.walk.members[4].current.pos-tail)<.001f,"The held trailing member moved during the queue check");
 }
 // Restore the displaced member at its planted home station; do not move the
 // section marker, open a wall, change the rally point or pay for another job.
 w.members[4].previous=w.members[4].current=home;
 g.step(SimulationStep);require(queue.empty()&&g.units.size()==before+1&&g.players[0].credits==paid,"Vacating the last berth did not release exactly one paid squad");
 const Unit& recruit=g.units.back();require(recruit.owner==0&&recruit.kind==order.kind,"Wrong queued unit released");inspect(g,recruit,true);inspect(g,recruit,false);
 for(int i=0;i<recruit.members;++i){const V2 p=recruit.squadState.walk.members[i].previous.pos;
  require(p.x>site.x+half.x+.1599f&&p.x<=23.591f&&std::abs(p.z-site.z)<.028f,"Recruit appeared outside the connected bay");}
 for(int i=0;i<3;++i)g.step(SimulationStep);
 require(g.units.size()==before+1&&g.players[0].credits==paid,"Finished job issued a duplicate squad or charge");
 // Keep the rifle unit in its bay and the rally pointing east. A single
 // alternate corridor opens west, first blocked by a parked ground vehicle,
 // then by the empty plot of an unfinished obstacle.
 for(int z=int(site.z*8)-4;z<=int(site.z*8)+4;++z)for(int x=17*8;x<=18*8;++x)
  for(int y=16;y<26;++y)g.world.set(x,y,z,Mat::Air);
 const V2 parking=actor(g,tank).pos;actor(g,tank).pos={16.75f,site.z};
 order.kind=Kind::AntiTank;require(g.issue(0,order).ok,"Could not reserve support job");queue.front().elapsed=queue.front().total;
 g.step(SimulationStep);require(queue.size()==1&&g.units.size()==before+1,"Support crew appeared past a parked vehicle");
 actor(g,tank).pos=parking;
 Stamp work=g.world.stamp(Build::TankTrap,{16.75f,site.z},0,0,false);
 g.step(SimulationStep);require(queue.size()==1&&g.units.size()==before+1,"Support crew appeared across an unfinished plot");
 g.world.retire(work);
 g.step(SimulationStep);require(queue.empty()&&g.units.size()==before+2,"A clear alternate gate failed to release the paid support crew");
 const Unit& support=g.units.back();require(support.kind==Kind::AntiTank&&support.pos.x<site.x,"Crew did not use the alternate exit");inspect(g,support,true);inspect(g,support,false);
 out<<"  Four paid-ready ticks held on the displaced fifth member; one open five-person formation after vacating. Three-person crew used the alternate gate after the vehicle and unfinished plot cleared.\n";
}

// The closest clear spot outside a barracks is not necessarily a useful
// departure. Both the anchor and the people must leave for a distant rally.
void rallyDeparture(std::ostream& out){
 Game g;Config cfg;cfg.biome=Biome::Desert;cfg.climate=Climate::Clear;cfg.faction=Faction::Russia;
 g.start(cfg);
 auto& b=barracks(g);const V2 start=b.pos;
 Order order;order.action=Action::Rally;order.building=b.id;order.point=g.map.launchPad+V2{-.01f,-2.08f};
 require(g.issue(0,order).ok,"Could not set distant rally");
 order.action=Action::Train;order.kind=Kind::AntiTank;
 require(g.issue(0,order).ok&&g.issue(0,order).ok,"Could not queue consecutive crews");
 for(int i=0;i<220;++i)g.step(SimulationStep);
 int crews=0;
 for(const auto& u:g.units)if(!u.owner&&u.kind==Kind::AntiTank){
  ++crews;float nearest=len(u.pos-start);
  for(int i=0;i<u.members;++i)nearest=std::min(nearest,len(u.squadState.walk.members[i].current.pos-start));
  out<<"  Rally departure #"<<u.id<<" at "<<u.pos.x<<','<<u.pos.z<<", nearest to barracks "<<nearest<<'\n';
  require(nearest>6,"A paid formation did not clear its starting yard on a distant rally");
 }
 require(crews==2,"Expected both queued formations in the field");
}
}
bool spawnClearance(std::ostream& out){
 try{rallyDeparture(out);pocket(out);starts(out);return true;}catch(const std::exception& e){out<<"  Spawn clearance: "<<e.what()<<'\n';return false;}
}
}
