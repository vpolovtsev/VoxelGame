#include "game.hpp"
#include "weather_strips.hpp"
#include <cfloat>
#include <unordered_map>
#include <utility>

namespace vf {
namespace {
int fi(float x){return int(std::floor(x));}
int cell(float x){return fi(x*BrickEdge);}
int local(int x,int y,int z){return (x&7)+8*((z&7)+8*(y&7));}
uint32_t mix(uint32_t a){a^=a>>16;a*=0x7feb352du;a^=a>>15;a*=0x846ca68bu;return a^(a>>16);}
struct Dice {uint32_t key;float next(){key+=0x9e3779b9u;return float(mix(key)>>8)*(1.f/16777216.f);} float sym(){return next()*2-1;}};
bool earth(Mat m){return m==Mat::Soil||m==Mat::Sand||m==Mat::Grass||m==Mat::Clay;}
bool fibrous(Mat m){return m==Mat::Wood||m==Mat::Succulent;}
bool fuel(Mat m){return fibrous(m)||m==Mat::Leaf||m==Mat::Grass||m==Mat::Fabric;}
bool architecturalFinish(Mat m){return m==Mat::Plaster||m==Mat::RoofSheet||m==Mat::TileRoof;}
bool groundDeposit(Mat m,int y,int natural){return earth(m)||m==Mat::Bedrock||m==Mat::Water||m==Mat::Ice||m==Mat::Asphalt||m==Mat::Aggregate||m==Mat::Rubble||((m==Mat::Rock||m==Mat::Concrete)&&y<natural);}
bool cohesive(Mat m){return m!=Mat::Air&&m!=Mat::Water;}
// Live offset from the nearest solid course in 1/1024 world units. A voxel
// edit retains it; a continuous cut/fill renormalizes it at the next half pitch.
struct Column {uint16_t top=0,land=0,base=0,natural=0;int8_t residual=0;uint8_t compacted=0;};
static_assert(sizeof(Column)==10,"contact pressure must fit the existing column stride");
constexpr int skinScale=1024,skinStep=skinScale/BrickEdge;
constexpr uint32_t frameBits=0xff000000u;
uint32_t packSkin(uint32_t prior,const Column& c,Mat material){
 uint32_t metadata=prior&(frameBits|LandTrafficBit);if(!c.land)return metadata;
 int height=std::clamp(int(c.land)*skinStep+c.residual,0,WorldHeight*skinScale);
 return metadata|uint32_t(height)|(uint32_t(material)<<16);
}
struct Grain {int x,y,z;Mat m;};
struct Falling {std::vector<Grain> cells;float speed=0,fraction=0;uint32_t seed=1;};
struct Clod {V3 p,v;Mat m;int grains;};
struct Fabric {
 Stamp stamp;int remaining=0,reservation=-1;Build kind=Build::HQ;V2 center{},half{},axis{};
 float floor=0,yaw=0;int owner=0,lift=-1;
};
struct Frame {V2 c;float s,k; Frame(V2 p,float yaw):c(p),s(std::sin(yaw)),k(std::cos(yaw)){} V2 world(float x,float z) const{return {c.x+k*x+s*z,c.z-s*x+k*z};} V2 point(float x,float z) const{x-=c.x;z-=c.z;return {k*x-s*z,s*x+k*z};}};
struct Rect {int x0,z0,x1,z1;};
Rect bounds(const Frame& f,float x0,float z0,float x1,float z1){auto mid=f.world((x0+x1)*.5f,(z0+z1)*.5f);float ex=(std::abs(f.k)*(x1-x0)+std::abs(f.s)*(z1-z0))*.5f,ez=(std::abs(f.s)*(x1-x0)+std::abs(f.k)*(z1-z0))*.5f;return {cell(mid.x-ex),cell(mid.z-ez),int(std::ceil((mid.x+ex)*8)),int(std::ceil((mid.z+ez)*8))};}
constexpr int ceiling=WorldHeight*BrickEdge;
constexpr uint64_t fineKey(int width,int x,int y,int z){return x+uint64_t(width)*(z+uint64_t(width)*y);}
// These distinct cells in a 1280-unit theater alias exactly in 32 bits.
static_assert(fineKey(10240,3319,50,6723)-fineKey(10240,9463,9,7132)==(1ull<<32));
#include "view_foliage.inl"
}
struct World::Impl {
 using Counts=std::array<uint16_t,int(Mat::Count)>;
 using Owners=std::array<uint32_t,512>;
 std::vector<Counts> hist;
 std::vector<uint32_t> refs,unused;
 std::vector<uint64_t> check;
 std::vector<uint8_t> dd,db,ds,dh,lit;
 std::vector<uint8_t> shapeFlags,linkFlags,lossFlags;
 std::vector<uint32_t> freeShapes,freeLinks,reapBins;
 std::unordered_map<uint32_t,std::vector<uint32_t>> fabricShells;
 uint32_t shellEpoch=0;
 uint64_t sparseSurfaceVersion=0,fullSurfaceVersion=0;
 void dropShells(World&,uint32_t owner);
 void shellGeometry(World&,const ShellShape&);
 void loseContact(World&,uint32_t brick,int localCell,Mat old);
 std::vector<Column> cols;
 struct SoilLoss {std::array<uint32_t,64> column{};uint32_t last=0;};
 std::unordered_map<uint32_t,SoilLoss> soilLoss;
 uint32_t soilSerial=0;bool watchSubstrate=false;
 void replaceSubstrate(const World&,int x,int z);
 std::vector<uint32_t> walkEdits;uint32_t editSerial=0,stanceSerial=0;int regions=0;
 struct WalkTile {uint16_t low=0,high=0;bool known=false;};
 std::vector<WalkTile> walkTiles;
 std::vector<uint32_t> food,flames;
 std::unordered_map<uint32_t,Owners> owners;
 std::vector<Fabric> structures;
 std::vector<uint32_t> reservations;
 std::vector<uint32_t> worksites,wires; // only unfinished blocking plots / fabrics with surviving wire cells
 static void unlist(std::vector<uint32_t>& ids,uint32_t id){
    auto it=std::find(ids.begin(),ids.end(),id);if(it!=ids.end()){*it=ids.back();ids.pop_back();}
 }
 std::vector<Falling> falls;
 std::vector<Clod> ejecta;
 std::vector<PaperSheet> paper,previewPaper;
 float previewRemainder=0;uint32_t previewTick=0;bool previewReady=false;
 uint32_t author=0,clock=0,weatherPhase=0;
 bool moving=false,terrainReady=false;
 float remainder=0;
 static int wide(const World&w){return w.size*8;}
 static uint32_t id(const World&w,int x,int y,int z){return uint32_t((x>>3)+w.size*((z>>3)+w.size*(y>>3)));}
 static uint64_t key(const World&w,int x,int y,int z){return fineKey(wide(w),x,y,z);}
 static bool valid(const World&w,int x,int y,int z){return unsigned(x)<unsigned(wide(w))&&unsigned(z)<unsigned(wide(w))&&unsigned(y)<ceiling;}
 static int tile(const World&w,int x,int z){return (x>>3)+(z>>3)*w.size;}
 Column& col(const World&w,int x,int z){return cols[x+z*wide(w)];}
 const Column& col(const World&w,int x,int z)const{return cols[x+z*wide(w)];}
 uint32_t ownerAt(const World&w,int x,int y,int z)const{auto it=owners.find(id(w,x,y,z));return it==owners.end()?0:it->second[local(x,y,z)];}
 void release(uint32_t owner){
  auto& b=structures[owner-1];if(b.reservation<0)return;
  uint32_t last=reservations.back();reservations[b.reservation]=last;structures[last-1].reservation=b.reservation;
  reservations.pop_back();b.reservation=-1;
  size_t count=worksites.size();unlist(worksites,owner);editSerial+=worksites.size()!=count;
 }
 // A continuous solid run from bedrock bounds the search, but an overhead
 // roof does not: a sheltered post may still have ventilated side faces.
 int openFrom(const World&w,int x,int z)const{
  if(!x||!z||x+1==wide(w)||z+1==wide(w))return 0;
  return std::max(0,std::min({int(col(w,x,z).base)-1,int(col(w,x-1,z).base),int(col(w,x+1,z).base),
                              int(col(w,x,z-1).base),int(col(w,x,z+1).base)}));
 }
 // Closed-over air needs a connectivity test. Walk complete vertical air
 // intervals and stop upon reaching a sky-connected column or map edge.
 struct AirSpan {int x,z,lo,hi;};
 mutable std::vector<AirSpan> airQueue;
 mutable std::unordered_map<uint64_t,uint8_t> vents; // 0 visiting, 1 sealed, 2 open
 AirSpan airSpan(const World&w,int x,int y,int z)const{
  int lo=y,hi=y+1,top=col(w,x,z).top;
  while(lo&&w.get(x,lo-1,z)==Mat::Air)--lo;
  while(hi<top&&w.get(x,hi,z)==Mat::Air)++hi;
  return {x,z,lo,hi};
 }
 bool outsideAir(const World&w,int x,int y,int z)const{
  if(y<0)return false;
  if(!valid(w,x,0,z)||y>=col(w,x,z).top)return true;
  if(w.get(x,y,z)!=Mat::Air)return false;
  auto first=airSpan(w,x,y,z);auto root=vents.try_emplace(key(w,x,first.lo,z),0);
  if(!root.second)return root.first->second==2;
  airQueue.clear();airQueue.push_back(first);bool open=false;
  constexpr int sides[4][2]={{-1,0},{1,0},{0,-1},{0,1}};
  for(size_t i=0;i<airQueue.size()&&!open;++i){const AirSpan s=airQueue[i];
   for(auto& side:sides){int nx=s.x+side[0],nz=s.z+side[1];
    if(!valid(w,nx,0,nz)||s.hi>col(w,nx,nz).top){open=true;break;}
    for(int h=s.lo;h<s.hi;){if(w.get(nx,h,nz)!=Mat::Air){++h;continue;}
     auto run=airSpan(w,nx,h,nz);auto slot=vents.try_emplace(key(w,nx,run.lo,nz),0);
     if(slot.second)airQueue.push_back(run);else if(slot.first->second==2){open=true;break;}
     h=run.hi;
    }
    if(open)break;
   }
  }
  for(auto& s:airQueue)vents.find(key(w,s.x,s.lo,s.z))->second=open?2:1;
  return open;
 }
 bool exposed(const World&w,int x,int y,int z)const{
  return outsideAir(w,x,y+1,z)||outsideAir(w,x-1,y,z)||outsideAir(w,x+1,y,z)||
         outsideAir(w,x,y,z-1)||outsideAir(w,x,y,z+1)||outsideAir(w,x,y-1,z);
 }
 int exposedFuel(const World&w,int x,int z)const{
  for(int y=int(col(w,x,z).top)-1,low=openFrom(w,x,z);y>=low;--y)if(fuel(w.get(x,y,z))&&exposed(w,x,y,z))return y;
  return -1;
 }
 bool canBurn(const World&w,int t)const{
  if(!food[t])return false;int x0=t%w.size*8,z0=t/w.size*8;
  for(int z=z0;z<z0+8;++z)for(int x=x0;x<x0+8;++x)if(exposedFuel(w,x,z)>=0)return true;
  return false;
 }
 void dirChanged(World&w,uint32_t d){if(!(dd[d]&1)){dd[d]|=1;w.dirtyDir.push_back(d);}}
 void geometryChanged(World&w,uint32_t d){if(!(dd[d]&2)){dd[d]|=2;w.dirtyGeometry.push_back(d);}}
 void clearGeometry(World&w){for(auto d:w.dirtyGeometry)dd[d]&=uint8_t(~2u);w.dirtyGeometry.clear();}
 void brickChanged(World&w,uint32_t b){if(!db[b]){db[b]=1;w.dirtyBrick.push_back(b);}}
 void skinChanged(World&w,uint32_t t){if(!(ds[t]&1)){ds[t]|=1;w.dirtySkinTiles.push_back(t);}}
 void surfaceChanged(World&w,uint32_t t){if(!(ds[t]&2)){ds[t]|=2;w.dirtySurface.push_back(t);}}
 void publishSurface(World&w){
  if(sparseSurfaceVersion!=w.surfaceVersion)fullSurfaceVersion=w.surfaceVersion;
  sparseSurfaceVersion=++w.surfaceVersion;
 }
 static Hit trace(const World&,const std::vector<uint32_t>&,Ray,float,const FoliageView* view=nullptr,const uint16_t* vision=nullptr,uint16_t bit=0);
 uint32_t alloc(World&w){if(!unused.empty()){auto n=unused.back();unused.pop_back();refs[n]=1;return n;}auto n=uint32_t(w.bricks.size());w.bricks.emplace_back();hist.emplace_back();db.push_back(0);refs.push_back(1);return n;}
 void store(World& w,uint32_t d,int i,Mat old,Mat m){
  geometryChanged(w,d);
  const int tile=int(d%(w.size*w.size));walkTiles[tile].known=false;walkEdits[(tile%w.size)/8+(tile/w.size)/8*regions]=++stanceSerial;++editSerial;
  auto& entry=w.directory[d];uint32_t b=entry&~Mixed;
  if(!(entry&Mixed)){
   b=alloc(w);w.bricks[b].v.fill(uint8_t(old));hist[b].fill(0);hist[b][int(old)]=512;
   entry=Mixed|b;dirChanged(w,d);
  }else if(refs[b]>1){
   uint32_t source=b;--refs[source];b=alloc(w);w.bricks[b]=w.bricks[source];hist[b]=hist[source];
   entry=Mixed|b;dirChanged(w,d);
  }
  w.bricks[b].v[i]=uint8_t(m);--hist[b][int(old)];
  if(++hist[b][int(m)]==512){entry=uint32_t(m);refs[b]=0;unused.push_back(b);dirChanged(w,d);}
  else brickChanged(w,b);
 }
 void enqueue(const World&w,int x,int y,int z){if(valid(w,x,y,z)&&cohesive(w.get(x,y,z))&&y>=col(w,x,z).base)check.push_back(key(w,x,y,z));}
 // Unedited cells below the generated terrain line are land. Store only
 // exceptions, per fine cell: removing a buried cell must not disown the cap
 // above it, and filling that cavity with a roof must not create a new hill.
 using LandMask=std::array<uint64_t,BrickEdge>;
 std::unordered_map<uint32_t,LandMask> landChanges;
 bool isLand(const World&w,const Column& c,int x,int y,int z)const{
  const bool original=y<c.natural;
  if(landChanges.empty())return original;
  auto it=landChanges.find(id(w,x,y,z));
  if(it==landChanges.end())return original;
  int i=local(x,y,z);return original!=bool((it->second[i>>6]>>(i&63))&1u);
 }
 void flipLand(const World&w,int x,int y,int z){
  auto result=landChanges.try_emplace(id(w,x,y,z));
  auto& bits=result.first->second;int i=local(x,y,z);
  bits[i>>6]^=uint64_t(1)<<(i&63);
  if(!bits[i>>6]&&std::all_of(bits.begin(),bits.end(),[](uint64_t row){return !row;}))landChanges.erase(result.first);
 }
 using BedMass=std::array<int,int(Mat::Count)>; // height quanta at one fixed column area
 bool openBed(const World&,int x,int z)const;
 int shiftBed(World&,int x,int z,int delta,Mat coat,BedMass* cut=nullptr,bool compression=false);
 bool spreadClod(World&,V3 contact,Mat,int grains);
 void detect(World&);void drop(World&,float);void weather(World&,float,const Atmos&);void burn(World&,float,const Atmos&);
};
#include "world_substrate.inl"
World::World():impl(std::make_unique<Impl>()){}
World::~World()=default;
void World::reset(int n){
 size=std::max(0,n);++generation;++surfaceVersion;
 directory.assign(size_t(size)*size*WorldHeight,0);bricks.clear();surface.assign(size_t(size)*size,{});effects.clear();dirtyDir.clear();dirtyBrick.clear();
 dirtyGeometry.clear();
 *impl=Impl{};impl->dd.resize(directory.size());impl->cols.resize(size_t(size)*size*64);impl->food.resize(surface.size());impl->lit.resize(surface.size());
 impl->regions=(size+7)/8;impl->walkEdits.resize(impl->regions*impl->regions);
 impl->walkTiles.resize(surface.size());
 surveyDirectory.clear();surveySkin.clear();surveySnow.clear();landSkin.assign(impl->cols.size(),0);
 roadMarks.clear();roadBins.clear();roadRefs.clear();
 shellShapes.clear();shellLinks.clear();shellHeads.assign(directory.size(),0);dirtyShellHeads.clear();impl->dh.resize(directory.size());
 dirtyShellShapes.clear();dirtyShellLinks.clear();shellLoss.clear();shellLossHeads.assign(directory.size(),0);surveyLossHeads.clear();dirtyLoss.clear();dirtyLossHeads.clear();
 dirtySkinTiles.clear();dirtySurface.clear();weatherBands={};impl->ds.resize(surface.size());
}
Mat World::get(int x,int y,int z)const{if(!Impl::valid(*this,x,y,z))return Mat::Air;auto d=directory[Impl::id(*this,x,y,z)];return d&Mixed?Mat(bricks[d&~Mixed].v[local(x,y,z)]):Mat(d);}
void World::setColumnFrame(int vx,int vz,uint8_t yawCode){
 if(!Impl::valid(*this,vx,0,vz))return;
 auto& texel=landSkin[vx+Impl::wide(*this)*vz];uint32_t next=(texel&~frameBits)|(uint32_t(yawCode)<<24);
 if(next!=texel){texel=next;impl->skinChanged(*this,Impl::tile(*this,vx,vz));}
}
#include "world_shell.inl"
void World::set(int x,int y,int z,Mat m){writeVoxel(x,y,z,m,true);}
void World::writeVoxel(int x,int y,int z,Mat m,bool replaceSurface){
 if(!Impl::valid(*this,x,y,z))return;
 auto&a=*impl;auto d=Impl::id(*this,x,y,z);auto& entry=directory[d];auto i=local(x,y,z);auto b=entry&~Mixed;Mat old=(entry&Mixed)?Mat(bricks[b].v[i]):Mat(entry);
 if(old==m)return;
 if(old!=Mat::Air&&shellHeads[d])a.loseContact(*this,d,i,old);
 if((old==Mat::Air||m==Mat::Air)&&!a.vents.empty())a.vents.clear();
 a.store(*this,d,i,old,m);
 auto t=Impl::tile(*this,x,z);if(fuel(old))--a.food[t];if(fuel(m))++a.food[t];
 auto& c=a.col(*this,x,z);if(m!=Mat::Air)c.top=uint16_t(std::max(int(c.top),y+1));else if(y+1==c.top){do{--c.top;}while(c.top&&get(x,c.top-1,z)==Mat::Air);}
 const int previousLand=c.land;
 // The walker and the skin use the uppermost surviving terrain cell, not
 // the length of a solid run up from bedrock. Material deposited against
 // terrain becomes land; debris perched on an artificial roof does not.
 bool deposit=groundDeposit(m,y,c.natural);
 if(y<c.land||deposit){
  bool wasLand=y<c.land&&a.isLand(*this,c,x,y,z);
  bool nowLand=m!=Mat::Air&&!architecturalFinish(m)&&(wasLand||(deposit&&(!y||a.isLand(*this,c,x,y-1,z))));
  if(wasLand!=nowLand){
   a.flipLand(*this,x,y,z);
   if(nowLand){
    int next=y+1;
    while(next<c.top&&!a.isLand(*this,c,x,next,z)&&groundDeposit(get(x,next,z),next,c.natural)){
     a.flipLand(*this,x,next,z);++next;
    }
    c.land=uint16_t(std::max(int(c.land),next));
   }else if(y+1==c.land){
    do{--c.land;}while(c.land&&!a.isLand(*this,c,x,c.land-1,z));
   }
  }
 }
 if(previousLand!=c.land||y==int(c.land)-1){
  if(replaceSurface)a.replaceSubstrate(*this,x,z);
  c.compacted=0;
  auto& texel=landSkin[x+Impl::wide(*this)*z];
  Mat coat=!c.land?Mat::Air:y==int(c.land)-1?m:get(x,c.land-1,z);
  uint32_t next=packSkin(texel,c,coat);if(texel!=next){texel=next;a.skinChanged(*this,t);}
 }
 if(!cohesive(m)&&y<c.base)c.base=uint16_t(y);else if(cohesive(m)&&y==c.base){do{++c.base;}while(c.base<c.top&&cohesive(get(x,c.base,z)));}
 if(!a.owners.empty()||a.author){auto it=a.owners.find(d);if(it!=a.owners.end()&&it->second[i]){auto previous=it->second[i];auto& oldFabric=a.structures[previous-1];
    if(!--oldFabric.remaining&&previous!=a.author){if(oldFabric.kind==Build::Wire)a.unlist(a.wires,previous);a.release(previous);a.dropShells(*this,previous);}it->second[i]=0;}
  if(a.author&&m!=Mat::Air){a.owners[d][i]=a.author;auto& rec=a.structures[a.author-1];auto&s=rec.stamp;++rec.remaining;s.x0=std::min(s.x0,x);s.x1=std::max(s.x1,x+1);s.y0=std::min(s.y0,y);s.y1=std::max(s.y1,y+1);s.z0=std::min(s.z0,z);s.z1=std::max(s.z1,z+1);}}
 if(!a.moving&&cohesive(old)&&!cohesive(m)){a.enqueue(*this,x,y+1,z);a.enqueue(*this,x,y-1,z);a.enqueue(*this,x+1,y,z);a.enqueue(*this,x-1,y,z);a.enqueue(*this,x,y,z+1);a.enqueue(*this,x,y,z-1);}
}
namespace {
Mat strata(int y,int h,Mat coat){int depth=h-1-y;if(depth<0)return Mat::Air;if(!depth)return coat;if(y<2)return Mat::Bedrock;if(depth>=13)return Mat::Rock;if(coat==Mat::Water&&depth<=4)return Mat::Water;if(coat==Mat::Sand&&depth<=8)return Mat::Sand;if(coat==Mat::Ice&&depth<=2)return Mat::Ice;if(coat==Mat::Rock)return Mat::Rock;if(coat==Mat::Clay||depth>=9)return Mat::Clay;if(coat==Mat::Asphalt&&depth<3)return Mat::Asphalt;if(coat==Mat::Concrete&&depth<3)return Mat::Concrete;return Mat::Soil;}
}
// Generation only: replace the shallow geological column without creating a gameplay excavation.
// A shoreline can carry a thin ice lid over water, or open water over a mineral bed.
void World::terrainColumn(int x,int z,float height,Mat coat,int wetLayers){
 auto& a=*impl;auto& c=a.col(*this,x,z);int oldTop=c.top;
 height=std::clamp(height,0.f,float(WorldHeight));int n=int(std::lround(height*BrickEdge));
 bool wet=coat==Mat::Water||coat==Mat::Ice;
 int depth=wet?std::min(std::max(0,n-2),wetLayers>0?wetLayers:(coat==Mat::Water?5:3)):0;
 int bed=n-depth,ice=coat==Mat::Ice?std::min(2,depth):0,t=Impl::tile(*this,x,z);
 for(int y=std::max(0,std::min(oldTop,bed)-13),end=std::max(oldTop,n);y<end;++y){
  Mat m=y>=n?Mat::Air:!wet?strata(y,n,coat):y>=bed?(y>=n-ice?Mat::Ice:Mat::Water):strata(y,bed,Mat::Rock);
  Mat old=get(x,y,z);if(m==old)continue;
  a.store(*this,Impl::id(*this,x,y,z),local(x,y,z),old,m);
  if(fuel(old))--a.food[t];if(fuel(m))++a.food[t];
 }
 c.natural=c.land=c.top=uint16_t(n);c.base=uint16_t(depth>ice?bed:n);
 c.residual=int8_t(int(std::lround(height*skinScale))-n*skinStep);
 auto& word=landSkin[x+Impl::wide(*this)*z];uint32_t next=packSkin(word,c,coat);
 if(word!=next){word=next;a.skinChanged(*this,t);a.replaceSubstrate(*this,x,z);}
}
#include "terrain_palette.inl"
void World::fillTerrain(const std::vector<Tile>& tiles){
 if(tiles.size()!=size_t(size)*size)return;
 if(impl->terrainReady||!surveyDirectory.empty()||!bricks.empty()||!impl->structures.empty()||!shellShapes.empty()||impl->clock)reset(size);
 auto&a=*impl;auto sample=[&](int x,int z){return tiles[std::clamp(x,0,size-1)+size*std::clamp(z,0,size-1)].height;};
 TerrainPalette geology{*this,a};a.terrainReady=true;
 for(int z=0;z<size;++z)for(int x=0;x<size;++x){int t=x+size*z;auto coat=tiles[t].material;int heights[64],highest=0,lowest=ceiling;
  float rows[3][8];for(int i=0;i<3;++i){float h=sample(x,z+i-1),left=sample(x-1,z+i-1),right=sample(x+1,z+i-1);
   for(int j=0;j<8;++j){float ax=std::abs(j-3.5f)*Pitch;rows[i][j]=h*(1-ax)+(j<4?left:right)*ax;}}
  for(int k=0;k<8;++k)for(int j=0;j<8;++j){float az=std::abs(k-3.5f)*Pitch;float h=rows[1][j]*(1-az)+rows[k<4?0:2][j]*az;
   int n=std::clamp(int(std::lround(h*8)),0,ceiling),vx=x*8+j,vz=z*8+k;
   heights[j+8*k]=n;highest=std::max(highest,n);lowest=std::min(lowest,n);auto&c=a.col(*this,vx,vz);
   c.natural=c.top=c.land=c.base=uint16_t(n);
   c.residual=int8_t(int(std::lround(std::clamp(h,0.f,float(WorldHeight))*skinScale))-n*skinStep);
   if(coat==Mat::Water||coat==Mat::Air){while(c.base&&!cohesive(strata(c.base-1,n,coat)))--c.base;if(coat==Mat::Air)c.natural=c.top=c.land=c.base;}
   if(c.land&&architecturalFinish(coat))c.natural=--c.land;
   auto& texel=landSkin[vx+Impl::wide(*this)*vz];
   texel=packSkin(texel,c,c.land&&c.land!=n?strata(c.land-1,n,coat):coat);
  }
  // These two extrema already cover every sole sample in the pristine tile.
  // Water, air caps and separate architectural faces need the exact column test.
  a.walkTiles[t]={uint16_t(lowest),uint16_t(highest),
                  coat!=Mat::Water&&coat!=Mat::Air&&!architecturalFinish(coat)};
  surface[t]=Surface{};surface[t].heat=12.f;
  uint64_t above=0;if(highest==lowest+1)for(int i=0;i<64;++i)above|=uint64_t(heights[i]!=lowest)<<i;
  const auto* profiles=geology.strataFor(coat);
  for(int by=0;by*8<highest;++by){int y0=by*8;uint32_t d=x+size*(z+size*by);
   if(y0>=2&&lowest-y0>=21){directory[d]=uint32_t(Mat::Rock);continue;}
   auto entry=geology.layer(profiles+by*(ceiling+1),lowest,highest,above,heights);directory[d]=entry;
   a.food[t]+=geology.fuelCells(entry);
  }
 }
 a.clearGeometry(*this);
 ++generation;++surfaceVersion;
}
namespace {
void binRoadMarks(World& w) {
 if(w.roadMarks.empty())return;
 auto& bins=w.roadBins;
 bins.assign(size_t(w.size)*w.size+1,0);
 auto footprint=[&](const RoadMark& mark,auto visit) {
  // Let the neighboring pixel footprint see a line that falls on a tile seam.
  const float ex=std::abs(mark.along.x)*mark.half.z+std::abs(mark.along.z)*mark.half.x+.13f;
  const float ez=std::abs(mark.along.z)*mark.half.z+std::abs(mark.along.x)*mark.half.x+.13f;
  int x0=std::max(0,int(std::floor(mark.center.x-ex))),x1=std::min(w.size-1,int(std::floor(mark.center.x+ex)));
  int z0=std::max(0,int(std::floor(mark.center.z-ez))),z1=std::min(w.size-1,int(std::floor(mark.center.z+ez)));
  for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)visit(bins[x+z*w.size]);
 };
 for(const auto& m:w.roadMarks)footprint(m,[](uint32_t& end){++end;});
 uint32_t count=0;for(auto& end:bins){count+=end;end=count;}
 w.roadRefs.resize(count);
 for(uint32_t i=0;i<w.roadMarks.size();++i)footprint(w.roadMarks[i],[&](uint32_t& end){w.roadRefs[--end]=i;});
}
}
void World::freezeSurvey(){
 if(!size||!surveyDirectory.empty())return;
 binRoadMarks(*this);
 surveyDirectory=directory;surveySkin=landSkin;
 const auto snowy=std::find_if(surface.begin(),surface.end(),[](const Surface& s){return s.snow>0;});
 if(snowy!=surface.end()){
  surveySnow.resize(surface.size());
  std::transform(snowy,surface.end(),surveySnow.begin()+(snowy-surface.begin()),[](const Surface& s){return s.snow;});
 }
 if(!shellLoss.empty())surveyLossHeads=shellLossHeads;
 impl->fabricShells.clear(); // All current frames belong to the immutable survey now.
 // Pin by directory entry (including repeated references to a shared terrain
 // profile). Normal writes now detach before modifying or recycling a payload.
 for(auto entry:surveyDirectory)if(entry&Mixed)++impl->refs[entry&~Mixed];
 impl->clearGeometry(*this);
 ++generation;
}
float World::surveyedGround(V2 p)const{
 int x=cell(p.x),z=cell(p.z);if(!Impl::valid(*this,x,0,z))return 0;
 const auto& skin=surveySkin.empty()?landSkin:surveySkin;
 return float(skin[x+Impl::wide(*this)*z]&0xffffu)/skinScale;
}
float World::height(V2 p)const{int x=cell(p.x),z=cell(p.z);return Impl::valid(*this,x,0,z)?impl->col(*this,x,z).top*Pitch:0;}
float World::ground(V2 p)const{int x=cell(p.x),z=cell(p.z);return Impl::valid(*this,x,0,z)?impl->col(*this,x,z).land*Pitch:0;}
uint64_t World::surfaceFullRevision()const{return impl->sparseSurfaceVersion==surfaceVersion?impl->fullSurfaceVersion:surfaceVersion;}
const std::vector<uint32_t>& World::activeFlames()const{return impl->flames;}
Surface World::conditions(V2 p)const{int x=fi(p.x),z=fi(p.z);return unsigned(x)<unsigned(size)&&unsigned(z)<unsigned(size)?surface[x+size*z]:Surface{};}
void World::acknowledge(){
 for(auto d:dirtyDir)impl->dd[d]=0;for(auto b:dirtyBrick)impl->db[b]=0;
 impl->clearGeometry(*this);
 for(auto t:dirtySkinTiles)impl->ds[t]&=uint8_t(~1u);
 for(auto t:dirtySurface)impl->ds[t]&=uint8_t(~2u);
 for(auto b:dirtyShellHeads)impl->dh[b]=0;
 for(auto b:dirtyLossHeads)impl->dh[b]=0;
 for(auto b:dirtyLoss)impl->lossFlags[b]=0;
 for(auto i:dirtyShellShapes)impl->shapeFlags[i]=0;
 for(auto i:dirtyShellLinks)impl->linkFlags[i]=0;
 dirtyShellHeads.clear();dirtyShellShapes.clear();dirtyShellLinks.clear();dirtyLoss.clear();dirtyLossHeads.clear();
 dirtyDir.clear();dirtyBrick.clear();dirtySkinTiles.clear();dirtySurface.clear();weatherBands={};
}

