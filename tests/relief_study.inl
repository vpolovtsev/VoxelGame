// Controlled damp headland, ordinary skirmish deployments and Move orders. The
// pre-set impact isolates the ground response from aim and damage to other units.
namespace fgcheck {
bool reliefStudy(const std::filesystem::path& output,std::ostream& out){
 CameraRig rig(output,out,"relief-study");rig.format(1440,900);rig.view.screen=Screen::Battle;rig.view.sampling=0;
 Game g;Config cfg;cfg.biome=Biome::Village;cfg.climate=Climate::Clear;cfg.seed=17091;constexpr int n=72;
 auto& w=g.world;w.reset(n);std::vector<Tile> land(size_t(n)*n);
 for(int z=0;z<n;++z)for(int x=0;x<n;++x){float grade=3.f+.017f*x+.055f*std::sin(.19f*z+.04f*x);
  land[x+z*n]={grade,z<18||z>29?Mat::Grass:Mat::Clay};}
 w.fillTerrain(land);for(auto& s:w.surface)s.wet=.72f;
 w.prop(Prop::House,{24.5f,13.4f},-.18f,721);w.prop(Prop::Fence,{23.6f,16.12f},.14f,628);
 w.prop(Prop::Hedge,{27.7f,16.3f},-.17f,90);w.prop(Prop::Broadleaf,{33.2f,14.7f},.34f,515);w.freezeSurvey();
 MapInfo info;info.title="Clay headland";info.starts={{12,23},{60,52}};info.nodes={{21,23},{51,52},{36,36}};info.launchPad={36,36};info.satelliteWorks={36,55};
 g.deploy(cfg,std::move(info));Id tank=0,squad=0;for(const auto& u:g.units)if(!u.owner){if(u.kind==Kind::Rifle)squad=u.id;else if(u.kind==Kind::Tank)tank=u.id;}
 if(!squad||!tank)throw std::runtime_error("Missing ordinary starting formation on clay field");
 auto& c=rig.view.camera;const V2 strike{24.48f,24.32f};float h=w.terrainSupport(strike);
 if(!g.visibleTo(0,strike))throw std::runtime_error("Controlled impact would be beyond the player's live survey");
 c.center={strike.x,h+.13f,strike.z};c.span=6.4f;c.elevation=.58f;c.yaw=.86f;
 auto landscape=[&](const char* filename){
  // Eight 63-quad Landscape components per edge, twice the ground sample rate.
  // At the aerial study's art scale (300 cm/unit), import XY=18.75, Z=37.5.
  constexpr int edge=505;std::ofstream file(rig.dir/filename,std::ios::binary);file.exceptions(std::ios::badbit|std::ios::failbit);
  std::array<uint16_t,edge> row{};for(int z=0;z<edge;++z){for(int x=0;x<edge;++x){
   V2 q=strike+V2{(x-252)/16.f,(z-252)/16.f};float y=w.terrainSupport(q);
   row[x]=uint16_t(std::lround(y*1024)+32768);}file.write(reinterpret_cast<const char*>(row.data()),sizeof(row));}
 };
 landscape("headland-undisturbed.r16");
 rig.shoot(g,"01-headland");w.impact({strike.x,h,strike.z},{.18f,-1,.11f},2.6f,Blow::Blast,7157);
 // Same light, lens, wetness and time before and immediately after the physical edit.
 w.effects.clear();rig.shoot(g,"02-crater");float cut=0,lip=0;int fractional=0;
 std::ofstream csv(rig.dir/"ground-section.csv");csv.exceptions(std::ios::badbit|std::ios::failbit);csv<<"x,z,civilian_survey_y,live_soil_y,downward_contact_y\n";
 for(int i=-48;i<=48;++i){V2 q=strike+V2{i/20.f,.0f};float live=w.terrainSupport(q);auto ray=Ray{{q.x,10,q.z},{0,-1,0}};
  auto before=w.castView(ray,10,true,g.air,cfg.biome,0),after=w.castRelief(ray,10);
  if(!before.hit||!after.hit||std::abs(after.point.y-live)>.008f)throw std::runtime_error("Crater profile did not agree with the live physical ray");
  float delta=live-before.point.y;cut=std::max(cut,-delta);lip=std::max(lip,delta);
  if(std::abs(delta)>.004f&&std::abs(live/Pitch-std::round(live/Pitch))>.08f)++fractional;
  csv<<q.x<<','<<q.z<<','<<before.point.y<<','<<live<<','<<after.point.y<<'\n';
 }
 if(cut<.12f||lip<.009f||fractional<9)throw std::runtime_error("No continuous negative bed and positive lip on the native camera transect");
 auto move=[&](Id id,V2 goal){Order o;o.action=Action::Move;o.units={id};o.point=goal;auto reply=g.issue(0,o);if(!reply.ok)throw std::runtime_error(reply.message);};
 const V2 start=g.unit(tank)->pos,along=norm(strike-start),across{along.z,-along.x};
 const V2 through=strike+across*.95f;move(tank,through+norm(through-start)*4.2f);move(squad,strike+along*5.f-across*1.65f);
 float nearest=1000;for(int k=0;k<146;++k){g.step(SimulationStep);auto u=g.unit(tank);if(!u||!g.unit(squad))throw std::runtime_error("Lost the moving inspection formation");
  nearest=std::min(nearest,len(u->pos-strike));if(k==45){c.span=14.1f;c.elevation=.74f;rig.shoot(g,"03-crossing");}
  w.effects.clear();}
 if(nearest>2.12f||dot(g.unit(tank)->pos-strike,along)<2.f)throw std::runtime_error("Tank did not cross the crater rim under its Move order");
 auto all=g.presentationTime();int boots=0,pads=0;float bestBoot=1e6f,bestTrack=1e6f;V2 boot{},tread{};
 g.surfaceMarks.visit(w,strike-V2{9,8},strike+V2{8,8},[&](const auto& m){
  if(m.born>all||!g.visibleTo(0,m.pos)||std::abs(w.terrainSupport(m.pos)-m.supportY)>.09f)return;
  bool shoe=m.kind==ContactKind::LeftBoot||m.kind==ContactKind::RightBoot;if(shoe)++boots;else ++pads;
  auto d=m.pos-strike;float ds=dot(d,d);if(shoe&&ds<bestBoot){bestBoot=ds;boot=m.pos;}if(!shoe&&ds<bestTrack){bestTrack=ds;tread=m.pos;}
 });if(boots<3||pads<4)throw std::runtime_error("No paired track and individual trail records in the observed scene");
 landscape("headland-driven.r16");
 c.center={strike.x,h,strike.z};c.span=39;c.yaw=.79f;c.elevation=.84f;rig.shoot(g,"04-tactical");
 c.span=7.2f;c.elevation=.89f;rig.shoot(g,"05-trail-and-rim");
 c.center={tread.x,w.terrainSupport(tread),tread.z};c.span=2.75f;c.elevation=.91f;rig.shoot(g,"06-track-detail");
 c.center={boot.x,w.terrainSupport(boot),boot.z};c.span=2.70f;c.elevation=1.14f;rig.shoot(g,"07-boot-detail");
 auto stored=std::move(g.surfaceMarks);g.surfaceMarks={};rig.shoot(g,"08-same-soil-without-sole-detail");g.surfaceMarks=std::move(stored);
 auto bytes=[&](const char* name){std::ifstream f(rig.dir/name,std::ios::binary);if(!f)throw std::runtime_error("Missing native mark comparison");return std::vector<char>(std::istreambuf_iterator<char>(f),{});};
 auto original=bytes("07-boot-detail.bmp"),control=bytes("08-same-soil-without-sole-detail.bmp");int changed=0;
 if(original.size()!=control.size())throw std::runtime_error("Mismatched output sizes for sole detail comparison");
 for(int y=rig.view.height/2-31;y<=rig.view.height/2+31;++y)for(int x=rig.view.width/2-31;x<=rig.view.width/2+31;++x){size_t off=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+4*(x+y*rig.view.width);
  for(int channel=0;channel<3;++channel)if(std::abs(int(uint8_t(original[off+channel]))-int(uint8_t(control[off+channel])))>3){++changed;break;}}
 if(changed<12)throw std::runtime_error("Visible boot did not resolve in the live backbuffer against the identical physical-soil control");
 out<<"  Controlled exposed clay impact: cut "<<cut<<", raised lip "<<lip<<" map units; "<<fractional<<" sub-pitch profile samples. Real Move orders: closest tank approach "<<nearest<<", "<<pads<<" observed track pads and "<<boots<<" boot contacts. Same-frame microdetail A/B: "<<changed<<" distinct pixels in the selected sole region.\n";return true;
}
}
