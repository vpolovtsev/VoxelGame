#include "world.hpp"
#include <ostream>

namespace fgcheck {
using namespace vf;
namespace {
void lot(World& w,Mat mat=Mat::Asphalt,float height=2.f){w.reset(16);w.fillTerrain(std::vector<Tile>(256,{height,mat}));}
Atmos breeze(float x){Atmos a;a.wind={x,0};return a;}
float run(World& w,const Atmos& a,int ticks){float peak=0;for(int i=0;i<ticks;++i){w.step(.1f,a);if(!w.papers().empty())peak=std::max(peak,w.papers()[0].pos.y);}return peak;}
}
bool paperWeather(std::ostream& out){
 bool ok=true;auto check=[&](bool result,const char* what){if(!result)out<<"Paper: "<<what<<'\n';ok&=result;};
 const V2 site{7.5f,7.5f};constexpr uint32_t seed=46;
 World east,west,wet;auto rain=breeze(1.4f);rain.weather=Weather::Rain;rain.intensity=1;
 for(auto* w:{&east,&west,&wet}){lot(*w);w->addPaper(site,seed);w->freezeSurvey();}
 if(east.papers().empty()||west.papers().empty()||wet.papers().empty()){out<<"Paper: no newsprint on unobstructed paving\n";return false;}
 auto initial=east.papers()[0];auto dry=breeze(1.4f);
 auto start=initial.pos;float high=run(east,dry,48);run(west,breeze(-1.4f),48);run(wet,rain,48);
 auto& e=east.papers()[0];auto& r=wet.papers()[0];float dryTravel=e.pos.x-start.x,rainTravel=r.pos.x-start.x;
 check(dryTravel>1 && west.papers()[0].pos.x<start.x-1 && high>start.y+.09f,"a dry newspaper must both lift and travel down the chosen wind");
 check(r.wetness>.85f && rainTravel<dryTravel*.47f && std::abs(r.pos.y-start.y)<.023f,"rain should soak, settle and pin the same edition, not merely tint it");
 out<<"  Opposing dry winds x="<<e.pos.x<<" / "<<west.papers()[0].pos.x<<" from "<<start.x<<"; lift "<<high-start.y<<", wet travel "<<rainTravel<<" vs "<<dryTravel<<", wetness "<<r.wetness<<".\n";
 auto held=World::paperPose(e,.41f);east.step(0,breeze(-3));auto again=World::paperPose(e,.41f);
 check(len(held.pos-again.pos)==0 && held.roll==again.roll && len(held.pos-(e.previous+(e.pos-e.previous)*.41f))<.0001f,"pause must hold sub-tick position and tumble");
 World preview;lot(preview);preview.addPaper(site,seed);check(preview.papers(true)[0].pos.x==start.x,"unticked briefing needs the initial placement");
 preview.stepPaperPreview(.043f,dry);check(preview.papers(true)[0].pos.x==start.x,"partial briefing tick must not advance simulation");
 for(int i=0;i<48;++i)preview.stepPaperPreview(.1f,dry);
 auto f=World::paperPose(preview.papers(true)[0],preview.paperPreviewAlpha());
 check(len(preview.papers(true)[0].pos-e.pos)<.001f && len(preview.papers()[0].pos-start)<.001f && len(f.pos-World::paperPose(e,.43f).pos)<.002f,"briefing advances the same fixed poses without moving deployment");
 preview.stepPaperPreview(0,rain);check(len(World::paperPose(preview.papers(true)[0],preview.paperPreviewAlpha()).pos-f.pos)==0,"held preview callback changed pose");
 // Visible center but one edge is unknown; similarly a previous hidden anchor
 // cannot cast or render along the interpolated path into the visible sector.
 std::vector<uint16_t> masks(36,1);PaperSheet crossing=initial;masks[1+6*2]=2;
 crossing.previous=crossing.pos={6.03f,start.y,7.1f};check(!east.paperVisible(crossing,masks.data(),1),"folded edge crossing a fog seam leaked");
 crossing.pos.x=6.3f;crossing.previous.x=5.92f;check(!east.paperVisible(crossing,masks.data(),1),"former hidden position leaked through interpolation");
 crossing.previous=crossing.pos;check(east.paperVisible(crossing,masks.data(),1) && !east.paperVisible(crossing,masks.data(),2),"live sight must follow the viewer's own intel bit");
 World wall;lot(wall);for(int x=64;x<66;++x)for(int z=36;z<92;++z)for(int y=16;y<37;++y)wall.set(x,y,z,Mat::Brick);
 wall.addPaper({7.36f,7.5f},seed);wall.addPaper({8.56f,7.5f},seed);float wallEdge=0,leePeak=0;
 if(wall.papers().size()!=2){out<<"Paper: wall placement lost neighbor\n";return false;}
 for(int i=0;i<58;++i){wall.step(.1f,dry);wallEdge=std::max(wallEdge,wall.papers()[0].pos.x+len(wall.papers()[0].half));leePeak=std::max(leePeak,wall.papers()[1].pos.y-start.y);}
 check(wallEdge<=8.005f && wall.papers()[0].pos.x>7.60f && leePeak<.017f && wall.papers()[1].pos.x<8.95f,"swept sheet must stop at the windward face while its lee stays calm");
 for(int z=54;z<67;++z)for(int x=64;x<66;++x)for(int y=16;y<37;++y)wall.set(x,y,z,Mat::Air);
 run(wall,dry,46);check(wall.papers()[0].pos.x>8.25f,"removing the wall must reopen the passage, not leave a proxy blocker");
 World strike;lot(strike);strike.addPaper(site,seed);strike.addPaper({12,12},seed);strike.freezeSurvey();
 strike.impact(start+V3{-.45f,.10f,0},{1,0,0},1.2f,Blow::Blast,77);
 check(strike.papers()[0].velocity.x>.18f && strike.papers()[0].velocity.y>.3f && len(strike.papers()[1].velocity)==0,"nearby blast must kick the nearby loose sheet, not the entire street");
 run(strike,breeze(0),19);auto kicked=strike.papers()[0].pos;check(kicked.x>start.x+.09f,"blast impulse must become displacement");
 strike.impact(kicked+V3{0,.04f,0},{0,-1,0},.55f,Blow::Incendiary,41);run(strike,breeze(0),28);
 check(strike.papers().size()==1 && strike.papers()[0].pos.x==12,"dry paper must char away, unrelated newspaper must survive");
 World pit;lot(pit,Mat::Asphalt,2.044f);pit.addPaper(site,seed);float top=pit.papers()[0].pos.y;pit.freezeSurvey();
 for(int z=56;z<65;++z)for(int x=56;x<65;++x)for(int y=10;y<17;++y)pit.set(x,y,z,Mat::Air);
 pit.step(.1f,breeze(0));float falling=pit.papers()[0].pos.y;run(pit,breeze(0),15);
 check(top>2.04f && falling<top-.01f && falling>1.8f && pit.papers()[0].pos.y<1.40f && pit.surveyedGround(site)>2.03f,"excavation removes actual support; fall over time without changing the survey");
 World water;lot(water,Mat::Water);water.addPaper(site,seed);run(water,dry,36);
 check(water.papers()[0].wetness>.99f && water.papers()[0].pos.y<2.02f && water.papers()[0].pos.x>site.x+.02f,"floating sheet should soak and drift without dry lift");
 water.impact(water.papers()[0].pos,{0,-1,0},.08f,Blow::Incendiary,12);check(!water.papers()[0].burning,"saturated sheet ignited");
 World snow;lot(snow);snow.addPaper(site,seed);Atmos frost=breeze(0);frost.temperature=-7;frost.weather=Weather::Snow;frost.intensity=1;
 run(snow,frost,40);frost.wind=dry.wind;float snowPeak=run(snow,frost,32);
 check(snow.papers()[0].snow>.9f && snowPeak<2.025f && snow.papers()[0].pos.x-site.x<.05f,"snow cover must hold down the sheet");
 World spark;lot(spark);spark.addPaper(site,seed);spark.ignite(site,.8f);run(spark,breeze(0),24);
 check(spark.papers().empty() && spark.conditions(site).fire==0,"dry paper is its own fuel on noncombustible paving");
 World lip;lot(lip);lip.addPaper({7.501f,7.50f},seed);
 for(int z=55;z<66;++z)for(int x=60;x<67;++x)for(int y=9;y<16;++y)lip.set(x,y,z,Mat::Air);
 run(lip,breeze(0),9);check(lip.papers()[0].pos.y>1.85f,"sheet spanning a cut bank fell through its trailing support");
 World canopy;lot(canopy);for(int x=52;x<68;++x)for(int z=52;z<68;++z)canopy.set(x,24,z,Mat::Concrete);
 // Anchor the slab on a column outside the sheet, leaving an open-sided shelter.
 for(int y=16;y<24;++y)canopy.set(53,y,53,Mat::Concrete);
 canopy.addPaper(site,seed);auto stillRain=rain;stillRain.wind={};run(canopy,stillRain,35);
 check(canopy.papers().size()==1 && canopy.papers()[0].wetness<.07f && canopy.papers()[0].pos.y<2.03f,"an overhead slab is a shelter, not a new paper floor");
 for(int x=58;x<=62;++x)for(int z=58;z<=62;++z)for(int y=16;y<=25;++y)canopy.set(x,y,z,Mat::Concrete);
 run(canopy,breeze(0),15);check(canopy.papers().empty(),"new construction must not ratchet buried paper through a solid ceiling");
 preview.reset(0);preview.stepPaperPreview(.2f,rain);preview.step(.2f,rain);
 check(preview.papers().empty() && preview.papers(true).empty() && preview.paperPreviewAlpha()==0,"reset should clear both copies and fractional preview time");
 return ok;
}
}
