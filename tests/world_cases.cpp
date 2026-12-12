#include "world.hpp"
#include <ostream>

namespace vf {
namespace {
void plain(World&w,int n=16,Mat m=Mat::Grass,float h=2.f){w.reset(n);w.fillTerrain(std::vector<Tile>(size_t(n)*n,{h,m}));}
bool close(float a,float b){return std::abs(a-b)<.0002f;}
bool effect(const World&w,FxKind k){return std::any_of(w.effects.begin(),w.effects.end(),[=](const Fx& fx){return fx.kind==k;});}
int boxCount(const World&w,int xa,int ya,int za,int xb,int yb,int zb,Mat m){int count=0;for(int y=ya;y<yb;++y)for(int z=za;z<zb;++z)for(int x=xa;x<xb;++x)count+=w.get(x,y,z)==m;return count;}
void panel(World& w,int x,int y,int z,int nx,int nz,Mat mat){
 for(int j=0;j<nz;++j)for(int i=0;i<nx;++i)w.set(x+i,y,z+j,mat);
 w.addShellShape({{(x+nx*.5f)*Pitch,(y+.5f)*Pitch,(z+nz*.5f)*Pitch,0},
                  {nx*.5f*Pitch,0,0,float(mat)},{0,Pitch*.5f,0,0},{0,0,nz*.5f*Pitch,0}});
}
}
#include "pick_surface_cases.inl"
bool testWorld(std::ostream& out){
 bool ok=true;auto check=[&](bool result,const char* name){if(!result){out<<"World: "<<name<<'\n';ok=false;}};
 checkSurfacePicks(out,ok);
 {constexpr int n=16;World w;w.reset(n);std::vector<Tile> t(n*n);const float ridge[]{3.5f,3.56f,4.75f,3.87f};
  for(int z=0;z<n;++z)for(int x=0;x<n;++x)t[x+n*z]={ridge[x%4]+(z%4==1?.125f:0.f),Mat::Sand};
  w.fillTerrain(t);w.freezeSurvey();bool identical=true;
  for(int z=16;z<44;++z)for(int x=16;x<44;++x){
   V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch};int h=int(w.ground(p)*BrickEdge);
   for(int y=0;y<=h;++y){const int d=h-1-y;Mat expected=y==h?Mat::Air:y<2?Mat::Bedrock:d>=13?Mat::Rock:d>8?Mat::Clay:Mat::Sand;
    if(w.get(x,y,z)!=expected||w.get(x+32,y,z)!=expected)identical=false;}
  }
  check(identical,"repeated shallow and steep terrain strata retain sand, clay, rock and bedrock at each original depth");
  int x=26,z=39;V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch};int y=int(w.ground(p)*BrickEdge)-1;
  w.set(x,y,z,Mat::Air);
  auto frozen=w.castSurvey({{p.x,8,p.z},{0,-1,0}},8);
  check(frozen.hit&&std::abs(frozen.point.y-(y+1)*Pitch)<.002f&&w.get(x+32,y,z)==Mat::Sand
        &&w.get(x,y,z)==Mat::Air,"a cut in repeated geology changes neither the other ridge nor the frozen survey");}
 {World w;plain(w,5,Mat::Grass,3.f);
  w.terrainColumn(11,11,2.82f,Mat::Water,4);w.terrainColumn(12,11,2.82f,Mat::Ice,5);
  constexpr int h=23;V2 water{11.5f*Pitch,11.5f*Pitch},ice{12.5f*Pitch,11.5f*Pitch};
  w.freezeSurvey();
  check(w.get(11,h-1,11)==Mat::Water&&w.get(11,h-4,11)==Mat::Water&&w.get(11,h-5,11)==Mat::Rock
        &&w.get(10,h,11)==Mat::Grass,"fine shoreline has the authored water depth and leaves its adjacent bank intact");
  check(w.get(12,h-1,11)==Mat::Ice&&w.get(12,h-2,11)==Mat::Ice&&w.get(12,h-3,11)==Mat::Water&&w.get(12,h-6,11)==Mat::Rock,
        "frozen shore has an editable lid and liquid over a mineral bed");
  w.set(12,h-1,11,Mat::Air);w.set(12,h-2,11,Mat::Air);
  check(w.ground(ice)==(h-2)*Pitch&&std::abs(w.surveyedGround(water)-2.82f)<1.f/1024
        &&w.castSurvey({{ice.x,4,ice.z},{0,-1,0}},3).material==Mat::Ice,"breaching the ice exposes lower water, not the frozen survey");}
 {World w;w.reset(5);for(int y=8;y<16;++y)for(int z=8;z<16;++z)for(int x=8;x<16;++x)w.set(x,y,z,Mat::Brick);
  w.set(24,11,10,Mat::Steel);int d=1+5*(1+5);check(w.directory[d]==uint32_t(Mat::Brick),"filled brick compacts to a uniform directory entry");w.acknowledge();
  for(int x=8;x<16;++x)w.set(x,11,10,Mat::Air);
  check((w.directory[d]&Mixed)!=0&&w.dirtyDir.size()==1&&w.dirtyBrick.size()==1,"opening a tunnel invalidates its directory and payload exactly once");
  auto a=w.cast({{-.25f,11.5f*Pitch,10.5f*Pitch},{2,0,0}},5);check(a.hit&&a.material==Mat::Steel&&close(a.distance,3.25f)&&a.normal.x==-1,"outside ray traverses a fine tunnel and two brick boundaries");
  auto b=w.cast({{3.f,12.5f*Pitch,10.5f*Pitch},{-1,0,0}},3);check(b.hit&&b.material==Mat::Brick&&close(b.point.x,2.f)&&b.normal.x==1,"negative ray enters last occupied cell on exact integer plane");
  check(!w.cast({{.5f,11.5f*Pitch,10.5f*Pitch},{1,0,0}},2.49f).hit,"visibility stops at segment endpoint");
  w.acknowledge();for(int x=8;x<16;++x)w.set(x,11,10,Mat::Brick);w.set(7,11,10,Mat::Wood);w.set(8,11,10,Mat::Air);auto c=w.cast({{1.125f,11.5f*Pitch,10.5f*Pitch},{-1,0,0}},1.f);check(c.hit&&c.material==Mat::Wood&&close(c.distance,.125f),"editing adjacent bricks leaves no stale face or recycled payload");
  w.acknowledge();check(w.dirtyDir.empty()&&w.dirtyBrick.empty(),"GPU acknowledgement retires both update lists");}
 {World w;w.reset(6);int d=1+6*(1+6);
  w.set(8,8,8,Mat::Wood);w.acknowledge();w.set(9,9,9,Mat::Steel);w.set(10,9,9,Mat::Brick);
  check(w.dirtyDir.empty()&&w.dirtyGeometry.size()==1&&w.dirtyGeometry.front()==d,"in-place voxel edits invalidate their spatial caster brick, not the payload slot");
  w.set(16,9,9,Mat::Wood);check(w.dirtyGeometry.size()==2&&w.dirtyGeometry.back()==d+1,"a cross-brick edit invalidates both places");
  w.acknowledge();w.set(16,9,9,Mat::Wood);check(w.dirtyGeometry.empty(),"acknowledged and no-op edits leave the geometry history reusable");}
 {World w;plain(w,5,Mat::Grass);w.acknowledge();w.set(7,15,13,Mat::Air);w.set(8,15,13,Mat::Sand);
  auto left=w.cast({{7.5f*Pitch,4,13.5f*Pitch},{0,-1,0}},3),right=w.cast({{8.5f*Pitch,4,13.5f*Pitch},{0,-1,0}},3);
  check(left.hit&&left.material==Mat::Soil&&close(left.point.y,1.875f)&&right.material==Mat::Sand&&close(right.point.y,2.f)&&w.get(23,15,13)==Mat::Grass,"opposite edits across shared terrain bricks remain local");}
 {int missing[2]{};for(int i=0;i<2;++i){World w;w.reset(8);Mat m=i?Mat::Brick:Mat::Wood;for(int y=12;y<36;++y)for(int z=14;z<34;++z)for(int x=14;x<34;++x)w.set(x,y,z,m);w.impact({3,3,3},{0,0,1},1.15f,Blow::Kinetic,319);missing[i]=boxCount(w,14,12,14,34,36,34,Mat::Air);check(effect(w,i?FxKind::Chips:FxKind::Splinters),"chips and oriented wood splinters use distinct debris");}
  check(missing[0]>missing[1]&&missing[1]>0,"same impulse splits more wood than masonry");}
 {World w;plain(w,14,Mat::Sand,3);V2 p{6.5f,6.5f};w.impact({p.x,3,p.z},{0,-1,0},3.2f,Blow::Blast,1009);float crater=w.ground(p);check(crater<2.4f&&effect(w,FxKind::Dust)&&effect(w,FxKind::Blast),"granular impact cuts a physical crater");w.step(3,{});int rim=boxCount(w,24,24,24,80,30,80,Mat::Sand);check(rim>0,"displaced sand lands above the old surface outside the excavation");}
 {World w;plain(w,10,Mat::Rock);for(int y=16;y<28;++y)w.set(39,y,40,Mat::Wood);for(int x=35;x<44;++x)for(int z=39;z<42;++z)w.set(x,28,z,Mat::Brick);
  for(int y=16;y<28;++y)w.set(39,y,40,Mat::Air);
  w.step(.2f,{});auto n=w.cast({{36.5f*Pitch,5,40.5f*Pitch},{0,-1,0}},4);
  check(n.hit&&n.material==Mat::Brick&&n.point.y<29*Pitch&&n.point.y>2.75f,"detached panel remains ray-visible in flight after the last support is cut");
  w.step(1.7f,{});check(!boxCount(w,33,28,36,47,31,45,Mat::Brick)&&boxCount(w,30,16,34,51,28,49,Mat::Rubble)>0,"detached section leaves independently editable solid rubble");}
 for(int level:{28,16}){
  World w;plain(w,6,Mat::Rock);
  auto post=[&](int x,int top,Mat m){for(int y=16;y<top;++y)w.set(x,y,24,m);};
  post(22,level+1,Mat::Wood); // a second support for the left brick only
  for(int x:{23,25}){post(x,level,Mat::Wood);w.set(x,level,24,Mat::Brick);}
  post(24,level+2,Mat::Wood);w.set(24,level+2,24,Mat::Glass);
  post(24,level+2,Mat::Air);w.step(.2f,{});
  check(w.get(24,level,24)==Mat::Glass&&w.get(23,level,24)==Mat::Brick&&w.get(25,level,24)==Mat::Brick,
        "the falling pane passes between two independently supported bricks");
  for(int x:{23,25}){post(x,level,Mat::Air);w.set(x,15,24,Mat::Air);}
  w.step(1.f,{});
  check(w.get(23,level,24)==Mat::Brick,"a passing fragment does not hide the surviving side support");
  check(w.get(25,level,24)==Mat::Air&&w.get(25,15,24)==Mat::Rubble,
        level==16?"a pane about to shatter on the bed cannot anchor a neighbor":"a passing pane cannot hold up a detached brick");
 }
 {World w;plain(w,6,Mat::Rock);
  for(int y=16;y<28;++y)w.set(24,y,24,Mat::Wood);
  for(int x=23;x<=25;++x)for(int z=23;z<=25;++z)w.set(x,28,z,Mat::Concrete);
  for(int y=16;y<=31;++y)w.set(27,y,24,Mat::Wood);
  for(int x=25;x<27;++x)w.set(x,31,24,Mat::Wood);
  w.set(24,31,24,Mat::Brick);w.set(25,31,24,Mat::Air);w.step(.2f,{});
  check(w.get(24,29,24)==Mat::Brick&&w.get(24,28,24)==Mat::Concrete,"a falling brick reaches the center of the supported slab");
  for(int y=16;y<28;++y)w.set(24,y,24,Mat::Air);
  w.step(1.5f,{});
  check(w.get(24,28,24)==Mat::Air&&w.get(24,29,24)==Mat::Air&&boxCount(w,23,16,23,26,18,26,Mat::Rubble)==10,
        "a slab released at vertical contact carries all its debris down without leaving a floating grain");}
 {World w;plain(w,12);V2 center{6,6};check(w.canPlace(Build::Barracks,center,.52f)&&!w.canPlace(Build::HQ,{.4f,.4f},.52f),"rotated footprint fits only inside the map");auto s=w.stamp(Build::Barracks,center,.52f,1);check(s.solids>0&&close(w.integrity(s),1.f)&&!w.canPlace(Build::Mine,center,0),"construction fabric blocks overlapping placement");
  int x=(s.x0+s.x1)/2,z=(s.z0+s.z1)/2,y=int(std::round(w.height({(x+.5f)*Pitch,(z+.5f)*Pitch})/Pitch))-1;
  V3 roofCell{(x+.5f)*Pitch,(y+.5f)*Pitch,(z+.5f)*Pitch};
  V3 corner{(s.x0+.5f)*Pitch,2.8f,(s.z0+.5f)*Pitch};
  check(w.belongs(s,roofCell)&&!w.belongs(s,corner),"picking a rotated building accepts roof fabric but not its empty bounding-box corner");
  Mat roof=w.get(x,y,z);w.set(x,y,z,Mat::Air);float damaged=w.integrity(s);
  check(damaged<1.f&&std::abs(damaged-(1.f-1.f/s.solids))<.1f/s.solids,"removing one roof voxel debits exactly its own fabric");
  w.set(x,y,z,roof);check(w.integrity(s)==damaged&&!w.belongs(s,roofCell),"unowned replacement material is neither healed fabric nor a building hit");w.ruin(s);check(w.integrity(s)==0&&w.get(x,y,z)==roof,"ruin preserves geometry not owned by the building");}
 {World w;plain(w,6);auto old=w.stamp(Build::Mine,{3,3},0,0);
  for(int y=old.y0;y<old.y1;++y)for(int z=old.z0;z<old.z1;++z)for(int x=old.x0;x<old.x1;++x)w.set(x,y,z,Mat::Air);
  auto rebuilt=w.stamp(Build::Mine,{3,3},0,0);V3 casing{3.0625f,2.0625f,3.0625f};w.ruin(old);
  check(w.integrity(old)==0&&w.integrity(rebuilt)==1&&!w.belongs(old,casing)&&w.belongs(rebuilt,casing),"same-site replacement belongs only to the new fabrication");
  plain(w,6);auto fresh=w.stamp(Build::Mine,{3,3},0,0);
  check(!w.belongs(old,casing)&&w.belongs(fresh,casing),"reset invalidates even a matching construction slot and footprint");}
 {World w;plain(w,14);w.prop(Prop::Apartment,{7,7},0,311);
  auto through=w.cast({{7,2.8f,11},{0,0,-1}},7);check(through.hit&&through.point.z<4.7f&&through.point.z>4.1f,"an apartment ray enters the real doorway and reaches the back wall");
  auto floor=w.cast({{7,4.4f,7},{0,-1,0}},2);check(floor.hit&&floor.material==Mat::Concrete&&floor.point.y>3.35f,"intermediate storey is a physical floor, not a facade texture");}
 {World w;plain(w,8,Mat::Soil);V2 p{4.5f,4.5f};for(auto&s:w.surface)s.wet=.92f;w.track(p,0,true);float right=w.ground({4.81f,4.5f});auto track=w.conditions(p);check(right<2&&close(w.ground(p),2.f)&&track.track>.1f&&close(track.trackZ,1.f),"wet vehicle tread leaves two physical grooves along heading, not a flattened disk");w.track(p,Pi*.5f,true);w.step(8,{});check(w.conditions(p).track>.1f&&w.conditions(p).trackX>.95f&&w.get(38,14,36)==Mat::Clay,"mud exposure and rut direction persist after the vehicle passes");}
 {World w;plain(w,6,Mat::Soil);V2 p{2.5f,2.5f};for(auto&s:w.surface)s.heat=-8;w.surface[2+2*w.size].heat=72;Atmos air;air.weather=Weather::Snow;air.temperature=-8;air.intensity=1;w.step(6,air);check(w.conditions(p).snow<.02f&&w.conditions({3.5f,2.5f}).snow>.15f,"snow settles on cold surfaces, not the heated patch");w.step(44,air);check(w.conditions(p).heat<0&&w.conditions(p).snow>.08f,"once the patch cools snow can accumulate there");float before=w.conditions(p).snow;air.temperature=21;air.weather=Weather::Clear;w.step(12,air);check(w.conditions(p).snow<before&&w.conditions(p).wet>0,"thaw converts snow cover to moisture");}
 {World w;plain(w,6,Mat::Soil);int z=2;for(int x=1;x<=3;++x)for(int dx=0;dx<8;++dx)for(int dz=0;dz<8;++dz)for(int y=16;y<28;++y)w.set(8*x+dx,y,8*z+dz,Mat::Wood);V2 wet{1.5f,2.5f};w.surface[1+z*w.size].wet=.98f;w.ignite(wet,1);check(w.conditions(wet).fire==0,"saturated wood rejects ignition");w.ignite({2.5f,2.5f},1);Atmos dry;dry.wind={3,0};bool spread=false;for(int j=0;j<80&&!spread;++j){w.step(.1f,dry);spread=w.conditions({3.5f,2.5f}).fire>.01f;}check(spread&&w.conditions(wet).fire==0&&effect(w,FxKind::Flame),"fire consumes real fuel and spreads downwind to dry rather than saturated wood");Atmos rain=dry;rain.weather=Weather::Rain;rain.intensity=1;w.step(8,rain);check(!w.conditions({2.5f,2.5f}).fire&&w.conditions({2.5f,2.5f}).wet>.34f&&boxCount(w,16,16,16,24,28,24,Mat::Wood)<768,"sustained rain quenches a visibly consumed fuel bed");}
 {World w;plain(w,8);V2 p{4.5f,4.5f};for(int z=33;z<40;++z)for(int x=33;x<40;++x)w.set(x,32,z,Mat::Steel);check(w.passable(p,true)&&!w.canPlace(Build::Mine,p,0),"headroom under an overhang is navigable, but the site is occupied");for(int y=16;y<31;++y)w.set(36,y,36,Mat::Brick);check(!w.passable(p,false)&&!w.passable(p,true),"fine center pillar obstructs both body sizes");}
 {World w;plain(w,8,Mat::Soil);V2 p{4.5f,4.5f};
  // Supported canopy with clear space beneath it and heavy debris above it.
  for(int y=16;y<32;++y)w.set(30,y,36,Mat::Brick);
  for(int z=31;z<=41;++z)for(int x=30;x<=41;++x){w.set(x,32,z,Mat::Steel);w.set(x,33,z,Mat::Rubble);w.set(x,34,z,Mat::Soil);}
  check(close(w.height(p),35*Pitch)&&close(w.ground(p),2)&&w.passable(p,true),"roof load remains overhead without lifting or obstructing a sheltered vehicle");
  w.set(36,16,36,Mat::Rubble);check(close(w.ground(p),17*Pitch),"rubble on the actual terrain raises the floor under the same roof");}
 {World w;plain(w,8);V2 p{3.5f,3.5f};auto& snow=w.surface[3+3*w.size];snow.snow=.38f;snow.heat=-4;
  w.impact({p.x,11,p.z},{0,-1,0},2.f,Blow::Incendiary,51);w.impact({p.x,13,p.z},{0,-1,0},3.f,Blow::Blast,52);
  check(snow.heat==-4&&snow.snow==.38f&&!snow.fire&&!snow.scuff,"high airbursts leave distant snow and dry fuel untouched");
  w.impact({p.x,2.15f,p.z},{0,-1,0},1.f,Blow::Incendiary,53);
  check(snow.heat>-4&&snow.snow<.38f&&snow.fire>0&&!w.conditions({6.5f,3.5f}).fire,"a low burst couples only to nearby exposed surfaces");}
 {World w;plain(w,6,Mat::Soil);V2 p{2.5f,2.5f};w.set(18,7,18,Mat::Wood);w.ignite(p,1);
  check(!w.conditions(p).fire,"a sealed combustible inclusion cannot ignite through its soil cover");
  w.set(20,15,20,Mat::Grass);w.ignite(p,1);check(w.conditions(p).fire>0,"exposing a blade of grass makes surface ignition possible");
  w.step(.3f,{});check(!w.conditions(p).fire&&w.get(20,15,20)==Mat::Soil&&w.get(18,7,18)==Mat::Wood,"surface fire exhausts its exposed fuel without mining buried wood");}
 {World w;plain(w,12);V2 center{6,6};auto h=w.stamp(Build::HQ,center,0,0);
  for(int z=41;z<=54;++z)for(int x=41;x<=54;++x)for(int y=16;y<h.y1;++y)w.set(x,y,z,Mat::Air);
  V3 fragment{7.5625f,0,6.0625f};fragment.y=w.height(xz(fragment))-.5f*Pitch;float before=w.integrity(h);
  check(!w.canPlace(Build::Mine,center,0),"an active construction still reserves a cleared part of its footprint");
  w.retire(h);w.retire(h);
  check(w.canPlace(Build::Mine,center,0)&&w.belongs(h,fragment)&&w.integrity(h)==before,"retiring frees the cleared site while retaining ownership of the surviving roof");
  w.set(int(fragment.x*8),int(fragment.y*8),int(fragment.z*8),Mat::Air);
  check(!w.belongs(h,fragment)&&w.integrity(h)<before,"retired remains are still physically destructible");}
 {World w;plain(w,10);V2 p{4.5f,4.5f};int cx=36,cz=36;auto trap=w.stamp(Build::TankTrap,p,0,1);
  check(w.passable(p,false)&&!w.passable(p,true),"infantry slips through an intact trap that obstructs heavy traffic");
  for(int y=21;y<26;++y)w.set(cx,y,cz,Mat::Brick);check(!w.passable(p,false),"unowned masonry inside the trap is still a wall");
  for(int y=21;y<26;++y)w.set(cx,y,cz,Mat::Air);
  auto clearWidth=[&](int radius){for(int z=trap.z0;z<trap.z1;++z)for(int x=cx-radius;x<cx+radius;++x)for(int y=trap.y0;y<trap.y1;++y)
   if(w.belongs(trap,{(x+.5f)*Pitch,(y+.5f)*Pitch,(z+.5f)*Pitch}))w.set(x,y,z,Mat::Air);};
  clearWidth(1);check(!w.passable(p,true),"a slit narrower than a tracked body does not clear the obstacle");
  clearWidth(4);check(w.integrity(trap)>0&&w.passable(p,true),"a full body-width breach admits armor without deleting distant trap fabric");
  for(int y=8;y<16;++y)w.set(cx,y,cz,Mat::Air);
  check(!w.passable(p,false),"a steep hole at a trap site still obstructs infantry");}
 {World w;constexpr int n=6;w.reset(n);std::vector<Tile> tiles(n*n);
  for(int z=0;z<n;++z)for(int x=0;x<n;++x)tiles[x+n*z]={2.f+x*.0625f,Mat::Grass};
  w.fillTerrain(tiles);constexpr int z=20,x=19,index=x+z*(n*8),tile=2+2*n;
  const uint32_t initial=w.landSkin[index],next=w.landSkin[index+1];
  check((initial&65535u)==2172&&(next&65535u)==2180&&skinMaterial(initial)==Mat::Grass&&w.get(x,16,z)==Mat::Grass&&w.get(x+1,16,z)==Mat::Grass,"a shallow slope retains distinct sub-pitch heights over identical physical steps");
  w.acknowledge();w.set(x,16,z,Mat::Clay);
  check(w.landSkin[index]==((initial&0xff80ffffu)|(uint32_t(Mat::Clay)<<16))&&w.dirtySkinTiles.size()==1&&w.dirtySkinTiles[0]==tile,"changing a surface coat invalidates the tile without shifting its skin");
  w.set(x,16,z,Mat::Air);w.set(x+1,16,z,Mat::Air);
  check((w.landSkin[index]&65535u)==(initial&65535u)-128&&skinMaterial(w.landSkin[index])==Mat::Soil&&w.dirtySkinTiles.size()==1,"multiple edits in one tile reveal the underlying coat and retain the slope residual");
  w.acknowledge();w.set(x,24,z,Mat::Steel);check(w.dirtySkinTiles.empty(),"an edit isolated above the terrain does not invalidate the skin");
  for(int y=15;y>=0;--y)w.set(x,y,z,Mat::Air);
  check((w.landSkin[index]&0x00ffffffu)==0&&w.dirtySkinTiles.size()==1,"a column with no terrain leaves no phantom skin beneath an elevated prop");
  for(int y=15;y>=0;--y)w.set(x,y,z,y?Mat::Soil:Mat::Bedrock);
  check((w.landSkin[index]&65535u)==(initial&65535u)-128,"backfilling an excavated column recovers its original fractional offset");}
 {World w;plain(w,8,Mat::Grass,2.03515625f);for(auto&s:w.surface)s.wet=.9f;w.acknowledge();
  constexpr int width=64,tile=4+4*8,tread=38+36*width,center=36+36*width;
  w.track({4.5f,4.5f},0,true);
  int pressed=int(w.landSkin[tread]&65535u);check(pressed<2084&&pressed>2084-128&&skinMaterial(w.landSkin[tread])==Mat::Clay&&w.dirtySkinTiles.size()==1&&w.dirtySkinTiles[0]==tile,"both wet treads carve a sub-pitch groove and share one tile upload");
  w.acknowledge();w.impact({4.5f,2,4.5f},{0,-1,0},2.5f,Blow::Blast,635);
  int encoded=int(w.landSkin[center]&65535u);check(encoded<2084&&std::abs(encoded-int(w.ground({4.5f,4.5f})*1024))<=64&&std::count(w.dirtySkinTiles.begin(),w.dirtySkinTiles.end(),tile)==1,"the crater residual stays within half a course of the excavated matter");}
 {World w;plain(w,6,Mat::Grass,2.03125f);w.set(9,27,12,Mat::Wood);
  Ray ray{{0,27.5f*Pitch,12.5f*Pitch},{1,0,0}};V2 p{9.5f*Pitch,12.5f*Pitch};int index=9+12*48;
  w.surface[5].snow=.72f;
  w.freezeSurvey();w.set(9,27,12,Mat::Air);w.set(21,27,12,Mat::Steel);w.set(9,15,12,Mat::Air);
  w.surface[5].snow=.08f;w.freezeSurvey();
  check(w.surveySnow.size()==w.surface.size()&&close(w.surveySnow[5],.72f)&&w.surveySnow[4]==0,"fog keeps original drifts after visible snow melts");
  auto live=w.cast(ray,5),survey=w.castSurvey(ray,5);
  check(live.hit&&survey.hit&&live.material==Mat::Steel&&survey.material==Mat::Wood&&close(live.distance,21*Pitch)&&close(survey.distance,9*Pitch),"live and surveyed rays retain independent hits across payload detachment and reuse");
  check(close(w.surveyedGround(p),2.03125f)&&skinMaterial(w.surveySkin[index])==Mat::Grass&&skinMaterial(w.landSkin[index])==Mat::Soil,"surveyed ground and coating do not follow live excavation");
  plain(w,5,Mat::Sand,1.5f);check(!w.castSurvey(ray,5).hit&&close(w.surveyedGround(p),1.5f)&&w.surveyDirectory.empty()&&w.surveySkin.empty()&&w.surveySnow.empty()&&w.dirtySkinTiles.empty(),"a new generation discards the previous survey and pending skin uploads");
  w.set(11,27,12,Mat::Brick);check(w.castSurvey(ray,5).material==Mat::Brick,"before a survey is taken ray queries use the current world");}
 for(float h:{2.f,float(WorldHeight)}){
  World w;plain(w,6,Mat::Grass,h);int top=int(h*8),cut=top-8,z=19,x=17;V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch};
  auto before=w.landSkin[x+48*z];w.acknowledge();for(int j=0;j<20;++j)w.set(j,cut,z,Mat::Air);
  w.step(.2f,{});auto above=w.cast({{p.x,h+1,p.z},{0,-1,0}},2);
  auto through=w.cast({{-.5f,(cut+.5f)*Pitch,p.z},{1,0,0}},4);
  auto ceilingHit=w.cast({{p.x,(cut+.5f)*Pitch,p.z},{0,1,0}},.5f);
  check(w.landSkin[x+48*z]==before&&w.dirtySkinTiles.empty()&&close(w.ground(p),h)&&w.passable(p,true)&&above.material==Mat::Grass&&close(above.point.y,h),"a laterally supported natural cap retains its walking height and coat when excavated from below");
  check(through.hit&&close(through.cellCenter.x,20.5f*Pitch)&&ceilingHit.hit&&close(ceilingHit.point.y,(cut+1)*Pitch)&&ceilingHit.normal.y==-1,"the same intact cap has a real side-accessible cavity and underside");
 }
 {World w;plain(w,6);int x=18,z=18;V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch};
  for(int y=8;y<15;++y)w.set(x,y,z,Mat::Air);w.set(x,10,z,Mat::Steel);w.set(x,11,z,Mat::Rubble);
  w.set(x,15,z,Mat::Air);check(close(w.ground(p),1.f)&&close(w.height(p),1.5f),"removing the last natural cap does not promote an artificial roof rebuilt below the original grade");}
 {World w;w.reset(4);w.set(15,15,15,Mat::Wood);w.freezeSurvey();w.set(15,15,15,Mat::Air);w.set(7,7,7,Mat::Brick);
  Ray diag{{3,3,3},{-1,-1,-1}};auto a=w.castSurvey(diag,8),b=w.cast(diag,8);
  auto center=[](const Hit& hit,int cell){float v=(cell+.5f)*Pitch;return hit.hit&&close(hit.cellCenter.x,v)&&close(hit.cellCenter.y,v)&&close(hit.cellCenter.z,v);};
  check(center(a,15)&&center(b,7)&&a.material==Mat::Wood&&b.material==Mat::Brick,"negative diagonal corner contacts identify the selected fine cell on all axes in both scenes");
  check(center(w.cast({{.98f,.93f,.91f},{0,1,0}},1),7),"an origin inside a solid reports its cell center rather than its origin");}
 {World w;w.reset(4);for(int y=8;y<16;++y)for(int z=8;z<16;++z)for(int x=8;x<16;++x)w.set(x,y,z,Mat::Leaf);
  panel(w,8,7,9,5,5,Mat::Steel);Ray gap{{10*Pitch,2.5f,11*Pitch},{0,-1,0}};Atmos wind;
  auto rigid=w.cast(gap,3),view=w.castView(gap,3,false,wind,Biome::Forest,1);
  check(rigid.material==Mat::Leaf&&close(rigid.point.y,2)&&view.material==Mat::Steel&&close(view.point.y,1),"an opening through a uniform leaf brick selects the solid behind it without changing projectile contact");}
 {World w;w.reset(3);panel(w,8,8,8,3,3,Mat::Steel);w.set(9,12,9,Mat::Leaf);w.freezeSurvey();
  Atmos air;air.wind={1.4f,-.8f};Ray cursor{{1.18f,2.f,1.21f},{0,-1,0}};
  auto oak=w.castView(cursor,2,false,air,Biome::Forest,0);
  auto pine=w.castView(cursor,2,true,air,Biome::Tundra,0);
  auto moved=w.castView(cursor,2,false,air,Biome::Forest,2);
  // For this ray, h = world Y - 1.57460291 on the positive wing gives
  // 5818.24374 h² - 68.88012 h + .03522848 = 0. The higher root is visible.
  check(oak.material==Mat::Leaf&&close(oak.point.y,1.585906f)&&close(oak.normal.y,.720507f)&&close(len(oak.normal),1),"broadleaf picks use the pointed leaf surface and midrib gradient rather than the box face");
  check(pine.material==Mat::Leaf&&close(pine.point.y,1.57724f)&&moved.material==Mat::Steel,"presentation biome and wind phase change which surface is under the cursor");
  panel(w,9,12,9,1,1,Mat::Succulent);
  auto stem=w.castView(cursor,2,false,air,Biome::Forest,2);
  check(stem.material==Mat::Succulent&&close(stem.point.y,13*Pitch)&&w.castView(cursor,2,true,air,Biome::Forest,2).material==Mat::Steel&&w.castSurvey(cursor,2).material==Mat::Leaf,"a solid trunk edit affects only the live view while a surveyed foliage gap stays open");
  w.ignite({1.18f,1.21f},1);w.impact(stem.cellCenter,{0,-1,0},1,Blow::Kinetic,791);
  check(w.conditions({1.18f,1.21f}).fire>0&&std::any_of(w.effects.begin(),w.effects.end(),[](const Fx& fx){return fx.material==Mat::Succulent&&fx.kind==FxKind::Splinters;}),"exposed dry cactus accepts ignition and sheds fibrous debris rather than masonry chips");}
 {World w;plain(w,8,Mat::Grass,2.03125f);int x=36,z=36,i=x+64*z;uint32_t before=w.landSkin[i];
  w.acknowledge();w.setColumnFrame(x,z,193);w.setColumnFrame(x+1,z,27);w.setColumnFrame(x,z,193);
  check(w.landSkin[i]==(before|(193u<<24))&&w.dirtySkinTiles.size()==1&&w.dirtySkinTiles[0]==36,"author yaw changes only the frame byte and shares one upload for adjacent columns");
  w.freezeSurvey();w.acknowledge();w.setColumnFrame(x,z,193);check(w.dirtySkinTiles.empty(),"reapplying the same frame does not invalidate the tile");
  w.impact({4.5f,2,4.5f},{0,-1,0},2.2f,Blow::Blast,880);
  uint32_t crater=w.landSkin[i];check((crater>>24)==193&&(crater&65535u)<(before&65535u)&&skinMaterial(crater)!=Mat::Grass,"excavation changes height and coating independently of the architecture frame");
  w.setColumnFrame(x,z,255);
  check((w.landSkin[i]&0x00ffffffu)==(crater&0x00ffffffu)&&(w.landSkin[i]>>24)==255&&w.surveySkin[i]==(before|(193u<<24)),"the live frame can be reauthored without altering either the crater or the survey");
  for(int y=15;y>=0;--y)w.set(x,y,z,Mat::Air);check(w.landSkin[i]==0xff000000u,"frame metadata survives even where ground has been removed entirely");}
 {for(auto finish:{Mat::Plaster,Mat::RoofSheet,Mat::TileRoof}){
   World w;plain(w,8,Mat::Soil);for(int z=24;z<=40;++z)for(int x=24;x<=40;++x)w.set(x,28,z,finish);
   V2 p{32.5f*Pitch,32.5f*Pitch};Ray ray{{p.x,5,p.z},{0,-1,0}};
   check(w.cast(ray,5).material==finish&&close(w.ground(p),2),"architectural surfacing is occupied geometry, not elevated landscape");
   w.impact({p.x,28.5f*Pitch,p.z},{0,-1,0},1.25f,Blow::Kinetic,829);
   check(w.cast(ray,5).material==Mat::Soil,"a strike opens a real hole through the finish");
   FxKind fx=finish==Mat::RoofSheet?FxKind::Sparks:finish==Mat::TileRoof?FxKind::Chips:FxKind::Dust;
   check(effect(w,fx),"sheet, fired tiles and plaster produce metal sparks, chips and mineral powder respectively");
   if(finish==Mat::RoofSheet)check(boxCount(w,24,27,24,41,28,41,Mat::RoofSheet)>0,"the cladding lip folds around intact metal outside the puncture");
  }}
 {World w;w.reset(9);
  ShellShape shape{{4.f,4.5f,4.f,0},{1.05f,0,1.05f,float(Mat::Brick)},{.18f,.40f,0,0},{-1.05f,0,1.05f,0}};
  auto contains=[&](int x,int y,int z,uint32_t index){for(auto link=w.shellHeads[x+9*(z+9*y)];link;link=w.shellLinks[link-1][1])if(w.shellLinks[link-1][0]==index)return true;return false;};
  w.addShellShape(shape);w.set(32,36,32,Mat::Brick);w.set(20,36,20,Mat::Brick);w.freezeSurvey();w.acknowledge();
  shape.centerKind[3]=1;shape.axisYSurvey[0]=0;w.addShellShape(shape);
  check(contains(1,4,4,0)&&!contains(1,4,4,1)&&contains(2,4,4,0)&&contains(2,4,4,1),"sheared boxes and rounded shells use their own conservative spatial bounds");
  check(w.shellShapes[0].axisYSurvey[3]==1&&w.shellShapes[1].axisYSurvey[3]==0&&w.shellShapes[0].axisYSurvey[0]==.18f&&w.shellShapes[0].axisZ[0]==-1.05f,"authored orientation survives the survey and later primitives remain live-only");
  ShellShape capsule{{4.f,4.18f,4.f,2},{0,0,.11f,float(Mat::Steel)},{1.7f,0,0,1},{0,.11f,0,0}};
  w.addShellShape(capsule);uint32_t middle=4+9*(4+9*4);
  check(contains(2,3,4,2)&&contains(5,4,4,2)&&!contains(4,2,4,2)&&std::count(w.dirtyShellHeads.begin(),w.dirtyShellHeads.end(),middle)==1,"capsule padding reaches the next brick and overlapping additions require one head upload");
  check(w.dirtyGeometry.size()==1&&w.dirtyGeometry.front()==middle,"adding a supported analytic ellipsoid invalidates its surviving source brick, not halo bins, empty steel or same-material cells outside the hull");
  Ray r{{32.5f*Pitch,6,32.5f*Pitch},{0,-1,0}};w.set(32,36,32,Mat::Air);
  check(!w.cast(r,4).hit&&w.castSurvey(r,4).material==Mat::Brick,"removing a shell's last occupied contact opens a live breach without erasing the original survey");
  w.reset(4);check(w.shellShapes.empty()&&w.shellLinks.empty()&&w.dirtyShellHeads.empty()&&std::all_of(w.shellHeads.begin(),w.shellHeads.end(),[](uint32_t h){return h==0;}),"reset discards the previous map's surfaces and links");}
 {World w;w.reset(7);V3 c{3.45f,2.62f,3.21f},X{.29f,.04f,.18f},Y{0,.45f,0},Z{-.22f,0,.35f};
  float det=dot(X,cross(Y,Z));V3 dx=cross(Y,Z)*(1/det),dy=cross(Z,X)*(1/det),dz=cross(X,Y)*(1/det);
  for(int z=19;z<33;++z)for(int y=15;y<28;++y)for(int x=21;x<34;++x){
   V3 d={(x+.5f)*Pitch-c.x,(y+.5f)*Pitch-c.y,(z+.5f)*Pitch-c.z};
   float px=dot(d,dx),py=dot(d,dy),pz=dot(d,dz);
   if(std::abs(px)<=1 && py*py+pz*pz<=1)w.set(x,y,z,Mat::Steel);
  }
  w.addShellShape({{c.x,c.y,c.z,4},{X.x,X.y,X.z,float(Mat::Steel)},{Y.x,Y.y,Y.z,0},{Z.x,Z.y,Z.z,0}});
  w.freezeSurvey();
  auto shoot=[&](V3 point,V3 out,bool survey=false){out=norm(out);return w.castView({point+out*.65f,out*(-1)},1.2f,survey,{},Biome::City,0);};
  for(float side:{-1.f,1.f}){
   V3 face=c+X*side+Y*.3f-Z*.2f;auto h=shoot(face,X*side);
   check(h.material==Mat::Steel&&len(h.point-face)<.0002f&&dot(h.normal,norm(dx)*side)>.999f,"a sheared wheel disc has a planar cap even away from its axle");
  }
  V3 radial=Y*.6f+Z*.8f,wall=c+X*.22f+radial;auto side=shoot(wall,radial);
  check(side.material==Mat::Steel&&len(side.point-wall)<.0002f&&dot(side.normal,norm(dy*.6f+dz*.8f))>.999f,"elliptical rim has the barrel normal, not a box face");
  check(!shoot(c+X+Y*.97f+Z*.97f,X).hit,"square corner outside the rim is open to an axial ray");
  for(int z=19;z<33;++z)for(int y=15;y<28;++y)for(int x=21;x<34;++x)w.set(x,y,z,Mat::Air);
  auto lost=shoot(wall,radial),known=shoot(wall,radial,true);
  check(!lost.hit&&known.material==Mat::Steel&&len(known.point-wall)<.0002f,"removed rim backing vanishes from live contact, not the civilian survey");}
 {World w;w.reset(5);float y=20.5f*Pitch;
  for(int x=18;x<21;++x)for(int z=17;z<23;++z)for(int j=17;j<23;++j)if((z-20)*(z-20)+(j-20)*(j-20)<=9)w.set(x,j,z,Mat::Steel);
  w.addShellShape({{2.5f,y,y,4},{.1875f,0,0,float(Mat::Steel)},{0,.375f,0,0},{0,0,.375f,0}});
  auto h=w.castView({{3.5f,y,y},{-1,0,0}},2,false,{},Biome::City,0);
  check(h.material==Mat::Steel&&close(h.point.x,2.6875f)&&h.normal.x>.999f,"a wheel cap exactly on the excluded row of cell centers still has a supported closed face");}
 {World w;w.reset(5);
  w.stampBackedPanel({{2,2.5f,2.5f,ShellShape::backedBox({.125f,1,1})},
                      {-.0625f,0,0,float(Mat::Wood)},{0,.25f,0,0},{0,0,.5f,0}});
  Ray gap{{1.9375f,2.5f,1.5f},{0,0,1}},face{{1.5f,2.5f,2.5f},{1,0,0}};
  auto wood=w.castView(face,1,false,{},Biome::City,0);
  check(w.get(15,20,20)==Mat::Air&&w.get(16,20,20)==Mat::Wood&&
        !w.castView(gap,2,false,{},Biome::City,0).hit&&wood.material==Mat::Wood&&close(wood.point.x,1.9921875f),
        "a mirrored pressing keeps its real support and has no loose wood beside the visible edge");}
 {World w;w.reset(5);const float h=2.5f;
  for(int z=13;z<27;++z)for(int x=13;x<27;++x)for(int y=19;y<=20;++y)w.set(x,y,z,Mat::RoofSheet);
  w.addShellShape({{2.5f,h,2.5f,ShellShape::backedBox({1,.1875f,1})},{.875f,0,0,float(Mat::RoofSheet)},{0,.125f,0,0},{0,0,.875f,0}});
  w.freezeSurvey();Ray down{{2.48f,4,2.48f},{0,-1,0}},up{{2.48f,1,2.48f},{0,1,0}};
  auto sight=[&](Ray r,bool surveyed=false){return w.castView(r,4,surveyed,{},Biome::City,0);};
  auto upper=sight(down),lower=sight(up);
  check(upper.material==Mat::RoofSheet&&lower.material==Mat::RoofSheet&&close(upper.point.y,h+.0234375f)&&
        close(lower.point.y,h-.0234375f)&&!sight({{1,h-.065f,2.48f},{1,0,0}}).hit,
        "roof skin thinner than a voxel has an open view under the hem even when no voxel center is inside the sheet");
  for(int z=17;z<=22;++z)for(int x=17;x<=22;++x)for(int y=19;y<=20;++y)w.set(x,y,z,Mat::Air);
  check(!sight(down).hit&&!sight({{2.48f,2.435f,2.48f},{1,0,0}}).hit&&close(sight(down,true).point.y,upper.point.y)&&sight({{3.09f,4,2.48f},{0,-1,0}}).material==Mat::RoofSheet,
        "cutting sheet backing opens only the live breach without losing the surviving outer lip");}
 {World w;plain(w,7,Mat::Soil);
  for(int z=16;z<32;++z)for(int x=16;x<32;++x)for(int y=16;y<32;++y)if(x==16||x==31||z==16||z==31||y==31)w.set(x,y,z,Mat::Steel);
  for(int y=16;y<31;++y)w.set(23,y,23,Mat::Wood);V2 p{23.5f*Pitch,23.5f*Pitch};w.ignite(p,1);
  check(!w.conditions(p).fire,"a post with only a sealed pocket of air cannot start a surface fire");
  for(int z=17;z<31;++z)for(int y=16;y<31;++y)w.set(16,y,z,Mat::Air);
  w.ignite(p,1);w.step(.2f,{});check(w.conditions(p).fire>0&&boxCount(w,23,16,23,24,31,24,Mat::Wood)<15,"opening the side ventilates sheltered fuel without removing its broad metal roof");}
 {World w;plain(w,10);auto wire=w.stamp(Build::Wire,{5,5},0,0);int x=-1,z=-1,y=wire.y1-1;
  for(int iz=wire.z0;iz<wire.z1&&x<0;++iz)for(int ix=wire.x0;ix<wire.x1;++ix)if(w.belongs(wire,{(ix+.5f)*Pitch,(y+.5f)*Pitch,(iz+.5f)*Pitch})){x=ix;z=iz;break;}
  if(x<0){check(false,"wire has an owned post or strand");}else{
   V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch};int floor=std::min(16,y-5);
   for(int iz=z-5;iz<=z+5;++iz)for(int ix=x-5;ix<=x+5;++ix)for(int iy=floor;iy<16;++iy)w.set(ix,iy,iz,Mat::Air);
   float integrity=w.integrity(wire);check(!w.passable(p,true)&&w.passable(p,true,true)&&w.integrity(wire)==integrity,"a proposed tracked stride can ignore an active wire obstacle without cutting it");
   int block=y+1;w.set(x,block,z,Mat::Brick);check(!w.passable(p,true,true),"the same stride cannot ignore unrelated solid contact beside the wire");
   w.set(x,block,z,Mat::Air);w.retire(wire);
   check(!w.passable(p,true)&&w.passable(p,true,true)&&w.wireContact(p,p,.12f,false)&&w.integrity(wire)==integrity,
         "a surviving strand obstructs ordinary movement and is still crushable after its command slot is retired");
  }}
 {World w;w.reset(6);auto paint=[&](int z0,int z1,float start){
   for(int z=z0;z<z1;++z)for(int y=12;y<20;++y)for(int x=16;x<18;++x)w.set(x,y,z,Mat::Brick);
   w.addShellShape({{start+.125f,2,(z0+z1)*Pitch*.5f,0},{.125f,0,0,float(Mat::Brick)},{0,.5f,0,0},{0,0,(z1-z0)*Pitch*.5f,0}});
  };
  paint(12,28,2);uint32_t oldBirth=World::shellBirth(w.shellShapes.back());
  // Force a shared pre-survey loss payload in the very brick edited below.
  w.set(17,19,19,Mat::Air);w.set(17,19,19,Mat::Brick);w.freezeSurvey();w.acknowledge();
  for(int z=12;z<20;++z)for(int y=12;y<20;++y)for(int x=16;x<18;++x)w.set(x,y,z,Mat::Air);
  paint(12,20,2.04f);
  auto face=[&](float z,bool survey){return w.castView({{1,2.0625f,z},{1,0,0}},2,survey,{},Biome::Village,0);};
  auto rebuild=face(16.5f*Pitch,false),intact=face(24.5f*Pitch,false),frozen=face(16.5f*Pitch,true);
  check(w.shellCutoff(17,19,19,true)==oldBirth&&!w.shellCutoff(16,16,16,true)&&w.shellCutoff(16,16,16)==oldBirth,"surveyed controls retain earlier losses without inheriting later losses to neighbors in the same payload");
  check(rebuild.material==Mat::Brick&&close(rebuild.point.x,2.04f)&&intact.material==Mat::Brick&&close(intact.point.x,2.f)&&frozen.material==Mat::Brick&&close(frozen.point.x,2.f),"same-material reconstruction picks the replacement plane, not the old one; untouched and surveyed halves keep the original");
 }
 {World w;plain(w,12,Mat::Soil);w.freezeSurvey();size_t shapes=0,links=0;uint32_t prevBirth=0;bool bounded=true,republished=true,age=true;
  for(int j=0;j<100;++j){w.acknowledge();Stamp wire=w.stamp(Build::Wire,{6,6},0,0);
   uint32_t bin=6+12*(6+12*2),head=w.shellHeads[bin];if(!head){bounded=false;break;}
   uint32_t born=World::shellBirth(w.shellShapes[w.shellLinks[head-1][0]]);age&=born>prevBirth;prevBirth=born;
   if(!j){
    // This later, independent solid must survive removal of links beneath it.
    w.set(54,22,54,Mat::Brick);w.addShellShape({{6.8125f,2.8125f,6.8125f,0},{Pitch*.5f,0,0,float(Mat::Brick)},{0,Pitch*.5f,0,0},{0,0,Pitch*.5f,0}});
    shapes=w.shellShapes.size();links=w.shellLinks.size();
   }else republished&=!w.dirtyShellShapes.empty()&&!w.dirtyShellLinks.empty();
   w.acknowledge();w.ruin(wire);auto survivor=w.shellHeads[bin];
   bounded&=survivor&&w.shellLinks[survivor-1][1]==0&&int(w.shellShapes[w.shellLinks[survivor-1][0]].axisXMat[3])==int(Mat::Brick)&&w.shellShapes.size()==shapes&&w.shellLinks.size()==links;
   if(!j)republished&=!w.dirtyShellLinks.empty();
   // Remove displaced rubble and restore exact footing for the next identical build.
   for(int z=wire.z0-4;z<wire.z1+4;++z)for(int x=wire.x0-4;x<wire.x1+4;++x)for(int y=wire.y0-1;y<wire.y1+4;++y)if(x!=54||y!=22||z!=54)w.set(x,y,z,y<16?Mat::Soil:Mat::Air);
  }
  auto kept=w.castView({{6.8125f,3.5f,6.8125f},{0,-1,0}},1.5f,false,{},Biome::Village,0);
  check(bounded&&age&&republished&&kept.material==Mat::Brick&&close(kept.point.y,2.875f),"100 wire build/ruin cycles reuse shape and link storage, preserve birth order, update surviving predecessors, and leave no dead wire in the trace");
 }
 {World woods;plain(woods,26,Mat::Clay);
  constexpr int a=6,b=18,z0=12;woods.plantGroves({{a,z0,true,172},{b,z0,true,172}});woods.freezeSurvey();
  auto bark=[&](int x,bool survey){Ray r{{x+.64f,2.1875f,z0-.2f},{0,0,1}};return woods.castView(r,1.2f,survey,{},Biome::Forest,0);};
  Hit stem=bark(a,false);
  check(stem.material==Mat::Wood&&stem.normal.x>.4f&&stem.normal.z<-.25f,
        "a grazing ray beside a grove trunk lost the curved donor bark between lattice samples");
  int cx=-1,cy=0,cz=0;
  for(int y=18;y<25&&cx<0;++y)for(int z=z0*8;z<(z0+1)*8&&cx<0;++z)for(int x=a*8;x<(a+1)*8;++x)
   if(woods.get(x,y,z)==Mat::Wood){cx=x;cy=y;cz=z;break;}
  check(cx>=0,"a regional pine has no solid wood above its footing");
  if(cx>=0){
   V3 point{(cx+.5f)*Pitch,(cy+.5f)*Pitch,(cz+.5f)*Pitch};
   unsigned twin=boxCount(woods,b*8-22,16,z0*8-22,b*8+30,80,z0*8+30,Mat::Leaf);
   woods.impact(point,{1,0,0},2.2f,Blow::Blast,4401);
   check(twin>0&&woods.get(cx,cy,cz)==Mat::Air&&woods.get(cx+8*(b-a),cy,cz)==Mat::Wood&&
         woods.castSurvey({point,{1,0,0}},.05f).material==Mat::Wood&&
         boxCount(woods,b*8-22,16,z0*8-22,b*8+30,80,z0*8+30,Mat::Leaf)==twin,
         "a hit on a regional pine alters its other instance or its immutable survey");
   Hit cut=bark(a,false),standing=bark(b,false),original=bark(a,true);
   check(!cut.hit&&standing.material==Mat::Wood&&original.material==Mat::Wood&&
         std::abs(standing.distance-stem.distance)<.001f&&std::abs(original.distance-stem.distance)<.001f,
         "a severed grove trunk kept a phantom capsule or changed the bark of its twin or survey");
   woods.ignite({b+.5f,z0+.5f},1);
   check(woods.conditions({b+.5f,z0+.5f}).fire>0,"regional trees outside the settlement layer cannot ignite");
  }
 }
 return ok;
}
}
