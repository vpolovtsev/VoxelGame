#include "clay_encounter.hpp"
#include <ostream>
#include <stdexcept>

namespace vf {
namespace {
void require(bool condition,const char* failure){if(!condition)throw std::runtime_error(failure);}
Order task(Action action,Id id,V2 point={}){Order o;o.action=action;o.units={id};o.point=point;return o;}
Id facility(const Game& g,int owner,Build k){for(auto& b:g.buildings)if(b.owner==owner&&b.kind==k)return b.id;return 0;}
Id actor(const Game& g,int owner,Kind k){for(auto& u:g.units)if(u.owner==owner&&u.kind==k)return u.id;return 0;}
// Saved encounter equivalent: command slots, controllers, IDs and tick clock are from a real
// deployment. An unobstructed clay field isolates specified barriers, sight lines and ruts.
struct Field {
 Game g;Id rifles[2],armor[2];
 Field(){Config c;c.climate=Climate::Clear;fgcheck::deployClayEncounter(g,c,{"Command field",{{10,10},{150,150}},{{20,17}}});g.sectors.front().radius=4;
  for(auto& b:g.buildings){b.pos=g.map.starts[b.owner]+V2{b.kind==Build::Barracks?(b.owner?-6.f:6.f):0.f,0};b.yaw=0;b.rally=b.pos+V2{0,5};b.stamp=g.world.stamp(b.kind,b.pos,0,b.owner);}
  for(int i=0;i<2;i++){rifles[i]=actor(g,i,Kind::Rifle);armor[i]=actor(g,i,Kind::Tank);require(rifles[i]&&armor[i],"Missing starter squad or armor");pose(rifles[i],Kind::Rifle,g.map.starts[i]+V2{-3,5});pose(armor[i],Kind::Tank,g.map.starts[i]+V2{1,5});}
 }
 Unit& pose(Id id,Kind k,V2 p,float yaw=0){for(auto& u:g.units)if(u.id==id){u.kind=k;u.pos=p;u.y=g.world.ground(p)+(spec(k).airborne?(k==Kind::Plane?12.f:7.f):0.f);u.yaw=u.turret=yaw;u.hp=spec(k).hp;u.members=k==Kind::Rifle?5:k==Kind::AntiTank?3:1;u.mud=u.bog=0;u.linked=true;require(g.issue(u.owner,task(Action::Stop,id)).ok,"Cannot position exercise force");return u;}throw std::runtime_error("Exercise actor unavailable: id "+std::to_string(id)+", kind "+std::to_string(int(k)));}
 void ticks(int n,bool holdOpponent=false){for(int i=0;i<n;i++){if(holdOpponent){for(auto& u:g.units)if(u.owner==1)g.issue(1,task(Action::Stop,u.id));}g.step(.1f);g.world.acknowledge();g.sounds.clear();g.world.effects.clear();}}
};
void publicSpecifications(){
 const auto* m829=weaponSpec(Kind::Tank,Faction::NATO,false,Kind::Tank);
 require(m829&&std::abs(m829->effectiveRangeMeters-4000)<.01f&&std::abs(m829->muzzleVelocityMps-1555)<.01f&&std::abs(m829->projectileMassKg-10)<.01f&&m829->penetrator==Penetrator::Kinetic,"M829A3 public ballistic data drifted");
 const auto* m795=groundWeaponSpec(Kind::Artillery,Faction::NATO,false);
 require(m795&&std::abs(m795->effectiveRangeMeters-22500)<.01f&&std::abs(m795->explosiveKgTnt-10.8f)<.01f&&std::abs(m795->casualtyRadiusMeters-125)<.01f&&std::abs(m795->dispersionMrad-5.6f)<.01f,"M795 range, fill or precision data drifted");
 const auto* hj12=weaponSpec(Kind::AntiTank,Faction::China,true,Kind::Tank);
 require(hj12&&std::abs(hj12->effectiveRangeMeters-4000)<.01f&&std::abs(hj12->penetrationMmRha-1100)<.01f&&hj12->topAttack,"HJ-12 public performance data drifted");
 const auto* tondar=weaponSpec(Kind::Tank,Faction::Iran,false,Kind::Tank);
 require(tondar&&std::abs(tondar->effectiveRangeMeters-4000)<.01f&&std::abs(tondar->penetrationMmRha-700)<.01f&&tondar->guided,"Karrar Tondar data drifted");
 const auto& m1=equipment(Kind::Tank,Faction::NATO).armor;
 require(m1.frontKe==850&&m1.sideKe==300&&m1.rearKe==80&&m1.frontCe==1300,"Directional M1A2 estimate drifted");
 const auto& nato=radioSpec(Faction::NATO);const auto& russian=radioSpec(Faction::Russia);
 require(nato.manpackRangeMeters==7000&&nato.vehicleRangeMeters==40000&&nato.hopsPerSecond==100&&russian.manpackRangeMeters==10000&&russian.vehicleRangeMeters==60000&&russian.hopsPerSecond==100,"Public tactical-radio data drifted");
 const auto& mine=mineWeaponSpec();require(mine.explosiveKgTnt==10.3f&&mine.casualtyRadiusMeters==30&&mine.topAttack,"Anti-tank mine explosive data drifted");
}
void commandEconomy(){Field s;auto& g=s.g;Id barracks=facility(g,0,Build::Barracks);float bank=g.players[0].credits;Order train;train.action=Action::Train;train.building=barracks;train.kind=Kind::Tank;
 require(g.players[0].income==0&&g.players[1].income==0,"Deployment displayed income before either team controlled a sector");
 Id marcher=s.rifles[0];V2 initial=g.unit(marcher)->pos;
 require(g.issue(0,task(Action::Move,marcher,initial+V2{0,3})).ok,"Could not initiate interpolation exercise");
 g.step(.1f);
 V2 authoritative=g.unit(marcher)->pos;
 require(len(authoritative-initial)>.1f&&len(g.pose(*g.unit(marcher)).pos-initial)<.001f,"Frame began at future simulation pose");
 g.step(.05f);
 require(len(g.unit(marcher)->pos-authoritative)<.001f&&len(g.pose(*g.unit(marcher)).pos-(initial+authoritative)*.5f)<.001f,"Half-tick frame did not interpolate independent of simulation");
 require(std::abs(g.presentationTime()-.05f)<.001f,"Animation time disagrees with half-tick pose");
 g.step(.05f);g.issue(0,task(Action::Stop,marcher));
 require(g.players[0].income==0&&g.players[0].credits==bank,"An unoccupied sector paid its commander");
 require(!g.issue(0,train).ok&&!g.issue(0,task(Action::Move,s.rifles[1],{18,15})).ok&&!g.issue(0,task(Action::Move,s.rifles[0],{-1,6})).ok,"Invalid producer, foreign unit or off-field order accepted");require(bank==g.players[0].credits,"Rejected order charged credits");
 Order upgrade=task(Action::Upgrade,s.rifles[0]);require(g.issue(0,upgrade).ok&&g.unit(s.rifles[0])->weapon==1,"Squad weapon refit did not install");float after=g.players[0].credits;require(!g.issue(0,upgrade).ok&&after==g.players[0].credits,"Repeated upgrade charged a squad twice");
 train.kind=Kind::AntiTank;require(g.issue(0,train).ok&&std::abs(g.players[0].credits-after+spec(train.kind).cost)<.01f,"Queue failed to reserve exact cost");
 Order rally;rally.action=Action::Rally;rally.building=barracks;rally.point={21,13};require(g.issue(0,rally).ok,"Completed producer rejected rally");
 s.pose(s.armor[0],Kind::Tank,{21,17});bank=g.players[0].credits;s.ticks(45);float heldRate=g.players[0].income;
 require(g.sectors.front().team==0&&heldRate>0&&g.players[0].credits>bank,"Ground presence did not capture and fund sector");require(!actor(g,0,Kind::AntiTank)&&!g.building(barracks)->queue.empty(),"Reserved squad deployed before clock elapsed");
 Order build;build.action=Action::Build;build.build=Build::Trench;build.point={19,17};require(g.issue(0,build).ok,"Could not build a field trench at friendly flag");Id trench=facility(g,0,Build::Trench);require(trench&&g.world.integrity(g.building(trench)->stamp)>.98f,"Trench has no editable construction fabric");require(!g.issue(0,build).ok,"Overlapping site accepted");s.ticks(42);require(g.building(trench)->progress==1&&actor(g,0,Kind::AntiTank)&&g.building(barracks)->queue.empty(),"Construction or paid squad did not complete");
 Id trained=actor(g,0,Kind::AntiTank);require(g.unit(trained)->members==3&&len(g.unit(trained)->pos-rally.point)<6,"Completed team did not deploy toward its rally");s.pose(s.armor[0],Kind::Tank,{9,17});s.pose(trained,Kind::AntiTank,{11,17});bank=g.players[0].credits;s.ticks(83);require(g.sectors.front().team==0&&g.players[0].income==heldRate&&g.players[0].credits>bank+8*heldRate,"Vacated sector did not pay its trench holder");
 s.pose(s.armor[1],Kind::Jammer,{22,18});bank=g.players[0].credits;s.ticks(2,true);
 require(g.players[0].income==0&&g.players[1].income==0&&g.players[0].credits==bank,"A contested trench paid through the blockade");
 require(facility(g,1,Build::MotorPool)&&actor(g,1,Kind::Rifle),"Computer did not establish production");bool recruited=false;for(auto& u:g.units)if(u.owner==1&&u.id!=s.armor[1]&&u.id!=s.rifles[1])recruited=true;require(recruited,"Computer failed to recruit from its base");
 g.world.ruin(g.building(facility(g,1,Build::HQ))->stamp);s.ticks(9);require(g.status==Status::Victory&&!g.players[1].alive&&!g.issue(0,train).ok,"Physical loss of last hostile HQ did not end all commands");}
void facingCoverRadio(){Field s;auto& g=s.g;g.players[1].credits=0;Id shooter=s.armor[0],target=s.armor[1];s.pose(shooter,Kind::Tank,{24,25});s.pose(target,Kind::Tank,{24,39},Pi);float hull=spec(Kind::Tank).hp;s.ticks(1,true);require(g.unit(target)->hp==hull&&!g.shots.empty(),"Cannon damage occurred without projectile travel");s.ticks(4,true);float frontLoss=hull-g.unit(target)->hp;require(frontLoss>0,"Clear engagement missed stationary target");
 s.pose(shooter,Kind::Tank,{30,25});s.pose(target,Kind::Tank,{30,39},0);for(int i=0;i<75;i++){auto* v=g.unit(target);if(!v||v->hp<hull)break;s.ticks(1,true);}auto* rearTarget=g.unit(target);float rearLoss=rearTarget?hull-rearTarget->hp:hull;require(rearLoss>1.6f*frontLoss&&rearTarget,"Turning rear armor toward the same opponent did not increase damage");s.pose(target,Kind::Tank,{30,39},Pi);
 s.pose(shooter,Kind::Tank,{36,25});s.pose(target,Kind::Tank,{36,35},Pi);auto wall=[&](bool write){int solids=0;for(int z=30*8;z<31*8;z++)for(int x=33*8;x<39*8;x++)for(int y=16;y<41;y++){if(write)g.world.set(x,y,z,Mat::Concrete);solids+=g.world.get(x,y,z)==Mat::Concrete;}return solids;};int before=wall(true);s.ticks(65,true);require(g.unit(target)->hp==hull&&wall(false)==before,"Guard fired at a contact through opaque terrain");require(g.issue(0,task(Action::FireGround,shooter,{36,35})).ok,"Forced ground fire rejected");s.ticks(12,true);require(wall(false)<before&&g.unit(target)->hp==hull,"Ground shot ignored the intervening voxel wall");
 s.pose(shooter,Kind::Jammer,{35,40});s.pose(target,Kind::Jammer,{47,43});Id squad=s.rifles[0];auto start=V2{40,40};s.pose(squad,Kind::Rifle,start);require(g.issue(0,task(Action::Move,squad,{40,49})).ok,"Could not send pre-denial movement order");s.ticks(7,true);require(!g.unit(squad)->linked&&!g.issue(0,task(Action::Stop,squad)).ok,"Jammed squad accepted remote stop");auto jammedPos=g.unit(squad)->pos;s.ticks(5,true);require(len(g.unit(squad)->pos-jammedPos)>.65f,"Disconnected squad abandoned its last local route");Order refit=task(Action::Upgrade,squad);refit.upgrade=Upgrade::Radio;require(g.issue(0,refit).ok&&g.unit(squad)->linked&&g.issue(0,task(Action::Stop,squad)).ok,"Field radio upgrade failed to restore command");auto stop=g.unit(squad)->pos;s.ticks(3,true);require(len(g.unit(squad)->pos-stop)<.05f,"Reconnected squad ignored stop");}
void mobilityAndDelivery(){Field s;auto& g=s.g;Id tank=s.armor[0],rifle=s.rifles[0];g.players[1].credits=0;V2 start{18,30},end{47,30};s.pose(tank,Kind::Tank,start,Pi*.5f);require(g.issue(0,task(Action::Move,tank,end)).ok,"Dry move rejected");s.ticks(14,true);float dry=len(g.unit(tank)->pos-start);start.z=end.z=36;s.pose(tank,Kind::Tank,start,Pi*.5f);g.setClimate(Climate::Rain);for(auto& w:g.world.surface)w.wet=1;g.issue(0,task(Action::Move,tank,end));s.ticks(14,true);require(len(g.unit(tank)->pos-start)<dry*.8f&&g.unit(tank)->mud>.1f,"Saturated clay did not coat and slow armor");bool bogged=false,recovered=false;V2 stuck{};for(int i=0;i<165&&!recovered;i++){s.ticks(1,true);auto& u=*g.unit(tank);if(u.bog>0){bogged=true;stuck=u.pos;}if(bogged&&u.bog==0&&len(u.pos-stuck)>.22f)recovered=true;}require(bogged&&recovered,"Saturated armor failed to bog and resume its route");bool ruts=false;for(int z=35*8;z<37*8;z++)for(int x=19*8;x<25*8;x++){V2 q{(x+.5f)/8,(z+.5f)/8};if(g.world.conditions(q).track>.1f&&g.world.ground(q)<2.f)ruts=true;}require(ruts,"Movement left no physical tread marks");
 // Put an intact blocker across the direct route. Heavy unit must take the sides.
 for(auto& w:g.world.surface)w.wet=0;g.setClimate(Climate::Clear);s.pose(tank,Kind::Tank,{24,45},Pi*.5f);for(int z=43*8;z<48*8;z++)for(int x=28*8;x<30*8;x++)for(int y=16;y<32;y++)g.world.set(x,y,z,Mat::Rock);g.issue(0,task(Action::Move,tank,{35,45}));bool around=false;for(int i=0;i<95&&g.unit(tank)->pos.x<34.5f;i++){s.ticks(1,true);V2 p=g.unit(tank)->pos;if(p.x>27.9f&&p.x<30.1f&&(p.z<43||p.z>48))around=true;}require(around&&g.unit(tank)->pos.x>34.f,"Heavy unit could not route around a solid obstacle");
 s.pose(rifle,Kind::Rifle,{20,23});Order ground=task(Action::DeployMines,rifle,{26,23});float reserve=g.players[0].credits;require(g.issue(0,ground).ok&&g.issue(0,task(Action::Stop,rifle)).ok&&std::abs(g.players[0].credits-reserve)<.01f,"Interrupted mine delivery lost or minted credits");
 ground.point={21,23};require(g.issue(0,ground).ok,"Adjacent squad mine site rejected");s.ticks(1,true);Id mine=facility(g,0,Build::Mine);require(mine&&g.world.integrity(g.building(mine)->stamp)>.9f,"Squad failed to fabricate an armed mine");
 s.pose(rifle,Kind::Rifle,{3,45});s.pose(s.armor[1],Kind::Tank,{21,23},Pi);s.ticks(1,true);require(!g.building(mine)&&g.unit(s.armor[1])->hp<spec(Kind::Tank).hp,"Hostile ground contact failed to consume mine and damage hull");s.pose(s.armor[1],Kind::Tank,{62,61});
 for(Kind k:{Kind::Artillery,Kind::Plane}){
  float z=k==Kind::Plane?29.f:25.f;Id platform=k==Kind::Plane?rifle:tank;s.pose(platform,k,{24,z});V2 site{36,z};
  const Id existing=g.buildings.back().id;auto drop=task(Action::DeployMines,platform,site);require(g.issue(0,drop).ok,"Remote mine task rejected");
  const auto* delivery=groundWeaponSpec(k,g.players[0].faction,false);float meters=len(site-g.unit(platform)->pos)*OperationalMetersPerUnit;
  float cep=std::max(delivery->cepMeters,meters*delivery->dispersionMrad/1000.f);float tolerance=3.f*cep/EffectMetersPerUnit+.2f;
  bool inFlight=false;const Building* placed=nullptr;
  for(int i=0;i<58&&!placed;i++){s.ticks(1,true);for(const auto& q:g.shots)if(q.owner==0&&q.source==k)inFlight=true;
   for(const auto& b:g.buildings)if(b.id>existing&&b.owner==0&&b.kind==Build::Mine){placed=&b;break;}}
  require(inFlight,k==Kind::Artillery?"Artillery mine round never entered flight":"Aircraft mine round never entered flight");
  require(placed,"Paid delivery did not establish a new field marker");require(g.world.integrity(placed->stamp)>.9f,"Delivered field marker lacks intact physical fabric");
  float error=len(placed->pos-site);
  if(error>tolerance)throw std::runtime_error("Field marker landed "+std::to_string(error)+" game units from the order; expected within "+std::to_string(tolerance));
 }
 // Beyond the battery's own optics there is no shared firing solution until the scout arrives.
 s.pose(tank,Kind::Artillery,{32,42});s.pose(rifle,Kind::Recon,{9,15});s.pose(s.armor[1],Kind::Tank,{54,42});
 s.ticks(8,true);float hp=g.unit(s.armor[1])->hp;
 require(!g.visibleTo(0,{54,42})&&hp==spec(Kind::Tank).hp,"Battery acquired an unobserved distant contact");
 auto hiddenRevision=g.visionRevision;size_t texel=54/3+(42/3)*((g.world.size+2)/3);
 require((g.visionMask().at(texel)&1u)==0,"Presentation mask exposed an unspotted contact");
 s.pose(rifle,Kind::Recon,{56,53});bool relay=false,published=false,batteryRound=false;
 for(int i=0;i<170&&g.unit(s.armor[1])->hp==hp;i++){s.ticks(1,true);relay|=g.visibleTo(0,{54,42});published|=g.visionRevision>hiddenRevision&&(g.visionMask().at(texel)&1u);for(auto& q:g.shots)batteryRound|=q.owner==0&&q.source==Kind::Artillery;}
 require(relay&&batteryRound&&g.unit(s.armor[1])->hp<hp,"Recon handoff failed to enable indirect engagement");
 require(published,"Spotter handoff did not publish a visible terrain texel");
 // Link loss interrupts an explicit track even while another scout can still
 // see it. The hull investigates the original mark, not the contact's new cell.
 const V2 gun{30,39},last=gun+V2{0,14},shifted=last+V2{2,0};
 Id jammer=s.rifles[1];V2 reservePost=g.map.starts[1]+V2{0,4};
 s.pose(jammer,Kind::Jammer,reservePost);s.pose(tank,Kind::Tank,gun);s.pose(rifle,Kind::Recon,last+V2{5,0});s.pose(s.armor[1],Kind::Recon,last);
 for(int z=37*8;z<42*8;++z)for(int y=16;y<48;++y)g.world.set(20*8,y,z,Mat::Concrete);
 s.ticks(6,true);
 Order track=task(Action::Attack,tank);track.target=s.armor[1];require(g.issue(0,track).ok,"Could not mark relayed contact");
 s.pose(jammer,Kind::Jammer,gun-V2{0,12});s.pose(s.armor[1],Kind::Recon,shifted);s.ticks(1,true);
 require(!g.unit(tank)->linked,"Close unobstructed jammer did not deny the vehicle link");
 require(g.visibleTo(0,shifted),"Independent scout lost the shifted contact");
 require(len(g.unit(tank)->goal-last)<.01f,"Disconnected hull continued tracking a contact outside local optics");
 // Withdraw the battery's only observer between target scans. A contact still
 // inside the previous published sight area must no longer drive live aim.
 V2 remote=gun+V2{21,0};
 s.pose(jammer,Kind::Rifle,reservePost);s.pose(tank,Kind::Artillery,gun);s.pose(rifle,Kind::Recon,{7,15});s.pose(s.armor[1],Kind::Rifle,remote);s.ticks(6,true);
 require(!g.visibleTo(0,remote)&&std::abs(g.unit(tank)->turret)<.01f,"Battery had a distant contact before its scout arrived");
 s.pose(rifle,Kind::Recon,remote+V2{4,4});
 for(int i=0;i<18&&g.unit(tank)->turret<.1f;++i)s.ticks(1,true);
 float trackedAngle=g.unit(tank)->turret;
 require(trackedAngle>.1f&&g.visibleTo(0,remote+V2{0,3}),"Scout failed to establish a live battery contact");
 s.pose(rifle,Kind::Recon,{7,15});s.pose(s.armor[1],Kind::Rifle,remote+V2{0,3});
 require(!g.issue(0,track).ok,"Stale map sight allowed a new live target designation without a spotter");
 s.ticks(1,true);
 require(g.unit(tank)->turret<trackedAngle,"Battery followed a moving target after losing its only observer");
 s.pose(tank,Kind::Jammer,{9,17});s.pose(rifle,Kind::FPV,{46,47});s.pose(s.armor[1],Kind::Tank,{48,47});hp=g.unit(s.armor[1])->hp;
 for(int i=0;i<50&&g.unit(s.armor[1])&&g.unit(s.armor[1])->hp==hp;i++)s.ticks(1,true);
 require(!g.unit(rifle)&&(!g.unit(s.armor[1])||g.unit(s.armor[1])->hp<hp),"Expendable drone was not consumed on its attack");
 // A linked crew has construction reach across this wall, but no sight there.
 // Compare the same shrouded civilian plot before and after a hidden edit.
 g.sectors.clear();V2 plot{13.5f,49.5f};auto& crew=s.pose(tank,Kind::Rifle,plot-V2{0,6});crew.radio=1;
 for(int x=11*8;x<14*8;++x)for(int y=16;y<40;++y)g.world.set(x,y,48*8+2,Mat::Concrete);
 s.ticks(6,true);
 // The foundation fits entirely in the visible tile. A ground vehicle in the
 // neighboring shrouded tile would still overlap the required clearance.
 V2 edge{13.5f,46.7f},blindHull{14.5f,48.25f};Order edgeBuild;edgeBuild.action=Action::Build;edgeBuild.build=Build::Bunker;edgeBuild.point=edge;
 g.players[0].credits=spec(Build::Bunker).cost;
 require(g.visibleTo(0,edge)&&!g.visibleTo(0,blindHull)&&g.world.passable(blindHull,true)&&g.world.canPlace(Build::Bunker,edge,0),"Expected observable foundation beside an unobserved clearance strip");
 auto noHull=g.issue(0,edgeBuild);require(!noHull.ok&&!g.canBuild(0,Build::Bunker,edge,0),"Preview consulted an unobserved vehicle clearance strip");
 s.pose(jammer,Kind::Tank,blindHull);auto hiddenHull=g.issue(0,edgeBuild);
 require(!hiddenHull.ok&&hiddenHull.message==noHull.message&&!g.canBuild(0,Build::Bunker,edge,0),"A hidden tank changed the clearance preview or construction reply");
 s.pose(jammer,Kind::Rifle,reservePost);
 auto delivery=task(Action::DeployMines,tank,plot);Order foundation;foundation.action=Action::Build;foundation.build=Build::Mine;foundation.point=plot;
 float cost=spec(Build::Mine).cost;require(!g.visibleTo(0,plot)&&g.world.canPlace(Build::Mine,plot,0),"Expected a clear but occluded plot inside squad construction reach");
 auto probe=[&]{
  g.players[0].credits=0;auto unpaid=g.issue(0,delivery);
  g.players[0].credits=cost;require(!g.canBuild(0,Build::Mine,plot,0),"Construction preview disclosed hidden site clearance");
  auto build=g.issue(0,foundation),paid=g.issue(0,delivery);
  require(!unpaid.ok&&!build.ok&&paid.ok&&g.players[0].credits==0,"Blind order disclosed clearance, broke ground or failed to reserve exactly once");
  require(g.issue(0,task(Action::Stop,tank)).ok&&g.players[0].credits==cost,"Blind cancellation lost its reservation");
  return std::array<std::string,3>{unpaid.message,build.message,paid.message};
 };
 auto emptyReplies=probe();int px=int(plot.x/Pitch),pz=int(plot.z/Pitch),py=int(g.world.ground(plot)/Pitch);
 g.world.set(px,py,pz,Mat::Steel);
 require(!g.world.canPlace(Build::Mine,plot,0)&&probe()==emptyReplies,"Hidden debris changed immediate order feedback");
 require(g.issue(0,delivery).ok,"Blind delivery rejected before crew could inspect the site");
 for(int i=0;i<120&&g.players[0].credits<cost;++i)s.ticks(1,true);
 require(g.players[0].credits==cost&&len(g.unit(tank)->pos-plot)<1.5f,"Crew failed to refund an obstructed blind delivery on arrival");
 for(const auto& b:g.buildings)require(b.kind!=Build::Mine||len(b.pos-plot)>1,"Delivery fabricated a mine in obstructed ground");
 s.ticks(6,true);
 require(g.visibleTo(0,plot)&&!g.issue(0,delivery).ok&&g.players[0].credits==cost,"Observed obstruction did not reject delivery without charge");
 g.world.set(px,py,pz,Mat::Air);
 require(g.canBuild(0,Build::Mine,plot,0)&&g.issue(0,foundation).ok&&g.players[0].credits==0,"Scouted, cleared plot did not become buildable");
 // The landing plot is a maximum travel point, not permission to cross solid cover.
 s.pose(tank,Kind::Artillery,{27,17});V2 beyond{43,17};g.players[0].credits=cost;
 for(int z=14*BrickEdge;z<20*BrickEdge;++z)for(int y=2*BrickEdge;y<7*BrickEdge;++y)g.world.set(36*BrickEdge,y,z,Mat::Concrete);
 const Id lastSite=g.buildings.back().id;
 require(g.issue(0,task(Action::DeployMines,tank,beyond)).ok&&g.players[0].credits==0,"Blocked flight failed to reserve its field marker");
 bool airborne=false;
 for(int i=0;i<180&&g.players[0].credits<cost;++i){s.ticks(1,true);for(const auto& q:g.shots)if(q.owner==0&&q.source==Kind::Artillery)airborne=true;}
 require(airborne&&g.players[0].credits==cost&&std::none_of(g.buildings.begin(),g.buildings.end(),[&](const Building& b){
   return b.owner==0&&b.kind==Build::Mine&&b.id>lastSite;
 }),"Delivery crossed a solid obstruction or lost its placement credit");
}
void recoveryWithoutProducers(){
 Field s;auto& g=s.g;V2 home=g.map.starts[1];
 g.sectors={{home,10.f}};g.players[1].credits=250;
 for(auto& b:g.buildings)if(b.owner==1&&b.kind!=Build::HQ){g.world.ruin(b.stamp);b.health=0;}
 for(auto& u:g.units)if(u.owner==1)u.hp=0;
 s.ticks(1);require(!facility(g,1,Build::Barracks)&&!facility(g,1,Build::MotorPool)&&g.players[1].income==0,"Recovery encounter retained a starting producer or revenue");
 float began=-1;bool waited=false,booked=false,fielded=false;
 for(int i=0;i<390&&!g.players[1].income;++i){
    s.ticks(1);
    for(const auto& b:g.buildings)if(b.owner==1&&b.kind==Build::Barracks){
        if(began<0)began=g.time;
        if(b.progress<1&&g.time-began>3.2f)waited=true;
        for(const auto& j:b.queue)if(!spec(j.kind).airborne)booked=true;
    }
    fielded|=actor(g,1,Kind::Rifle)!=0;
    if(!booked&&!fielded)require(!facility(g,1,Build::MotorPool)&&g.players[1].credits>=spec(Kind::Rifle).cost,
        "Recovery planner spent its unpaid first capturer's credits on another facility");
 }
 require(waited&&booked&&fielded&&g.players[1].income>0,"Producerless 250-credit commander failed to wait across planning turns, recruit, and earn income");
}
void worksiteRouting(){
 Field s;auto& g=s.g;g.players[1].credits=0;g.players[0].credits=1000;g.orbit.recon[0]=true;s.ticks(1);
 Id producer=facility(g,0,Build::Barracks);
 Order train;train.action=Action::Train;train.building=producer;train.kind=Kind::AntiTank;
 require(g.issue(0,train).ok&&g.issue(0,train).ok,"Could not reserve two deployment slots");
 const V2 plot{16,14.5f};constexpr float yaw=.23f;const V2 f{std::sin(yaw),std::cos(yaw)},r{f.z,-f.x};auto h=spec(Build::MotorPool).half;
 Order rally;rally.action=Action::Rally;rally.building=producer;rally.point={16,18};require(g.issue(0,rally).ok,"Cannot set exit lane");
 s.ticks(73);auto& tank=s.pose(s.armor[0],Kind::Tank,plot+r*(h.x+1.65f));
 require(g.issue(0,task(Action::Move,tank.id,plot+r*(h.x-.12f))).ok,"Could not approach the future wall");
 s.ticks(1);
 Order build;build.action=Action::Build;build.build=Build::MotorPool;build.point=plot;build.yaw=yaw;
 require(g.issue(0,build).ok,"Clear plot across first deployment pad was rejected");
 Id site=facility(g,0,Build::MotorPool);bool twoArrivals=false;
 // Both paid slots come due before the final shell, initially aiming through
 // the empty side of the plot. Observe live movement, route and new spawns.
 for(int i=0;i<105;++i){s.ticks(1,true);if(g.building(site)->progress>=.89f)continue;
    int arrivals=0;for(const auto& u:g.units)if(u.owner==0&&!spec(u.kind).airborne){
        auto d=u.pos-plot;require(std::abs(dot(d,r))>=h.x+.10f||std::abs(dot(d,f))>=h.z+.10f,
            "A ground unit entered an unfinished wall/was deployed on a reserved plot");
        arrivals+=u.kind==Kind::AntiTank;
    }twoArrivals|=arrivals==2;
 }
 require(twoArrivals&&g.building(site)->progress==1,"Worksite blocked alternate exits or interrupted paid jobs");
 V2 before=g.unit(s.armor[0])->pos;
 require(g.issue(0,task(Action::Move,s.armor[0],before+r*3.f)).ok,"Hull lost its move command at handover");
 s.ticks(11,true);require(len(g.unit(s.armor[0])->pos-before)>1.f,"Finished wall entombed an approaching hull");
}
void fieldworksAndAir(){
 recoveryWithoutProducers();worksiteRouting();
 Field s;auto& g=s.g;const Id foot=s.rifles[0],hull=s.armor[0],target=s.armor[1];g.players[1].credits=0;
 const V2 bunker{7,21},wire{19.5f,21.5f},trap{18.5f,16.5f};g.sectors={ {bunker,2.5f} };
 auto place=[&](Build kind,V2 p,float yaw){Order o;o.action=Action::Build;o.build=kind;o.point=p;o.yaw=yaw;require(g.issue(0,o).ok,"Could not place exercise fieldwork");};
 s.ticks(1,true); // refresh sight at the restored deployment before breaking ground
 place(Build::Bunker,bunker,0);place(Build::Wire,wire,Pi*.5f);place(Build::TankTrap,trap,0);
 s.ticks(90,true);float holdings=g.players[0].credits;s.ticks(5,true);
 require(g.sectors.front().team==0&&g.players[0].income>0&&g.players[0].credits>holdings,"Bunker without a garrison failed to secure and fund its sector");
 auto march=[&](Id id,V2 dest){require(g.issue(0,task(Action::Move,id,dest)).ok,"Field movement order rejected");};
 auto footLane=[&](float z){V2 start{wire.x-1.2f,z};s.pose(foot,Kind::Rifle,start,Pi*.5f);march(foot,{wire.x+3,z});s.ticks(10,true);return len(g.unit(foot)->pos-start);};
 float open=footLane(wire.z+3);require(footLane(wire.z)<open*.82f,"Intact barbed wire did not delay a marching squad");
 s.pose(foot,Kind::Rifle,{7,15});const Id wireId=facility(g,0,Build::Wire);const Stamp belt=g.building(wireId)->stamp;
 for(auto& b:g.buildings)if(b.id==wireId)b.health=0;
 s.ticks(1,true);require(!g.building(wireId)&&g.world.integrity(belt)>0,"Expected surviving physical wire after its command record was lost");
 require(footLane(wire.z)<open*.82f,"Surviving retired wire no longer slows infantry");s.pose(foot,Kind::Rifle,{7,15});
 auto coreWire=[&](){int occupied=0;for(int z=belt.z0;z<belt.z1;z++){if(std::abs((z+.5f)*Pitch-wire.z)>.3f)continue;
  for(int x=belt.x0;x<belt.x1;x++)for(int y=belt.y0;y<belt.y1;y++){Mat m=g.world.get(x,y,z);occupied+=m==Mat::Wood||m==Mat::Steel;}}return occupied;};
 // A one-cell concrete wall rejects the forward stride beside this live belt.
 // Center-post cells lie inside its proposed tread sweep, outside any legal one.
 int postX=int(wire.x/Pitch)-1,postZ=int(wire.z/Pitch),barrierX=int((wire.x-.5f)/Pitch);
 auto post=[&]{int live=0;for(int z=postZ-1;z<=postZ;z++)for(int y=belt.y0;y<belt.y1;y++)
  live+=g.world.belongs(belt,{(postX+.5f)*Pitch,(y+.5f)*Pitch,(z+.5f)*Pitch});return live;};
 auto screen=[&](Mat m){for(int z=postZ-16;z<postZ+16;z++)for(int y=16;y<30;y++)g.world.set(barrierX,y,z,m);};
 screen(Mat::Concrete);int protectedPost=post();s.pose(hull,Kind::Tank,{wire.x-1,wire.z},Pi*.5f);march(hull,{wire.x+3,wire.z});s.ticks(1,true);
 require(protectedPost>0&&post()==protectedPost&&g.unit(hull)->pos.x<wire.x-.9f,"A rejected tracked stride cut through wire behind solid cover");
 screen(Mat::Air);
 int strands=coreWire();s.pose(hull,Kind::Tank,{wire.x-2,wire.z},Pi*.5f);march(hull,{wire.x+3,wire.z});s.ticks(20,true);
 require(strands>0,"Constructed belt has no physical strands in the crossing");
 require(g.unit(hull)->pos.x>wire.x+1,"Breachable wire diverted or stopped the tracked hull");
 require(coreWire()==0,"Tracked hull crossed but left wire voxels in its tread path");
 // New loose material occupies the cleared strip; it is not live fence fabric.
 const int debrisX=int(wire.x/Pitch),debrisZ=int(wire.z/Pitch);
 for(int z=debrisZ-2;z<=debrisZ+2;z++)g.world.set(debrisX,16,z,(z&1)?Mat::Wood:Mat::Steel);
 s.pose(hull,Kind::Tank,{9,15});require(footLane(wire.z)>open*.90f,"Neutral debris snagged a squad as if the cleared wire were still live");
 s.pose(foot,Kind::Rifle,{7,15});s.pose(hull,Kind::Tank,{wire.x-2,wire.z},Pi*.5f);march(hull,{wire.x+3,wire.z});s.ticks(20,true);
 for(int z=debrisZ-2;z<=debrisZ+2;z++)require(g.world.get(debrisX,16,z)==((z&1)?Mat::Wood:Mat::Steel),"Wire crushing erased unowned rubble");
 auto crossTrap=[&](Id id,Kind k){s.pose(id,k,{trap.x,trap.z-3});march(id,{trap.x,trap.z+3});bool through=false,arrived=false;
  for(int i=0;i<75&&!arrived;i++){s.ticks(1,true);auto p=g.unit(id)->pos;through|=std::abs(p.x-trap.x)<.43f&&std::abs(p.z-trap.z)<.28f;arrived=p.z>=trap.z+2.5f;}
  require(arrived,"Trap approach stranded unit instead of routing it");return through;};
 require(crossTrap(foot,Kind::Rifle),"Infantry could not thread the tank trap");s.pose(foot,Kind::Rifle,{7,15});
 require(!crossTrap(hull,Kind::Tank),"Heavy hull drove through the tank trap");
 g.setClimate(Climate::Rain);for(auto& w:g.world.surface)w.wet=1;
 s.pose(foot,Kind::Rifle,{24,24});float clean=g.unit(foot)->mud;march(foot,{31,24});s.ticks(15,true);
 require(g.unit(foot)->pos.x>25&&g.unit(foot)->mud>clean+.1f,"Squad traversed wet clay without visible mud accumulating");
 g.setClimate(Climate::Clear);
 auto volley=[&](Id id,Kind k,V2 start,Kind victim,V2 goal){
  s.pose(id,k,start);s.pose(target,victim,goal);float hp=g.unit(target)->hp;bool projectile=false;
  for(int i=0;i<60&&g.unit(target)&&g.unit(target)->hp==hp;i++){s.ticks(1,true);for(auto& q:g.shots)projectile|=q.owner==0&&q.source==k;}
  require(projectile&&g.unit(id)&&(!g.unit(target)||g.unit(target)->hp<hp),"Aircraft failed to engage its contact with a travelling shot");
 };
 s.pose(foot,Kind::Rifle,{7,15});volley(hull,Kind::Plane,{34,40},Kind::Tank,{45,40});
 s.pose(hull,Kind::Tank,{9,17});volley(foot,Kind::Heli,{37,31},Kind::Recon,{46,31});
 Id loiterTarget=s.rifles[1];s.pose(foot,Kind::Rifle,{7,15});s.pose(hull,Kind::Loiter,{40,45});s.pose(loiterTarget,Kind::Artillery,{49,45});s.ticks(7,true);
 Order attack=task(Action::Attack,hull);attack.target=loiterTarget;require(g.issue(0,attack).ok,"Loiter wing rejected a spotted ground target");
 bool dive=false;float hp=g.unit(loiterTarget)->hp;
 for(int i=0;i<150&&g.unit(loiterTarget)&&g.unit(loiterTarget)->hp==hp;i++){s.ticks(1,true);for(auto& q:g.shots)dive|=q.owner==0&&q.source==Kind::Loiter;}
 require(dive&&!g.unit(hull)&&(!g.unit(loiterTarget)||g.unit(loiterTarget)->hp<hp),"Loiter wing did not expend itself on the designated ground contact");
}
void groundCoverOwnership(std::ostream& out){
 Field s;auto& g=s.g;const Id foot=s.rifles[0];g.sectors.clear();
 // A quiet forward post with a relay, not a disconnected unit restored directly
 // into the shroud. Do not grant orbital sight or rely on another unit's tracer.
 V2 base=g.map.starts[1];
 for(Id id:{s.armor[1],s.rifles[1]})s.pose(id,Kind::Recon,base-V2{30,20});
 s.pose(s.armor[0],Kind::Jammer,base-V2{22,20});
 s.ticks(1,true); // publish the restored outposts before requesting a surveyed construction plot
 // Fire into a concrete column inside the rotated factory's enclosing box but
 // beyond its wall. The round must strike cover without becoming a direct factory hit.
 V2 site=g.map.starts[1]+V2{-6,-7};Order factory;factory.action=Action::Build;factory.build=Build::MotorPool;factory.point=site;factory.yaw=Pi*.25f;
 g.players[1].credits=spec(factory.build).cost;require(g.issue(1,factory).ok,"Could not stage rotated factory encounter");Id factoryId=facility(g,1,Build::MotorPool);
 s.ticks(int(std::ceil(spec(factory.build).seconds/SimulationStep))+1,true);
 require(g.building(factoryId)&&g.building(factoryId)->progress==1,"Factory walls never completed before the cover check");
 V2 column=site+V2{2.1f,2.1f};int cx=int(column.x/Pitch),cz=int(column.z/Pitch),floor=int(g.world.ground(column)/Pitch);
 auto columnSolids=[&](bool placeStone){int total=0;for(int z=cz-2;z<=cz+2;z++)for(int x=cx-2;x<=cx+2;x++)for(int y=floor;y<floor+9;y++){
  if(placeStone)g.world.set(x,y,z,Mat::Concrete);total+=g.world.get(x,y,z)==Mat::Concrete;}return total;};
 const int initial=columnSolids(true);float factoryHP=g.building(factoryId)->health;
 auto deployCrew=[&](V2 at){s.pose(foot,Kind::Jammer,at);s.ticks(6,true);s.pose(foot,Kind::Rifle,at);};
 deployCrew(column+V2{3,0});
 require(g.unit(foot)->linked&&g.visibleTo(0,column)&&g.issue(0,task(Action::FireGround,foot,column)).ok,"Visible neutral cover could not be marked");
 for(int i=0;i<60&&columnSolids(false)==initial;++i)s.ticks(1,true);
 const int remaining=columnSolids(false);require(remaining<initial,"Ground fire left the marked neutral concrete intact");
 require(std::abs(g.building(factoryId)->health-factoryHP)<.0001f,"Shot into neutral cover was credited as a direct hit on an unstruck factory");
 // Graze a real brick, not the all-height stamp bound: the barracks roof
 // overhangs its walls. At rifle impact height find the leftmost wall column
 // and its last occupied cell in +Z. Enter that cell just before its +Z face.
 Id grazed=facility(g,1,Build::Barracks);auto cornerStamp=g.building(grazed)->stamp;
 V2 corner{},diagonal=norm(V2{1,1});bool foundCorner=false;
 float grade=g.world.ground({cornerStamp.x0*Pitch-1,cornerStamp.z1*Pitch+1});
 for(int x=cornerStamp.x0;x<cornerStamp.x1&&!foundCorner;x++)for(int z=cornerStamp.z1-1;z>=cornerStamp.z0;z--){
  if(!g.world.belongs(cornerStamp,{(x+.5f)*Pitch,grade+1.5f*Pitch,(z+.5f)*Pitch}))continue;
  corner={x*Pitch,(z+1)*Pitch-.001f};foundCorner=true;break;
 }
 require(foundCorner,"Barracks has no owned wall at grazing height");
 // Start with a damaged but intact barracks: removing a few physical cells
 // cannot lower its health through the periodic integrity cap.
 for(auto& b:g.buildings)if(b.id==grazed)b.health=.75f;
 V2 cornerInset{.06f,-.06f};deployCrew(corner+cornerInset-diagonal*2.4f);
 const float intactBarracks=g.building(grazed)->health,wallFabric=g.world.integrity(cornerStamp);
 require(g.visibleTo(0,corner)&&g.issue(0,task(Action::FireGround,foot,corner+cornerInset+diagonal*.65f)).ok,"Could not designate the visible corner-grazing shot");
 for(int i=0;i<60&&g.world.integrity(cornerStamp)>=wallFabric;++i)s.ticks(1,true);
 require(g.world.integrity(cornerStamp)<wallFabric&&g.building(grazed)->health<intactBarracks,
         "Ground fire clipped owned wall fabric without a physical hit and matching building damage");
 out<<"  Marked neutral cover: "<<initial-remaining<<"/"<<initial<<" concrete voxels removed, nearby factory health unchanged. Marked owned wall: health "<<intactBarracks<<" -> "<<g.building(grazed)->health<<".\n";
}
void navigationAndClearance(){
 Field s;auto& g=s.g;g.players[1].credits=0;g.sectors.clear();g.orbit.comms[0]=true;
 const Id id=s.armor[0];auto move=[&](V2 p){require(g.issue(0,task(Action::Move,id,p)).ok,"Movement order rejected");};
 auto wall=[&](int x,int lo,int hi,Mat m){
  for(int z=lo*BrickEdge;z<hi*BrickEdge;++z)for(int y=2*BrickEdge;y<3*BrickEdge;++y)g.world.set(x*BrickEdge,y,z,m);
 };
 wall(30,27,34,Mat::Brick);
 const V2 centre{29.5f,30.5f},click{29.99f,30.5f};
 require(g.world.passable(centre,true)&&!g.world.passable(click,true),"Expected only the off-centre vehicle footprint to be blocked");
 for(Kind kind:{Kind::Tank,Kind::Jammer})for(V2 start:{centre,centre-V2{3,0}}){
  s.pose(id,kind,start);move(click);s.ticks(24,true);const auto& u=*g.unit(id);
  require(!u.moving&&len(u.pos-click)<1.f&&g.world.passable(u.pos,true)&&len(u.goal-u.pos)<.01f,
          "Blocked vehicle click did not finish on clear ground beside the wall");
 }
 // Reaching either end requires substantial travel away from the destination.
 // One order must survive many search slices without accepting a wall crossing.
 wall(79,10,150,Mat::Brick);
 const V2 start{78.5f,80.5f},end{138.5f,80.5f};
 s.pose(id,Kind::Jammer,start);move(end);bool crossed=false;
 for(int i=0;i<640&&g.unit(id)->moving;++i){
  // Remote edits on every tick must not discard the search frontier.
  if(i<60)g.world.set(154*BrickEdge,16,6*BrickEdge,i%2?Mat::Air:Mat::Brick);
  s.ticks(1,true);const auto& u=*g.unit(id);
  require(len(u.pos-u.previous.pos)<=spec(u.kind).speed*SimulationStep+.001f&&g.world.passable(u.pos,true),
          "Long detour teleported or entered solid fabric");
  if(u.previous.pos.x<79&&u.pos.x>=79){
   require(u.pos.z<10||u.pos.z>150,"Long detour cut through the wall");crossed=true;
  }
 }
 require(crossed&&!g.unit(id)->moving&&len(g.unit(id)->pos-end)<.45f,"Long barrier kept repeating the same partial route");
 // Open a passage on the direct line, then off to the side in an already
 // explored cell. The straight-ahead probe cannot see the second opening.
 const V2 near=start+V2{6,0};
 for(int gap:{79,82}){
  s.pose(id,Kind::Jammer,start);move(near);s.ticks(1,true);
  wall(79,gap,gap+3,Mat::Air);s.ticks(45,true);
  require(!g.unit(id)->moving&&len(g.unit(id)->pos-near)<.45f,"An edit did not release a pending vehicle route");
  wall(79,gap,gap+3,Mat::Brick);
 }

 const V2 apron{39.5f,38.5f},roof{40.5f,38.5f};
 auto tower=[&](int low,int high,Mat m){
  for(int x=40*BrickEdge;x<41*BrickEdge;++x)for(int z=38*BrickEdge;z<39*BrickEdge;++z)
   for(int y=low;y<high;++y)g.world.set(x,y,z,m);
 };
 tower(16,82,Mat::Concrete);const float top=g.world.height(roof);
 const float cruise=s.pose(id,Kind::Recon,apron).y;require(cruise<top,"Hover exercise needs a roof above cruising altitude");
 move(roof);g.step(SimulationStep*.5f);bool climbed=false;
 for(int i=0;i<20;++i){
  s.ticks(1,true);const auto& u=*g.unit(id);const auto mid=g.pose(u);
  require(u.y-u.previous.y<=7.f*SimulationStep+.001f&&std::abs(mid.y-(u.y+u.previous.y)*.5f)<.001f,
          "Aircraft snapped over a rooftop instead of climbing through the tick");
  climbed|=u.y>cruise&&u.pos.x<40;
  require(u.y>g.world.height(u.pos)&&mid.y>g.world.height(mid.pos),"Aircraft crossed solid scenery during approach");
 }
 const auto& hover=*g.unit(id);const auto at=hover.pos;const float high=hover.y;
 require(climbed&&!hover.moving&&at.x>=40&&len(at-roof)<.45f&&high>top,"Aircraft failed to hover above the stair housing");
 tower(82,96,Mat::Concrete);s.ticks(8,true);
 require(!hover.moving&&len(hover.pos-at)<.001f&&hover.y>g.world.height(at)&&hover.y>high,
         "Stationary aircraft ignored scenery raised under its hover");
 tower(16,96,Mat::Air);s.ticks(18,true);
 require(!hover.moving&&len(hover.pos-at)<.001f&&std::abs(hover.y-cruise)<.01f,
         "Hover did not settle back to cruise altitude over cleared ground");
}
void logisticsAndContact(){
 navigationAndClearance();
 Field s;auto& g=s.g;g.players[1].credits=0;g.sectors.clear();
 // Both neighboring coarse centers are clear. Only a swept edge notices this wall.
 for(int z=25*8;z<32*8;z++)for(int y=16;y<32;y++)g.world.set(30*8,y,z,Mat::Brick);
 require(g.world.passable({29.5f,28.5f},false)&&g.world.passable({30.5f,28.5f},false),"Exercise wall covers a route center");
 s.pose(s.rifles[0],Kind::Rifle,{26.5f,28.5f},Pi*.5f);V2 destination{35.5f,28.5f};
 require(g.issue(0,task(Action::Move,s.rifles[0],destination)).ok,"Thin-wall route rejected");
 bool detour=false;for(int i=0;i<110&&len(g.unit(s.rifles[0])->pos-destination)>.5f;i++){
  s.ticks(1,true);auto p=g.unit(s.rifles[0])->pos;if(std::abs(p.x-30)<.65f&&(p.z<25||p.z>32))detour=true;
 }
 require(detour&&len(g.unit(s.rifles[0])->pos-destination)<.5f,"A route repeatedly drove infantry into a one-voxel barrier");
 // A closed ring just beyond the barracks walls separates the paid job from every pad.
 Id depot=facility(g,0,Build::Barracks);Order train;train.action=Action::Train;train.kind=Kind::AntiTank;train.building=depot;
 for(int z=64;z<=96;z++)for(int x=110;x<=146;x++)if(x==110||x==146||z==64||z==96)for(int y=16;y<32;y++)g.world.set(x,y,z,Mat::Brick);
 require(g.issue(0,train).ok,"Could not queue team inside enclosed barracks");s.ticks(84,true);
 require(!actor(g,0,Kind::AntiTank)&&!g.building(depot)->queue.empty()&&g.building(depot)->queue.front().elapsed>=g.building(depot)->queue.front().total,"Ready team materialized beyond the sealed producer perimeter");
 // Opening the ring leads to a small enclosed yard, not to the distant outer rim.
 for(int z=96;z<=114;z++)for(int x=122;x<=134;x++)if(x==122||x==134||z==114)for(int y=16;y<32;y++)g.world.set(x,y,z,Mat::Brick);
 for(int x=123;x<134;x++)for(int y=16;y<32;y++)g.world.set(x,y,96,Mat::Air);
 s.pose(s.armor[0],Kind::Tank,{16,13.6f});s.ticks(2,true);
 require(!actor(g,0,Kind::AntiTank)&&!g.building(depot)->queue.empty(),"Enclosed producer deployed on top of an occupied pad");
 s.pose(s.armor[0],Kind::Recon,{11,15}); // clear the exit without an armed guard destroying the signal fixture
 s.pose(s.armor[1],Kind::Jammer,{20,15});g.step(.1f);Id deployed=actor(g,0,Kind::AntiTank);
 require(deployed&&g.building(depot)->queue.empty(),"Opening a genuine exit did not release the waiting job");
 require(g.unit(deployed)->pos.z>12.f&&g.unit(deployed)->pos.z<14.25f,"Unit skipped its reachable courtyard");
 require(!g.unit(deployed)->linked&&!g.issue(0,task(Action::Stop,deployed)).ok,"New squad accepted an order inside a denial field before its first intel refresh");
 // Watch a distant round from launch through impact without leaking either through audio.
 const V2 remote=g.map.starts[1]-V2{24,17};s.pose(s.armor[1],Kind::Tank,remote);s.ticks(7,true);
 require(!g.visibleTo(0,remote)&&g.issue(1,task(Action::FireGround,s.armor[1],remote+V2{0,8})).ok,"Could not stage off-screen shot");
 bool seenInFlight=false,terminal=false;V3 previous{};
 for(int i=0;i<24&&!terminal;i++){
  g.sounds.clear();g.world.effects.clear();g.step(.1f);
  for(auto& cue:g.sounds)require(len(cue.pos-remote)>12,"A spatial combat sound disclosed hidden fighting");
  for(auto& fx:g.world.effects)if(fx.kind==FxKind::Tracer&&len(xz(fx.pos)-remote)<12){require(seenInFlight&&len(fx.pos+fx.velocity-previous)<.001f&&len(fx.velocity)>.01f,"Terminal streak lost its final travelled segment");terminal=true;}
  for(auto& q:g.shots)if(q.owner==1&&q.source==Kind::Tank&&len(xz(q.pos)-remote)<12){seenInFlight=true;previous=q.pos;}
 }
 require(terminal,"Projectile vanished without its terminal streak");
 V2 remoteSite=remote+V2{6,-2};s.pose(s.rifles[1],Kind::Rifle,remoteSite+V2{1,0});s.ticks(6,true);g.players[1].credits=spec(Build::Mine).cost;
 require(g.issue(1,task(Action::DeployMines,s.rifles[1],remoteSite)).ok,"Hidden squad mine task rejected");g.sounds.clear();g.step(.1f);
 require(facility(g,1,Build::Mine)!=0,"Hidden squad failed to lay its mine");
 for(auto& cue:g.sounds)require(cue.cue!=Cue::Build,"Opponent mine delivery played local construction feedback");
 // Seed exactly four AI units, then leave its factory working but deny room for a deck.
 V2 home=g.map.starts[1];s.pose(s.rifles[1],Kind::Rifle,home+V2{-3,5});s.pose(s.armor[1],Kind::Tank,home+V2{1,5});
 s.ticks(6,true);g.players[1].credits=spec(Build::MotorPool).cost+2*spec(Kind::Rifle).cost;
 Order pool;pool.action=Action::Build;pool.build=Build::MotorPool;bool located=false;
 for(int i=0;i<16&&!located;++i){float a=i*Pi/8;pool.point=home+V2{std::sin(a),-std::cos(a)}*7.f;located=g.canBuild(1,pool.build,pool.point,0);}
 require(located&&g.issue(1,pool).ok,"No surveyed land production plot at restored AI headquarters");
 train.kind=Kind::Rifle;train.building=facility(g,1,Build::Barracks);require(g.issue(1,train).ok&&g.issue(1,train).ok,"Could not recruit AI field force");
 s.ticks(128,true);s.ticks(std::max(0,int(std::ceil((29.f-g.time)/.1f))),true);
 require(std::count_if(g.units.begin(),g.units.end(),[](const Unit& u){return u.owner==1;})==4&&g.building(train.building)->queue.empty(),"Land producer did not field both crews");
 for(auto& unit:g.units)if(unit.owner==1)s.pose(unit.id,Kind::Recon,unit.pos);
 g.sectors={{home+V2{-6,6},3.f}};g.players[1].credits=80;
 bool recovered=false;for(int i=0;i<138&&!recovered;i++){s.ticks(1);recovered=g.players[1].income>0;}
 require(actor(g,1,Kind::Rifle)&&recovered,"Broke air-only opponent failed to recruit a capturer and restore sector income");
 g.sectors.clear();
 for(int z=int(home.z)-16;z<g.world.size;z+=2)for(int x=int(home.x)-16;x<g.world.size;x+=2){
  V2 q{x+.5f,z+.5f};if(g.world.height(q)==g.world.ground(q))g.world.set(int(q.x/Pitch),int(g.world.ground(q)/Pitch),int(q.z/Pitch),Mat::Steel);
 }
 g.players[1].credits=spec(Build::Airfield).cost+spec(Kind::Artillery).cost;bool booked=false;
 for(int i=0;i<33&&!booked;i++){s.ticks(1,true);for(auto& b:g.buildings)if(b.owner==1&&!b.queue.empty())booked=true;}
 require(!facility(g,1,Build::Airfield)&&booked,"AI banked indefinitely instead of recruiting when a flight deck would not fit");
}
void defeatAndTeams(){Field s;auto& g=s.g;for(auto& u:g.units)if(u.owner==0)u.hp=0;Id home=facility(g,0,Build::HQ);for(auto& b:g.buildings)if(b.id==home)b.health=.065f;s.pose(s.armor[1],Kind::Tank,{10,21},Pi);for(int i=0;i<100&&g.status==Status::Running;i++)s.ticks(1);require(g.status==Status::Defeat&&!g.building(home),"Hostile assault did not cause local defeat");
 Config c;c.side=2;c.mode=Mode::Teams;g.start(c);
 const Id barracks=facility(g,0,Build::Barracks);const Building* active=g.building(barracks);
 require(active,"Missing barracks before HQ loss");const V2 site=active->pos;const float yaw=active->yaw;
 const Ray roofRay{{site.x,float(WorldHeight),site.z},{0,-1,0}};
 auto roof=g.world.cast(roofRay,WorldHeight);require(roof.hit&&roof.point.y>g.world.ground(site)+.5f,"Expected a solid barracks roof before HQ loss");
 auto defense=[&](Build k){Order b;b.action=Action::Build;b.build=k;for(float r=5.f;r<11;r+=1.f)for(int i=0;i<16;i++){V2 q=g.map.starts[0]+V2{std::cos(i*Pi/8)*r,std::sin(i*Pi/8)*r};if(g.canBuild(0,k,q,0)){b.point=q;require(g.issue(0,b).ok,"Could not establish defensive belt");return facility(g,0,k);}}return Id(0);};
 Id wire=defense(Build::Wire),trap=defense(Build::TankTrap),mine=defense(Build::Mine);require(wire&&trap&&mine,"Missing passive defenses before elimination");s.ticks(32);
 g.world.ruin(g.building(facility(g,0,Build::HQ))->stamp);s.ticks(9);
 require(!g.players[0].alive&&g.players[1].alive&&g.status==Status::Running,"Losing one allied command house ended a team skirmish");
 Order recruit;recruit.action=Action::Train;recruit.building=barracks;recruit.kind=Kind::Rifle;
 require(!g.building(barracks)&&!g.issue(0,recruit).ok,"Abandoned barracks retained command or production");
 auto retained=g.world.cast(roofRay,WorldHeight);
 require(retained.hit&&retained.material==roof.material&&std::abs(retained.distance-roof.distance)<Pitch*.1f&&!g.world.canPlace(Build::Barracks,site,yaw),"An untouched barracks stopped obstructing the world when its HQ fell");
 require(g.building(wire)&&g.building(trap)&&g.building(mine),"HQ loss disarmed standing passive defenses");
 Id intruder=actor(g,2,Kind::Tank);s.pose(intruder,Kind::Tank,g.building(mine)->pos);float healthy=g.unit(intruder)->hp;s.ticks(1);
 require(!g.building(mine)&&g.unit(intruder)&&g.unit(intruder)->hp<healthy,"Unspent mine stopped reacting after owner elimination");
 for(int opponent:{2,3})g.world.ruin(g.building(facility(g,opponent,Build::HQ))->stamp);s.ticks(9);require(g.status==Status::Victory,"Surviving ally could not win the team operation");c.mode=Mode::FFA;g.start(c);g.world.ruin(g.building(facility(g,1,Build::HQ))->stamp);s.ticks(9);require(g.players.size()==4&&g.players[0].team!=g.players[1].team&&g.status==Status::Running,"First eliminated rival incorrectly ended four-way FFA");g.world.ruin(g.building(facility(g,0,Build::HQ))->stamp);s.ticks(9);require(g.status==Status::Defeat,"Eliminated local FFA slot remained active");}
}
bool testGame(std::ostream& out){try{publicSpecifications();out<<"  Public weapon, armor, explosive and radio specifications\n";commandEconomy();out<<"  Commands, queue, stamped construction, sector income and AI recruitment\n";facingCoverRadio();out<<"  Traced volleys, facing armor, terrain occlusion and radio denial/recovery\n";mobilityAndDelivery();out<<"  Mud and ruts, obstacle routing, crew and ranged mine delivery, expendable drone\n";fieldworksAndAir();out<<"  Bunker control, wire breaching, tank traps, muddy infantry, strike and loiter aircraft\n";groundCoverOwnership(out);logisticsAndContact();out<<"  Thin walls, sealed exits, jammed deployment, hidden combat audio and adaptive recruitment\n";defeatAndTeams();out<<"  Hostile assault, surviving structures, team elimination and four-way free-for-all\n";return true;}catch(const std::exception& e){out<<"  Game case failed: "<<e.what()<<'\n';return false;}}
} // namespace vf
