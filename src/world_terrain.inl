// Exposed geological skin only. A roof, an unsupported cap (including one
// over water), and the underside of a tunnel still use voxel contacts.
namespace {
float compliance(Mat m){
 switch(m){
 case Mat::Sand:return 1.10f;case Mat::Grass:case Mat::Soil:return 1.f;
 case Mat::Clay:return .84f;case Mat::Aggregate:return .78f;case Mat::Rubble:return .69f;
 case Mat::Asphalt:return .55f;case Mat::Rock:return .42f;case Mat::Concrete:return .38f;
 case Mat::Bedrock:return .18f;default:return 0;
 }
}
int skinUnits(const Column& c){return int(c.land)*skinStep+c.residual;}
bool boundCourse(Mat m){return m==Mat::Asphalt||m==Mat::Concrete||m==Mat::Rock||m==Mat::Bedrock;}
struct CatchSite {int x,z;float weight;};
struct RimSite {int x,z;float weight;int units;};
}
bool World::Impl::openBed(const World&w,int x,int z)const{
 const auto& c=col(w,x,z);return c.land&&c.land==c.top&&c.base>=c.land&&
     compliance(w.get(x,c.land-1,z))>0&&!ownerAt(w,x,c.land-1,z);
}
// Integer height quanta are also volume quanta (all fine columns have the
// same area). Only crossing half a pitch adds/removes a solid. Loose beds mix
// at the surface; a dusting on a bound course doesn't replace the course.
int World::Impl::shiftBed(World&w,int x,int z,int delta,Mat coat,BedMass* cut,bool compression){
 auto& c=col(w,x,z);int start=skinUnits(c),level=start;
 int target=std::clamp(start+delta,skinStep/2,WorldHeight*skinScale);
 while(level>target){
  int y=c.land-1;Mat m=w.get(x,y,z);
  if(!compliance(m)||!isLand(w,c,x,y,z)||ownerAt(w,x,y,z))break;
  int boundary=c.land*skinStep-skinStep/2,stop=std::max(target,boundary);
  if(cut)(*cut)[int(m)]+=level-stop;
  level=stop;if(level==target)break;
  // Never let a partial cut replace the upper face of a buried prop with
  // ground, or descend through an air interval to a different support.
  Mat below=y?w.get(x,y-1,z):Mat::Air;
  if(!y||!isLand(w,c,x,y-1,z)||!compliance(below)||ownerAt(w,x,y-1,z)||(coat!=Mat::Air&&!earth(below)))break;
  w.writeVoxel(x,y,z,Mat::Air,false);
 }
 // A shallow subsequent scrape can remove only part of a previous dusting.
 int dust=level<start&&c.compacted&&boundCourse(w.get(x,c.land-1,z))?std::max(0,int(c.compacted)+level-start):0;
 if(target>start){
  int end=(target+skinStep/2)/skinStep;
  if(end==c.land){
   Mat support=w.get(x,c.land-1,z);
   if(boundCourse(support)){
    // Hard beds take no pressure compaction. In that same byte retain the
    // accumulated skim until it makes a grain layer (~1/16 of a course).
    // Crossing a course always places real incoming material above the seal.
    int skim=c.compacted+target-start;
    if(skim<skinStep/16){dust=skim;coat=Mat::Air;}
   }
  }
  while(c.land<end)w.writeVoxel(x,c.land,z,coat,false);
  level=target;
 }
 if(level==start)return 0;
 if(!compression)replaceSubstrate(w,x,z);
 if(coat!=Mat::Air)w.writeVoxel(x,c.land-1,z,coat,false);
 c.residual=int8_t(level-int(c.land)*skinStep);c.compacted=uint8_t(dust);
 auto& texel=w.landSkin[x+wide(w)*z];texel=packSkin(texel,c,w.get(x,c.land-1,z));
 skinChanged(w,tile(w,x,z));
 // A settled stance needs replanting on a residual-only edit. Its local
 // revision is separate from the global occupancy graph's walkEpoch.
 walkEdits[(x/64)+(z/64)*regions]=++stanceSerial;return level-start;
}
#include "world_terrain_ray.inl"
// An airborne packet of loose fines spreads its actual volume over a small
// contact patch. Other fragments, or contact with a wall/roof/cave, retain
// the ordinary solid-grain path; never project the impact onto ground below.
bool World::Impl::spreadClod(World&w,V3 p,Mat m,int count){
 if(!granular(m)&&m!=Mat::Rubble)return false;
 int cx=cell(p.x),cz=cell(p.z);if(!inBed(w,cx,cz)||!openBed(w,cx,cz))return false;
 int h=col(w,cx,cz).land;if(std::abs(p.y-w.terrainSupport(xz(p)))>Pitch*.6f)return false;
 constexpr int reach=2;std::array<CatchSite,25> sites;int used=0;float total=0;
 for(int z=cz-reach;z<=cz+reach;++z)for(int x=cx-reach;x<=cx+reach;++x){
  if(!inBed(w,x,z)||!openBed(w,x,z)||std::abs(int(col(w,x,z).land)-h)>1)continue;
  V2 q{(x+.5f)*Pitch-p.x,(z+.5f)*Pitch-p.z};float k=1-dot(q,q)/(4*Pitch*Pitch);if(k<=0)continue;
  sites[used++]={x,z,k*k};total+=k*k;
 }
 int units=count*skinStep,placed=0;float running=0;
 for(int i=0;i<used;++i){const auto& s=sites[i];running+=s.weight;
  int end=int(std::lround(units*(running/total)));if(end>placed)shiftBed(w,s.x,s.z,end-placed,m);placed=end;
 }
 return true;
}
void World::pressContact(V2 pos,float yaw,float halfWidth,float halfLength,bool vehicle){
 if(!size||halfWidth<=0||halfLength<=0)return;
 Frame f(pos,yaw);
 // A point contact has a finite reconstruction footprint. Otherwise a narrow
 // tire/boot passing between two column centers would leave no pressure at all.
 float rx=halfWidth+Pitch*.71f,rz=halfLength+Pitch*.71f;auto clip=bounds(f,-rx,-rz,rx,rz);
 bool changed=false,spray=false;
 int tx0=std::max(0,clip.x0)/8,tz0=std::max(0,clip.z0)/8;
 int tx1=std::min(size*8,clip.x1),tz1=std::min(size*8,clip.z1);
 for(int tz=tz0;tz*8<tz1;++tz)for(int tx=tx0;tx*8<tx1;++tx){
  int t=tx+size*tz;auto& s=surface[t];bool touched=false;
  for(int z=std::max(tz*8,clip.z0);z<std::min((tz+1)*8,tz1);++z)
   for(int x=std::max(tx*8,clip.x0);x<std::min((tx+1)*8,tx1);++x){
    V2 q=f.point((x+.5f)*Pitch,(z+.5f)*Pitch);float u=q.x/rx,v=q.z/rz,k=1-u*u-v*v;
    if(k<=0)continue;auto& c=impl->col(*this,x,z);
    if(!c.land||c.top!=c.land||impl->ownerAt(*this,x,c.land-1,z))continue;
    Mat m=get(x,c.land-1,z);if(!compliance(m)&&m!=Mat::Ice)continue;touched=true;
    if(!earth(m)||c.base<c.land)continue;
    int prior=c.compacted;float soft=m==Mat::Sand?.9f:.23f+.77f*s.wet;
    // A boot bends a dry sward; it doesn't peel the turf off an entire
    // support cell. The fitted sole still marks blades and snow. Once the
    // root mat is waterlogged, loads can churn the mineral bed underneath.
    if(!vehicle&&m==Mat::Grass)soft*=sat((s.wet-.52f)/.32f);
    int cap=int(std::lround((vehicle?187:49)*soft*k));
    int dose=std::min(cap-prior,int(std::lround((vehicle?110:30)*soft*k)));
    if(dose<=0)continue;
    Mat coat=s.wet>.52f&&m!=Mat::Sand?Mat::Clay:m==Mat::Grass?Mat::Soil:m;
    int lowered=-impl->shiftBed(*this,x,z,-dose,coat,nullptr,true);c.compacted=uint8_t(prior+lowered);
    if(!spray&&lowered&&s.wet>.60f&&s.track<.10f){spray=true;effects.push_back({FxKind::Track,Mat::Clay,{(x+.5f)*Pitch,skinUnits(c)/float(skinScale),(z+.5f)*Pitch},{-f.s*.36f,.51f,-f.k*.36f},vehicle?.58f:.26f,mix(t+impl->clock)});}
   }
  if(!touched)continue;
  float mark=(vehicle?.29f:.13f)*(.54f+.46f*s.wet);auto old=s;
  s.track=sat(s.track+mark);s.trackX=f.s;s.trackZ=f.k;s.scuff=sat(s.scuff+mark*.33f);s.snow=std::max(0.f,s.snow-.14f);
  if(s.track!=old.track||s.trackX!=old.trackX||s.trackZ!=old.trackZ||s.scuff!=old.scuff||s.snow!=old.snow){impl->surfaceChanged(*this,t);changed=true;}
 }
 if(changed)impl->publishSurface(*this);
}
void World::track(V2 pos,float yaw,bool heavy){
 if(!heavy){pressContact(pos,yaw,.075f,.14f,false);return;}
 Frame f(pos,yaw);for(float x:{-.315f,.315f})pressContact(f.world(x,0),yaw,.085f,.39f,true);
}
