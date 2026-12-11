// Device-independent output sink for Beds/admit. No endpoint, real-time capture,
// test-only gains or peak normalization. Only XAudio2's final resampler is approximated.
constexpr int takeHz=40,takeBlock=rate/takeHz;
struct Frame {float l=0,r=0;};
struct PrintVoice {
 const Pcm* pcm=nullptr;double pos=0;bool looping=false;float pitch=1,gain=0;std::array<float,2> lr{};
 void set(Mix m){pitch=m.speed;gain=busGain*m.gain/32768.f;lr=stereo(m.pan);}
 void start(const Pcm& take,bool loop,Id emitter,Mix m){pcm=&take;looping=loop;pos=double(loopOffset(emitter,take.size()));set(m);}
 float sample(Frame& f){
  if(!pcm)return 0;const auto& p=*pcm;const size_t j=size_t(pos),k=j+1<p.size()?j+1:looping?0:j;
  float x=(p[j]+float(pos-j)*(p[k]-p[j]))*gain;f.l+=x*lr[0];f.r+=x*lr[1];
  pos+=pitch;if(pos>=p.size()){if(looping)pos-=p.size();else pcm=nullptr;}return x;
 }
};
struct PrintMix {
 const Bank& bank;AudioMode mode;Beds beds{};std::array<PrintVoice,loopCount> loops{};
 std::array<PrintVoice,motorCount> accents{};std::array<PrintVoice,eventVoices> events{};
 std::array<EventSlot,eventVoices> slots{};uint32_t rng=0x378b9fd1;uint64_t counter=0;
 void event(const Sound& sound,const Camera& cam){
  admit(sound,cam,mode,slots,rng,counter,[&](int i){return events[i].pcm!=nullptr;},
   [&](int i,int id,Mix m){events[i].start(bank[id],false,0,m);return true;});
 }
 float focusKey(){return takeFocus(slots,[&](int i){return events[i].pcm!=nullptr;});}
 void step(const Scene& scene,float dt=1.f/takeHz){
  beds.step(bank,mode,scene,dt,focusKey(),[&](int i,LoopOp op,const LoopState& state,Mix m){
   if(op==LoopOp::Stop)loops[i].pcm=nullptr;
   else if(op==LoopOp::Start)loops[i].start(bank[state.clip],true,state.emitter,m);
   else loops[i].set(m);
  },[&](int k,bool start,Mix m){if(start)accents[k].start(bank[TrackCatch],false,0,m);else accents[k].set(m);});
 }
};
void printSample(Pcm& reel,Frame f){for(float v:{f.l,f.r})reel.push_back(static_cast<int16_t>(std::lround(32767.f*std::clamp(v,-1.f,1.f))));}
struct MotorTake {double idle=0,drive=0,bright=0,lightPull=0,heavyPull=0,coast=0,lateTrack=0,exit=0,departClick=0,brakeClick=0,left=0,right=0;};
MotorTake audition(const Bank& bank,AudioMode mode,Faction faction,Pcm* reel){
 PrintMix mix{bank,mode};MotorTake take;Unit u;u.kind=Kind::Tank;u.id=17;float last=0;
 for(int tick=0;tick<224;++tick){
  u.motion=tick<40?0.f:tick<88?.92f:tick<152?.50f:0.f;u.moving=tick>=40&&tick<152;
  u.mud=tick>=120&&tick<152?.85f:0.f;
  float pan=tick<48?-.64f:tick<94?-.64f+1.28f*(tick-48)/46.f:.64f;
  mix.beds.motors[0].goal=tick<196?motorSource(u,faction,{.91f,pan}):MotorSource{};mix.step({});
  for(int n=0;n<takeBlock;++n){
   Frame f;mix.loops[bedCount].sample(f);float load=mix.loops[bedCount+1].sample(f),track=mix.loops[bedCount+2].sample(f),hit=mix.accents[0].sample(f);
   float sum=f.l+f.r;
   if(tick>=16&&tick<40){take.idle+=sum*sum;take.bright+=(sum-last)*(sum-last);take.left+=f.l*f.l;take.right+=f.r*f.r;}
   if(tick>=64&&tick<88)take.drive+=sum*sum;
   if(tick>=104&&tick<120)take.lightPull+=load*load;
   if(tick>=136&&tick<152)take.heavyPull+=load*load;
   if(tick>=152&&tick<162)take.coast+=track*track;
   if(tick>=184&&tick<194)take.lateTrack+=track*track;
   if(tick>=213)take.exit+=sum*sum;
   if(tick>=40&&tick<65)take.departClick+=hit*hit;
   if(tick>=152&&tick<162)take.brakeClick+=hit*hit;
   if(reel)printSample(*reel,f);last=sum;
  }
 }
 return take;
}

