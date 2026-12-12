struct Roster {
 const Unit* first=nullptr;const Building* base=nullptr;const Unit* hoverUnit=nullptr;const Building* hoverBase=nullptr;
 std::array<int,int(Kind::Count)> counts{};int n=0,owned=0,linked=0,squads=0,armed=0,miners=0,fit=0,radios=0,members=0,bogged=0;
 float hp=0,maxHp=0;
};
std::vector<Id> selectedIds,selectedOrder;
Pixel pixel(const View& v,V3 p) const {auto q=v.camera.project(p,v.width,v.height);return {q.x/scale,q.y/scale};}
int myTeam(const Game& g)const{return g.players.empty()?-1:g.players[0].team;}
bool friendly(const Game& g,int player) const{return player>=0&&size_t(player)<g.players.size()&&g.players[player].team==myTeam(g);}
Color ownerColor(const Game& g,int owner) const {return owner>=0&&size_t(owner)<g.players.size()?teamColor(owner,g.players[owner].team,myTeam(g)):secondary;}
Faction faction(const Game& g,int player)const{return player>=0&&size_t(player)<g.players.size()?g.players[player].faction:g.config.faction;}
void meter(Box b,float f,Color c){fill(b,shadow);fill({b.x+1,b.y+1,(b.w-2)*sat(f),b.h-2},c);}
void ownership(float x,float y,const Game& g,int owner,float size){Color c=ownerColor(g,owner);if(owner==0){dotAt(x,y,size+1,deep);dotAt(x,y,size,c);}else if(friendly(g,owner)){fill({x-size-1,y-size-1,size*2+2,size*2+2},deep);outline({x-size,y-size,size*2,size*2},c,1.4f);}else{diamond(x,y,size+1,c,1.55f);}}
void posLine(const View& v,V3 a,V3 b,Color c,float width=1.3f,float alpha=1){auto p=pixel(v,a),q=pixel(v,b);line(p.x,p.y,q.x,q.y,c,width,alpha);}
float surveyGround(const Game& g,V2 p)const{return g.visibleTo(0,p)?g.world.ground(p):g.world.surveyedGround(p);}
void footprint(const Game& g,const View& v,V2 center,Build kind,float yaw,Color c,float height=-1){
 V2 h=spec(kind).half;float co=std::cos(yaw),si=std::sin(yaw);std::array<Pixel,4> ps;
 for(int i=0;i<4;++i){float x=(i==0||i==3)?-h.x:h.x,z=i<2?-h.z:h.z;V2 a{center.x+x*co+z*si,center.z+z*co-x*si};ps[i]=pixel(v,{a.x,height<0?surveyGround(g,a)+.08f:height,a.z});}
 for(int i=0;i<4;i++){auto a=ps[i],b=ps[(i+1)%4];line(a.x,a.y,b.x,b.y,shadow,3,.85f);line(a.x,a.y,b.x,b.y,c,1.5f);fill({a.x-1.7f,a.y-1.7f,3.4f,3.4f},c);}
}
Roster field(const Game& g,const View& v){
 Roster s;if(selectedOrder!=v.selected){selectedOrder=v.selected;selectedIds=v.selected;std::sort(selectedIds.begin(),selectedIds.end());}
 bool hoverCandidate=false;
 for(size_t i=0;i<g.sectors.size();++i){const auto& site=g.sectors[i];bool own=site.team==myTeam(g),seen=g.visibleTo(0,site.pos);float floorY=seen?g.world.ground(site.pos):g.world.surveyedGround(site.pos);auto p=pixel(v,{site.pos.x,floorY+.24f,site.pos.z});if(p.x<0||p.x>W||p.y<0||p.y>H)continue;
  float edge=site.radius*H/v.camera.span,ey=edge*std::sin(v.camera.elevation);
  if(std::abs(cx-p.x)<edge&&std::abs(cy-p.y)<ey){ellipse(p.x,p.y,edge,ey,shadow,2.2f,.75f);ellipse(p.x,p.y,edge,ey,own?teal:paper,1,.83f);}
  Color c=own?teal:seen&&site.team>=0?amber:paper;float rad=std::clamp(site.radius*H/v.camera.span*.13f,6.f,9.f);fill({p.x-rad,p.y-rad,rad*2,rad*2},ink,.92f);outline({p.x-rad,p.y-rad,rad*2,rad*2},c,1);char letter=char('A'+i%26);text({p.x-rad,p.y-rad-1,rad*2,rad*2+2},S(&letter,1),Micro,c,1);if(own)line(p.x-rad,p.y+rad+3,p.x+rad,p.y+rad+3,c,2);if(seen&&site.claim>=0&&site.progress>0&&site.progress<1)meter({p.x-11,p.y+rad+4,22,4},site.progress,site.claim==myTeam(g)?teal:amber);
 }
 for(auto& b:g.buildings){if(b.health<=0||(!friendly(g,b.owner)&&!g.visibleTo(0,b.pos)))continue;bool sel=b.id==v.building;if(sel)s.base=&b;float roof=b.stamp.y1*Pitch;auto q=pixel(v,{b.pos.x,roof+.15f,b.pos.z});if(q.x<-55||q.x>W+55||q.y<-55||q.y>H+55)continue;
  ownership(q.x,q.y-4,g,b.owner,2.6f);if(sel){footprint(g,v,b.pos,b.kind,b.yaw,teal,b.stamp.y0*Pitch+.05f);meter({q.x-20,q.y-13,40,5},b.health,teal);}
  if(sel&&b.owner==0&&(b.kind==Build::Barracks||b.kind==Build::MotorPool||b.kind==Build::Airfield)){auto f=pixel(v,{b.rally.x,surveyGround(g,b.rally)+.1f,b.rally.z});line(q.x,q.y,f.x,f.y,teal,1,.65f);fill({f.x-1,f.y-17,14,18},ink,.87f);glyph(Glyph::Rally,f.x-2,f.y-17,16,teal);}
  if(v.pointValid&&!hoverCandidate){V2 off=v.point-b.pos;float co=std::cos(b.yaw),si=std::sin(b.yaw);auto half=spec(b.kind).half;hoverCandidate=std::abs(off.x*co-off.z*si)<half.x+.15f&&std::abs(off.x*si+off.z*co)<half.z+.15f;}
 }
 const display::PickLens lens(v.camera,v.height);
 for(const auto& u:g.units){
  if(u.hp<=0)continue;
  const auto pose=g.pose(u);const auto& us=spec(u.kind);bool sel=!selectedIds.empty()&&std::binary_search(selectedIds.begin(),selectedIds.end(),u.id);
  V3 sum{};bool detail=sel && afx::infantry(u.kind) && v.camera.span<12.f;
  int shown=display::bodies(g,u,pose,[&](const display::Body& body){
   sum=sum+body.foot;
   if(!hoverCandidate)hoverCandidate=lens.score(body,v.camera.project(body.center,v.width,v.height),v.cursor)<1.f;
  });
  if(!shown)continue;
  if(sel){if(!s.first)s.first=&u;++s.n;s.counts[int(u.kind)]++;s.hp+=u.hp;s.maxHp+=us.hp;s.members+=u.members;if(u.owner==0){++s.owned;s.linked+=int(u.linked);s.bogged+=int(u.bog>0);bool inf=u.kind==Kind::Rifle||u.kind==Kind::AntiTank;if(inf){s.squads++;s.fit+=int(!u.weapon&&u.linked);s.radios+=int(!u.radio);}if(u.linked){if(u.kind!=Kind::Recon&&u.kind!=Kind::Jammer)++s.armed;if(inf||u.kind==Kind::Plane||u.kind==Kind::Artillery)++s.miners;}}}
  auto p=pixel(v,sum*(1.f/shown));float r=std::clamp(us.radius*H/v.camera.span,4.f,41.f),ry=r*std::sin(v.camera.elevation);
  if(p.x<-2*r||p.x>W+2*r||p.y<-2*r||p.y>H+2*r)continue;
  if(sel){Color c=u.linked?teal:amber;if(!detail){ellipse(p.x,p.y,r+2,ry+2,shadow,3);ellipse(p.x,p.y,r+2,ry+2,c,1.45f);meter({p.x-13,p.y-ry-11,26,4.5f},u.hp/std::max(1.f,us.hp),c);}
   if(s.n<=3&&u.moving&&len(u.goal-pose.pos)>1.2f){auto q=pixel(v,{u.goal.x,surveyGround(g,u.goal)+.1f,u.goal.z});line(p.x,p.y,q.x,q.y,c,.9f,.55f);ellipse(q.x,q.y,4,2.8f,c,1);}
  }else ownership(p.x,p.y-ry-3,g,u.owner,1.85f);
 }
 if(hoverCandidate&&!v.dragging&&!v.help&&v.aiming==Action::None){
  const auto h=pickObject(g,v,v.cursor,PickScope::Inspect);
  if(h.unit)s.hoverUnit=g.unit(h.unit);else if(h.building)s.hoverBase=g.building(h.building);
 }
 return s;
}
enum class Siting {Unseen,Blocked,Clear};
Action lastAim=Action::None;Build checkedPlan=Build::HQ;V2 checkedPoint{-100,-100};float checkedYaw=0,checkedAt=-1;Siting siting=Siting::Unseen;
void marker(const Game& g,const View& v){
 if(v.aiming==Action::None||!v.pointValid){lastAim=Action::None;return;}
 bool seen=g.visibleTo(0,v.point);float h=(seen?g.world.ground(v.point):g.world.surveyedGround(v.point))+.1f;auto p=pixel(v,{v.point.x,h,v.point.z});Color c=amber;
 if(v.aiming==Action::Build){
  if(!seen)siting=Siting::Unseen;
  else if(siting==Siting::Unseen||lastAim!=v.aiming||checkedPlan!=v.blueprint||checkedYaw!=v.buildYaw||len(v.point-checkedPoint)>.10f||v.realTime<checkedAt||v.realTime-checkedAt>.18f){
   checkedPoint=v.point;checkedPlan=v.blueprint;checkedYaw=v.buildYaw;checkedAt=v.realTime;siting=g.canBuild(0,v.blueprint,v.point,v.buildYaw)?Siting::Clear:Siting::Blocked;
  }
  c=siting==Siting::Clear?teal:siting==Siting::Blocked?danger:amber;footprint(g,v,v.point,v.blueprint,v.buildYaw,c);
  if(siting==Siting::Blocked){line(p.x-4,p.y-4,p.x+4,p.y+4,c,2);line(p.x-4,p.y+4,p.x+4,p.y-4,c,2);}
  else if(siting==Siting::Unseen){diamond(p.x,p.y,4,c);}
  else{auto half=spec(v.blueprint).half;V2 tip=v.point+V2{std::sin(v.buildYaw),std::cos(v.buildYaw)}*half.z;posLine(v,{v.point.x,h,v.point.z},{tip.x,surveyGround(g,tip)+.1f,tip.z},c,2);}
 }
 else{float pulse=1.f+std::sin(v.realTime*5.f)*.12f;ellipse(p.x,p.y,9*pulse,6*pulse,shadow,3);ellipse(p.x,p.y,9*pulse,6*pulse,c,1.3f);line(p.x-15,p.y,p.x-8,p.y,c,1.6f);line(p.x+8,p.y,p.x+15,p.y,c,1.6f);line(p.x,p.y-12,p.x,p.y-6,c,1.6f);line(p.x,p.y+6,p.x,p.y+12,c,1.6f);}
 lastAim=v.aiming;
}
void drag(const View& v){if(!v.dragging)return;float a=v.dragStart.x/scale,b=v.dragStart.y/scale;Box r{std::min(a,cx),std::min(b,cy),std::abs(cx-a),std::abs(cy-b)};fill(r,teal,.13f);outline(r,shadow,2.7f);outline(r,teal,1.1f);}
void fieldHover(const Game& g,const View& v,const Roster& s){
 if(region(cx,cy)||v.aiming!=Action::None||v.dragging||v.help||(!s.hoverUnit&&!s.hoverBase))return;
 if((s.hoverUnit&&s.n==1&&s.first==s.hoverUnit)||(s.hoverBase&&s.base==s.hoverBase))return;
 auto u=s.hoverUnit;auto b=s.hoverBase;int owner=u?u->owner:b->owner;const char* name=u?unitName(u->kind,faction(g,owner)):spec(b->kind).name;
 float w=std::clamp(std::max(118.f,float(S(name).size())*8+28),118.f,255.f),x=std::clamp(cx+15.f,4.f,W-w-4.f),y=std::clamp(cy-46.f,4.f,H-48.f);Box box{x,y,w,42};fill(box,ink,.98f);fill({x,y,2,42},ownerColor(g,owner));text({x+8,y+1,w-16,16},owner==0?"YOUR COMMAND":friendly(g,owner)?"ALLIED COMMAND":"OPPOSING COMMAND",Micro,secondary);text({x+8,y+17,w-16,21},name,Bold);float health=u?u->hp/std::max(1.f,spec(u->kind).hp):b->health;meter({x+1,y+39,w-2,3},health,ownerColor(g,owner));
}
void topRail(const Game& g,const View& v){
 Box a{m,m,std::min(268.f,W-610.f),51};panel(a,teal);glyph(Glyph::Atlas,a.x+10,a.y+10,28,teal);text({a.x+47,a.y+2,a.w-55,24},"FIELDGLASS",Lead);text({a.x+48,a.y+25,a.w-56,21},g.map.title,Small,secondary);
 float rw=549,x=W-m-rw,y=m;panel({x,y,rw,51},rule);auto metric=[&](float bx,float width,S title,S value,Color c=paper){text({bx,y+5,width,14},title,Micro,secondary);text({bx,y+19,width,26},value,Bold,c);};
 const auto* p=g.players.empty()?nullptr:&g.players[0];int control=0;for(const auto& z:g.sectors)control+=int(p&&z.team==p->team);
 metric(x+10,82,"TREASURY",p?print("%d cr",int(p->credits)):"0 cr");metric(x+94,60,"FLOW / S",p?print("+%.1f",p->income):"+0",teal);line(x+154,y+9,x+154,y+42,rule);
 metric(x+163,58,"CONTROL",print("%d / %u",control,unsigned(g.sectors.size())));line(x+225,y+9,x+225,y+42,rule);
 float wind=len(g.air.wind);metric(x+234,110,label(g.air.weather),print("%.0f\xC2\xB0" "C   %s",g.air.temperature,wind<.45f?"Calm":"Wind"));
 if(wind>.01f){V2 d=g.air.wind*(1.f/wind);float wx=x+327,wy=y+32,tx=wx+5*d.x,ty=wy+5*d.z;line(wx-5*d.x,wy-5*d.z,tx,ty,teal,1.4f);line(tx,ty,wx+2*d.z,wy-2*d.x,teal,1.4f);line(tx,ty,wx-2*d.z,wy+2*d.x,teal,1.4f);}line(x+344,y+9,x+344,y+42,rule);
 metric(x+352,67,"ELAPSED",clockText(g.time));chip({x+418,y+11,42,29},BattlePaces[v.pace].label,UiCmd::Speed,(v.pace+1)%int(BattlePaces.size()),false,"Cycle battle clock; the camera stays at normal speed");
 chip({x+465,y+11,32,29},"F1",UiCmd::Help,0,false,"Open the field manual");Box pb{x+502,y+11,36,29};fill(pb,pb.has(cx,cy)?rule:card);glyph(Glyph::Pause,pb.x+11,pb.y+7,15,paper);area(pb,UiCmd::Pause,0,"Pause and change field settings");
}