// Slab entry and both grid levels share one distance parameter. Boundary ownership is
// direction-dependent; a negative ray on an integer plane starts on the lower side.
Hit World::Impl::trace(const World&w,const std::vector<uint32_t>& scene,Ray r,float limit,const FoliageView* view,const uint16_t* vision,uint16_t bit){
 const int size=w.size;
 Hit miss;float length=len(r.dir);if(!size||length<=1.e-8f||limit<0)return miss;r.dir=r.dir*(1/length);
 const double o[]={r.origin.x,r.origin.y,r.origin.z},v[]={r.dir.x,r.dir.y,r.dir.z},ext[]={double(size),double(WorldHeight),double(size)};double enter=0,leave=limit;int face=-1;
 for(int a=0;a<3;++a){if(v[a]==0){if(o[a]<0||o[a]>=ext[a])return miss;continue;}double t0=-o[a]/v[a],t1=(ext[a]-o[a])/v[a];if(t0>t1)std::swap(t0,t1);if(t0>enter||(t0==enter&&face<0)){enter=t0;face=a;}leave=std::min(leave,t1);if(enter>leave)return miss;}
 int c[3];const int n[]={size*8,ceiling,size*8};const int sign[]={v[0]<0?-1:1,v[1]<0?-1:1,v[2]<0?-1:1};
 auto coord=[&](int a,double t){double p=(o[a]+v[a]*t)*8;double nearest=std::round(p);if(std::abs(p-nearest)<1.e-10)p=nearest;return v[a]<0?int(std::ceil(p))-1:int(std::floor(p));};
 for(int a=0;a<3;++a)c[a]=coord(a,enter);
 if(face<0&&enter==0)for(int a=0;a<3;++a)if(v[a]!=0&&o[a]*8==std::floor(o[a]*8)){face=a;break;}
 double t=enter;
 while(t<=leave&&unsigned(c[0])<unsigned(n[0])&&unsigned(c[1])<unsigned(n[1])&&unsigned(c[2])<unsigned(n[2])){
  if(view&&t>=leave)break;
  uint32_t index=id(w,c[0],c[1],c[2]);
  bool hidden=vision && (vision[(c[0]/24)+(c[2]/24)*((size+2)/3)]&bit)==0;
  auto entry=hidden?w.surveyDirectory[index]:scene[index];bool mixed=bool(entry&Mixed);Mat m=mixed?Mat(w.bricks[entry&~Mixed].v[local(c[0],c[1],c[2])]):Mat(entry);
  bool leaflet=view&&m==Mat::Leaf;
  if(m!=Mat::Air&&!leaflet){
   Hit hit;hit.hit=true;hit.distance=float(t);hit.point=r.origin+r.dir*hit.distance;hit.material=m;
   if(face==0)hit.normal.x=float(-sign[0]);else if(face==1)hit.normal.y=float(-sign[1]);else if(face==2)hit.normal.z=float(-sign[2]);
   hit.cellCenter={(c[0]+.5f)*Pitch,(c[1]+.5f)*Pitch,(c[2]+.5f)*Pitch};return hit;
  }
  double next[3];int edge=(mixed||leaflet)?1:8;
  for(int a=0;a<3;++a){int boundary=(c[a]/edge+(sign[a]>0))*edge;next[a]=v[a]==0?DBL_MAX:(boundary*double(Pitch)-o[a])/v[a];}
  int axis=(next[0]<=next[1]&&next[0]<=next[2])?0:(next[1]<=next[2]?1:2);double crossing=next[axis];
  if(leaflet&&crossing>t){Hit hit;if(foliageHit(*view,r,c,float(t),float(std::min(crossing,leave)),hit))return hit;}
  t=crossing;if(t>leave)break;face=axis;
  for(int a=0;a<3;++a){if(next[a]==t)c[a]=(c[a]/edge+(sign[a]>0))*edge-(sign[a]<0);else if(edge==8)c[a]=coord(a,t);}
 }return miss;
}
#include "view_shell.inl"
// Link bins deliberately include a filter halo. Only matching, surviving
// controls inside the primitive can change its visible surface. Usually the
// painter has already marked these bricks, so no further cell walk is needed.
void World::Impl::shellGeometry(World& w,const ShellShape& s){
 ShellBins bins(w,s,0);const uint32_t material=uint32_t(s.axisXMat[3]),birth=World::shellBirth(s);
 std::optional<viewShell::FrameShape> shape;
 bins.each(w.size,[&](uint32_t d){
    if(dd[d]&2)return;uint32_t entry=w.directory[d];const Brick* payload=nullptr;
    if(entry&Mixed){if(!hist[entry&~Mixed][material])return;payload=&w.bricks[entry&~Mixed];}
    else if(entry!=material)return;
    if(!shape)shape.emplace(s);
    int x0=int(d%w.size)*8,z0=int(d/w.size%w.size)*8,y0=int(d/(w.size*w.size))*8;
    uint32_t losses=w.shellLossHeads[d];
    for(int i=0;i<512;++i){
        if((payload&&payload->v[i]!=material)||(losses&&w.shellLoss[losses-1][i]>=birth))continue;
        if(shape->inside(viewShell::center({x0+(i&7),y0+(i>>6),z0+((i>>3)&7)}))){geometryChanged(w,d);return;}
    }
 });
}
Hit World::cast(Ray r,float limit)const{return Impl::trace(*this,directory,r,limit);}
Hit World::castSurvey(Ray r,float limit)const{return Impl::trace(*this,surveyDirectory.empty()?directory:surveyDirectory,r,limit);}
Hit World::castView(Ray ray,float limit,bool surveyed,const Atmos& air,Biome biome,float time,const uint16_t* vision,uint16_t viewerBit)const{
 FoliageView view{air.wind*(1.f/std::sqrt(1.f+dot(air.wind,air.wind))),biome,time};
 const auto& scene=surveyed&&!surveyDirectory.empty()?surveyDirectory:directory;
 auto raw=[&](Ray r,float maxDistance){return Impl::trace(*this,scene,r,maxDistance,&view,surveyed||surveyDirectory.empty()?nullptr:vision,viewerBit);};
 return presentationHit(*this,ray,limit,surveyed,raw,vision,viewerBit);
}
namespace {
bool rigidFooting(Mat m){return m!=Mat::Air&&m!=Mat::Leaf&&m!=Mat::Water&&m!=Mat::Fabric;}
}
bool World::clearWalkBox(V2 a,V2 b)const{
 constexpr float r=.16f;float x0=std::min(a.x,b.x)-r,z0=std::min(a.z,b.z)-r,x1=std::max(a.x,b.x)+r,z1=std::max(a.z,b.z)+r;
 if(x0<0||z0<0||x1>=size||z1>=size)return false;
 for(auto id:impl->worksites){const auto& s=impl->structures[id-1];float pad=worksiteClearance(false);
    float ex=std::abs(s.axis.x)*(s.half.x+pad)+std::abs(s.axis.z)*(s.half.z+pad),ez=std::abs(s.axis.z)*(s.half.x+pad)+std::abs(s.axis.x)*(s.half.z+pad);
    if(s.center.x+ex>=x0&&s.center.x-ex<=x1&&s.center.z+ez>=z0&&s.center.z-ez<=z1)return false;}
 int low=ceiling,high=0;
 for(int z=int(z0);z<=int(z1);++z)for(int x=int(x0);x<=int(x1);++x){auto& t=impl->walkTiles[x+z*size];
    if(!t.known){
        t.known=true;t.low=ceiling;t.high=0;
        for(int j=0;j<8&&t.low;j++){int start=8*x+(8*z+j)*size*8;
            for(int k=start;k<start+8;++k){const auto& c=impl->cols[k];
                if(!c.land||c.top!=c.land||skinMaterial(landSkin[k])==Mat::Water){t.low=0;break;}
                t.low=std::min(t.low,c.land);t.high=std::max(t.high,c.land);}}
    }
    if(!t.low)return false;low=std::min(low,int(t.low));high=std::max(high,int(t.high));if(high-low>5)return false;
 }
 return true;
}
uint64_t World::walkEpoch()const{return (generation<<32)|impl->editSerial;}
uint64_t World::walkRevision(V2 p)const{
 const int rx=int(p.x)/8,rz=int(p.z)/8,n=impl->regions;uint32_t revision=0;
 for(int z=std::max(0,rz-1);z<std::min(n,rz+2);++z)for(int x=std::max(0,rx-1);x<std::min(n,rx+2);++x)
    revision=std::max(revision,impl->walkEdits[x+z*n]);
 uint64_t key=(generation<<32)|revision;
 for(auto id:impl->worksites){V2 d=impl->structures[id-1].center-p;if(dot(d,d)<144.f)key^=uint64_t(id)*11400714819323198485ull;}
 return key;
}
float World::stepHeight(V2 p)const{
 const int x=cell(p.x),z=cell(p.z);if(!Impl::valid(*this,x,0,z))return 0;
 const auto& c=impl->col(*this,x,z);int h=c.land,limit=h+2;
 if(c.top>limit){ // a board across a shallow post socket is reachable from its rim
    int rim=h;for(auto d:{V2{Pitch,0},V2{-Pitch,0},V2{0,Pitch},V2{0,-Pitch}})rim=std::max(rim,int(ground(p+d)*BrickEdge));
    limit=std::min(h+4,rim+2);
 }
 for(int y=std::min(int(c.top),limit);y>h;--y)if(rigidFooting(get(x,y-1,z))&&!rigidFooting(get(x,y,z)))return y*Pitch;
 return h*Pitch;
}
float World::walkOverlap(V2 p,bool formation)const{
 // Open terrain is also the common case for single-foot occupancy and light-unit
 // routing, not just swept strides. The cached box rejects *any* obstacle or
 // worksite before certifying an entire footprint; mixed tiles take the exact path.
 if(clearWalkBox(p,p))return 0;
 constexpr float r=.16f;int x0=cell(p.x-r),x1=cell(p.x+r),z0=cell(p.z-r),z1=cell(p.z+r);
 if(!Impl::valid(*this,x0,0,z0)||!Impl::valid(*this,x1,0,z1))return 1e4f;
 float overlap=0;int low=ceiling,high=0;
 for(auto id:impl->worksites){const auto& s=impl->structures[id-1];V2 d=p-s.center;float pad=worksiteClearance(false);
    float depth=std::min(s.half.x+pad-std::abs(dot(d,s.axis)),s.half.z+pad-std::abs(dot(d,V2{-s.axis.z,s.axis.x})));
    if(depth>0)overlap+=depth;
 }
 for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
    float dx=std::max({x*Pitch-p.x,0.f,p.x-(x+1)*Pitch}),dz=std::max({z*Pitch-p.z,0.f,p.z-(z+1)*Pitch});
    float rr=dx*dx+dz*dz;if(rr>r*r)continue;
    const auto& c=impl->col(*this,x,z);int h=c.land;if(!h||get(x,h-1,z)==Mat::Water)return 1e4f;
    low=std::min(low,h);high=std::max(high,h);
    if(c.top<=h)continue;
    int floor=int(stepHeight({(x+.5f)*Pitch,(z+.5f)*Pitch})*BrickEdge);
    for(int y=floor,end=std::min<int>(c.top,std::max(floor+7,h+9));y<end;++y){
        if(!rigidFooting(get(x,y,z)))continue;
        if(formation){auto id=impl->ownerAt(*this,x,y,z);if(id&&impl->structures[id-1].kind==Build::TankTrap)continue;}
        overlap+=r+.001f-std::sqrt(rr);break;
    }
 }
 return overlap+(high-low>5?float(high-low-5):0.f);
}
bool World::passable(V2 p,bool heavy,bool crushWire)const{
 if(!heavy)return walkOverlap(p,true)==0;
 constexpr float r=.43f;int x0=cell(p.x-r),z0=cell(p.z-r),x1=cell(p.x+r),z1=cell(p.z+r);if(!Impl::valid(*this,x0,0,z0)||!Impl::valid(*this,x1,0,z1))return false;
 for(auto id:impl->worksites){
    const auto& s=impl->structures[id-1];V2 d=p-s.center;float pad=worksiteClearance(heavy);
    if(std::abs(dot(d,s.axis))<s.half.x+pad&&std::abs(dot(d,V2{-s.axis.z,s.axis.x}))<s.half.z+pad)return false;
 }
 int low=ceiling,high=0;constexpr int step=4;bool crush=crushWire&&!impl->wires.empty();
 auto liveWire=[&](uint32_t id){return id&&impl->structures[id-1].kind==Build::Wire;};
 for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){float dx=std::max({x*Pitch-p.x,0.f,p.x-(x+1)*Pitch}),dz=std::max({z*Pitch-p.z,0.f,p.z-(z+1)*Pitch});if(dx*dx+dz*dz>r*r)continue;auto&c=impl->col(*this,x,z);int h=c.land;
  if(crush&&h&&liveWire(impl->ownerAt(*this,x,h-1,z))){do{--h;}while(h&&(!impl->isLand(*this,c,x,h-1,z)||liveWire(impl->ownerAt(*this,x,h-1,z))));}
  if(!h||get(x,h-1,z)==Mat::Water)return false;
  low=std::min(low,h);high=std::max(high,h);if(high-low>step)return false;
  for(int y=h+2;y<std::min<int>(c.top,h+11);++y){
   Mat m=get(x,y,z);if(m==Mat::Leaf||m==Mat::Air||m==Mat::Fabric)continue;
   if(y>=h+step&&!crush)return false;
   auto owner=impl->ownerAt(*this,x,y,z);if(crush&&liveWire(owner))continue;
   bool trap=owner&&impl->structures[owner-1].kind==Build::TankTrap;
   if(y>=h+step||trap)return false;
  }}
 return true;
}
bool World::wireContact(V2 from,V2 to,float radius,bool crush){
 auto& a=*impl;if(a.wires.empty())return false;
 V2 sweep=to-from;float sq=dot(sweep,sweep),inv=sq>0?1.f/sq:0.f;bool contact=false;
 int lx=cell(std::min(from.x,to.x)-radius),hx=int(std::ceil((std::max(from.x,to.x)+radius)*BrickEdge));
 int lz=cell(std::min(from.z,to.z)-radius),hz=int(std::ceil((std::max(from.z,to.z)+radius)*BrickEdge));
 // Cutting the last strand removes this ID by swap/pop. Reverse iteration
 // keeps every unrelated belt reachable without preserving dead command slots.
 for(size_t i=a.wires.size();i-->0;){
    auto id=a.wires[i];const auto& s=a.structures[id-1].stamp;
    int x0=std::max(lx,s.x0),x1=std::min(hx,s.x1),z0=std::max(lz,s.z0),z1=std::min(hz,s.z1);
    if(x0>=x1||z0>=z1)continue;
    for(int z=z0;z<z1;++z)for(int x=x0;x<x1;++x){
      V2 q{(x+.5f)*Pitch,(z+.5f)*Pitch};V2 d=q-(from+sweep*sat(dot(q-from,sweep)*inv));
      if(dot(d,d)>radius*radius)continue;
      for(int y=s.y0;y<s.y1;++y)if(a.ownerAt(*this,x,y,z)==id){
        if(!crush)return true;set(x,y,z,Mat::Air);contact=true;
      }
    }
 }
 return contact;
}
bool World::canPlace(Build kind,V2 p,float yaw)const{
 auto half=spec(kind).half;Frame f(p,yaw);Rect r=bounds(f,-half.x,-half.z,half.x,half.z);
 if(r.x0<0||r.z0<0||r.x1>size*8||r.z1>size*8)return false;
 V2 ux{f.k,-f.s},uz{f.s,f.k};
 for(uint32_t id:impl->reservations){const auto& b=impl->structures[id-1];V2 vx=b.axis,vz{-vx.z,vx.x},delta=p-b.center;bool apart=false;
  for(V2 axis:{ux,uz,vx,vz}){float support=half.x*std::abs(dot(ux,axis))+half.z*std::abs(dot(uz,axis))+b.half.x*std::abs(dot(vx,axis))+b.half.z*std::abs(dot(vz,axis));if(std::abs(dot(delta,axis))>=support){apart=true;break;}}
  if(!apart)return false;}
 int lo=ceiling,hi=0;bool found=false;float margin=Pitch*.5f*(std::abs(f.k)+std::abs(f.s));
 for(int z=r.z0;z<r.z1;++z)for(int x=r.x0;x<r.x1;++x){auto q=f.point((x+.5f)*Pitch,(z+.5f)*Pitch);if(std::abs(q.x)>=half.x+margin||std::abs(q.z)>=half.z+margin)continue;
  auto&c=impl->col(*this,x,z);if(!c.land||c.top!=c.land||get(x,c.land-1,z)==Mat::Water)return false;lo=std::min(lo,int(c.land));hi=std::max(hi,int(c.land));if(hi-lo>5)return false;found=true;}
 return found;
}
#include "world_shapes.inl"
#include "world_groves.inl"
#include "world_litter.inl"
#include "world_dynamics.inl"
} // namespace vf