// Short-term power over both channels. Keep weather and soles separate from events;
// a rifle peak cannot disguise an inaudible boot, impact, or radio click.
enum Stem { Motors, WeatherBed, Boots, Radio, RifleShot, ImpactHit, CannonShot, Blast, StemCount };
struct BattleTake {
 double idle=0,rolling=0,group=0,distant=0,attack=0,release=0,recovered=0,peak=0,idleBoot=0,idleWeather=0,groupWeather=0;
 std::array<double,StemCount> strongest{};
 bool distantAdmitted=false;double distantReport=0;
};
constexpr int battleTicks=400;
BattleTake battleTake(const Bank& bank,AudioMode mode,bool withEvents,Pcm* reel){
 PrintMix mix{bank,mode};BattleTake take;Camera cam;cam.center={0,2,0};cam.span=28;cam.yaw=0;
 Atmos air;air.weather=Weather::Rain;air.intensity=.68f;
 const std::array<V2,3> at{{{-2,1},{4,-2},{0,3}}};const Faction families[]={Faction::NATO,Faction::China,Faction::Russia};
 std::array<std::array<double,4>,StemCount> last{}; // 100 ms accents, not isolated PCM peaks
 for(int tick=0;tick<battleTicks;++tick){
  cam.center.x=42.f*sat(float(tick-332)/32.f);Field field(cam);Scene scene{};climate(scene,air,field);
  // A moving member on a firm surface, then a second filing behind. Offers compete,
  // as they do in play; there is still only one voice for each type of footfall.
  for(int i=0;i<2;++i){MemberPose m;m.pos={4.f+i,2.f-.014f*tick};m.speed=i?.73f:.94f;footsteps(scene,m,{},field.from(m.pos));}
  for(int k=0;k<motorCount;++k){
   Unit u;u.kind=Kind::Tank;u.id=17+k*29;u.pos=at[k];u.motion=tick>=80&&tick<300?.94f:0.f;u.moving=u.motion>0;
   mix.beds.motors[k].goal=k==0||(tick>=136&&tick<300)?motorSource(u,families[k],field.from(u.pos)):MotorSource{};
  }
  if(withEvents){ // Game emitter gains; pan world cues, keep the command desk centred.
   if(tick==54)mix.event({Cue::Select,{},1.f},cam);
   if(tick==182)mix.event({Cue::Order,{},1.f},cam);
   if(tick==203)mix.event({Cue::Rifle,{5,1},.65f},cam);
   if(tick==212)mix.event({Cue::Impact,{-3,2},.42f},cam);
   if(tick==230)mix.event({Cue::Cannon,at[0],.87f},cam);
   if(tick==242)mix.event({Cue::Explosion,{6,4},.78f},cam);
   if(tick==278){ // Above the gain floor but outside the proximity gate.
    auto before=mix.counter;mix.event({Cue::Cannon,{32,0},.87f},cam);take.distantAdmitted=mix.counter!=before;
   }
  }
  mix.step(scene);
  std::array<std::array<Frame,takeBlock>,StemCount> stem{};
  auto render=[&](PrintVoice& voice,Stem s){if(voice.pcm)for(auto& f:stem[s])voice.sample(f);};
  for(int i=0;i<loopCount;++i)render(mix.loops[i],groundMotor(i)?Motors:i<=Snow-Wind?WeatherBed:Boots);
  for(auto& voice:mix.accents)render(voice,Motors);
  for(int i=0;i<eventVoices;++i)if(mix.events[i].pcm){int id=mix.slots[i].clip;
   render(mix.events[i],id==key(Cue::Rifle)?RifleShot:id==key(Cue::Impact)?ImpactHit:id==key(Cue::Cannon)?CannonShot:id==key(Cue::Explosion)?Blast:Radio);
  }
  std::array<double,StemCount> power{};
  for(int n=0;n<takeBlock;++n){Frame f;
   for(int s=0;s<StemCount;++s){auto v=stem[s][n];power[s]+=v.l*v.l+v.r*v.r;f.l+=v.l;f.r+=v.r;}
   take.peak=std::max(take.peak,double(std::max(std::abs(f.l),std::abs(f.r))));if(reel)printSample(*reel,f);
  }
  for(int s=0;s<StemCount;++s){
   power[s]/=(2*takeBlock);last[s][tick%4]=power[s];auto& p=last[s];const double shortTerm=(p[0]+p[1]+p[2]+p[3])*.25;
   if(tick>=16&&tick<54&&s==Boots)take.idleBoot=std::max(take.idleBoot,shortTerm);
   if(tick>=150&&tick<274)take.strongest[s]=std::max(take.strongest[s],shortTerm);
  }
  if(tick>=16&&tick<54){take.idle+=power[Motors]/38;take.idleWeather+=power[WeatherBed]/38;}
  if(tick>=108&&tick<132)take.rolling+=power[Motors]/24;
  if(tick>=150&&tick<178){take.group+=power[Motors]/28;take.groupWeather+=power[WeatherBed]/28;}
  if(tick>=182&&tick<184)take.attack+=power[Motors]/2;
  if(tick>=251&&tick<255)take.release+=power[Motors]/4;
  if(tick>=272&&tick<296)take.recovered+=power[Motors]/24;
  if(tick>=278&&tick<296)take.distantReport+=power[CannonShot]/18;
  if(tick>=378)take.distant+=power[Motors]/(battleTicks-378);
 }
 return take;
}
// Three distinct tanks in a line at the listener, all departing on the same tick.
// Their loop phases differ; the same-speed catches start on the *same sample*.
bool checkStarts(const Bank& bank,AudioMode mode,std::ostream& out){
 PrintMix solo{bank,mode},trio{bank,mode};Camera cam;cam.center={0,2,0};cam.yaw=0;cam.span=28;Field field(cam);
 double one=0,three=0,soloStart=0,trioStart=0;float peak=0;
 for(int tick=0;tick<100;++tick){
  for(int k=0;k<motorCount;++k){Unit u;u.id=17+29*k;u.kind=Kind::Tank;u.motion=tick>=28?.94f:0;u.moving=u.motion>0;
   auto src=motorSource(u,Faction::NATO,field.from({0.f,k==0?0.f:k==1?-3.f:3.f}));trio.beds.motors[k].goal=src;if(!k)solo.beds.motors[0].goal=src;
  }
  solo.step({});trio.step({});
  for(int n=0;n<takeBlock;++n){
   const bool catching=solo.accents[0].pcm!=nullptr;
   Frame a,b;solo.accents[0].sample(a);for(auto& v:trio.accents)v.sample(b);
   one+=a.l*a.l+a.r*a.r;three+=b.l*b.l+b.r*b.r;
   for(int i=bedCount;i<bedCount+3;++i)solo.loops[i].sample(a);
   for(int i=bedCount;i<loopCount;++i)trio.loops[i].sample(b);
   if(catching){soloStart+=a.l*a.l+a.r*a.r;trioStart+=b.l*b.l+b.r*b.r;}
   peak=std::max(peak,std::max(std::abs(b.l),std::abs(b.r)));
  }
 }
 if(!(one>0&&three>one*.80&&three<one*1.26&&trioStart<soloStart*2.52&&peak<.89f)){
  out<<"Simultaneous starts failed: catch energy "<<one<<'/'<<three<<", complete solo/trio "<<soloStart<<'/'<<trioStart<<", trio peak "<<peak<<'\n';return false;
 }
 // One tank brakes; the two steady bystanders must not jump in level with its catch.
 float steady=trio.loops[bedCount+3].gain;trio.beds.motors[0].goal.motion=0;trio.step({});
 if(!trio.accents[0].pcm||trio.loops[bedCount+3].gain>1.045f*steady){out<<"One brake catch lifted a neighbouring motor\n";return false;}
 // A late control tick has aged the newly submitted braking catch out of its
 // estimate, but the output voice has not drained. Pause must stop that voice too.
 solo.beds.motors[0].goal.motion=0;solo.step({});
 const float duration=static_cast<float>(bank[TrackCatch].size())/(rate*solo.accents[0].pitch);
 for(int i=0;i<=int(duration/.25f);++i)solo.step({},.25f);
 if(!solo.accents[0].pcm||solo.beds.motors[0].accentLeft>0){out<<"Stalled catch fixture did not reach a queued tail\n";return false;}
 solo.beds.quiet([&](int i){solo.loops[i].pcm=nullptr;},[&](int k){solo.accents[k].pcm=nullptr;});
 if(solo.accents[0].pcm){out<<"Paused track catch still queued\n";return false;}return true;
}
bool checkBattleMix(const Bank& bank,AudioMode mode,const wchar_t* dir,BattleTake& a,std::ostream& out){
 const bool lib=mode==AudioMode::Library;Pcm reel;if(dir)reel.reserve(battleTicks*takeBlock*2);
 a=battleTake(bank,mode,true,dir?&reel:nullptr);const auto dry=battleTake(bank,mode,false,nullptr);
 auto db=[](double power){return 10.*std::log10(std::max(1.e-16,power));};
 const auto name=lib?"Library":"Generated";std::ostringstream line;line.setf(std::ios::fixed);line.precision(1);
 line<<name<<" battle: idle/rolling/three/far "<<db(a.idle)<<'/'<<db(a.rolling)<<'/'<<db(a.group)<<'/'<<db(a.distant)<<" dBFS RMS; "
     <<"boot over idle "<<db(a.idleBoot)-db(a.idle)<<" dB; weather over idle/three "<<db(a.idleWeather)-db(a.idle)<<'/'<<db(a.groupWeather)-db(a.group)
     <<" dB; best 100ms over rolling group [boot/desk/rifle/impact/cannon/blast]";
 for(int s=Boots;s<StemCount;++s)line<<' '<<db(a.strongest[s])-db(a.group);
 line<<" dB; focus attack/releasing/recovered "<<db(a.attack)-db(dry.attack)<<'/'<<db(a.release)-db(dry.release)<<'/'<<db(a.recovered)-db(dry.recovered)
     <<" dB; mix peak "<<db(a.peak*a.peak)<<" dBFS\n";out<<line.str();
 // Keep a perceptible solo motor, but not a wall of sound. Verify actual summed PCM
 // (including correlated neighbours), vs both sustained detail and brief foreground cues.
 if(!(db(a.idle)>-51&&db(a.idle)<-36&&db(a.rolling)>-48&&db(a.group)>-51&&std::abs(db(a.group)-db(a.rolling))<3&&
      a.distant<a.idle*.08&&a.distant>a.idle*.001&&a.idleBoot>a.idle&&a.strongest[Boots]>a.group&&
      db(a.idleWeather)-db(a.idle)>-10&&db(a.groupWeather)-db(a.group)>-10&&
      a.strongest[Radio]>a.group*1.6&&a.strongest[RifleShot]>a.group*2.5&&a.strongest[ImpactHit]>a.group&&
      a.strongest[CannonShot]>a.group*2.5&&a.strongest[Blast]>a.group*2.5&&a.peak<.89)){
  out<<"Battle stem balance/headroom failed: "<<name<<'\n';return false;
 }
 if(!(a.attack>dry.attack*.45&&a.attack<dry.attack*.65&&a.release>dry.release*.65&&a.release<dry.release*.93&&
      a.distantAdmitted&&a.distantReport>0&&a.recovered==dry.recovered)){
  out<<"Motor focus failed quick attack, finite release or distant-report immunity: "<<name<<'\n';return false;
 }
 PrintMix pool{bank,mode};Camera cam;cam.center={0,2,0};for(int i=0;i<4;++i)pool.event({Cue::Cannon,{},.87f},cam);
 pool.focusKey();pool.event({Cue::Cannon,{12,0},.65f},cam);
 if(pool.counter!=4||pool.focusKey()>0){out<<"Rejected report keyed motor focus\n";return false;}
 pool.event({Cue::Select,{},1.f},cam); // This command has finished before the next mixer tick.
 for(auto& v:pool.events)if(v.pcm==&bank[key(Cue::Select)])while(v.pcm){Frame f;v.sample(f);}
 if(pool.counter!=5||pool.focusKey()!=0){out<<"Expired command keyed motor focus\n";return false;}
 if(!checkStarts(bank,mode,out))return false;
 if(dir){auto path=std::filesystem::path(dir)/(lib?L"battle-library.wav":L"battle-generated.wav");
  if(!writeReel(path,reel)){out<<"Could not write battle audition: "<<path.u8string()<<'\n';return false;}out<<"Wrote "<<path.u8string()<<'\n';}
 return true;
}
