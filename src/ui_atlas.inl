// Included inside Ui::Impl; layout coordinates are logical pixels, not DIPs supplied by the host.
Config plotConfig{};MapInfo plot{};int plotSize=0;
void displayControls(float x,float y,float w,const View& v){
 const bool stack=w<300;const float bw=stack?w:(w-6)*.5f;
 button({x,y,bw,29},Glyph::Shade,print("%s   F4",samplingLabel(v.sampling)),UiCmd::Sampling,0,"Change world sampling; the HUD stays at display resolution");
 button({stack?x:x+bw+6,stack?y+33:y,bw,29},Glyph::Clock,v.verticalSync?"VSync on   F6":"Unlocked   F6",UiCmd::SyncDisplay,0,"Switch between display-synchronized and unlocked play");
 button({x,y+(stack?66.f:33.f),w,29},Glyph::Atlas,"Toggle fullscreen   F11",UiCmd::Fullscreen,0,"Switch between borderless fullscreen and your previous window");
}
void setup(const Game&,const View& v){
 const auto& d=v.draft;
 if(!plotSize||d.seed!=plotConfig.seed||d.biome!=plotConfig.biome||d.mode!=plotConfig.mode||d.side!=plotConfig.side||d.faction!=plotConfig.faction){plotConfig=d;plot=describeMap(d,plotSize);}
 constexpr float pw=362,ph=578;float x=m,y=std::max(m,(H-ph)*.5f),left=x+18,w=pw-36;
 panel({x,y,pw,ph},teal);brand(left,y+16,"FIELD OPERATIONS  /  ATLAS SERIES");text({x+pw-74,y+15,55,19},"VOL. 01",Micro,amber,2);
 line(left,y+63,x+pw-18,y+63,rule);text({left,y+71,w,40},"Skirmish atlas",Title);text({left,y+111,w,19},"Choose a field, assemble a force, take control.",Body,secondary);
 text({left,y+145,w,14},"01   THEATER",Micro,teal);float step=(w+3)/5;
 for(int i=0;i<5;++i)chip({left+i*step,y+163,step-3,28},label(Biome(i)),UiCmd::Biome,i,int(d.biome)==i);
 float sw=157,mx=left+sw+13,mw=w-sw-13;text({left,y+202,sw,15},d.mode==Mode::Teams?"02   COMMANDERS / SIDE":"02   COMMANDERS",Micro,teal);
 text({mx,y+202,mw,15},"FORMATION",Micro,teal);step=(sw+3)/5;
 for(int i=1;i<=5;++i)chip({left+(i-1)*step,y+221,step-3,28},print("%d",d.mode==Mode::Teams?i:2*i),UiCmd::Side,i,d.side==i,d.mode==Mode::Teams?"Commanders on each side":"Total independent commanders, including you");
 step=(mw+3)/2;chip({mx,y+221,step-3,28},"Teams",UiCmd::Mode,int(Mode::Teams),d.mode==Mode::Teams);chip({mx+step,y+221,step-3,28},"FFA",UiCmd::Mode,int(Mode::FFA),d.mode==Mode::FFA,"Free-for-all: every commander is independent");
 text({left,y+261,w,15},"03   YOUR COMMAND",Micro,teal);step=(w+3)/4;
 for(int i=0;i<4;++i)chip({left+i*step,y+280,step-3,28},label(Faction(i)),UiCmd::Faction,i,int(d.faction)==i);
 text({left,y+320,w,15},"04   WEATHER",Micro,teal);climates(left,y+339,w,d.climate);
 line(left,y+386,left+w,y+386,rule);text({left,y+398,w/2,13},"SURVEY SEED",Micro,secondary);text({left,y+411,w/2,25},print("%010u",unsigned(d.seed)),Lead);
 button({left+w-126,y+399,126,34},Glyph::Dice,"New seed",UiCmd::Seed,0,"Generate a new map seed");
 options(left,y+446,w,v);button({left,y+510,w,39},Glyph::Next,"Deploy to field",UiCmd::Start,0,"Start the skirmish with these settings",true);
 text({left+w-77,y+510,62,39},"ENTER",Code,deep,2);
 Box help{left,y+550,141,26},quit{left+w-64,y+550,64,26};text(help,"F1   Field manual",Code,help.has(cx,cy)?paper:teal);area(help,UiCmd::Help);text(quit,"Quit",Code,quit.has(cx,cy)?paper:secondary,2);area(quit,UiCmd::Quit);
 // A schematic of the draft, deliberately separate from the live staging landscape.
 float rw=225,rx=W-m-rw,ry=m;panel({rx,ry,rw,312},amber);float ax=rx+14;
 text({ax,ry+8,155,15},"DEPLOYMENT PLATE",Micro,amber);text({rx+rw-62,ry+8,47,15},print("%02d / 05",int(d.biome)+1),Micro,secondary,2);
 text({ax,ry+26,rw-28,28},plot.title.empty()?S(label(d.biome)):S(plot.title),Lead);
 Box chart{ax,ry+66,105,105};fill(chart,card);outline(chart,rule);for(int i=1;i<4;++i){line(chart.x+i*chart.w/4,chart.y,chart.x+i*chart.w/4,chart.y+chart.h,rule,.7f);line(chart.x,chart.y+i*chart.h/4,chart.x+chart.w,chart.y+i*chart.h/4,rule,.7f);}
 auto pos=[&](V2 p){return Pixel{chart.x+p.x*chart.w/std::max(1,plotSize),chart.y+p.z*chart.h/std::max(1,plotSize)};};
 for(auto n:plot.nodes){auto p=pos(n);diamond(p.x,p.y,2.4f,secondary);}
 auto pad=pos(plot.launchPad),works=pos(plot.satelliteWorks);line(works.x,works.y,pad.x,pad.y,amber,1.5f);outline({works.x-2,works.y-2,4,4},amber);ellipse(pad.x,pad.y,4,4,amber);
 for(size_t i=0;i<plot.starts.size();++i){auto p=pos(plot.starts[i]);bool friendly=d.mode==Mode::Teams&&int(i)<d.side;Color c=i==0?teal:friendly?paper:amber;if(i==0){ellipse(p.x,p.y,5,5,c,1);dotAt(p.x,p.y,2,c);}else if(friendly)outline({p.x-2.5f,p.y-2.5f,5,5},c,1.6f);else diamond(p.x,p.y,3.4f,c,1.6f);}
 float bx=ax+118; text({bx,ry+64,78,15},"ROSTER",Micro,secondary);text({bx,ry+80,77,25},d.mode==Mode::Teams?print("%d : %d",d.side,d.side):print("%d FFA",2*d.side),Lead);
 text({bx,ry+117,83,15},"CONTROL",Micro,secondary);text({bx,ry+132,83,23},print("%u sites",unsigned(plot.nodes.size())),Bold);
 text({bx,ry+159,94,17},print("%d × %d",plotSize,plotSize),Code,secondary);
 static constexpr const char* trait[][2]={
  {"M1A2 / M109A7","SINCGARS / F-16"},
  {"Type 99A / PLZ-05","HJ-12 / J-10"},
  {"T-90A / 2S19","R-168 / R-330Zh"},
  {"Karrar / Raad-2","Toophan / F-4"}
 };
 static_assert(sizeof(trait)/sizeof(*trait)==int(Faction::Count));
 line(ax,ry+184,rx+rw-14,ry+184,rule);
 text({ax,ry+189,124,16},"EQUIPMENT SET",Code,teal);text({ax+126,ry+189,rw-154,16},label(d.faction),Code,amber,2);
 text({ax,ry+210,rw-28,18},trait[int(d.faction)][0],Body);
 text({ax,ry+229,rw-28,18},trait[int(d.faction)][1],Body);
 line(ax,ry+252,rx+rw-14,ry+252,rule);text({ax,ry+256,rw-28,16},"DEPLOYMENT LIGHT",Micro,teal);
 static constexpr int hours[]={6,14,18,0};static constexpr const char* times[]={"Dawn","Day","Dusk","Night"};
 step=(rw-28+3)/4;for(int i=0;i<4;++i)chip({ax+i*step,ry+276,step-3,26},times[i],UiCmd::StartHour,hours[i],d.startHour==hours[i]);
 const float dy=ry+320;panel({rx,dy,rw,131});text({ax,dy+6,77,16},"DISPLAY",Micro,teal);
 text({ax+77,dy+6,rw-105,16},print("%d × %d",v.width,v.height),Micro,secondary,2);
 displayControls(ax,dy+26,rw-28,v);
}
void pause(const Game& g,const View& v){
 float pw=354,ph=516,x=m,y=(H-ph)*.5f,a=x+20,w=pw-40;panel({x,y,pw,ph},amber);brand(a,y+15,"OPERATIONS  /  HOLDING");line(a,y+63,a+w,y+63,rule);
 text({a,y+73,w,42},"Field on hold",Title);text({a,y+119,w-84,20},g.map.title,Body,secondary);text({a+w-80,y+119,80,20},clockText(g.time),Code,secondary,2);
 text({a,y+151,w,15},"SIMULATION RATE",Micro,teal);float step=(w+3)/BattlePaces.size();
 for(int i=0;i<int(BattlePaces.size());++i)chip({a+i*step,y+170,step-3,28},BattlePaces[i].label,UiCmd::Speed,i,v.pace==i);
 text({a,y+210,w,15},"WEATHER",Micro,teal);climates(a,y+229,w,g.config.climate);options(a,y+272,w,v);
 float bw=(w-6)/2;
 displayControls(a,y+329,w,v);
 button({a,y+399,w,37},Glyph::Play,"Resume field",UiCmd::Resume,0,"P or Esc to resume",true);
 button({a,y+445,bw,29},Glyph::Help,"Field manual",UiCmd::Help);button({a+bw+6,y+445,bw,29},Glyph::Atlas,"Skirmish setup",UiCmd::Setup,0,"Leave this operation and return to setup");
 Box q{a+w-94,y+480,94,27};text(q,"Quit game",Code,q.has(cx,cy)?paper:secondary,2);area(q,UiCmd::Quit);
}
void result(const Game& g,const View&){
 bool won=g.status==Status::Victory;Color c=won?teal:amber;float pw=374,ph=348,x=m,y=(H-ph)*.5f,a=x+20,w=pw-40;panel({x,y,pw,ph},c);brand(a,y+16,"ARCHIVE  /  AFTER-ACTION REPORT");line(a,y+63,a+w,y+63,rule);
 text({a,y+80,w,17},won?"01   /   OPERATION SUCCESSFUL":"02   /   OPERATION LOST",Code,c);text({a,y+100,w,55},won?"Victory":"Defeat",Display);text({a,y+158,w,21},g.map.title,Bold,secondary);
 int team=g.players.empty()?-2:g.players.front().team,sites=0,units=0;for(auto& f:g.sectors)if(f.team==team)++sites;for(auto& u:g.units)if(u.owner==0&&u.hp>0)++units;
 float step=w/3;const char* cols[]={"ELAPSED","SITES HELD","FIELD UNITS"};std::string values[]={clockText(g.time),print("%d / %u",sites,unsigned(g.sectors.size())),print("%d",units)};
 for(int i=0;i<3;i++){float bx=a+i*step;text({bx,y+198,step-5,17},cols[i],Micro,secondary);text({bx,y+216,step-5,27},values[i],Lead);}
 line(a,y+260,a+w,y+260,rule);button({a,y+276,w,36},Glyph::Atlas,"Return to skirmish atlas",UiCmd::Setup,0,{},true);Box q{a+w-100,y+317,100,25};text(q,"Quit game",Code,secondary,2);area(q,UiCmd::Quit);
}
void manual(const View& v){
 used=0;fill({0,0,W,H},shadow,.52f);area({0,0,W,H});constexpr float pw=744,ph=590;float x=(W-pw)*.5f,y=(H-ph)*.5f,a=x+22,w=pw-44;
 panel({x,y,pw,ph},teal);brand(a,y+16,"REFERENCE  /  POCKET EDITION");button({x+pw-117,y+19,95,28},Glyph::Exit,"Close F1",UiCmd::Help);line(a,y+64,a+w,y+64,rule);
 if(v.screen==Screen::Battle||v.screen==Screen::Pause)text({x+pw-282,y+19,151,28},"MATCH PAUSED",Code,amber,2);
 text({a,y+71,w,44},"Field manual",Title);text({a,y+115,w,20},"Hold survey sites to stream credits. Eliminate opposing headquarters to win.",Body,secondary);
 auto entry=[&](float bx,float by,S key,S desc){text({bx,by,110,22},key,Code,amber);text({bx+111,by,227,22},desc,Body,paper);};
 float b=a+w*.5f+9;line(b-13,y+153,b-13,y+365,rule);text({a,y+152,330,18},"01   UNITS & ORDERS",Code,teal);text({b,y+152,330,18},"02   CAMERA & FIELD",Code,teal);
 entry(a,y+178,"LMB / DRAG","Select one / box-select");entry(a,y+201,"SHIFT + LMB","Add to the current selection");entry(a,y+224,"RMB","Move, engage or set a rally");entry(a,y+247,"A / F","Aim attack-move / ground fire");entry(a,y+270,"LMB / ESC","Confirm / cancel a point order");entry(a,y+293,"X / R","Stop units / rotate a blueprint");entry(a,y+316,"CTRL + 1..9","Store a command group");entry(a,y+339,"1..9","Recall a command group");
 entry(b,y+178,"ARROWS","Pan in all directions");entry(b,y+201,"MMB + DRAG","Pan across the field");entry(b,y+224,"W / A / S / D","Pan; A needs no units selected");entry(b,y+247,"Q / E","Turn the camera");entry(b,y+270,"WHEEL","Zoom to detail or back to map");entry(b,y+293,"SPACE / H","Focus (hold to track) / HQ");entry(b,y+316,"FIELD CHART","Click to jump or drag to pan");entry(b,y+339,"P / ESC / F1","Pause / cancel or pause / help");
 entry(a,y+362,"DOUBLE LMB","Select this class in view");entry(a,y+385,"SHIFT + BUILD","Place another of the same plan");entry(b,y+362,"F2","Switch sound bank");entry(b,y+385,"ENTER","Deploy from the skirmish atlas");
 line(a,y+415,a+w,y+415,rule);
 text({a,y+418,w,19},"CAMERA   /   Ctrl + middle drag: orbit and tilt     PgUp / PgDn: tilt     F3: hide HUD",Code,secondary);
 text({a,y+438,w,19},"DISPLAY  /   F4: world sampling   F6: VSync   F11: fullscreen   L: spaceport",Code,secondary);
 line(a,y+461,a+w,y+461,rule);text({a,y+467,w,17},"03   FIELDCRAFT",Code,teal);
 text({a,y+488,w,20},"Keep ground units, bunkers or trenches inside a site's perimeter to hold it and earn credits.",Body);
 text({a,y+510,w,20},"T: dig a trench. B: build a bunker. Place near a base, outpost or linked squad.",Body);
 text({a,y+532,w,20},"Hold the central launch pad. Order a satellite at the works, dispatch it and protect the convoy.",Body);
 text({a,y+552,w,16},"CHART KEY     DOT  YOUR FORCE     SQUARE  ALLY     DIAMOND  OPPONENT     GOLD LINE  SPACEPORT",Micro,secondary);
 text({a,y+569,w,16},"MODEL CREDITS & VISUAL STAND-INS     assets/models/roster.CREDITS.txt",Micro,secondary);
}
