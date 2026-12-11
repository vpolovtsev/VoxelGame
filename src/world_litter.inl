namespace {
constexpr float paperSkin=.004f;
struct PaperBed {float h=0;V2 slope{};Mat mat=Mat::Air;};
// Fast path for exposed land, including the authored sub-voxel residual. A steep
// cut is not a height field. Start its vertical ray at the sheet, NOT the roof
// of the map: bridges, collapsed interiors and overheads stay overhead.
PaperBed paperBed(const World& w,V2 p,float start){
 const int n=w.size*8,x=cell(p.x),z=cell(p.z);if(unsigned(x)>=unsigned(n)||unsigned(z)>=unsigned(n))return {};
 const float land=w.ground(p),top=w.height(p);
 if(land>0 && start>=land-.08f && (top==land || (start>=land && start<top &&
    w.get(x,cell(start),z)==Mat::Air && !w.cast({{p.x,start,p.z},{0,-1,0}},std::max(0.f,start-land-.0001f)).hit))){
  auto height=[&](int ix,int iz){return (w.landSkin[std::clamp(ix,0,n-1)+n*std::clamp(iz,0,n-1)]&65535u)/1024.f;};
  float u=p.x*8-.5f,v=p.z*8-.5f;int a=fi(u),b=fi(v);u-=a;v-=b;
  float h0=height(a,b),h1=height(a+1,b),h2=height(a,b+1),h3=height(a+1,b+1);
  if(std::min({h0,h1,h2,h3})>0 && std::max({std::abs(h1-h0),std::abs(h2-h0),std::abs(h3-h1),std::abs(h3-h2)})<.222f){
   float low=h0+u*(h1-h0),high=h2+u*(h3-h2);
   return {low+v*(high-low),{8*((1-v)*(h1-h0)+v*(h3-h2)),8*(high-low)},skinMaterial(w.landSkin[x+n*z])};
  }
 }
 Ray ray{{p.x,start,p.z},{0,-1,0}};auto h=w.castView(ray,start+.01f,false,Atmos{},Biome::City,0);
 if(!h.hit)return {};
 V2 slope=h.normal.y>.58f?xz(h.normal)*(-1.f/h.normal.y):V2{};
 return {h.point.y,slope,h.material};
}
// Newsprint is fuel even on bare paving. It burns itself, not the street
// beneath it, and a flame on an elevated roof cannot light a paper below.
void lightPaper(const World& w,std::vector<PaperSheet>& sheets,V2 pos,float amount){
 float reach=.16f+.55f*sat(amount),h=w.height(pos);
 for(auto& s:sheets){if(s.burning||s.wetness+.8f*s.snow>.60f)continue;
  V3 d={pos.x-s.pos.x,h-s.pos.y,pos.z-s.pos.z};float r2=dot(d,d);if(r2>reach*reach)continue;
  if(r2>.0256f&&w.cast({s.pos+V3{0,.085f,0},d},std::sqrt(r2)-.12f).hit)continue;
  s.burning=true;
 }
}
// The anchor may already be over a broken curb while the trailing half of
// the sheet still rests on its lip. Seat the folded footprint on its highest
// reachable contact. A wall or roof above the probe is not a paper floor.
struct PaperFoot {
 V2 across,along;
 explicit PaperFoot(const PaperSheet& s){
  float c=std::cos(s.yaw),v=std::sin(s.yaw);
  across=V2{c,-v}*(s.half.x*std::cos(s.roll));along=V2{v,c}*s.half.z;
 }
 PaperBed seat(const World& w,V2 p,float start)const{
  PaperBed b=paperBed(w,p,start);const V2 grade=b.slope;
  for(V2 side:{along+across,along-across,across-along,(across+along)*(-1)}){
   V2 q=p+side;float dy=dot(grade,side),top=w.height(q);
   // Avoid detailed contact tests in flight or for a corner over free air.
   if(top+.09f<start-.38f+dy || top+.09f<=b.h+dy)continue;
   auto corner=paperBed(w,q,start+dy);
   if(corner.mat!=Mat::Air && corner.h>dy+b.h && corner.h<start+dy-.002f){
    b.h=corner.h-dy;b.mat=corner.mat;
   }
  }
  return b;
 }
};
// Test the finite sheet against neighboring cells rather than just tracing its
// anchor. Move by at most half a cell per substep; tangential motion survives
// a wall hit. Clearance follows the local land plane, not the column maximum.
bool paperBlocked(const World& w,V3 base,float radius,float tall,V2 slope){
 if(base.x-radius<0||base.z-radius<0||base.x+radius>=w.size||base.z+radius>=w.size)return true;
 for(int z=cell(base.z-radius);z<=cell(base.z+radius);++z)for(int x=cell(base.x-radius);x<=cell(base.x+radius);++x){
  V2 c{(x+.5f)*Pitch,(z+.5f)*Pitch};float dx=std::clamp(c.x-base.x,-radius,radius),dz=std::clamp(c.z-base.z,-radius,radius);
  float low=base.y+dot(slope,V2{dx,dz})+.024f;
  float land=w.ground(c),top=w.height(c);if(top<low)continue;
  if(land>low+.101f && w.get(x,cell(low),z)!=Mat::Air)return true;
  if(top<=land)continue;
  for(int y=std::max(cell(low),cell(land));y<=cell(low+tall)&&y<cell(top);++y)if(w.get(x,y,z)!=Mat::Air)return true;
 }
 return false;
}
void paperImpulse(const World& w,std::vector<PaperSheet>& sheets,V3 origin,V3 direction,float power,float radius,Blow blow){
 const float reach=radius*(blow==Blow::Blast?2.45f:1.65f)+.18f;
 for(auto& s:sheets){
  V3 tip=s.pos+V3{0,.055f,0},d=tip-origin;float dist=len(d);if(dist>=reach)continue;
  // Backtrace from free air: the strike itself is often inside the struck cell.
  if(dist>.22f && w.cast({tip,origin-tip},dist-.20f).hit)continue;
  float pull=(1-dist/reach)*std::min(2.7f,.72f+std::sqrt(power))*(1-.82f*s.wetness)*(1-.81f*s.snow);
  V2 out=norm(xz(d));if(!dot(out,out))out=norm(xz(direction));
  s.velocity.x+=pull*out.x;s.velocity.z+=pull*out.z;s.velocity.y=std::max(s.velocity.y,1.22f*pull);
  s.spin=(s.seed&1?1.f:-1.f)*(2+pull);s.cooldown=.65f;
  if(blow==Blow::Incendiary && dist<radius*1.6f && s.wetness+.75f*s.snow<.58f){s.burning=true;s.burn=std::max(s.burn,.035f);}
 }
}
void tickPaper(const World& w,std::vector<PaperSheet>& sheets,const Atmos& air,uint32_t tick,float dt){
 float rain=air.weather==Weather::Rain?sat(air.intensity):0,snow=air.weather==Weather::Snow?sat(air.intensity):0;
 V2 wind=air.wind;float speed=len(wind);V2 down=speed>0?wind*(1/speed):V2{};speed=std::min(speed,4.f);float t=tick*dt;
 for(size_t i=0;i<sheets.size();){
  auto& s=sheets[i];s.previous=s.pos;s.prior=s;
  const PaperFoot foot(s);PaperBed bed=foot.seat(w,xz(s.pos),s.pos.y+.11f);auto surf=w.conditions(xz(s.pos));
  bool contact=s.pos.y<=bed.h+paperSkin+.014f && bed.mat!=Mat::Air;
  bool water=contact&&bed.mat==Mat::Water,sky=w.height(xz(s.pos))<=s.pos.y+.13f;
  float drip=sky?rain:0,frost=sky?snow:0;
  s.snow=sat(s.snow+dt*(frost*.27f-(.022f+.025f*std::max(0.f,air.temperature)+.5f*drip)*s.snow));
  if(contact&&sky)s.snow=std::max(s.snow,surf.snow*.72f);
  float soak=drip*.70f+(contact&&sky?surf.wet*.65f:0);if(water)s.wetness=1;
  else s.wetness=sat(s.wetness+dt*(soak*(1-s.wetness)-(.022f+.0014f*std::max(0.f,air.temperature))*s.wetness*(1-drip)));
  if(s.wetness+.8f*s.snow>.60f)s.burning=false;
  else if(contact&&sky&&surf.fire>.14f)s.burning=true;
  if(s.burning)s.burn+=dt*(.49f-.32f*s.wetness);
  // A pour or falling section can bury a sheet between ticks. Do not lift
  // it through an interior volume looking for its new column top.
  const int ix=cell(s.pos.x),iz=cell(s.pos.z);
  bool buried=w.get(ix,cell(s.pos.y+.035f),iz)!=Mat::Air && w.get(ix,cell(s.pos.y+.109f),iz)!=Mat::Air;
  if(buried || s.burn>=1 || (!contact && s.pos.y<-.18f)){
   if(i+1!=sheets.size())s=sheets.back();sheets.pop_back();continue;
  }
  float exposure=1;
  if(speed>.02f){auto h=w.cast({s.pos+V3{0,.23f,0},{-down.x,.05f,-down.z}},1.75f);
   if(h.hit)exposure=.035f+.20f*h.distance/1.75f;}
  float gust=.60f+.34f*std::sin(t*1.48f+s.phase+.31f*s.pos.x+.19f*s.pos.z)+.21f*std::sin(.73f*t+.7f*s.phase);
  float dry=(1-s.wetness)*(1-s.snow),drive=speed*exposure*gust;
  s.cooldown=std::max(0.f,s.cooldown-dt);
  if(contact && !water && s.cooldown==0 && drive*dry*dry>.69f){
   s.velocity.y=std::max(s.velocity.y,std::min(2.f,.55f+.91f*drive)*dry);
   s.spin=(s.seed&1?1.f:-1.f)*(2.6f+2*drive);s.cooldown=.94f+.18f*std::sin(s.phase);
  }
  bool lifted=!contact || s.velocity.y>.08f;
  float slide=water?.052f:lifted?.83f:bed.mat==Mat::Ice?.69f:.40f;
  V2 target=down*(drive*slide*(water?1.f:dry*dry));
  if(!lifted&&!water&&drive*dry*dry<.16f)target={};
  float response=lifted?1.9f:water?2.1f:4.f+4.f*(1-dry);
  V2 drift=xz(s.velocity)+(target-xz(s.velocity))*std::min(1.f,dt*response);
  if(!dot(target,target)&&dot(drift,drift)<.0001f)drift={};
  float driftSpeed=len(drift);if(driftSpeed>3.f){drift=drift*(3/driftSpeed);driftSpeed=3;}
  s.velocity.x=drift.x;s.velocity.z=drift.z;s.velocity.y=std::max(-3.f,s.velocity.y-dt*(3.4f+1.8f*(1-dry)));
  float radius=len(s.half),tall=.018f+std::abs(std::sin(s.roll))*2*s.half.x;
  int steps=std::max(1,int(std::ceil(std::max(driftSpeed,std::abs(s.velocity.y))*dt/(Pitch*.5f))));float h=dt/steps;
  for(int j=0;j<steps;++j){
   if(s.velocity.y>0){V3 up=s.pos;up.y+=h*s.velocity.y;
    if(paperBlocked(w,up,radius,tall,s.slope))s.velocity.y=0;else s.pos.y=up.y;}
   auto move=[&](float& axis,float& v){if(!v)return;float from=axis;axis+=h*v;
    if(paperBlocked(w,s.pos,radius,tall,s.slope)){axis=from;v=0;return;}
    auto next=foot.seat(w,xz(s.pos),s.pos.y+.11f);
    if(next.h>s.pos.y+.089f){axis=from;v=0;return;}bed=next;
   };
   move(s.pos.x,s.velocity.x);move(s.pos.z,s.velocity.z);
   if(s.velocity.y<=0)s.pos.y+=h*s.velocity.y;
   if(bed.mat!=Mat::Air && s.pos.y<=bed.h+paperSkin){s.pos.y=bed.h+paperSkin;s.velocity.y=0;s.slope=bed.slope;}
  }
  if(s.pos.y>bed.h+paperSkin+.016f){s.slope=s.slope*std::max(0.f,1-6*dt);s.roll+=dt*s.spin;s.yaw+=dt*(.35f*s.spin+.22f*drive);}
  else {s.roll-=std::remainder(s.roll,Pi)*std::min(1.f,dt*(7+2*s.wetness));s.spin*=.55f;s.yaw+=dt*.30f*len(xz(s.velocity))*(s.seed&1?1.f:-1.f);}
  ++i;
 }
}
}
void World::addPaper(V2 p,uint32_t seed){
 Dice rng{seed};PaperSheet sheet;sheet.seed=seed;float scale=.90f+.20f*rng.next();
 sheet.half=V2{(seed&4)?.084f:.065f,.106f}*scale;float r=len(sheet.half);
 if(p.x<r||p.z<r||p.x+r>=size||p.z+r>=size)return;
 sheet.yaw=rng.next()*2*Pi;sheet.phase=rng.next()*2*Pi;
 auto bed=PaperFoot(sheet).seat(*this,p,ground(p)+.12f);if(bed.mat==Mat::Air)return;
 sheet.slope=bed.slope;sheet.pos={p.x,bed.h+paperSkin,p.z};
 if(paperBlocked(*this,sheet.pos,r,.012f,sheet.slope))return;
 auto s=conditions(p);sheet.wetness=bed.mat==Mat::Water?1.f:s.wet*.8f;sheet.snow=s.snow*.72f;
 sheet.previous=sheet.pos;sheet.prior=sheet;
 impl->paper.push_back(sheet);if(impl->previewReady)impl->previewPaper.push_back(sheet);
}
const std::vector<PaperSheet>& World::papers(bool preview)const{return preview&&impl->previewReady?impl->previewPaper:impl->paper;}
PaperPose World::paperPose(const PaperSheet& s,float a){
 a=sat(a);auto blend=[a](float l,float r){return l+(r-l)*a;};
 return {s.previous+(s.pos-s.previous)*a,s.prior.slope+(s.slope-s.prior.slope)*a,blend(s.prior.yaw,s.yaw),blend(s.prior.roll,s.roll),
         blend(s.prior.wetness,s.wetness),blend(s.prior.burn,s.burn),blend(s.prior.snow,s.snow)};
}
bool World::paperVisible(const PaperSheet& s,const uint16_t* vision,uint16_t bit)const{
 if(!bit)return true;if(!vision)return false;
 // A one-tick swept box is smaller than an intel sector; check the actual
 // crossed cells, including both endpoint footprints and folded/curled tips.
 const int n=(size+2)/3;float r=len(s.half)+.008f;
 int x0=std::max(0,fi((std::min(s.pos.x,s.previous.x)-r)/3)),x1=std::min(n-1,fi((std::max(s.pos.x,s.previous.x)+r)/3));
 int z0=std::max(0,fi((std::min(s.pos.z,s.previous.z)-r)/3)),z1=std::min(n-1,fi((std::max(s.pos.z,s.previous.z)+r)/3));
 for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)if(!(vision[x+n*z]&bit))return false;
 return true;
}
void World::stepPaperPreview(float dt,const Atmos& air){
 auto& a=*impl;if(dt<=0 || (!a.previewReady&&a.paper.empty()))return;
 if(!a.previewReady){a.previewPaper=a.paper;a.previewReady=true;}
 if(a.previewPaper.empty())return;a.previewRemainder+=dt;
 while(a.previewRemainder+1.e-6f>=SimulationStep){a.previewRemainder=std::max(0.f,a.previewRemainder-SimulationStep);tickPaper(*this,a.previewPaper,air,++a.previewTick,SimulationStep);}
}
float World::paperPreviewAlpha()const{return sat(impl->previewRemainder/SimulationStep);}
