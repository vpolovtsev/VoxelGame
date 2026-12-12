// Included inside Ui::Impl. Coordinates are logical pixels throughout the deck.
void displayControls(float x,float y,float w,const View& v){
 const bool stack=w<300;const float bw=stack?w:(w-6)*.5f;
 button({x,y,bw,29},Glyph::Shade,print("%s   F4",samplingLabel(v.sampling)),UiCmd::Sampling,0,"Change world sampling; the HUD stays at display resolution");
 button({stack?x:x+bw+6,stack?y+34:y,bw,29},Glyph::Clock,v.verticalSync?"VSync on   F6":v.frameLimit?"VSync off   F6":"Unlocked   F6",UiCmd::SyncDisplay,0,"Toggle display sync. Set a separate frame limit in Graphics options.");
 button({x,y+(stack?68.f:34.f),w,29},Glyph::Frame,"Toggle fullscreen   F11",UiCmd::Fullscreen,0,"Switch between borderless fullscreen and your previous window");
}
void exitKey(float right,float y){
 Box q{right-88,y,88,26};text(q,"Quit game",Code,q.has(cx,cy)?paper:secondary,2);area(q,UiCmd::Quit);
}
void setup(const Game& g,const View& v){
 const auto& d=v.draft;
 constexpr float pw=362,rw=244,ph=514;
 const float x=m,y=(H-ph-76)*.5f+76,left=x+18,w=pw-36,rx=W-m-rw;
 shadeEdge(620);shadeEdge(350,true);
 mast(x+6,y-76,"FIELD OPERATIONS   /   COMMAND DECK");
 // The window between the two instruments is the actual starting yard.
 const Box view{x+pw+16,y,rx-(x+pw)-32,ph};
 brackets(view,19,shadow,4,.5f);brackets(view,18,paper,1.5f,.82f);
 const float tape=std::min(318.f,view.w);
 bearingTape({view.x+(view.w-tape)*.5f,y-65,tape,51},v.camera);
 graphicsLink({rx,y-62,rw,44});
 panel({x,y,pw,ph});
 text({left,y+10,w-36,36},"Skirmish atlas",Title);glyph(Glyph::Atlas,left+w-28,y+15,25,teal);
 text({left,y+45,w,20},"Choose a field and assemble your force.",Body,secondary);
 auto labelRow=[&](float at,int n,S title){
  text({left,y+at,22,16},print("%02d",n),Code,teal);
  text({left+26,y+at,w-26,16},title,Code,secondary);
 };
 labelRow(78,1,"THEATER");float step=(w+3)/5;
 for(int i=0;i<5;++i)chip({left+i*step,y+98,step-3,29},label(Biome(i)),UiCmd::Biome,i,int(d.biome)==i);
 const float sw=158,mx=left+sw+14,mw=w-sw-14;
 labelRow(137,2,d.mode==Mode::Teams?"COMMANDERS / SIDE":"COMMANDERS");
 text({mx,y+137,mw,16},"FORMATION",Code,secondary);step=(sw+3)/5;
 for(int i=1;i<=5;++i)chip({left+(i-1)*step,y+157,step-3,29},print("%d",d.mode==Mode::Teams?i:2*i),UiCmd::Side,i,d.side==i,d.mode==Mode::Teams?"Commanders on each side":"Total independent commanders, including you");
 step=(mw+3)/2;
 chip({mx,y+157,step-3,29},"Teams",UiCmd::Mode,int(Mode::Teams),d.mode==Mode::Teams);
 chip({mx+step,y+157,step-3,29},"FFA",UiCmd::Mode,int(Mode::FFA),d.mode==Mode::FFA,"Free-for-all: every commander is independent");
 labelRow(196,3,"YOUR COMMAND");step=(w+3)/4;
 for(int i=0;i<4;++i)chip({left+i*step,y+216,step-3,29},label(Faction(i)),UiCmd::Faction,i,int(d.faction)==i);
 labelRow(255,4,"WEATHER");climates(left,y+275,w,d.climate);
 line(left,y+317,left+w,y+317,rule);
 text({left,y+326,w*.5f,15},"SURVEY SEED",Code,secondary);
 text({left,y+342,w*.5f,24},print("%010u",unsigned(d.seed)),Lead);
 button({left+w-126,y+328,126,35},Glyph::Dice,"New seed",UiCmd::Seed,0,"Generate a new map seed");
 options(left,y+374,w,v);
 button({left,y+438,w,41},Glyph::Next,"Deploy to field",UiCmd::Start,0,"Start the skirmish with these settings",true);
 Box enter{left+w-63,y+447,51,22};outline(enter,deep,1,.6f);text(enter,"ENTER",Code,deep,1);
 Box help{left,y+482,145,26};text(help,"F1   Field manual",Code,help.has(cx,cy)?paper:teal);area(help,UiCmd::Help);
 exitKey(left+w,y+482);

 // Preparation finishes before the first frame, so thumbnail and field share
 // a single terrain, start layout and survey. No new terrain work per frame.
 const float a=rx+15,r=rw-30;
 panel({rx,y,rw,358},amber);
 text({a,y+11,142,17},"DEPLOYMENT PLATE",Code,amber);
 text({a+142,y+11,r-142,17},print("%02d / 05",int(d.biome)+1),Code,secondary,2);
 text({a,y+29,r,28},g.map.title,Lead);
 Box plot{a,y+68,131,131};
 if(g.world.size>0){
  mapBackdrop(g,v,plot);
  auto pos=[&](V2 p){return Pixel{plot.x+p.x*plot.w/g.world.size,plot.y+p.z*plot.h/g.world.size};};
  for(auto node:g.map.nodes){auto p=pos(node);ellipse(p.x,p.y,2.6f,2.6f,paper,1.2f);}
  spaceportMarks(pos(g.map.launchPad),pos(g.map.satelliteWorks));
  for(size_t i=0;i<g.map.starts.size();++i){
   const auto p=pos(g.map.starts[i]);
   if(i==0){dotAt(p.x,p.y,6,deep);ellipse(p.x,p.y,5,5,teal,1.5f);dotAt(p.x,p.y,2.3f,teal);}
   else if(d.mode==Mode::Teams&&int(i)<d.side)outline({p.x-3,p.y-3,6,6},teal,1.8f);
   else diamond(p.x,p.y,4,amber,1.8f);
  }
 }
 const float bx=a+145;
 auto metric=[&](float dy,S name,S value){
  text({bx,y+dy,r-145,15},name,Micro,secondary);
  text({bx,y+dy+16,r-145,23},value,Bold);
 };
 metric(65,"ROSTER",d.mode==Mode::Teams?print("%d : %d",d.side,d.side):print("%d FFA",2*d.side));
 metric(112,"CONTROL",print("%u sites",unsigned(g.map.nodes.size())));
 text({bx,y+159,r-145,15},"FIELD",Micro,secondary);
 text({bx,y+175,r-145,23},print("%d×%d",g.world.size,g.world.size),Code,paper);
 static constexpr const char* trait[][2]={
  {"M1A2 / M109A7","SINCGARS / F-16"},
  {"Type 99A / PLZ-05","HJ-12 / J-10"},
  {"T-90A / 2S19","R-168 / R-330Zh"},
  {"Karrar / Raad-2","Toophan / F-4"}
 };
 static_assert(sizeof(trait)/sizeof(*trait)==int(Faction::Count));
 line(a,y+213,a+r,y+213,rule);
 text({a,y+221,130,16},"EQUIPMENT SET",Code,secondary);text({a+130,y+221,r-130,16},label(d.faction),Code,teal,2);
 text({a,y+240,r,19},trait[int(d.faction)][0],Body);text({a,y+259,r,19},trait[int(d.faction)][1],Body);
 line(a,y+288,a+r,y+288,rule);
 text({a,y+296,143,17},"DEPLOYMENT LIGHT",Code,secondary);
 text({a+143,y+296,r-143,17},print("%02d:00",int(d.startHour)),Code,amber,2);
 static constexpr int hours[]={6,14,18,0};static constexpr const char* times[]={"Dawn","Day","Dusk","Night"};
 step=(r+3)/4;for(int i=0;i<4;++i)chip({a+i*step,y+317,step-3,29},times[i],UiCmd::StartHour,hours[i],d.startHour==hours[i]);
 const float dy=y+368;panel({rx,dy,rw,146});
 text({a,dy+10,76,18},"DISPLAY",Code,teal);
 text({a+76,dy+10,r-76,18},print("%d × %d",v.width,v.height),Code,secondary,2);
 displayControls(a,dy+35,r,v);
}
void pause(const Game& g,const View& v){
 const float pw=362,ph=514,x=m,y=(H-ph-76)*.5f+76,a=x+18,w=pw-36;
 shadeEdge(620);mast(x+6,y-76,"FIELD OPERATIONS   /   PAUSED");panel({x,y,pw,ph},amber);
 text({a,y+11,w-35,40},"Field on hold",Title);glyph(Glyph::Pause,a+w-26,y+18,24,amber);
 text({a,y+52,w-84,20},g.map.title,Body,secondary);text({a+w-80,y+52,80,20},clockText(g.time),Bold,amber,2);
 line(a,y+83,a+w,y+83,rule);
 text({a,y+94,w,16},"SIMULATION RATE",Code,secondary);const float step=(w+3)/BattlePaces.size();
 for(int i=0;i<int(BattlePaces.size());++i)chip({a+i*step,y+114,step-3,29},BattlePaces[i].label,UiCmd::Speed,i,v.pace==i);
 text({a,y+153,w,16},"WEATHER",Code,secondary);climates(a,y+173,w,g.config.climate);
 options(a,y+212,w,v);displayControls(a,y+268,w,v);
 graphicsLink({a,y+342,w,41});
 button({a,y+394,w,41},Glyph::Play,"Resume field",UiCmd::Resume,0,"P or Esc to resume",true);
 text({a+w-110,y+394,96,41},"P  /  ESC",Code,deep,2);
 const float bw=(w-6)/2;
 button({a,y+443,bw,30},Glyph::Help,"Field manual",UiCmd::Help);
 button({a+bw+6,y+443,bw,30},Glyph::Atlas,"Skirmish setup",UiCmd::Setup,0,"Leave this operation and return to setup");
 exitKey(a+w,y+479);
}
void result(const Game& g,const View&){
 const bool won=g.status==Status::Victory;const Color c=won?teal:amber;
 const float pw=374,ph=302,x=m,y=(H-ph-76)*.5f+76,a=x+20,w=pw-40;
 shadeEdge(620);mast(x+6,y-76,"FIELD OPERATIONS   /   AFTER-ACTION");panel({x,y,pw,ph},c);
 text({a,y+15,w,18},won?"OPERATION SUCCESSFUL":"OPERATION LOST",Code,c);
 text({a,y+35,w,53},won?"Victory":"Defeat",Display);text({a,y+90,w,21},g.map.title,Bold,secondary);
 const int team=myTeam(g);int sites=0,units=0;
 for(auto& sector:g.sectors)if(sector.team==team)++sites;
 for(auto& u:g.units)if(u.owner==0&&u.hp>0)++units;
 line(a,y+126,a+w,y+126,rule);
 const float step=w/3;const char* cols[]={"ELAPSED","SITES HELD","FIELD UNITS"};
 std::string values[]={clockText(g.time),print("%d / %u",sites,unsigned(g.sectors.size())),print("%d",units)};
 for(int i=0;i<3;i++){
  const float bx=a+i*step;
  text({bx,y+140,step-5,17},cols[i],Micro,secondary);text({bx,y+158,step-5,27},values[i],Lead);
 }
 line(a,y+200,a+w,y+200,rule);
 button({a,y+216,w,41},Glyph::Atlas,"Return to skirmish atlas",UiCmd::Setup,0,{},true);exitKey(a+w,y+264);
}
void manual(const View& v){
 fill({0,0,W,H},shadow,.59f);area({0,0,W,H});
 constexpr float pw=784,ph=590;const float x=(W-pw)*.5f,y=(H-ph)*.5f,a=x+22,w=pw-44;
 panel({x,y,pw,ph});insignia(a+24,y+41,24);
 text({a+63,y+12,265,20},"FIELDGLASS  /  POCKET EDITION",Code,teal);
 text({a+62,y+30,260,38},"Field manual",Title);
 button({a+w-103,y+21,103,31},Glyph::Exit,"Close F1",UiCmd::Help);
 if(v.screen==Screen::Battle||v.screen==Screen::Pause)text({a+w-279,y+21,156,31},"MATCH PAUSED",Code,amber,2);
 text({a,y+76,w,20},"Hold survey sites to stream credits. Eliminate opposing headquarters to win.",Body,paper);
 line(a,y+109,a+w,y+109,rule);
 const float b=a+w*.5f+12;
 auto section=[&](float bx,float by,Glyph symbol,S name){
  glyph(symbol,bx,by+1,16,teal);text({bx+24,by,275,19},name,Code,teal);
 };
 section(a,y+121,Glyph::Pointer,"UNITS & ORDERS");section(b,y+121,Glyph::Frame,"CAMERA & FIELD");
 auto entry=[&](float bx,int row,S binding,S desc){
  const float by=y+146+row*24;
  fill({bx,by+1,105,21},card,.8f);
  text({bx+5,by,99,23},binding,Code,amber);text({bx+115,by,243,23},desc,Body);
 };
 entry(a,0,"LMB / DRAG","Select one / box-select");entry(a,1,"SHIFT + LMB","Toggle a unit in the selection");
 entry(a,2,"DOUBLE LMB","Select this class in view");entry(a,3,"RMB","Move, engage or set a rally");
 entry(a,4,"A / F","Aim attack-move / ground fire");entry(a,5,"LMB / ESC","Confirm / cancel a point order");
 entry(a,6,"X / R","Stop units / rotate a blueprint");entry(a,7,"SHIFT + BUILD","Place another of the same plan");
 entry(a,8,"CTRL + 1..9","Store a command group");entry(a,9,"1..9","Recall a command group");
 entry(b,0,"ARROWS","Pan in all directions");entry(b,1,"MMB + DRAG","Pan across the field");
 entry(b,2,"W / A / S / D","Pan; A needs no units selected");entry(b,3,"Q / E","Turn the camera");
 entry(b,4,"WHEEL","Zoom to detail or back to map");entry(b,5,"SPACE / H","Focus (hold to track) / HQ");
 entry(b,6,"FIELD CHART","Click to jump or drag to pan");entry(b,7,"P / ESC / F1","Pause / cancel or pause / help");
 entry(b,8,"F2","Switch sound bank");entry(b,9,"ENTER","Deploy from the skirmish atlas");
 line(a,y+396,a+w,y+396,rule);
 text({a,y+402,w,19},"CAMERA   /   Ctrl + middle drag: orbit and tilt     PgUp / PgDn: tilt     F3: hide HUD",Code,secondary);
 text({a,y+423,w,19},"DISPLAY  /   F4: sampling   F5: graphics   F6: VSync   F11: fullscreen   L: spaceport",Code,secondary);
 line(a,y+449,a+w,y+449,rule);section(a,y+457,Glyph::Atlas,"FIELDCRAFT");
 text({a,y+478,w,20},"Keep ground units, bunkers or trenches inside a site's perimeter to hold it and earn credits.",Body);
 text({a,y+499,w,20},"T: dig a trench. B: build a bunker. Place near a base, outpost or linked squad.",Body);
 text({a,y+520,w,20},"Hold the central launch pad. Order a satellite at the works, dispatch it and protect the convoy.",Body);
 const float keyY=y+554;
 text({a,keyY-9,90,18},"CHART KEY",Code,teal);
 dotAt(a+100,keyY,3,teal);text({a+113,keyY-9,107,18},"YOUR FORCE",Code,secondary);
 outline({a+232,keyY-3,6,6},paper,1.5f);text({a+249,keyY-9,80,18},"ALLY",Code,secondary);
 diamond(a+334,keyY,4,amber,1.5f);text({a+348,keyY-9,107,18},"OPPONENT",Code,secondary);
 line(a+458,keyY,a+477,keyY,amber,2);text({a+488,keyY-9,176,18},"SPACEPORT",Code,secondary);
 text({a,y+566,w,17},"MODEL CREDITS & VISUAL STAND-INS     assets/models/roster.CREDITS.txt",Micro,secondary);
}
