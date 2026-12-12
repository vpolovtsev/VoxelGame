#include "world.hpp"
#include <cstring>
#include <ostream>
#include <set>

namespace fgcheck {
bool terrainRelief(std::ostream& out){
 using namespace vf;
 bool ok=true;auto need=[&](bool passed,const char* why){if(!passed){ok=false;out<<"Terrain relief: "<<why<<'\n';}};
 constexpr int n=14,width=n*BrickEdge,initial=3108;constexpr float h=initial/1024.f;
 constexpr uint32_t seed=1009;const V2 impact{7,7};
 auto pos=[](int x,int z){return V2{(x+.5f)*Pitch,(z+.5f)*Pitch};};
 World w;w.reset(n);w.fillTerrain(std::vector<Tile>(n*n,{h,Mat::Clay}));
 for(int z=0;z<width;++z)for(int x=0;x<width;++x){auto q=pos(x,z)-impact;if(dot(q,q)<1.68f*1.68f)w.terrainColumn(x,z,h,Mat::Sand);}
 // Discontinuous supports in the catchment: one geological bridge has an
 // open interval below it; one post protrudes beyond the terrain skin.
 int cz=56,caveX=71,postX=40;w.set(caveX,15,cz,Mat::Air);w.set(postX,24,cz,Mat::Steel);
 w.freezeSurvey();w.acknowledge();w.impact({impact.x,h,impact.z},{0,-1,0},3.2f,Blow::Blast,seed);
 int minH=initial,maxH=initial,fractionalCuts=0,fractionalFills=0,thinSand=0,solidSand=0,maxEdge=0;
 int excavated=0,deposited=0;std::set<int> depths;
 for(int z=1;z<width-1;++z)for(int x=1;x<width-1;++x){int i=x+z*width;
  uint32_t texel=w.landSkin[i];int level=int(texel&65535),diff=level-initial;
  if(!diff)continue;minH=std::min(minH,level);maxH=std::max(maxH,level);
  int cells=int(w.ground(pos(x,z))/Pitch),physical=cells*128;
  need(std::abs(physical-level)<=64,"surface diverged by more than half a voxel from underground matter");
  if(diff<0){excavated-=diff;depths.insert(level);fractionalCuts+=(-diff%128)!=0;}
  else{deposited+=diff;fractionalFills+=(diff%128)!=0;
   if(skinMaterial(w.surveySkin[i])==Mat::Clay&&skinMaterial(texel)==Mat::Sand){
    if(cells==24)++thinSand;else if(cells>24&&w.get(x,24,z)==Mat::Sand)++solidSand;
   }
  }
  maxEdge=std::max({maxEdge,std::abs(level-int(w.landSkin[i+1]&65535)),std::abs(level-int(w.landSkin[i+width]&65535))});
 }
 need(minH<initial-512&&maxH>initial+64&&depths.size()>30&&fractionalCuts>80&&fractionalFills>50,"pit bed and displaced lip did not span many sub-pitch levels");
 need(maxEdge<228,"adjacent controls in the flat open test field produce a sheer voxel ledge");
 need(thinSand>5&&solidSand>5,"displaced sand failed to leave both a fractional coating and new solid sand courses over clay");
 need(deposited>excavated/6&&deposited<=excavated*36/100,"rim volume not bounded by the cut material");
 need(w.get(caveX,15,cz)==Mat::Air&&w.landSkin[caveX+cz*width]==w.surveySkin[caveX+cz*width]&&w.get(postX,24,cz)==Mat::Steel&&w.landSkin[postX+cz*width]==w.surveySkin[postX+cz*width],"rim filled a cavity or smoothed through a post");
 auto bed=w.landSkin;w.acknowledge();w.step(2.f,{});w.freezeSurvey();
 need(w.landSkin==bed&&w.dirtySkinTiles.empty()&&w.surveyedGround(impact)==h,"settling, upload acknowledgment or a second survey erased the profile");
 float support=w.terrainSupport(impact),a=w.terrainSupport(pos(55,55)),b=w.terrainSupport(pos(56,55)),c=w.terrainSupport(pos(55,56)),d=w.terrainSupport(pos(56,56));
 need(std::abs(support-(a+b+c+d)*.25f)<1.e-5f,"walking support does not interpolate across the edited brick seam");
 Ray climb{{impact.x,2.42f,impact.z},{1,-.06f,.11f}};Hit slope=w.castRelief(climb,4),stepped=w.cast(climb,4);
 need(slope.hit&&stepped.hit&&slope.normal.x<-.2f&&std::abs(slope.point.y-w.terrainSupport(xz(slope.point)))<.0001f&&
      !w.castRelief(climb,slope.distance-.001f).hit,"a shallow shot missed the true crater wall or touched it in an earlier tick");
 Ray under{{pos(caveX,cz).x,15.5f*Pitch,pos(caveX,cz).z},{0,1,0}};
 auto ceiling=w.castRelief(under,.3f),post=w.castRelief({{pos(postX,cz).x,4,pos(postX,cz).z},{0,-1,0}},2);
 need(ceiling.hit&&ceiling.normal.y==-1&&ceiling.point.y==16*Pitch&&post.material==Mat::Steel&&post.point.y==25*Pitch,"skin reconstruction displaced a voxel roof, cave underside or post");
 out<<"  Shallow shot: relief distance "<<slope.distance<<" vs voxel "<<stepped.distance<<", support error "<<std::abs(slope.point.y-w.terrainSupport(xz(slope.point)))<<" units.\n";
 out<<"  Sand into clay, seed "<<seed<<", 14-unit field, pitch "<<Pitch<<": cut "<<(initial-minH)/1024.f<<", rim +"<<(maxH-initial)/1024.f<<" units; "<<fractionalCuts<<" fractional bed / "<<fractionalFills<<" fractional rim columns, "<<thinSand<<" sub-course sand coats and "<<solidSand<<" new solid sand columns over clay. Retained "<<deposited<<'/'<<excavated<<" volume quanta; max neighbor rise "<<maxEdge/1024.f<<".\n";
 {World saddle;saddle.reset(3);saddle.fillTerrain(std::vector<Tile>(9,{2.f,Mat::Clay}));
  for(int z=8;z<=9;++z)for(int x=8;x<=9;++x)saddle.terrainColumn(x,z,x==z?1.996f:2.058f,Mat::Clay);
  Ray skim{{8.5f*Pitch,2.018f,8.5f*Pitch},{1,0,1}};float length=std::sqrt(2.f)*Pitch;
  auto hit=saddle.castRelief(skim,length);
  need(!saddle.cast(skim,length).hit&&hit.hit&&hit.distance>0&&hit.distance<length*.5f&&
       std::abs(saddle.terrainSupport(xz(hit.point))-skim.origin.y)<.0001f,"raised bilinear saddle between two clear segment endpoints was skipped");
 }
 {World stone;stone.reset(8);stone.fillTerrain(std::vector<Tile>(64,{h,Mat::Rock}));
  stone.impact({4,h,4},{0,-1,0},3.2f,Blow::Blast,seed);
  need(h-stone.terrainSupport({4,4})<(initial-minH)/2048.f,"rock has the same excavation response as unconsolidated sand");
 }
 {World road;constexpr int side=10,span=side*BrickEdge;constexpr float grade=2;
  road.reset(side);road.fillTerrain(std::vector<Tile>(side*side,{grade,Mat::Asphalt}));
  for(int z=0;z<span;++z)for(int x=0;x<span;++x)road.set(x,14,z,Mat::Aggregate);
  road.freezeSurvey();road.acknowledge();
  road.impact({5,grade+.65f,5},{0,-1,0},1.45f,Blow::Blast,1741);
  int dust=0,mantle=0,open=0,cut=0,fill=0;
  for(int z=0;z<span;++z)for(int x=0;x<span;++x){
   int i=x+z*span;auto texel=road.landSkin[i];int change=int(texel&65535)-2048;
   if(change>0){
    fill+=change;
    if(change<8){
     ++dust;need(skinMaterial(texel)==Mat::Asphalt&&road.get(x,15,z)==Mat::Asphalt,
                 "a sub-grain dusting replaced an entire rigid pavement course");
    }else if(skinMaterial(texel)==Mat::Aggregate)++mantle;
   }else if(change<0){cut-=change;open+=skinMaterial(texel)==Mat::Aggregate&&road.get(x,15,z)==Mat::Air;}
  }
  need(dust&&mantle&&open&&fill>0&&fill<=cut,"raised pavement strike lost dust relief, substantial mineral coats, exposed subbase or the cut budget");
  road.acknowledge();need(skinMaterial(road.surveySkin[40+40*span])==Mat::Asphalt&&road.surveyedGround({5,5})==grade,
                         "acknowledging the pavement cut replaced its civilian survey");
  out<<"  Pavement air strike, seed 1741, 0.65 units over grade: "<<dust<<" thin fills retaining seal, "<<mantle
     <<" mineral coats, "<<open<<" open subbase columns; "<<fill<<'/'<<cut<<" returned/cut height quanta.\n";
 }
 {World marks;marks.reset(8);marks.fillTerrain(std::vector<Tile>(64,{2.f,Mat::Soil}));for(auto& s:marks.surface)s.wet=.87f;
  marks.freezeSurvey();marks.acknowledge();auto base=marks.surfaceVersion;
  V2 p=pos(31,31);marks.pressContact(p,.32f,.065f,.12f,false);float boot=2-marks.terrainSupport(p);
  need(boot>0&&boot<Pitch*.5f&&marks.ground(p)==2&&marks.get(31,15,31)==Mat::Clay,"boot failed to press the residual or incorrectly removed a full course");
  for(int i=0;i<30;++i)marks.pressContact(p,.32f,.065f,.12f,false);
  float saturated=marks.terrainSupport(p);marks.pressContact(p,.32f,.065f,.12f,false);
  need(saturated==marks.terrainSupport(p)&&saturated>2-Pitch&&marks.surveyedGround(p)==2,"overlapping contacts mine an unbounded pit or mutate the survey");
  need(marks.dirtySkinTiles.size()>1&&marks.surfaceFullRevision()<=base&&marks.dirtySurface.size()>1,"pressure across a tile seam did not publish both sides sparsely");
  auto old=marks.dirtySurface;std::sort(old.begin(),old.end());need(std::unique(old.begin(),old.end())==old.end(),"coarse contact updates repeat a tile before acknowledgement");
  marks.acknowledge();marks.surface[0].snow=.65f;uint64_t external=++marks.surfaceVersion;marks.pressContact({2.5f,2.5f},0,.10f,.28f,true);
  need(marks.surfaceFullRevision()==external&&!marks.dirtySurface.empty(),"a direct published weather edit was hidden by a later sparse change");
  out<<"  Boot depth "<<boot<<" units; repeated pressure stops at "<<2-saturated<<" units with original rigid course and immutable survey.\n";
 }
 {World verge;verge.reset(5);verge.fillTerrain(std::vector<Tile>(25,{2.f,Mat::Grass}));verge.freezeSurvey();
  V2 a=pos(15,15),b=pos(25,25);verge.pressContact(a,0,.024f,.058f,false);
  need(verge.get(15,15,15)==Mat::Grass&&verge.terrainSupport(a)==2&&verge.conditions(a).scuff>0,
       "one boot stripped or excavated dry turf instead of leaving a sole impression");
  verge.surface[int(a.x)+verge.size*int(a.z)].wet=.93f;verge.pressContact(a,0,.024f,.058f,false);
  verge.pressContact(b,0,.085f,.22f,true);
  need(verge.get(15,15,15)==Mat::Clay&&verge.terrainSupport(a)<2&&verge.get(25,15,25)==Mat::Soil&&verge.terrainSupport(b)<2&&verge.surveyedGround(a)==2,
       "saturated turf and heavy treads should still yield without modifying the dry civilian survey");}
 {World fire;fire.reset(8);fire.fillTerrain(std::vector<Tile>(64,{2.f,Mat::Grass}));fire.acknowledge();
  fire.ignite({4.5f,4.5f},1.f);int t=4+8*4;need(fire.activeFlames().size()==1&&fire.activeFlames()[0]==t&&fire.dirtySurface==std::vector<uint32_t>{uint32_t(t)},"ignition does not publish its active tile");
  fire.acknowledge();Atmos snow;snow.temperature=-8;snow.weather=Weather::Snow;snow.intensity=1;fire.step(.1f,snow);
  for(int i=0;i<8;++i)need(fire.surface[i].heat<12&&std::find(fire.dirtySurface.begin(),fire.dirtySurface.end(),i)!=fire.dirtySurface.end(),"weather phase skipped an edited coarse sample");
 }
 {World rain;rain.reset(40);rain.fillTerrain(std::vector<Tile>(1600,{2.f,Mat::Clay}));rain.acknowledge();
  Atmos storm;storm.weather=Weather::Rain;storm.intensity=1;rain.step(.1f,storm);
  need(rain.surface[199].wet>0&&rain.surface[200].wet==0&&rain.weatherBands[0].begin==0&&rain.weatherBands[0].end==200
       &&rain.dirtySurface.empty(),"a rain band skipped its far edge or became hundreds of scattered uploads");
  rain.step(.1f,storm);need(rain.weatherBands[0].end==200&&rain.weatherBands[1].begin==200&&rain.weatherBands[1].end==400,"a second uncaptured weather band lost the first transfer");
  rain.acknowledge();need(std::none_of(rain.weatherBands.begin(),rain.weatherBands.end(),[](auto b){return b.end!=0;}),"presented weather is still marked for upload");}
 {World field,control;constexpr uint32_t side=521,total=side*side,band=total/8;
  field.reset(side);control.reset(4);Atmos clear;clear.temperature=0;
  // Compare sparse pairs across the wide band with a two-tile climate phase.
  const Surface hot{.2f,.4f,48,0,.7f,.6f,.8f,.3f},rut{0,0,0,0,.6f,-1,0,0};
  std::vector<uint32_t> ids{0,8191,8192,16383,16384,24575,24576,32767,32768,band-1};
  for(auto i:ids)field.surface[i]=(i&1)?rut:hot;
  field.surface[band]=hot;field.surface.back()=rut;
  control.surface[0]=hot;control.surface[1]=rut;control.step(.1f,clear);
  auto same=[](const Surface& lhs,const Surface& rhs){return !std::memcmp(&lhs,&rhs,sizeof(Surface));};
  auto version=field.surfaceVersion;field.step(.1f,clear);
  need(field.dirtySurface==ids&&field.surfaceVersion==version+1&&same(field.surface[band],hot)&&
       std::all_of(ids.begin(),ids.end(),[&](auto i){return same(field.surface[i],control.surface[i&1])&&same(field.surface[i^1],Surface{});}),
       "sparse weather changed a neighbor, missed a hot tile or rut, or published out of order");
  field.step(.8f,clear);ids.push_back(band);ids.push_back(total-1);
  need(same(field.surface[band],control.surface[0])&&same(field.surface.back(),control.surface[1])&&field.surface[0].heat<control.surface[0].heat,
       "weather skipped the uneven tail or advanced a phase more than once per cycle");
  need(field.dirtySurface==ids&&field.surfaceVersion==version+4&&field.surfaceFullRevision()==version&&
       std::none_of(field.weatherBands.begin(),field.weatherBands.end(),[](auto b){return b.end!=0;}),
       "revisiting unacknowledged sparse weather duplicated tiles or forced a bulk upload");
  field.acknowledge();field.step(.1f,clear);
  need(field.dirtySurface==std::vector<uint32_t>{band},"acknowledging weather lost the next change to the same tile");}
 return ok;
}
} // namespace fgcheck
