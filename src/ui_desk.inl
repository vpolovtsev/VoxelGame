void engineering(const Game& g,const View& v,Box box){
 panel(box,amber);
 glyph(Glyph::Engineer,box.x+10,box.y+7,16,amber);
 text({box.x+33,box.y+5,box.w-110,20},"CONSTRUCTION",Code,paper);
 text({box.x+box.w-85,box.y+5,74,20},"COST / cr",Micro,secondary,2);
 const float x=box.x+8,y=box.y+31,w=(box.w-20)*.5f;
 const float credits=g.players.empty()?0:g.players[0].credits;
 for(int i=1;i<int(Build::Count);++i){
  const auto k=Build(i);const auto& b=spec(k);
  Box r{x+((i-1)%2)*(w+4),y+((i-1)/2)*35.f,w,32};
  const bool active=v.aiming==Action::Build&&v.blueprint==k;
  key(r,active);
  glyph(symbol(k),r.x+6,r.y+7,17,active?teal:amber);
  text({r.x+29,r.y,r.w-32,17},k==Build::Trench?"Dig trench  T":k==Build::Bunker?"Bunker  B":b.name,Small,paper);
  text({r.x+29,r.y+15,r.w-33,14},print("%d cr",int(b.cost)),Micro,credits>=b.cost?secondary:danger);
  area(r,UiCmd::Build,i,print("Plan %s  /  %d credits  /  R rotates; LMB places",b.name,int(b.cost)));
 }
}
void deskHead(Box b,Glyph icon,S over,S name,Color c=teal,float reserved=0){
 const Box badge{b.x+12,b.y+11,39,39};
 fill(badge,deep);brackets(badge,7,c);glyph(icon,badge.x+8,badge.y+8,23,c);
 const float width=b.w-76-reserved;
 text({b.x+64,b.y+8,width,17},over,Code,c);
 text({b.x+64,b.y+25,width,27},name,Lead);
}
void orderCell(Box b,Glyph icon,S labelText,UiCmd cmd,int val,S hint,bool enabled=true,bool active=false){
 key(b,active,enabled);
 glyph(icon,b.x+7,b.y+(b.h-15)*.5f,15,enabled?teal:edge);
 text({b.x+28,b.y,b.w-30,b.h},labelText,Small,enabled?paper:secondary);
 area(b,enabled?cmd:UiCmd::Consume,val,hint);
}
void unitDesk(const Game& g,const View& v,const Roster& s,float x,float bottom,float width){
 const auto& u=*s.first;const bool mine=s.owned>0,one=s.n==1;
 const int nActions=mine?(2+int(s.armed>0)+int(s.miners>0)+(s.squads?2:0)):0;
 const int cols=width>=387?3:2,rows=(nActions+cols-1)/cols;
 const float h=103+rows*34.f;Box b{x,bottom-h,width,h};
 const bool lostLink=mine&&s.linked<s.owned;
 const Color state=lostLink||s.bogged?amber:teal;
 panel(b,state);
 const auto factionId=faction(g,u.owner);
 if(one)deskHead(b,symbol(u.kind),print("%s   /   U-%04u   /   %s",label(factionId),unsigned(u.id),role(u.kind)),unitName(u.kind,factionId),state);
 else deskHead(b,symbol(u.kind),print("COMMAND GROUP   /   %d OF %d LINKED",s.linked,s.owned),print("%d units selected",s.n),state);
 const float a=x+12,w=width-24,y=b.y+56;
 std::string detail;
 if(one){
  if(s.squads)detail=print("%d members   /   Weapon %s   /   Radio %s",u.members,u.weapon?"II":"I",u.radio?"II":"I");
  else detail=print("%s   /   %s",u.linked?"Uplink active":"Link interrupted",u.bog>0?"Bogged":u.mud>.48f?"Muddy running gear":u.moving?"In motion":"On station");
 }else{
  for(int i=0;i<int(Kind::Count);++i)if(s.counts[i]){
   if(!detail.empty())detail+="  /  ";
   detail+=print("%d %s",s.counts[i],role(Kind(i)));
  }
 }
 text({a,y,w,18},detail,Small,secondary);
 if(!one)area({a,y,w,18},UiCmd::Consume,0,detail);
 const float health=sat(s.hp/std::max(1.f,s.maxHp));
 meter({a,y+25,101,8},health,health<.3f?danger:teal);
 text({a+111,y+19,w-111,20},lostLink?print("LINK LOST  /  %d disconnected",s.owned-s.linked):s.bogged?print("BOGGED  /  %d stalled",s.bogged):print("%d%% condition   /   %s",int(health*100+.5f),mine?"Hold Space to track":"Observed contact"),Micro,state==amber?amber:secondary);
 if(!mine)return;
 int i=0;const float step=(w+4)/cols;
 auto add=[&](Glyph icon,S title,UiCmd cmd,int value,S hint,bool enabled=true,Action action=Action::None){
  Box r{a+i%cols*step,b.y+100+i/cols*34.f,step-4,30};
  orderCell(r,icon,title,cmd,value,hint,enabled,action!=Action::None&&v.aiming==action);++i;
 };
 add(Glyph::Attack,"Attack-move A",UiCmd::AttackMove,0,"A then LMB: engage while moving",s.linked>0,Action::AttackMove);
 add(Glyph::Stop,"Stop  X",UiCmd::Stop,0,"X: halt linked units",s.linked>0);
 if(s.armed)add(Glyph::Ground,"Ground fire F",UiCmd::FireGround,0,"F then LMB: fire on a point",true,Action::FireGround);
 if(s.miners)add(Glyph::Mine,"Deliver mines",UiCmd::DeployMines,0,print("Choose a point for a minefield  /  %d credits",int(spec(Build::Mine).cost)),true,Action::DeployMines);
 if(s.squads){
  add(Glyph::Fit,"Weapon refit",UiCmd::Upgrade,int(Upgrade::Weapon),s.fit?"Refit eligible linked squads  /  45 credits each":"Needs a linked squad without a weapon refit",s.fit>0);
  add(Glyph::Link,"Radio refit",UiCmd::Upgrade,int(Upgrade::Radio),s.radios?"Refit squad radios  /  35 credits each":"All selected squads already have a radio refit",s.radios>0);
 }
}
void buildingDesk(const Game& g,const View& v,const Building& b,float x,float bottom,float width){
 std::array<Kind,int(Kind::Count)> offered{};int count=0;
 if(b.owner==0)for(int i=0;i<int(Kind::Count);++i)if(spec(Kind(i)).producer==b.kind)offered[count++]=Kind(i);
 const bool online=b.progress>=1,ready=online&&b.queue.size()<5;
 const int rows=(count+1)/2;
 const float h=count?142.f+rows*34:100.f;
 const Color state=online?teal:amber;
 const auto factionId=faction(g,b.owner);
 Box box{x,bottom-h,width,h};panel(box,state);
 const auto id=print("%s / SITE-%04u / %s",label(factionId),unsigned(b.id),online?"ONLINE":"BUILDING");
 deskHead(box,symbol(b.kind),id,spec(b.kind).name,state,count?88.f:0.f);
 const float a=x+12,w=width-24,y=box.y+55;
 const float value=sat(online?b.health:b.progress);
 meter({a,y+6,101,8},value,online&&value<.3f?danger:state);
 text({a+111,y,w-111,20},online?print("Integrity %d%%",int(value*100+.5f)):print("Construction %d%%",int(value*100)),Code,secondary);
 if(!count){text({a,y+19,w,17},b.owner?"OBSERVED STRUCTURE":"FIELD INSTALLATION",Micro,secondary);return;}
 orderCell({x+width-94,box.y+13,82,32},Glyph::Rally,"Rally",UiCmd::Rally,0,"Set a delivery point for new units",online,v.aiming==Action::Rally);
 const float step=(w+4)*.5f,by=y+27;
 for(int i=0;i<count;++i){
  auto k=offered[i];const auto& ks=spec(k);const char* name=unitName(k,factionId);
  Box r{a+(i%2)*step,by+(i/2)*34.f,step-4,30};key(r,false,ready);
  glyph(symbol(k),r.x+6,r.y+7,16,ready?teal:edge);
  text({r.x+27,r.y,r.w-62,30},name,Small,ready?paper:secondary);
  text({r.x+r.w-36,r.y,30,30},print("%d",int(ks.cost)),Code,amber,2);
  area(r,ready?UiCmd::Train:UiCmd::Consume,int(k),print("%s %s  /  %s  /  %d credits  /  %.0fs",online?(ready?"Train":"Queue full:"):"Offline:",name,role(k),int(ks.cost),ks.seconds));
 }
 const float q=by+rows*34.f+2;
 line(a,q,a+w,q,rule);
 text({a,q+4,w,17},b.queue.empty()?"PRODUCTION   /   QUEUE EMPTY":print("PRODUCTION   /   %u OF 5   /   %s",unsigned(b.queue.size()),unitName(b.queue.front().kind,factionId)),Micro,secondary);
 const float qw=(w+4)/5;
 for(int j=0;j<5;++j){
  Box r{a+j*qw,q+25,qw-4,18};fill(r,j<int(b.queue.size())?rule:ink2);
  if(j>=int(b.queue.size()))continue;
  const auto& job=b.queue[j];
  const float remain=std::max(0.f,job.total-job.elapsed);
  if(j==0){
   const float done=r.w*sat(job.elapsed/std::max(.01f,job.total));
   fill({r.x,r.y,done,r.h},activeKey);fill({r.x,r.y+r.h-2,done,2},teal);
   text({r.x+20,r.y,r.w-25,17},print("%.0fs",std::ceil(remain)),Code,paper,2);
  }
  glyph(symbol(job.kind),r.x+4,r.y+2,14,paper);
  area(r,UiCmd::Consume,0,print("Slot %d: %s  /  %.0fs remaining",j+1,unitName(job.kind,factionId),remain));
 }
}
static constexpr float portKeys=212,portWidth=324,portHeight=254,portOffset=59;
void messages(const View& v){
 // Match the port rail exactly; even the minimum-width layout leaves room
 // for a placement instruction and a wrapping status notice beside it.
 const float left=m+portKeys+8,right=W-m-(v.orbitalDesk?portWidth+8:0);
 auto center=[&](float width){return std::clamp((W-width)*.5f,left,right-width);};
 float y=m+portOffset;
 if(v.aiming!=Action::None){
  S action="Choose a point";std::string placement;
  switch(v.aiming){
   case Action::Build:placement=print("Plan: %s",spec(v.blueprint).name);action=placement;break;
   case Action::FireGround:action="Mark ground fire";break;
   case Action::DeployMines:action="Mark mine delivery";break;
   case Action::AttackMove:action="Mark attack-move";break;
   case Action::Rally:action="Mark rally point";break;
   default:break;
  }
  S guide="LMB CONFIRM     ESC CANCEL";Color state=amber;
  if(v.aiming==Action::Build){
   guide="LMB PLACE   R ROTATE   ESC CANCEL";
   if(v.pointValid&&siting==Siting::Blocked){guide="BLOCKED   R ROTATE   ESC CANCEL";state=danger;}
   else if(v.pointValid&&siting==Siting::Unseen)guide="UNSURVEYED   R ROTATE   ESC CANCEL";
  }
  const float width=std::min(right-left,v.aiming==Action::Build?302.f:245.f);
  Box r{center(width),y,width,45};panel(r,state);
  glyph(v.aiming==Action::Build?symbol(v.blueprint):Glyph::Ground,r.x+11,y+12,21,state);
  text({r.x+43,y+3,r.w-50,22},action,Bold);text({r.x+43,y+23,r.w-49,17},guide,Micro,state);y+=52;
 }
 if(v.toastUntil>v.realTime&&!v.toast.empty()){
  Box r=noticeSize(v.toast,std::min(530.f,right-left));r.x=center(r.w);r.y=y;notice(r,v.toast);
 }
}
void battle(const Game& g,const View& v){
 const auto s=field(g,v);marker(g,v);drag(v);topRail(g,v);
 if(v.showFps){
  Box rate{m,m+portOffset+36,portKeys,26};
  fill(rate,deep,.94f);fill({m,rate.y,3,rate.h},teal);
  text({m+11,rate.y,94,rate.h},v.fps>0?print("%.0f FPS",v.fps):"Measuring",Bold);
  if(v.fps>0)text({m+106,rate.y,portKeys-116,rate.h},print("%.2f ms",1000.f/v.fps),Code,teal,2);
  area(rate,UiCmd::Consume,0,"Average frame rate and time per frame  /  F5 graphics");
 }
 const float bottom=H-m,mw=std::clamp(W*.15f,172.f,186.f),ew=std::clamp(W*.235f,260.f,282.f);
 const float cw=std::min(445.f,W-2*m-mw-ew-18),x=W-m-cw;
 chart(g,v,{m,bottom-mw-36,mw,mw+36});
 engineering(g,v,{m+mw+9,bottom-177,ew,177});
 if(s.base)buildingDesk(g,v,*s.base,x,bottom,cw);
 else if(s.n)unitDesk(g,v,s,x,bottom,cw);
 else{
  const float idle=std::min(310.f,cw);Box b{W-m-idle,bottom-83,idle,83};panel(b);
  deskHead(b,Glyph::Pointer,"COMMAND DESK","Awaiting selection");
  text({b.x+12,b.y+55,idle-24,20},"LMB or drag a box   /   F1 field manual",Small,secondary);
 }
 orbitalControls(g,v);messages(v);fieldHover(g,v,s);
}
