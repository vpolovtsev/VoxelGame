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
void meter(Box b,float f,Color c){
 fill(b,shadow);fill(inset(b,1),rule);
 fill({b.x+1,b.y+1,(b.w-2)*sat(f),b.h-2},c);
 if(b.w>=76)for(int i=1;i<10;++i)fill({b.x+b.w*.1f*i,b.y+1,1,b.h-2},shadow,.74f);
}
void ownership(float x,float y,const Game& g,int owner,float size){Color c=ownerColor(g,owner);if(owner==0){dotAt(x,y,size+1,deep);dotAt(x,y,size,c);}else if(friendly(g,owner)){fill({x-size-1,y-size-1,size*2+2,size*2+2},deep);outline({x-size,y-size,size*2,size*2},c,1.4f);}else{diamond(x,y,size+1,c,1.55f);}}
void posLine(const View& v,V3 a,V3 b,Color c,float width=1.3f,float alpha=1){auto p=pixel(v,a),q=pixel(v,b);line(p.x,p.y,q.x,q.y,c,width,alpha);}
float surveyGround(const Game& g,V2 p)const{return g.visibleTo(0,p)?g.world.ground(p):g.world.surveyedGround(p);}
void footprint(const Game& g,const View& v,V2 center,Build kind,float yaw,Color c,float height=-1){
 V2 h=spec(kind).half;float co=std::cos(yaw),si=std::sin(yaw);std::array<Pixel,4> ps;
 for(int i=0;i<4;++i){float x=(i==0||i==3)?-h.x:h.x,z=i<2?-h.z:h.z;V2 a{center.x+x*co+z*si,center.z+z*co-x*si};ps[i]=pixel(v,{a.x,height<0?surveyGround(g,a)+.08f:height,a.z});}
 for(int i=0;i<4;i++){
  auto a=ps[i],b=ps[(i+1)%4];
  line(a.x,a.y,b.x,b.y,shadow,3,.85f);line(a.x,a.y,b.x,b.y,c,1.25f);
  const float tx=(b.x-a.x)*.14f,ty=(b.y-a.y)*.14f;
  line(a.x,a.y,a.x+tx,a.y+ty,c,2.8f);line(b.x,b.y,b.x-tx,b.y-ty,c,2.8f);
 }
}
Roster field(const Game& g,const View& v){
 Roster s;if(selectedOrder!=v.selected){selectedOrder=v.selected;selectedIds=v.selected;std::sort(selectedIds.begin(),selectedIds.end());}
 bool hoverCandidate=false;
 const float tilt=std::sin(v.camera.elevation);
 for(size_t i=0;i<g.sectors.size();++i){const auto& site=g.sectors[i];bool own=site.team==myTeam(g),seen=g.visibleTo(0,site.pos);float floorY=seen?g.world.ground(site.pos):g.world.surveyedGround(site.pos);auto p=pixel(v,{site.pos.x,floorY+.24f,site.pos.z});if(p.x<0||p.x>W||p.y<0||p.y>H)continue;
  const float radius=site.radius*H/v.camera.span,ey=radius*tilt;
  const Color c=own?teal:seen&&site.team>=0?amber:paper;
  const float rad=std::clamp(radius*.13f,7.f,10.f);
  if(std::abs(cx-p.x)<radius&&std::abs(cy-p.y)<ey){
   ellipse(p.x,p.y,radius,ey,shadow,2.6f,.8f);ellipse(p.x,p.y,radius,ey,c,1.2f,.9f);
  }
  Box badge{p.x-11,p.y-rad,22,rad*2};
  fill(badge,deep,.95f);outline(badge,c,1);
  if(own)brackets(inset(badge,-2),4,teal,1.6f);
  text({badge.x,badge.y-1,badge.w,badge.h+2},print("%02u",unsigned(i+1)),Code,c,1);
  if(seen&&site.claim>=0&&site.progress>0&&site.progress<1)meter({p.x-12,p.y+rad+4,24,5},site.progress,site.claim==myTeam(g)?teal:amber);
 }
 for(auto& b:g.buildings){if(b.health<=0||(!friendly(g,b.owner)&&!g.visibleTo(0,b.pos)))continue;bool sel=b.id==v.building;if(sel)s.base=&b;float roof=b.stamp.y1*Pitch;auto q=pixel(v,{b.pos.x,roof+.15f,b.pos.z});if(q.x<-55||q.x>W+55||q.y<-55||q.y>H+55)continue;
  ownership(q.x,q.y-4,g,b.owner,2.6f);
  if(sel){
   const bool ready=b.progress>=1;
   const Color c=ready?teal:amber;
   footprint(g,v,b.pos,b.kind,b.yaw,c,b.stamp.y0*Pitch+.05f);
   meter({q.x-21,q.y-14,42,5},ready?b.health:b.progress,c);
  }
  if(sel&&b.owner==0&&(b.kind==Build::Barracks||b.kind==Build::MotorPool||b.kind==Build::Airfield)){auto f=pixel(v,{b.rally.x,surveyGround(g,b.rally)+.1f,b.rally.z});line(q.x,q.y,f.x,f.y,teal,1,.65f);fill({f.x-1,f.y-17,14,18},ink,.87f);glyph(Glyph::Rally,f.x-2,f.y-17,16,teal);}
  if(v.pointValid&&!hoverCandidate){V2 off=v.point-b.pos;float co=std::cos(b.yaw),si=std::sin(b.yaw);auto half=spec(b.kind).half;hoverCandidate=std::abs(off.x*co-off.z*si)<half.x+.15f&&std::abs(off.x*si+off.z*co)<half.z+.15f;}
 }
 const display::PickLens lens(v.camera,v.height);
 for(const auto& u:g.units){
  if(u.hp<=0)continue;
  const auto pose=g.pose(u);const auto& us=spec(u.kind);bool sel=!selectedIds.empty()&&std::binary_search(selectedIds.begin(),selectedIds.end(),u.id);
  V3 sum{};
  const bool detail=sel&&(afx::infantry(u.kind)?v.camera.span<12.f:us.radius*H/v.camera.span>65);
  int shown=display::bodies(g,u,pose,[&](const display::Body& body){
   sum=sum+body.foot;
   if(!hoverCandidate)hoverCandidate=lens.score(body,v.camera.project(body.center,v.width,v.height),v.cursor)<1.f;
  });
  if(!shown)continue;
  if(sel){if(!s.first)s.first=&u;++s.n;s.counts[int(u.kind)]++;s.hp+=u.hp;s.maxHp+=us.hp;s.members+=u.members;if(u.owner==0){++s.owned;s.linked+=int(u.linked);s.bogged+=int(u.bog>0);bool inf=u.kind==Kind::Rifle||u.kind==Kind::AntiTank;if(inf){s.squads++;s.fit+=int(!u.weapon&&u.linked);s.radios+=int(!u.radio);}if(u.linked){if(u.kind!=Kind::Recon&&u.kind!=Kind::Jammer)++s.armed;if(inf||u.kind==Kind::Plane||u.kind==Kind::Artillery)++s.miners;}}}
  auto p=pixel(v,sum*(1.f/shown));float r=std::clamp(us.radius*H/v.camera.span,4.f,41.f),ry=r*tilt;
  if(p.x<-2*r||p.x>W+2*r||p.y<-2*r||p.y>H+2*r)continue;
  if(sel){
   const Color c=u.linked?teal:amber;
   if(!detail){
    ellipse(p.x,p.y,r+2,ry+2,shadow,3,.85f);ellipse(p.x,p.y,r+2,ry+2,c,1.4f);
    if(r>=8){
     // Project the moving body's nose into the same oblique plane as the ring.
     const float a=pose.yaw-v.camera.yaw;
     const V2 d=norm(V2{std::sin(a),std::cos(a)*tilt});
     const V2 ray{d.x/(r+2),d.z/(ry+2)};
     const float t=1.f/len(ray),px=p.x+t*d.x,py=p.y+t*d.z;
     line(px,py,px+5*d.x,py+5*d.z,shadow,4);line(px,py,px+5*d.x,py+5*d.z,c,2.3f);
    }
    const float condition=u.hp/std::max(1.f,us.hp);
    meter({p.x-14,p.y-ry-14,28,5},condition,condition<.3f?danger:c);
   }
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
void drag(const View& v){
 if(!v.dragging)return;
 const float a=v.dragStart.x/scale,b=v.dragStart.y/scale;
 Box r{std::min(a,cx),std::min(b,cy),std::abs(cx-a),std::abs(cy-b)};
 fill(r,teal,.11f);outline(r,shadow,2.7f);outline(r,teal,1);
 brackets(r,std::min({11.f,r.w*.35f,r.h*.35f}),paper,2);
}
void fieldHover(const Game& g,const View& v,const Roster& s){
 if(region(cx,cy)||v.aiming!=Action::None||v.dragging||v.help||(!s.hoverUnit&&!s.hoverBase))return;
 if((s.hoverUnit&&s.n==1&&s.first==s.hoverUnit)||(s.hoverBase&&s.base==s.hoverBase))return;
 auto u=s.hoverUnit;auto b=s.hoverBase;int owner=u?u->owner:b->owner;const char* name=u?unitName(u->kind,faction(g,owner)):spec(b->kind).name;
 const float w=std::clamp(float(S(name).size())*8.6f+32,145.f,272.f);
 // Flip away from the open orbital desk rather than masking its buttons
 // when inspecting an object immediately beside the bezel.
 const float y=cy>H*.5f?cy-58:cy+22;
 const bool besidePort=v.orbitalDesk&&y<m+portOffset+portHeight&&y+48>m+portOffset;
 const float right=W-m-(besidePort?portWidth+6:0);
 const float x=std::clamp(cx+15+w<=right?cx+15:cx-w-15,m,right-w);
 const Color c=ownerColor(g,owner);
 Box box{x,y,w,48};fill(box,deep,.98f);outline(box,rule);
 fill({x,y,3,48},c);
 text({x+10,y+2,w-16,16},owner==0?"YOUR COMMAND":friendly(g,owner)?"ALLIED COMMAND":"OPPOSING COMMAND",Micro,secondary);
 text({x+10,y+17,w-16,23},name,Bold);
 const float health=u?u->hp/std::max(1.f,spec(u->kind).hp):b->health;
 meter({x+4,y+42,w-5,5},health,health<.3f?danger:c);
}
void bearingTape(Box b,const Camera& camera){
 // Screen up is (-sin(yaw), -cos(yaw)) in map X,Z. Keep tick positions
 // continuous across north; wrap their labels, never the ruler itself.
 const float heading=-camera.yaw*180.f/Pi,center=b.x+b.w*.5f;
 const float pixelsPerDegree=std::clamp((b.w-20)/93.f,2.65f,3.5f);
 const float half=(b.w*.5f-9)/pixelsPerDegree;
 const int first=int(std::ceil((heading-half)/5)),last=int(std::floor((heading+half)/5));
 static constexpr const char* rose[]={"N","NE","E","SE","S","SW","W","NW"};
 panel(b,edge);
 line(b.x+9,b.y+28,b.x+b.w-9,b.y+28,edge);
 for(int i=first;i<=last;++i){
  const int degrees=(i*5%360+360)%360;
  const float x=center+(i*5-heading)*pixelsPerDegree;
  const bool major=degrees%15==0,cardinal=degrees%45==0;
  const Color c=cardinal?teal:secondary;
  line(x,b.y+28,x,b.y+(major?19:24),c,cardinal?2.f:1.2f);
  if(!major||x<b.x+14||x>b.x+b.w-14)continue;
  if(cardinal)text({x-13,b.y+2,26,17},rose[degrees/45],Code,c,1);
  else text({x-13,b.y+2,26,17},print("%03d",degrees),Micro,c,1);
 }
 line(center-5,b.y+28,center,b.y+22,teal,2);line(center+5,b.y+28,center,b.y+22,teal,2);
 const Box value{center-26,b.y+28,52,22};
 fill(value,activeKey);outline(value,teal,1);
 text(value,print("%03d°",(int(std::lround(heading))%360+360)%360),Bold,paper,1);
 const float side=b.w*.5f-37;
 text({b.x+9,b.y+29,side,19},side>90?"CAMERA HDG":"HDG",Micro,teal);
 text({center+28,b.y+29,side,19},print("TILT %02d°",int(std::lround(camera.elevation*180.f/Pi))),Micro,secondary,2);
}
void topRail(const Game& g,const View& v){
 const float rail=std::clamp(W*.31f,320.f,362.f),x=W-m-rail,y=m;
 const float tape=std::min(336.f,W-2*(rail+m+9));
 bearingTape({(W-tape)*.5f,y,tape,51},v.camera);
 panel({m,y,rail,51});
 insignia(m+24,y+25,18);
 const float finance=m+rail-149;
 text({m+48,y+4,finance-m-53,22},"FIELDGLASS",Bold);
 text({m+48,y+24,finance-m-53,20},g.map.title,Small,secondary);
 line(finance,y+8,finance,y+43,rule);
 const auto* p=g.players.empty()?nullptr:&g.players[0];int control=0;
 for(const auto& z:g.sectors)control+=int(p&&z.team==p->team);
 text({finance+10,y+5,72,22},print("%d cr",p?int(p->credits):0),Bold,amber);
 text({finance+10,y+26,72,18},print("%+.1f/s",p?p->income:0.f),Code,teal);
 line(finance+80,y+8,finance+80,y+43,rule);
 text({finance+89,y+6,57,15},"CONTROL",Micro,secondary);
 text({finance+89,y+21,57,24},print("%d / %u",control,unsigned(g.sectors.size())),Bold);

 panel({x,y,rail,51});
 const float wind=len(g.air.wind),timeX=x+rail-205;
 text({x+12,y+5,timeX-x-20,16},label(g.air.weather),Code,secondary);
 text({x+12,y+22,timeX-x-19,23},print("%.0f°C  %s",g.air.temperature,wind<.45f?"Calm":"Wind"),Bold);
 if(wind>.01f){
  const V2 d=g.air.wind*(1.f/wind);
  const bool dial=timeX-x>=136;
  const float wx=timeX-(dial?24:18),wy=y+(dial?25:15),tx=wx+6*d.x,ty=wy+6*d.z;
  if(dial){
   ellipse(wx,wy,13,13,edge);
   line(wx,wy-15,wx,wy-10,paper,1.6f);
   line(wx-13,wy,wx-10,wy,edge);line(wx+13,wy,wx+10,wy,edge);line(wx,wy+13,wx,wy+10,edge);
  }
  line(wx-6*d.x,wy-6*d.z,tx,ty,teal,1.7f);
  line(tx,ty,wx+3*d.z,wy-3*d.x,teal,1.7f);line(tx,ty,wx-3*d.z,wy+3*d.x,teal,1.7f);
 }
 line(timeX,y+8,timeX,y+43,rule);
 text({timeX+10,y+5,66,16},"ELAPSED",Micro,secondary);
 text({timeX+10,y+22,66,23},clockText(g.time),g.time<3600?Bold:Code);
 chip({timeX+79,y+10,42,31},BattlePaces[v.pace].label,UiCmd::Speed,(v.pace+1)%int(BattlePaces.size()),false,"Cycle battle clock; the camera stays at normal speed");
 chip({timeX+125,y+10,32,31},"F1",UiCmd::Help,0,false,"Open the field manual");
 Box pb{timeX+161,y+10,33,31};key(pb);glyph(Glyph::Pause,pb.x+9,pb.y+8,15,amber);
 area(pb,UiCmd::Pause,0,"Pause and change field settings");
}
