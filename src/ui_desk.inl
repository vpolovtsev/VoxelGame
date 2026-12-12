void engineering(const Game& g,const View& v,Box box){
 panel(box,amber);text({box.x+10,box.y+6,box.w-72,18},"02   CONSTRUCTION",Code,amber);text({box.x+box.w-63,box.y+6,53,18},"COST / cr",Micro,secondary,2);
 float x=box.x+7,y=box.y+30,w=(box.w-17)*.5f;float credits=g.players.empty()?0:g.players[0].credits;
 for(int i=1;i<int(Build::Count);++i){auto k=Build(i);const auto& b=spec(k);Box r{x+((i-1)%2)*(w+3),y+((i-1)/2)*32.f,w,29};bool active=v.aiming==Action::Build&&v.blueprint==k;
  fill(r,active?teal:r.has(cx,cy)?rule:card);Color c=active?ink:paper;glyph(symbol(k),r.x+5,r.y+7,15,active?ink:amber);text({r.x+26,r.y+1,r.w-28,15},k==Build::Trench?"Dig trench  T":k==Build::Bunker?"Bunker  B":b.name,Small,c);
  text({r.x+26,r.y+15,r.w-28,12},print("%d cr",int(b.cost)),Micro,active?ink:credits>=b.cost?secondary:danger);
  area(r,UiCmd::Build,i,print("Plan %s  /  %d credits  /  R rotates; LMB places",b.name,int(b.cost)));
 }
}
void deskHead(Box b,Glyph icon,S over,S name,Color c=teal){fill({b.x+10,b.y+10,37,37},card);glyph(icon,b.x+18,b.y+18,21,c);text({b.x+58,b.y+7,b.w-70,17},over,Micro,c);text({b.x+58,b.y+23,b.w-70,27},name,Lead);}
void orderCell(Box b,Glyph icon,S labelText,UiCmd cmd,int val,S hint,bool enabled=true){if(enabled)button(b,icon,labelText,cmd,val,hint);else{fill(b,ink2);glyph(icon,b.x+8,b.y+(b.h-15)*.5f,15,rule);text({b.x+30,b.y,b.w-34,b.h},labelText,Small,secondary);area(b,UiCmd::Consume,0,hint);}}
void unitDesk(const Game& g,const Roster& s,float x,float bottom,float width){
 const auto& u=*s.first;bool mine=s.owned>0;int nActions=mine?(2+int(s.armed>0)+int(s.miners>0)+(s.squads?2:0)):0;
 int cols=width>=387?3:2;int rows=(nActions+cols-1)/cols;float h=103+rows*32.f;Box b{x,bottom-h,width,h};panel(b,teal);
 bool one=s.n==1;std::string labelText=one?std::string(unitName(u.kind,faction(g,u.owner))):print("%d units selected",s.n);
 std::string over=one?print("%s   /   U-%04u   /   %s",label(faction(g,u.owner)),unsigned(u.id),role(u.kind)):print("COMMAND GROUP   /   %d OF %d LINKED",s.linked,s.owned);
 deskHead(b,symbol(u.kind),over,labelText);float a=x+10,w=width-20,y=b.y+56;
 std::string detail;if(one){if(s.squads)detail=print("%d members   /   Weapon %s   /   Radio %s",u.members,u.weapon?"II":"I",u.radio?"II":"I");else detail=print("%s   /   %s",u.linked?"Uplink active":"Link interrupted",u.bog>0?"Bogged":u.mud>.48f?"Muddy running gear":u.moving?"In motion":"On station");}
 else{for(int i=0;i<int(Kind::Count);++i)if(s.counts[i]){if(!detail.empty())detail+="  /  ";detail+=print("%d %s",s.counts[i],role(Kind(i)));}}
 text({a,y,w,17},detail,Small,secondary);float health=s.hp/std::max(1.f,s.maxHp);meter({a,y+23,85,7},health,health<.3f?danger:teal);
 text({a+94,y+16,w-94,20},mine&&s.linked<s.owned?print("LINK LOST  /  %d without orders",s.owned-s.linked):s.bogged?print("BOGGED  /  %d stalled",s.bogged):print("%d%% condition   /   %s",int(sat(health)*100+.5f),mine?"Hold Space to track":"Observed contact"),Micro,s.linked<s.owned||s.bogged?amber:secondary);
 if(!mine)return;int i=0;float step=(w+4)/cols;
 auto add=[&](Glyph icon,S text,UiCmd cmd,int value,S hint,bool enabled=true){Box r{a+i%cols*step,b.y+96+i/cols*32.f,step-4,28};orderCell(r,icon,text,cmd,value,hint,enabled);++i;};
 add(Glyph::Attack,"Attack-move  A",UiCmd::AttackMove,0,"A then LMB: engage while moving",s.linked>0);add(Glyph::Stop,"Stop  X",UiCmd::Stop,0,"X: halt linked units",s.linked>0);
 if(s.armed)add(Glyph::Ground,"Ground fire  F",UiCmd::FireGround,0,"F then LMB: fire on a point");if(s.miners)add(Glyph::Mine,"Deliver mines",UiCmd::DeployMines,0,print("Choose a point for a minefield  /  %d credits",int(spec(Build::Mine).cost)));
 if(s.squads){add(Glyph::Fit,"Weapon refit",UiCmd::Upgrade,int(Upgrade::Weapon),s.fit?"Refit eligible linked squads  /  45 credits each":"Needs a linked squad without a weapon refit",s.fit>0);add(Glyph::Link,"Radio refit",UiCmd::Upgrade,int(Upgrade::Radio),s.radios?"Refit squad radios  /  35 credits each":"All selected squads already have a radio refit",s.radios>0);}
}
void buildingDesk(const Game& g,const Building& b,float x,float bottom,float width){
 std::array<Kind,int(Kind::Count)> offered{};int count=0;if(b.owner==0){for(int i=0;i<int(Kind::Count);++i)if(spec(Kind(i)).producer==b.kind)offered[count++]=Kind(i);}
 bool online=b.progress>=1;int cols=2,rows=(count+cols-1)/cols;float h=count?132.f+rows*31:94.f;Box box{x,bottom-h,width,h};panel(box,teal);deskHead(box,symbol(b.kind),print("%s   /   SITE-%04u   /   %s",label(faction(g,b.owner)),unsigned(b.id),online?"ONLINE":"CONSTRUCTION"),spec(b.kind).name);
 float a=x+10,w=width-20,y=box.y+55;meter({a,y+5,87,7},online?b.health:b.progress,online?teal:amber);text({a+97,y-2,w-97,20},online?print("Integrity %d%%",int(sat(b.health)*100+.5f)):print("Construction %d%%",int(sat(b.progress)*100)),Code,secondary);
 if(!count){text({a,y+16,w,17},b.owner!=0?"OBSERVED STRUCTURE":"FIELD INSTALLATION",Micro,secondary);return;}
 Box rally{x+width-92,box.y+10,82,26};orderCell(rally,Glyph::Rally,"Rally",UiCmd::Rally,0,"Set a delivery point for new units",online);
 float step=(w+4)*.5f,by=y+27;for(int i=0;i<count;++i){auto k=offered[i];const auto& ks=spec(k);const char* name=unitName(k,faction(g,b.owner));bool ready=online&&b.queue.size()<5;Box r{a+(i%2)*step,by+(i/2)*31.f,step-4,28};fill(r,ready?(r.has(cx,cy)?rule:card):ink2);glyph(symbol(k),r.x+6,r.y+7,14,ready?teal:rule);text({r.x+25,r.y,r.w-60,28},name,Small,ready?paper:secondary);text({r.x+r.w-36,r.y,31,28},print("%d",int(ks.cost)),Micro,amber,2);
  area(r,ready?UiCmd::Train:UiCmd::Consume,int(k),print("%s %s  /  %s  /  %d credits  /  %.0fs",online?(ready?"Train":"Queue full:"):"Offline:",name,role(k),int(ks.cost),ks.seconds));}
 float q=by+rows*31.f+1;line(a,q,a+w,q,rule);text({a,q+3,w,17},b.queue.empty()?"PRODUCTION   /   QUEUE EMPTY":print("PRODUCTION   /   %u OF 5   /   %s",unsigned(b.queue.size()),unitName(b.queue.front().kind,faction(g,b.owner))),Micro,secondary);
 float qw=(w+3)/5;for(int j=0;j<5;++j){Box r{a+j*qw,q+24,qw-3,12};fill(r,j<int(b.queue.size())?rule:card);if(j<int(b.queue.size())){auto& job=b.queue[j];if(j==0)fill({r.x,r.y,r.w*sat(job.elapsed/std::max(.01f,job.total)),r.h},teal,.7f);glyph(symbol(job.kind),r.x+3,r.y+1,10,paper);area(r,UiCmd::Consume,0,print("Slot %d: %s  /  %.0fs remaining",j+1,unitName(job.kind,faction(g,b.owner)),std::max(0.f,job.total-job.elapsed)));}}
}
void messages(const View& v){
 // Keep the message strip clear of the orbit buttons and the open desk,
 // even in the narrowest logical viewport.
 const float left=m+198+8,right=W-m-(v.orbitalDesk?314+8:0);
 auto strip=[&](float y,float width,float height){
  const float w=std::min(width,right-left);
  return Box{std::clamp((W-w)*.5f,left,right-w),y,w,height};
 };
 float y=m+60;if(v.aiming!=Action::None){S action="Choose a point";std::string placement;switch(v.aiming){case Action::Build:placement=print("Plan: %s",spec(v.blueprint).name);action=placement;break;case Action::FireGround:action="Mark ground fire";break;case Action::DeployMines:action="Mark mine delivery";break;case Action::AttackMove:action="Mark attack-move";break;case Action::Rally:action="Mark rally point";break;default:break;}
  Box r=strip(y,v.aiming==Action::Build?340.f:277.f,43);panel(r,amber);glyph(v.aiming==Action::Build?symbol(v.blueprint):Glyph::Ground,r.x+10,y+11,20,amber);text({r.x+43,y+2,r.w-50,22},action,Bold);
  S guide="LMB  CONFIRM     ESC  CANCEL";
  if(v.aiming==Action::Build){guide="LMB PLACE   /   R ROTATE   /   ESC CANCEL";if(v.pointValid&&siting==Siting::Blocked)guide="BLOCKED   /   R ROTATE   /   ESC CANCEL";else if(v.pointValid&&siting==Siting::Unseen)guide="UNSURVEYED   /   R ROTATE   /   ESC CANCEL";}
  text({r.x+43,y+23,r.w-47,15},guide,Micro,amber);y+=50;
 }
 if(v.toastUntil>v.realTime&&!v.toast.empty()){Box r=strip(y,std::clamp(float(v.toast.size())*7.7f+54,170.f,550.f),30);panel(r,teal);fill({r.x+9,r.y+10,3,10},teal);text({r.x+18,r.y+1,r.w-24,28},v.toast,Body);}
}
void battle(const Game& g,const View& v){
 auto s=field(g,v);marker(g,v);drag(v);topRail(g,v);float bottom=H-m,mw=163,ew=250,cw=std::min(445.f,W-2*m-mw-ew-19);chart(g,v,{m,bottom-mw-30,mw,mw+30});engineering(g,v,{m+mw+8,bottom-161,ew,161});float x=W-m-cw;
 if(s.base)buildingDesk(g,*s.base,x,bottom,cw);else if(s.n)unitDesk(g,s,x,bottom,cw);else{float idle=std::min(306.f,cw);Box b{W-m-idle,bottom-78,idle,78};panel(b);text({b.x+11,b.y+5,idle-22,16},"03   COMMAND DESK",Micro,teal);text({b.x+11,b.y+22,idle-22,22},"Awaiting selection",Bold);text({b.x+11,b.y+46,idle-22,21},"LMB or drag a box   /   F1 field manual",Small,secondary);}
 messages(v);fieldHover(g,v,s);orbitalControls(g,v);
}
