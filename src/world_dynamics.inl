namespace {
constexpr int adjacent[6][3]={{0,-1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{0,1,0}};
bool metal(Mat m){return m==Mat::Steel||m==Mat::RoofSheet;}
FxKind fragments(Mat m){
 if(earth(m)||m==Mat::Plaster)return FxKind::Dust;
 if(fibrous(m)||m==Mat::Char)return FxKind::Splinters;
 if(metal(m))return FxKind::Sparks;
 return m==Mat::Water?FxKind::Splash:FxKind::Chips;
}
// Only a fragment large enough to occupy a cell returns to the solid bed.
// Fines from brittle facings are carried by the material's dust/chip event.
Mat loose(Mat m){
 switch(m){
 case Mat::Grass:return Mat::Soil;
 case Mat::Asphalt:return Mat::Aggregate;
 case Mat::TileRoof:return Mat::Clay;
 case Mat::Bedrock:case Mat::Rock:case Mat::Brick:case Mat::Concrete:return Mat::Rubble;
 case Mat::Plaster:case Mat::Glass:return Mat::Air;
 default:return m;
 }
}
bool granular(Mat m){return earth(m)||m==Mat::Aggregate;}
struct GrainSite {int x,y,z;};
bool inBed(const World&w,int x,int z){return unsigned(x)<unsigned(w.size*8)&&unsigned(z)<unsigned(w.size*8);}
// Start in air on the contact side. The first occupied cell below is the
// support, even under a roof or inside a breached wall.
void descend(const World&w,GrainSite& s){while(s.y>0&&w.get(s.x,s.y-1,s.z)==Mat::Air)--s.y;}
bool downhill(const World&w,GrainSite& s,uint32_t order){
 if(!s.y)return false;
 GrainSite best=s;
 for(int j=0;j<4;++j){
  const auto& d=adjacent[1+((order+j)&3)];int x=s.x+d[0],z=s.z+d[2];
  if(!inBed(w,x,z)||w.get(x,s.y,z)!=Mat::Air||w.get(x,s.y-1,z)!=Mat::Air)continue;
  GrainSite next{x,s.y-1,z};descend(w,next);if(next.y<best.y)best=next;
 }
 if(best.y==s.y)return false;s=best;return true;
}
void settlePacket(World&w,GrainSite s,Mat mat,int count,uint32_t seed){
 if(!inBed(w,s.x,s.z)||mat==Mat::Air)return;
 s.y=std::clamp(s.y,0,ceiling);
 GrainSite contact=s;
 for(int j=0;j<count;++j){
  uint32_t order=mix(seed+uint32_t(j));
  if(w.get(s.x,s.y,s.z)!=Mat::Air){
   // Contact filled by the previous grain. Fan along a free face, don't
   // move up through a wall or a floor to find somewhere to put the rest.
   GrainSite next=s;int closest=-1;
   for(int i=0;i<4;++i){
    const auto& d=adjacent[1+((order+i)&3)];int x=s.x+d[0],z=s.z+d[2];
    if(!inBed(w,x,z)||w.get(x,s.y,z)!=Mat::Air)continue;
    int dx=x-contact.x,dz=z-contact.z,dist=dx*dx+dz*dz;
    if(closest<0||dist<closest){next={x,s.y,z};closest=dist;}
   }
   if(closest>=0)s=next;
   else{if(s.y+1>=ceiling||w.get(s.x,s.y+1,s.z)!=Mat::Air)break;++s.y;}
  }
  descend(w,s);
  while(downhill(w,s,order))order>>=2;
  if(s.y==ceiling)break;
  if(!j)contact=s;
  w.set(s.x,s.y,s.z,mat);
 }
}
// One continuous fracture envelope down a sediment column. The interpolated
// controls perturb the bowl at bank scale, not independently at every depth.
float bedReach(int x,int z,uint32_t seed){
 auto sample=[seed](int i,int k){return float(mix(seed^(uint32_t(i)*1597334677u)^(uint32_t(k)*3812015801u))>>8)*(1.f/16777216.f);};
 int i=x>>3,k=z>>3;float u=(x&7)*.125f,v=(z&7)*.125f;
 u=u*u*(3-2*u);v=v*v*(3-2*v);
 float a=sample(i,k),b=sample(i,k+1);
 return .90f+.20f*((1-v)*(a+u*(sample(i+1,k)-a))+v*(b+u*(sample(i+1,k+1)-b)));
}
}
#include "world_terrain.inl"
void World::Impl::detect(World&w){
 if(check.empty())return;
 int n=wide(w);std::sort(check.begin(),check.end());check.erase(std::unique(check.begin(),check.end()),check.end());
 std::unordered_map<uint64_t,uint32_t> visited;std::vector<uint64_t> frontier;uint32_t group=0;
 // Group zero occupies space but cannot carry a load. An edited cell may
 // already have been replaced since the fragment last moved.
 for(const auto& f:falls)for(const auto& c:f.cells)if(w.get(c.x,c.y,c.z)==c.m)visited.emplace(key(w,c.x,c.y,c.z),0);
 auto decode=[n](uint64_t v){return GrainSite{int(v%n),int(v/n/n),int(v/n%n)};};
 for(uint64_t seed:check){auto [x,y,z]=decode(seed);if(y<col(w,x,z).base||!cohesive(w.get(x,y,z))||visited.count(seed))continue;
  ++group;frontier.clear();frontier.push_back(seed);visited.emplace(seed,group);bool anchored=false;
  for(size_t i=0;i<frontier.size()&&!anchored;++i){auto [sx,sy,sz]=decode(frontier[i]);
   for(auto& d:adjacent){
    int nx=sx+d[0],ny=sy+d[1],nz=sz+d[2];if(!valid(w,nx,ny,nz)||!cohesive(w.get(nx,ny,nz)))continue;
    auto k=key(w,nx,ny,nz);auto [mark,fresh]=visited.try_emplace(k,group);
    // Even a fragment flush with the bed can still break up on the next drop.
    if(!fresh&&(mark->second==0||mark->second==group))continue;
    if(!fresh||ny<col(w,nx,nz).base){anchored=true;break;}
    frontier.push_back(k);
   }
  }
  if(!anchored){Falling f;f.seed=mix(uint32_t(seed)^uint32_t(seed>>32));f.cells.reserve(frontier.size());for(auto v:frontier){auto [sx,sy,sz]=decode(v);f.cells.push_back({sx,sy,sz,w.get(sx,sy,sz)});}falls.push_back(std::move(f));}}
 check.clear();
}
void World::Impl::drop(World&w,float dt){
 moving=true;
 for(size_t i=0;i<falls.size();){auto& f=falls[i];f.speed+=8.4f*dt;f.fraction+=f.speed*dt*8;int travel=int(f.fraction);if(!travel){++i;continue;}f.fraction-=travel;
  auto& cells=f.cells;cells.erase(std::remove_if(cells.begin(),cells.end(),[&](auto g){return w.get(g.x,g.y,g.z)!=g.m;}),cells.end());
  for(auto g:cells)w.set(g.x,g.y,g.z,Mat::Air);
  int path=travel;
  for(const auto& g:cells){
   // Moving writes suppress normal neighbor checks. Revisit loads left
   // above the cleared section, including debris that landed on it in flight.
   if(g.y+1<col(w,g.x,g.z).top)enqueue(w,g.x,g.y+1,g.z);
   path=std::min(path,g.y);
   for(int d=1;d<=path;++d)if(w.get(g.x,g.y-d,g.z)!=Mat::Air){path=d-1;break;}
  }
  if(!cells.empty()&&path==travel){
   for(auto& g:cells){g.y-=path;w.set(g.x,g.y,g.z,g.m);}++i;continue;
  }
  // Break only at contact, keeping the section's mixed materials. A plaster
  // facing and its backing need not produce the same residue or impact effect.
  std::sort(cells.begin(),cells.end(),[](Grain a,Grain b){return a.y<b.y;});
  std::array<int,int(Mat::Count)> broken{};std::array<GrainSite,int(Mat::Count)> at{};
  for(auto g:cells){
   g.y-=path;GrainSite s{g.x,g.y,g.z};int m=int(g.m);
   if(broken[m]==0)at[m]=s;++broken[m];
   settlePacket(w,s,loose(g.m),1,f.seed^uint32_t(key(w,g.x,g.y,g.z)));
  }
  Dice rng{f.seed};for(int m=1;m<int(Mat::Count);++m)if(broken[m]){
   auto s=at[m];w.effects.push_back({fragments(Mat(m)),Mat(m),{(s.x+.5f)*Pitch,(s.y+.5f)*Pitch,(s.z+.5f)*Pitch},
    {rng.sym(),.8f,rng.sym()},std::min(2.f,.32f+broken[m]*.004f),mix(f.seed+m)});
  }
  if(i+1<falls.size())std::swap(f,falls.back());falls.pop_back();}
 moving=false;
}
void World::impact(V3 p,V3 dir,float power,Blow blow,uint32_t seed){
 if(!size||power<=0)return;dir=norm(dir);if(dot(dir,dir)<.5f)dir={0,-1,0};power=std::min(power,8.f);Dice rng{seed};bool blast=blow==Blow::Blast;
 float r=blast?(.39f+.38f*std::sqrt(power)+.16f*power):(.14f+.19f*std::sqrt(power));if(blow==Blow::Incendiary)r*=.78f;
 float extent=r*(blast?1.69f:2.08f)+Pitch;std::array<int,int(Mat::Count)> removed{};float rr=r*r;
 if(!impl->paper.empty())paperImpulse(*this,impl->paper,p,dir,power,r,blow);
 auto&a=*impl;
 std::array<V3,int(Mat::Count)> source{};std::array<float,int(Mat::Count)> nearest{};nearest.fill(FLT_MAX);
 Impl::BedMass cut{};std::vector<RimSite> rim;double rimWeight=0;
 // Tear the struck area out of thin cladding. An outer strip may fold
 // through a right angle around a surviving hinge instead of pulverizing.
 float sheetCut=r*(blast?.78f:.62f),foldEdge=sheetCut+Pitch,edgeSq=foldEdge*foldEdge;
 std::vector<std::array<int,3>> lips;
 int y0=std::max(0,cell(p.y-extent)),y1=std::min(ceiling,cell(p.y+extent)+1);
 for(int z=std::max(0,cell(p.z-extent));z<std::min(size*8,cell(p.z+extent)+1);++z)for(int x=std::max(0,cell(p.x-extent));x<std::min(size*8,cell(p.x+extent)+1);++x){
  auto& column=a.col(*this,x,z);int top=std::min(y1,int(column.top)),oldLand=column.land;
  if(top<=y0)continue;
  float dx=(x+.5f)*Pitch-p.x,dz=(z+.5f)*Pitch-p.z,side=dx*dx+dz*dz;
  float bed=bedReach(x,z,seed);
  // Only a strike coupled to the exposed geological surface is a height
  // edit. Deep contacts still bore in 3D; no disk is projected from a roof
  // hit or through a tunnel ceiling. Neighboring columns share one profile.
  float grade=skinUnits(column)/float(skinScale),dy=p.y-grade;
  if(dy>=-r*.82f&&a.openBed(*this,x,z)){
   Mat cap=get(x,oldLand-1,z);float u2=side/(rr*bed*bed);
   float coupling=sat(1-dy*dy/(rr*.82f*.82f));
   if(coupling>0&&u2<1){
    float k=1-u2,depth=r*(blast?.80f:.65f)*compliance(cap)*coupling*k*k;
    int dose=int(std::lround(depth*skinScale));
    if(dose>0){
     a.shiftBed(*this,x,z,-dose,Mat::Air,&cut);
     if(cap==Mat::Grass&&dose>=12&&get(x,column.land-1,z)==Mat::Grass)set(x,column.land-1,z,Mat::Soil);
     float d=side+dy*dy;if(d<nearest[int(cap)]){nearest[int(cap)]=d;source[int(cap)]={(x+.5f)*Pitch,grade,(z+.5f)*Pitch};}
    }
   }else if(coupling>0&&u2<1.52f*1.52f){
    float t=(std::sqrt(u2)-1)/.52f,k=4*t*(1-t),w=k*k*coupling;
    if(w>0){rim.push_back({x,z,w,0});rimWeight+=w;}
   }
   continue;
  }
  for(int y=y0;y<top;++y){
  Mat m=get(x,y,z);if(m==Mat::Air)continue;V3 q{dx,(y+.5f)*Pitch-p.y,dz};float forward=dot(q,dir);V3 across=q-dir*forward;float distance=dot(q,q),scale=1;uint32_t h=mix(uint32_t(Impl::key(*this,x,y,z))^seed);float grain=float(h>>8)*(1.f/16777216.f);
  bool isBed=granular(m)||m==Mat::Water||(m==Mat::Asphalt&&y<oldLand);
  if(isBed){
   distance=side+(blast?std::abs(q.y)*1.24f*r:q.y*q.y);
   scale=bed*(m==Mat::Sand?1.12f:m==Mat::Asphalt?.94f:1.f);
  }else if(fibrous(m)||m==Mat::Char){distance=dot(across,across)*1.38f+forward*forward*(forward<0?2.f:.58f)-q.y*q.y*.29f;scale=.76f+.56f*float(mix(uint32_t(x+631*z)^seed)>>8)*(1.f/16777216.f);}
  else if(m==Mat::Glass||m==Mat::Ice){scale=1.08f+.38f*grain;}
  else if(m==Mat::Leaf||m==Mat::Fabric){scale=1.17f;}
  else if(m==Mat::Plaster){
   // Gypsum spalls across the facing and crumbles readily at the strike.
   distance=.83f*dot(across,across)+1.13f*forward*forward;scale=1.06f+.29f*grain;
  }else if(m==Mat::TileRoof){
   // Neighboring clay voxels fracture in tile-sized groups, with small
   // variations at the broken margins rather than a circular punch.
   uint32_t piece=mix(uint32_t(x/3+1193*(z/3)+7121*(y/2))^seed);
   scale=.88f+.40f*float(piece>>8)*(1.f/16777216.f)+grain*.09f;
  }else if(m==Mat::RoofSheet){
   if(distance>sheetCut*sheetCut){if(distance<=edgeSq)lips.push_back({x,y,z});continue;}
   // The middle is removed below, along with the other persistent sources.
  }
  else {distance=blast?distance:dot(across,across)*1.15f+forward*forward*(forward<0?2.4f:.72f);float block=float(mix(uint32_t((x>>1)+173*(y>>1)+3187*(z>>1))^seed)>>8)*(1.f/16777216.f);scale=(m==Mat::Steel?.42f:m==Mat::Bedrock?.24f:m==Mat::Concrete||m==Mat::Rock?.61f:.78f)*(.73f+.41f*block+.13f*grain);}
  if(m!=Mat::RoofSheet&&distance>rr*scale*scale*(isBed?1.f:.88f+.20f*grain))continue;
  set(x,y,z,Mat::Air);++removed[int(m)];
  float d=side+q.y*q.y;if(d<nearest[int(m)]){nearest[int(m)]=d;source[int(m)]={(x+.5f)*Pitch,(y+.5f)*Pitch,(z+.5f)*Pitch};}
  }
 }
 // Return a material budget, not an invented ring or a shower of full-height
 // beads. Every destination integrates its share of the smooth annulus,
 // including the part too small to account for another occupied cell.
 Impl::BedMass available{};int returned=0;
 for(int j=1;j<int(Mat::Count);++j)if(cut[j]){
  Mat m=Mat(j),residue=loose(m);int units=int(std::lround(cut[j]*(granular(m)?.35f:.23f)));
  available[int(residue)]+=units;returned+=units;
 }
 if(returned&&rimWeight>0){
  // If most of the annulus is blocked, do not squeeze all its volume onto
  // a lone surviving sample. The unplaced material leaves as fine debris.
  double scale=returned/std::max(rimWeight,double(rr)*(BrickEdge*BrickEdge)*1.6);
  int remainder=std::min(returned,int(std::lround(rimWeight*scale)));
  for(auto& s:rim){
   double share=s.weight*scale;s.units=int(share);s.weight=float(share-s.units);remainder-=s.units;
  }
  if(remainder>0){
   // Round the footprint, not a running sum along raster rows. Otherwise
   // carry from a distant site puts single quanta out on the empty fringe.
   auto spatial=[](const RimSite& a,const RimSite& b){return a.z!=b.z?a.z<b.z:a.x<b.x;};
   auto end=rim.begin()+remainder;
   std::nth_element(rim.begin(),end,rim.end(),[&](const RimSite& a,const RimSite& b){
    return a.weight!=b.weight?a.weight>b.weight:spatial(a,b);
   });
   for(auto it=rim.begin();it!=end;++it)++it->units;
   if(std::count_if(available.begin(),available.end(),[](int amount){return amount!=0;})>1)
    std::sort(rim.begin(),rim.end(),spatial); // keep mixed sediment in adjacent runs
  }
  int material=1;
  for(auto& s:rim){
   while(s.units){
    while(!available[material])++material;
    int amount=std::min(s.units,available[material]);a.shiftBed(*this,s.x,s.z,amount,Mat(material));available[material]-=amount;s.units-=amount;
   }
  }
 }
 for(auto lip:lips){
  int x=lip[0],y=lip[1],z=lip[2];uint32_t owner=a.ownerAt(*this,x,y,z);
  int nx=x,ny=y,nz=z;float best=0;
  for(auto& along:adjacent){int hx=x+along[0],hy=y+along[1],hz=z+along[2];
   if(get(hx,hy,hz)!=Mat::RoofSheet||a.ownerAt(*this,hx,hy,hz)!=owner)continue;
   V3 radial{(hx+.5f)*Pitch-p.x,(hy+.5f)*Pitch-p.y,(hz+.5f)*Pitch-p.z};float hinge=dot(radial,radial);
   if(hinge<=edgeSq)continue; // anchor outside the folding strip
   for(auto& normal:adjacent){if(along[0]*normal[0]+along[1]*normal[1]+along[2]*normal[2])continue;
    float push=dir.x*normal[0]+dir.y*normal[1]+dir.z*normal[2],score=hinge*push;
    int fx=hx+normal[0],fy=hy+normal[1],fz=hz+normal[2];
    if(score<=best||!Impl::valid(*this,fx,fy,fz)||get(fx,fy,fz)!=Mat::Air)continue;
    if(owner){const Stamp& s=a.structures[owner-1].stamp;if(fx<s.x0||fy<s.y0||fz<s.z0||fx>=s.x1||fy>=s.y1||fz>=s.z1)continue;}
    nx=fx;ny=fy;nz=fz;best=score;
   }
  }
  if(best>0){a.author=owner;set(nx,ny,nz,Mat::RoofSheet);a.author=0;set(x,y,z,Mat::Air);}
 }
 for(int j=1;j<int(Mat::Count);++j){float chipped=removed[j]+float(cut[j])/skinStep;if(chipped<=0)continue;Mat m=Mat(j);FxKind fx=fragments(m);V3 velocity=dir*(fibrous(m)?1.8f:.46f)+V3{rng.sym()*.6f,1.6f+rng.next(),rng.sym()*.6f};effects.push_back({fx,m,nearest[j]<FLT_MAX?source[j]:p,velocity,std::min(3.2f,.33f+.105f*std::sqrt(chipped)),mix(seed+j)});
  Mat residue=loose(m);if(residue==Mat::Air||m==Mat::Water||m==Mat::Leaf||m==Mat::Fabric)continue;
  bool sediment=granular(residue);
  // Most masonry chips and splinters are sub-pitch; larger falling sections
  // still deliver their actual cells on contact. Sediment returns in short
  // runs of grains that settle together, rather than isolated random beads.
  float returned=earth(m)||m==Mat::Aggregate?.35f:m==Mat::Asphalt?.25f:m==Mat::TileRoof?.14f:.065f;
  int grains=int(removed[j]*returned);float root=std::sqrt(r);
  for(int n=0;n<grains;){
   float angle=2*Pi*rng.next(),horizontal=(blast?(sediment?2.f:1.f):.67f)*root*(.80f+.65f*rng.next());
   float up=(sediment?2.3f:1.25f)*root*(.92f+.47f*rng.next());
   V3 v{std::cos(angle)*horizontal,up,std::sin(angle)*horizontal};
   int packet=std::min(grains-n,sediment?6+int(rng.next()*7):2+int(rng.next()*4));
   a.ejecta.push_back({source[j],v,residue,packet});n+=packet;
  }
 }
 if(blast)effects.push_back({FxKind::Blast,Mat::Air,p,{0,1,0},power,seed});
 else if(blow==Blow::Incendiary){
  // The incandescent contact hangs briefly in air; the delayed soot curls
  // there too, never down at an unrelated projected ground point.
  effects.push_back({FxKind::Flame,Mat::Air,p,dir*(-.8f)+V3{0,.9f,0},power*.78f,seed});
  effects.push_back({FxKind::Smoke,Mat::Char,p,dir*(-.62f)+V3{0,1.12f,0},power*.62f,mix(seed)});
 }
 // Couple weather state to surfaces in three dimensions. A nearby facade can
 // receive heat, but a fireball over empty sky cannot heat the ground below.
 float reach=r*(blow==Blow::Incendiary?2.35f:1.65f)+Pitch,rrHeat=reach*reach;bool changed=false;
 auto gap=[](float point,int index){return std::max({index*Pitch-point,0.f,point-(index+1)*Pitch});};
 for(int tz=std::max(0,fi(p.z-reach));tz<=std::min(size-1,fi(p.z+reach));++tz)
  for(int tx=std::max(0,fi(p.x-reach));tx<=std::min(size-1,fi(p.x+reach));++tx){
   float closest=rrHeat,combustible=rrHeat;
   for(int z=tz*8;z<(tz+1)*8;++z)for(int x=tx*8;x<(tx+1)*8;++x){
    float dx=gap(p.x,x),dz=gap(p.z,z),side=dx*dx+dz*dz;if(side>=rrHeat)continue;
    int top=std::min(int(a.col(*this,x,z).top)-1,cell(p.y+reach)),bottom=std::max(a.openFrom(*this,x,z),cell(p.y-reach));
    for(int y=top;y>=bottom;--y){float dy=gap(p.y,y),d=side+dy*dy;if(d>=rrHeat)continue;Mat m=get(x,y,z);if(m==Mat::Air||!a.exposed(*this,x,y,z))continue;
     closest=std::min(closest,d);if(fuel(m))combustible=std::min(combustible,d);}
   }
   if(closest>=rrHeat)continue;float f=1.f-std::sqrt(closest)/reach;int t=tx+size*tz;auto&s=surface[t];auto old=s;
   s.heat=std::min(180.f,s.heat+f*(blow==Blow::Incendiary?65.f:blast?13.f:2.f)*power);s.scuff=sat(s.scuff+f*(blast?.8f:.23f));s.snow=std::max(0.f,s.snow-f*.36f);
   if(s.heat!=old.heat||s.scuff!=old.scuff||s.snow!=old.snow){a.surfaceChanged(*this,t);changed=true;}
   if(blow==Blow::Incendiary&&combustible<rrHeat)ignite({tx+.5f,tz+.5f},std::min(1.f,.53f+.20f*power)*(1-std::sqrt(combustible)/reach));
  }
 if(changed)a.publishSurface(*this);
}
void World::ignite(V2 p,float amount){
 int x=fi(p.x),z=fi(p.z);if(unsigned(x)>=unsigned(size)||unsigned(z)>=unsigned(size)||amount<=0)return;
 auto&a=*impl;int t=x+size*z;auto&s=surface[t];float dry=sat(1.f-s.wet*1.26f-s.snow*.92f);if(dry<.19f)return;
 if(!a.paper.empty())lightPaper(*this,a.paper,p,amount*dry);
 if(!a.canBurn(*this,t))return;float fire=s.fire,heat=s.heat;s.fire=sat(s.fire+amount*dry);s.heat=std::max(s.heat,25.f+52.f*s.fire);
 bool newlyLit=!a.lit[t];if(newlyLit){a.lit[t]=1;a.flames.push_back(t);}if(newlyLit||s.fire!=fire||s.heat!=heat){a.surfaceChanged(*this,t);a.publishSurface(*this);}
}
void World::Impl::weather(World&w,float dt,const Atmos& air){
 float rain=air.weather==Weather::Rain?sat(air.intensity):0,snow=air.weather==Weather::Snow?sat(air.intensity):0;unsigned phase=weatherPhase++&7;float cooling=1-std::exp(-dt*(.072f+.13f*rain+.006f*len(air.wind)));
 const uint32_t first=uint32_t(w.surface.size()*phase/8),last=uint32_t(w.surface.size()*(phase+1)/8);
 struct alignas(64) Changes {
  std::array<uint32_t,96> isolated;
  uint32_t count=0,lo,hi;
  void record(uint32_t begin,uint32_t end){
   if(!count)lo=begin;
   hi=end;
   if(count+end-begin<=isolated.size())
    for(uint32_t i=begin;i<end;++i)isolated[count+(i-begin)]=i;
   count+=end-begin;
  }
 };
 auto weatherOne=[&](Surface& s){auto old=s;s.heat+=(air.temperature-s.heat)*cooling;
  float melt=std::min(s.snow,dt*(.0038f*std::max(0.f,s.heat)+.08f*rain+.4f*s.fire));s.snow=sat(s.snow-melt+dt*.047f*snow*sat((1.8f-s.heat)/3.2f));
  s.wet=sat(s.wet+melt*.64f+dt*(rain*.103f*(1.10f-s.wet)-(.0021f+.00024f*std::max(0.f,s.heat)+.006f*s.fire)*s.wet));s.track=std::max(0.f,s.track-dt*(.00015f+rain*.0015f+snow*.0038f));s.scuff=std::max(0.f,s.scuff-dt*(.00022f+.001f*rain));
  return s.heat!=old.heat||s.snow!=old.snow||s.wet!=old.wet||s.track!=old.track||s.scuff!=old.scuff;
 };
 // Runs of identical tile states have identical physics, even at a climate
 // transition. Compare every byte (including fire and track axes); varied
 // snow, heat and wheel ruts still take the individual path.
 std::array<Changes,weather::maxStrips> changes;
 const auto lanes=weather::distribute(first,last,changes,[&](uint32_t begin,uint32_t stop,Changes& out){
  for(uint32_t i=begin;i<stop;){
   const uint32_t end=std::min(i+weather::block,stop);
   Surface* row=w.surface.data()+i;
   if(end-i>1 && !std::memcmp(row,row+1,(end-i-1)*sizeof(Surface))){
    Surface next=*row;bool modified=weatherOne(next);
    if(modified || std::memcmp(row,&next,sizeof(Surface)))std::fill(row,row+(end-i),next);
    if(modified)out.record(i,end);
   }else for(uint32_t j=i;j<end;++j)if(weatherOne(w.surface[j]))out.record(j,j+1);
   i=end;
  }
 });
 uint32_t changed=0,lo=last,hi=first;
 for(uint32_t i=0;i<lanes;++i)if(changes[i].count){
  if(!changed)lo=changes[i].lo;
  changed+=changes[i].count;hi=changes[i].hi;
 }
 if(!changed)return;
 if(changed<=changes[0].isolated.size()){
  for(uint32_t i=0;i<lanes;++i)for(uint32_t k=0;k<changes[i].count;++k)surfaceChanged(w,changes[i].isolated[k]);
 }else{auto& b=w.weatherBands[phase];b={b.end?std::min(lo,b.begin):lo,std::max(hi,b.end)};}
 publishSurface(w);
}
void World::Impl::burn(World&w,float dt,const Atmos& air){
 float rain=air.weather==Weather::Rain?sat(air.intensity):0;V2 wind=norm(air.wind);
 for(int i=int(flames.size())-1;i>=0;--i){int t=flames[i],x=t%w.size,z=t/w.size;auto&s=w.surface[t];Dice rng{mix(clock*31253u+t)};
  float oldFire=s.fire,oldHeat=s.heat,oldSnow=s.snow;
  auto extinguish=[&]{s.fire=0;lit[t]=0;flames[i]=flames.back();flames.pop_back();surfaceChanged(w,t);publishSurface(w);};
  float dry=sat(1.f-s.wet*1.17f-s.snow*.9f);s.fire=sat(s.fire+dt*(.38f*dry-.82f*s.wet-.98f*rain-.37f*s.snow));
  if(s.fire<.015f||!food[t]){extinguish();continue;}
  int want=std::max(1,int(dt*(5+24*s.fire)+rng.next())),start=int(rng.next()*64),stride=1+2*int(rng.next()*32);float peak=0;
  for(int k=0;k<64&&want>0&&food[t];++k){int c=(start+k*stride)&63,nx=x*8+(c&7),nz=z*8+(c>>3),y=exposedFuel(w,nx,nz);if(y<0)continue;
   Mat m=w.get(nx,y,nz),ash=m==Mat::Grass?Mat::Soil:fibrous(m)&&rng.next()<.42f?Mat::Char:Mat::Air;w.set(nx,y,nz,ash);peak=std::max(peak,(y+1)*Pitch);--want;}
  if(!peak){extinguish();continue;}
  s.heat=std::min(185.f,s.heat+dt*17.f*s.fire);s.snow=std::max(0.f,s.snow-dt*.42f*s.fire);
  if(!canBurn(w,t)){extinguish();continue;}
  V2 pos{x+.5f,z+.5f};
  if(((clock+t)&3)==0){V3 motion{air.wind.x*.27f,1.1f+s.fire,air.wind.z*.27f};w.effects.push_back({FxKind::Flame,Mat::Wood,{pos.x,peak,pos.z},motion,s.fire,rng.key});if(((clock+t)&7)==0)w.effects.push_back({FxKind::Smoke,Mat::Char,{pos.x,peak+.3f,pos.z},motion,.3f+s.fire,mix(rng.key)});}
  for(int j=1;j<=4;++j){int dx=adjacent[j][0],dz=adjacent[j][2],nx=x+dx,nz=z+dz;if(unsigned(nx)>=unsigned(w.size)||unsigned(nz)>=unsigned(w.size))continue;int nt=nx+nz*w.size;if(!food[nt]||lit[nt])continue;float alignment=wind.x*dx+wind.z*dz;float chance=dt*s.fire*dry*(1-rain)*(.29f+.93f*std::max(0.f,alignment))*(1-w.surface[nt].wet);if(rng.next()<chance)w.ignite({nx+.5f,nz+.5f},.29f+.25f*std::max(0.f,alignment));}
  if(s.fire!=oldFire||s.heat!=oldHeat||s.snow!=oldSnow){surfaceChanged(w,t);publishSurface(w);}}
}
void World::step(float dt,const Atmos& air){if(dt<=0||!size)return;auto&a=*impl;a.remainder+=dt;constexpr float tick=.10f;
 while(a.remainder+1.e-6f>=tick){a.remainder=std::max(0.f,a.remainder-tick);++a.clock;a.weather(*this,tick*8,air);a.burn(*this,tick,air);a.detect(*this);a.drop(*this,tick);
  if(!a.paper.empty())tickPaper(*this,a.paper,air,a.clock,tick);
  for(size_t i=0;i<a.ejecta.size();){auto&c=a.ejecta[i];c.v.x+=(air.wind.x*.35f-c.v.x)*tick*.42f;c.v.z+=(air.wind.z*.35f-c.v.z)*tick*.42f;c.v.y-=7.7f*tick;V3 drift=c.v*tick;float d=len(drift);auto hit=castRelief({c.p,drift},d);V3 next=c.p+drift;
   bool outside=next.x<0||next.x>=size||next.z<0||next.z>=size;if(!hit.hit&&!outside&&next.y>0){c.p=next;++i;continue;}
   if(hit.hit||!outside){
    V3 pos=hit.hit?hit.point-norm(drift)*(Pitch*.02f):next;
    if(!a.spreadClod(*this,pos,c.m,c.grains))settlePacket(*this,{cell(pos.x),cell(pos.y),cell(pos.z)},c.m,c.grains,mix(a.clock+uint32_t(i)));
   }
   if(i+1<a.ejecta.size())std::swap(c,a.ejecta.back());a.ejecta.pop_back();}}
}
