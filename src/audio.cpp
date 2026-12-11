#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "front.hpp"
#include <windows.h>
#include <objbase.h>
#include <xaudio2.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <sstream>

namespace vf {
namespace {
constexpr int rate=32000;
constexpr int key(Cue c){return static_cast<int>(c);}
enum Bed : int { Wind=key(Cue::Count), Rain, Snow, Engine, Treads, Steps, Mud, Crunch, Rotors, Turbine, Propellers,
                 TankFan, TankRush, TankIdle, TankPull, TrackCatch, Total };
constexpr int bedCount=TankFan-Wind;
constexpr const char* names[]={"select","order","build","train","rifle","cannon","artillery","rotor","jet","drone","explosion","impact","alert","victory","defeat","wind","rain","snow","engine","treads","steps","mud","crunch","rotors","turbine","propellers","tank_fan","tank_rush","tank_idle","tank_pull","track_catch"};
static_assert(std::size(names)==Total,"Every new cue needs an offline recording");
using Pcm=std::vector<int16_t>;
using Bank=std::array<Pcm,Total>;

// Only the shipped format is accepted. Skip RIFF metadata and its alignment byte;
// never hand a malformed length, channel count or sample rate to the native voice.
bool loadWave(const std::filesystem::path& file,Pcm& pcm,std::string& why){
 std::ifstream in(file,std::ios::binary|std::ios::ate);
 auto fail=[&](const char* reason){why="Audio assets: "+file.filename().string()+": "+reason;return false;};
 if(!in)return fail("cannot open recording");
 const auto size=static_cast<std::streamoff>(in.tellg());
 if(size<44||size>rate*2*30+65536)return fail("invalid recording length");
 in.seekg(0);auto get=[&](void* p,size_t n){return bool(in.read(static_cast<char*>(p),static_cast<std::streamsize>(n)));};
 char riff[4],wave[4];uint32_t bytes=0;
 if(!get(riff,4)||!get(&bytes,4)||!get(wave,4)||std::memcmp(riff,"RIFF",4)||std::memcmp(wave,"WAVE",4)||bytes!=size-8)return fail("invalid RIFF/WAVE header");
 bool format=false,data=false;std::streamoff pos=12;
 while(pos<size){
  char id[4];uint32_t n=0;
  if(size-pos<8||!get(id,4)||!get(&n,4))return fail("truncated chunk header");
  pos+=8;const std::streamoff padded=std::streamoff(n)+(n&1u);
  if(padded>size-pos)return fail("truncated chunk");
  if(!std::memcmp(id,"fmt ",4)){
   uint16_t type=0,ch=0,align=0,bits=0;uint32_t hz=0,bps=0;
   if(format||n<16||!get(&type,2)||!get(&ch,2)||!get(&hz,4)||!get(&bps,4)||!get(&align,2)||!get(&bits,2)||type!=1||ch!=1||hz!=rate||bps!=rate*2||align!=2||bits!=16)return fail("expected 32000 Hz mono PCM16");
   format=true;
  }else if(!std::memcmp(id,"data",4)){
   if(!format||data||n<rate/25||n>rate*2*30||(n&1u))return fail("invalid PCM block");
   pcm.resize(n/2);if(!get(pcm.data(),n))return fail("incomplete PCM data");data=true;
  }
  pos+=padded;in.seekg(pos);
 }
 if(!data)return fail("missing PCM data");
 return true;
}
bool loadLibrary(const std::wstring& root,Bank& lib,std::string& error){
 auto dir=std::filesystem::path(root)/L"audio";
 for(int i=0;i<Total;++i)if(!loadWave(dir/(std::string(names[i])+".wav"),lib[i],error))return false;
 return true;
}

uint32_t advance(uint32_t& v){v^=v<<13;v^=v>>17;v^=v<<5;return v;}
float sine(float cycles){return std::sin(2*Pi*cycles);}
float bell(float t,float start,float f,float decay){
 float s=t-start;if(s<=0)return 0;
 return std::min(1.f,310.f*s)*std::exp(-decay*s)*(sine(f*s)+.29f*std::exp(-11*s)*sine(f*2.72f*s));
}
struct Synth {
 uint32_t rng;float slow=0,band=0,patter=0,dropPhase=0,dropRate=0;
 float at(int id,float t,float duration){
  const uint32_t bits=advance(rng);const float n=float(bits>>8)*(2.f/16777216.f)-1.f;
  slow+=.018f*(n-slow);band+=.24f*(n-band);const float dark=5.1f*slow,grain=2.15f*(band-slow),fizz=n-band;
  const bool event=id<Wind;
  switch(id){
   case key(Cue::Select):return .8f*bell(t,0,760,32)+.27f*bell(t,.026f,1420,45);
   case key(Cue::Order):return .64f*bell(t,0,470,20)+.77f*bell(t,.065f,785,24);
   case key(Cue::Build):return .95f*std::exp(-16*t)*(dark+.45f*sine(157*t))+.44f*bell(t,.08f,585,19)+.55f*bell(t,.16f,785,17);
   case key(Cue::Train):return .55f*bell(t,0,392,12)+.75f*bell(t,.085f,523,11)+.64f*bell(t,.19f,659,9);
   case key(Cue::Alert):return .79f*(bell(t,0,710,17)+bell(t,.19f,710,17))+.5f*bell(t,.37f,557,11);
   case key(Cue::Victory):return .54f*bell(t,0,392,4)+.55f*bell(t,.17f,494,4)+.59f*bell(t,.33f,587,3.5f)+.68f*bell(t,.57f,784,3)+.28f*bell(t,.59f,392,2.5f);
   case key(Cue::Defeat):return .63f*bell(t,0,311,3)+.68f*bell(t,.33f,233,3)+.59f*bell(t,.72f,175,2.5f)+.2f*bell(t,.73f,262,2.6f);
   case key(Cue::Rifle):{
    const float s=std::abs(t-.093f);return 1.08f*std::exp(-91*t)*fizz+.92f*std::exp(-28*t)*(grain+.45f*sine(95*t+1.4f*(1-std::exp(-40*t))))+.27f*std::exp(-33*s)*grain+.34f*std::exp(-9*t)*dark;
   }
   case key(Cue::Cannon):return 1.1f*std::exp(-49*t)*(grain+.42f*fizz)+.95f*std::exp(-8.2f*t)*sine(52*t+1.6f*(1-std::exp(-16*t)))+.91f*std::exp(-5.5f*t)*dark;
   case key(Cue::Artillery):return 1.18f*std::exp(-22*t)*(grain+.37f*fizz)+.94f*std::exp(-5.1f*t)*sine(45*t+2.4f*(1-std::exp(-10*t)))+dark*(1.1f*std::exp(-3.7f*t)+.42f*std::exp(-9*std::abs(t-.29f)));
   case key(Cue::Explosion):return std::exp(-29*t)*(.8f*fizz+.94f*grain)+std::exp(-4.9f*t)*(.78f*sine(35*t+3.6f*(1-std::exp(-8*t)))+1.28f*dark)+.26f*std::exp(-2.8f*t)*grain*(.5f+.5f*sine(11*t));
   case key(Cue::Impact):return std::exp(-62*t)*(.79f*fizz+grain)+.45f*bell(t,0,295,23)+.27f*bell(t,.024f,840,26);
   case key(Cue::Rotor):case Rotors:{
    const float pulse=.5f+.5f*sine(12*t+.027f*sine(1.1f*t));return .34f*dark+.27f*sine(41*t)+pulse*pulse*pulse*(.86f*grain+.5f*sine(77*t));
   }
   case key(Cue::Drone):case Propellers:{
    float whir=181*t+.11f*sine(2.1f*t),beat=.63f+.24f*sine(6.4f*t);return beat*(.52f*sine(whir)+.26f*sine(whir*2.02f)+.17f*sine(whir*3.01f))+.23f*grain;
   }
   case key(Cue::Jet):case Turbine:{
    float pass=event?std::sin(Pi*t/duration):.86f+.14f*sine(.27f*t);return pass*(.66f*dark+.53f*grain+.16f*fizz+.22f*sine(203*t+.061f*sine(1.2f*t)));
   }
   case Wind:return (.63f+.24f*sine(.23f*t)+.12f*sine(.53f*t))*(dark+.17f*grain)+.06f*sine(198*t+.1f*sine(.7f*t));
   case Rain:{
    if((bits&2047u)<6){patter=.38f;dropRate=(.034f+.047f*float((bits>>12)&255u)/255.f);dropPhase=0;}
    dropPhase+=dropRate;patter*=.989f;return .46f*grain+.37f*fizz+.24f*dark+patter*sine(dropPhase);
   }
   case Snow:return (.55f+.27f*sine(.37f*t))*(.88f*dark+.19f*grain)+.07f*(fizz+.35f*sine(476*t));
   case Engine:{float ph=47*t+.06f*sine(1.3f*t);return .59f*sine(ph)+.29f*sine(ph*2)+.13f*sine(ph*3)+.34f*dark+.21f*grain;}
   case Treads:{
    float shoe=t*15.3f+.15f*sine(.86f*t),hit=shoe-std::floor(shoe);
    float link=std::exp(-hit*16.f),rebound=std::exp(-24.f*std::abs(hit-.34f));
    return .32f*dark+link*(grain+.61f*fizz+.31f*sine(193*t))+.49f*rebound*(grain+.38f*sine(470*t));
   }
   case TankFan:case TankRush:{
    bool pull=id==TankRush;float ph=(pull?498.f:352.f)*t+.16f*sine(1.6f*t)+.08f*sine(.51f*t);
    float breath=.86f+.10f*sine(.62f*t)+.035f*sine(3.7f*t);
    return breath*(.32f*sine(ph)+.14f*sine(2*ph+.13f*sine(3*t))+.085f*sine(3.04f*ph)
                  +.36f*dark+(pull?.80f:.46f)*grain+(pull?.19f:.09f)*fizz)+.12f*sine(71*t);
   }
   case TankIdle:case TankPull:{
    bool pull=id==TankPull;float ph=(pull?34.6f:23.8f)*t+.075f*sine(1.4f*t);
    float cycle=ph-std::floor(ph),knock=std::exp(-9.f*cycle),off=std::exp(-16.f*std::abs(cycle-.42f));
    return .37f*sine(2*ph)+.19f*sine(4*ph)+knock*(.62f*sine(5*ph)+.57f*dark+.36f*grain)
           +off*(.31f*sine(9*ph)+.25f*grain)+(pull?.39f:.20f)*dark+.10f*sine(7*ph);
   }
   case TrackCatch:return (.7f*grain+.43f*fizz+.59f*sine(141*t))*std::exp(-49*t)
                          +.45f*bell(t,.065f,315,37)+.14f*bell(t,.095f,660,47);
   case Steps:case Mud:case Crunch:{
    float period=id==Mud?.56f:.47f;int step=int(t/period);float s=t-period*step;
    const float heel=std::exp(-22*s)*std::min(s*210,1.f),toe=std::exp(-32*std::abs(s-.09f));const float alt=(step&1)?.82f:1.f;
    if(id==Crunch)return alt*(heel*grain+.68f*toe*(grain+fizz));
    if(id==Mud)return alt*(heel*(dark+.65f*sine(67*s))+.77f*toe*(grain+.33f*sine(115*s+1.6f*s*s)));
    return alt*(heel*(.85f*dark+.61f*sine(82*s))+.44f*toe*grain);
   }
  }
  return 0;
 }
};
void generateBank(Bank& bank){
 constexpr float seconds[]={.15f,.23f,.38f,.55f,.49f,.92f,1.48f,1.35f,2.36f,.98f,1.68f,.32f,.76f,1.9f,2.1f,4.9f,3.8f,4.25f,2.78f,2.82f,3.76f,4.48f,3.76f,3.58f,3.86f,2.97f,3.24f,3.78f,3.35f,3.62f,.22f};
 static_assert(std::size(seconds)==Total);
 for(int id=0;id<Total;++id){
  auto& data=bank[id];const bool loop=id>=Wind&&id!=TrackCatch;const int count=int(rate*seconds[id]),blend=loop?rate/10:0;
  data.resize(count+blend);Synth synth{0x72460c39u+uint32_t(id)*345871u};
  for(int i=0;i<count+blend;++i){
   float t=float(i)/rate,x=synth.at(id,t,seconds[id]);
   if(!loop){bool air=id>=key(Cue::Rotor)&&id<=key(Cue::Drone);x*=std::min(1.f,t*(air?9.f:1300.f))*sat((seconds[id]-t)*(air?4.f:24.f));}
   data[i]=static_cast<int16_t>(std::lround(31000*x/(.80f+std::abs(x))));
  }
  for(int i=0;i<blend;++i){float a=float(i)/blend;data[i]=static_cast<int16_t>((1-a)*data[count+i]+a*data[i]);}
  data.resize(count);
 }
}

struct Stereo {float gain=0,pan=0;};
struct Field {
 V2 center,right;float width,inverseRange2,detail;
 explicit Field(const Camera& cam):center(xz(cam.center)),right(xz(cam.right())),width(std::max(6.f,.61f*cam.span)),inverseRange2(1.f/(19.f*19.f)),detail(1.f/(1.f+.009f*std::max(0.f,cam.span-22.f))){}
 Stereo from(V2 pos)const{auto d=pos-center;float dist2=dot(d,d);return {detail*sat(1.f-dist2/(66.f*66.f))/(1.f+dist2*inverseRange2),std::clamp(dot(d,right)/width,-.96f,.96f)};}
};
std::array<float,2> stereo(float pan){return {std::sqrt(.5f*(1-pan)),std::sqrt(.5f*(1+pan))};}
bool interfaceCue(Cue c){return c<=Cue::Train||c>=Cue::Alert;}
constexpr float levels[]={.32f,.35f,.38f,.34f,.40f,.52f,.55f,.28f,.33f,.21f,.49f,.28f,.42f,.48f,.43f};
static_assert(std::size(levels)==key(Cue::Count));

struct Mix {float gain=0,pan=0,speed=1;};
using Scene=std::array<Mix,bedCount>;
void offer(Scene& scene,Bed bed,float gain,float pan,float speed=1.f){auto& m=scene[bed-Wind];if(gain>m.gain)m={gain,pan,speed};}
void climate(Scene& scene,const Atmos& a,const Field& f){
 float wind=sat(len(a.wind)*.24f),intensity=sat(a.intensity),pan=std::clamp(dot(a.wind,f.right)*.09f,-.38f,.38f);
 offer(scene,Wind,(.033f+.065f*wind)*(a.weather==Weather::Clear?1.f:.66f),pan,.91f+.15f*wind);
 if(a.weather==Weather::Rain)offer(scene,Rain,.075f+.19f*intensity,-pan*.24f,.96f+.09f*intensity);
 if(a.weather==Weather::Snow)offer(scene,Snow,.065f+.12f*intensity,pan*.5f,.92f+.07f*wind);
}
void footsteps(Scene& scene,const MemberPose& member,const Surface& ground,Stereo s){
 float m=sat(member.speed),wet=sat((ground.wet-.2f)*1.5f),snow=sat(ground.snow*2.f),pace=.71f+.36f*m;
 offer(scene,Steps,s.gain*.16f*m*(1-wet)*(1-snow),s.pan,pace);
 offer(scene,Mud,s.gain*.20f*m*wet*(1-snow),s.pan,pace*.93f);
 offer(scene,Crunch,s.gain*.18f*m*snow,s.pan,pace);
}
void vehicle(Scene& scene,const Unit& u,Stereo s){
 const float m=sat(u.motion),g=s.gain;auto add=[&](Bed b,float volume,float speed){offer(scene,b,volume*g,s.pan,speed);};
 if(u.kind==Kind::Heli)add(Rotors,.13f+.12f*m,.91f+.13f*m);
 else if(u.kind==Kind::Plane)add(Turbine,.06f+.23f*m,.87f+.24f*m);
 else if(u.kind==Kind::Recon||u.kind==Kind::Loiter||u.kind==Kind::FPV)add(Propellers,.08f+.09f*m,(u.kind==Kind::FPV?1.08f:.92f)+.12f*m);
 else{
  float strain=sat(u.mud+(u.bog>0?.35f:0.f));add(Engine,.045f+.15f*m+.07f*strain,.80f+.26f*m+.12f*strain);
  if(spec(u.kind).tracked)add(Treads,.18f*m*(1.f-.42f*strain),.71f+.4f*m);
  add(Mud,.13f*m*strain,.73f+.21f*m);
 }
}

// A few complete, separately panned motors (not a global loudest idle/track pair).
// Pitch, shift thresholds and mixing colours are art direction in unitless game motion.
constexpr int motorCount=3;
struct MotorSource {Id id=0;Faction faction=Faction::NATO;Stereo place{};float motion=0,strain=0;};
MotorSource motorSource(const Unit& u,Faction family,Stereo place){
 float strain=(u.moving||u.motion>.02f)?sat(u.mud+(u.bog>0?.65f:0.f)):0.f;
 return {u.id,family,place,sat(u.motion),strain};
}
struct Pick {MotorSource source{};float priority=0;};
using Picks=std::array<Pick,motorCount>;
void nominate(Picks& picks,MotorSource source,bool retained){
 float rank=source.place.gain*(.78f+.22f*source.motion)*(retained?1.22f:1.f);
 auto weakest=std::min_element(picks.begin(),picks.end(),[](const Pick& a,const Pick& b){return a.priority<b.priority;});
 if(rank>weakest->priority)*weakest={source,rank};
}
struct MotorMix {std::array<Mix,3> layer{};Mix catchSound{};};
struct MotorState {
 Id id=0;float wheel=0,pull=0,previous=0,cooldown=0,shift=0;int gear=0;
 MotorMix step(const MotorSource& s,float dt){
  MotorMix out;if(!s.id){*this={};return out;}
  const float m=s.motion,strain=s.strain,effort=sat(.83f*m+.70f*strain);
  const bool fresh=s.id!=id;
  if(fresh){id=s.id;previous=wheel=m;pull=effort;gear=m>.72f?2:m>.15f?1:0;cooldown=shift=0;}
  wheel+=(m-wheel)*(1-std::exp(-dt*(m>wheel?3.4f:3.0f)));
  float load=sat(effort+.55f*std::max(0.f,m-wheel));
  pull+=(load-pull)*(1-std::exp(-dt*(load>pull?7.f:4.5f)));
  float coast=std::max(0.f,wheel-m),catchGain=0;int next=gear;
  if(!gear&&wheel>.14f&&m>.30f)next=1;
  else if(gear==1&&wheel>.67f&&m>.75f)next=2;
  else if(wheel<.12f&&m<.10f)next=0;
  else if(gear==2&&wheel<.43f)next=1;
  cooldown-=dt;shift*=std::exp(-dt*10.f);
  if(!fresh&&cooldown<=0){
   if(m<.13f&&previous>.30f&&wheel>.23f)catchGain=.33f; // Slack settling on lift-off.
   else if(next>gear)catchGain=gear?.36f:.43f;
   if(catchGain>0){cooldown=.32f;shift=1;}
  }
  gear=next;previous=m;
  bool fan=s.faction==Faction::NATO;
  // Three cuts of the diesel palette: forward, dark, and rattly. Not engine specifications.
  float colour=s.faction==Faction::China?1.09f:s.faction==Faction::Iran?.90f:1.f;
  float shoe=s.faction==Faction::Iran?1.15f:s.faction==Faction::China?.92f:1.f;
  const float g=s.place.gain,pan=s.place.pan;
  out.layer[0]={g*(.265f-.125f*pull),pan,colour*(.89f+.24f*wheel+.09f*strain-.04f*shift)};
  out.layer[1]={g*(.39f*pull+.13f*coast)*(1.f-.17f*shift),pan,
                colour*((fan?.85f:.80f)+.34f*wheel+.17f*pull-.07f*shift)};
  out.layer[2]={g*shoe*(.23f*wheel+.085f*coast)*(1-.28f*strain),pan,.63f+.58f*wheel};
  out.catchSound={g*catchGain*shoe,pan,colour*(m<.13f?.80f:1.03f)};
  return out;
 }
};
std::array<int,3> motorClips(Faction f){return f==Faction::NATO?std::array<int,3>{TankFan,TankRush,Treads}:std::array<int,3>{TankIdle,TankPull,Treads};}
void ease(Mix& m,const Mix& goal,float a){
 m.gain+=(goal.gain-m.gain)*a;
 if(goal.gain>0){m.pan+=(goal.pan-m.pan)*a;m.speed+=(goal.speed-m.speed)*a;}
}

struct EventSlot {float score=0,pending=0;uint64_t stamp=0;int clip=-1;};
struct PoolVoice : EventSlot {IXAudio2SourceVoice* v=nullptr;};
struct LoopState {Mix current{};int clip=-1;Id emitter=0;AudioMode mode=AudioMode::Generated;};
enum class LoopOp {Silent,Stop,Start,Update};
LoopOp advanceLoop(LoopState& b,int clip,Id emitter,AudioMode mode,Mix goal,float attack,float release){
 // Freeze the old position/pitch while it fades; a hidden unit cannot steer an audible tail.
 if(b.clip>=0&&(b.clip!=clip||b.emitter!=emitter||b.mode!=mode))goal.gain=0;
 bool starting=b.clip<0;
 if(starting){if(goal.gain<=.001f)return LoopOp::Silent;b.current={0,goal.pan,goal.speed};}
 ease(b.current,goal,goal.gain<=.001f?release:attack);
 if(b.current.gain<.001f&&goal.gain<=.001f){b.clip=-1;return LoopOp::Stop;}
 if(starting){b.clip=clip;b.mode=mode;b.emitter=emitter;return LoopOp::Start;}
 return LoopOp::Update;
}
size_t loopOffset(Id emitter,size_t size){return (emitter*2654435761u)%size;}
constexpr int eventVoices=24,uiVoices=4,loopCount=bedCount+3*motorCount;
constexpr float busGain=.83f;
// Recorded drops/bootfalls have much higher crest factors than their synth counterparts.
// Trim the decoded sources, not the listener or the whole effects bus.
float clipTrim(AudioMode mode,int clip){
 const bool recorded=mode==AudioMode::Library;
 if(clip==TankIdle||clip==TankFan)return recorded?.18f:.24f;
 if(clip>=TankFan||clip==Treads)return recorded?.19f:.17f;
 switch(clip){
  case Engine:return .38f; // shared non-tank vehicle bed
  case Rain:return recorded?2.5f:.38f;
  case Steps:return recorded?2.35f:1.f;
  case Mud:return recorded?1.85f:1.f;
  case Crunch:return recorded?1.2f:1.f;
  case Snow:return recorded?1.45f:.78f;
  case key(Cue::Order):return recorded?1.45f:1.f;
  case key(Cue::Impact):return recorded?1.28f:1.70f; // keep the brief tap distinct from a rolling motor
  default:return 1.f;
 }
}
bool groundMotor(int i){return i>=bedCount||i==Engine-Wind||i==Treads-Wind;}
struct MotorLane {MotorSource goal{};MotorState motion{};Mix accent{};float accentLeft=0;uint32_t accentBatch=0;};
struct Beds {
 std::array<LoopState,loopCount> loops{};
 std::array<MotorLane,motorCount> motors{};
 float focus=0;uint32_t batch=0;bool running=false;
 template<class StopLoop,class StopAccent>void quiet(StopLoop stopLoop,StopAccent stopAccent){
  if(running){
   for(int i=0;i<loopCount;++i)if(loops[i].clip>=0)stopLoop(i);
   // Control time can lead the endpoint after a stall. Flush real catch voices on
   // entry to silence, including any whose estimated tail has already elapsed.
   for(int k=0;k<motorCount;++k)stopAccent(k);
  }
  *this={};
 }
 // Sum the power of the spatially attenuated, independently phased voices.
 // An arithmetic gain sum would make three tanks quieter than one as they enter earshot.
 // Only trim signals over the budget: a lone distant motor gets no makeup gain.
 template<class SendLoop,class SendAccent>
 void step(const Bank& bank,AudioMode mode,const Scene& scene,float dt,float transient,SendLoop sendLoop,SendAccent sendAccent){
  running=true;++batch;
  const float attack=1-std::exp(-dt*9.f),release=1-std::exp(-dt*28.f);
  std::array<LoopOp,loopCount> ops;std::array<bool,motorCount> onset{};
  auto advanceBed=[&](int i,int clip,Id emitter,Mix goal){
   goal.gain*=clipTrim(mode,clip);
   ops[i]=advanceLoop(loops[i],clip,emitter,mode,goal,attack,release);
   const float g=loops[i].clip>=0?loops[i].current.gain:0;return groundMotor(i)?g*g:0.f;
  };
  float power=0;for(int i=0;i<bedCount;++i)power+=advanceBed(i,Wind+i,0,scene[i]);
  float loudest=power;
  float accentPower=0,loudestAccent=0;
  for(int k=0;k<motorCount;++k){
   auto& lane=motors[k];const auto& s=lane.goal;const auto clips=motorClips(s.faction);auto mix=lane.motion.step(s,dt);
   float lanePower=0;for(int i=0;i<3;++i)lanePower+=advanceBed(bedCount+k*3+i,clips[i],s.id,mix.layer[i]);
   if(lane.accentLeft>0)lane.accentLeft-=dt;mix.catchSound.gain*=clipTrim(mode,TrackCatch);
   if(mix.catchSound.gain>.002f){
    onset[k]=true;lane.accent=mix.catchSound;lane.accentLeft=static_cast<float>(bank[TrackCatch].size())/(rate*lane.accent.speed);
    lane.accentBatch=batch;
   }
   if(lane.accentLeft>0){
    const float g=lane.accent.gain;accentPower+=g*g;loudestAccent=std::max(loudestAccent,g);
    for(int j=0;j<k;++j){const auto& other=motors[j];
     // Same submission batch = same bank and sample zero. With identical pitch
     // the catches remain coherent throughout their tails, unlike the staggered loops.
     if(other.accentLeft>0&&other.accentBatch==lane.accentBatch&&other.accent.speed==lane.accent.speed){
      auto a=stereo(lane.accent.pan),b=stereo(other.accent.pan);
      accentPower+=2*g*other.accent.gain*(a[0]*b[0]+a[1]*b[1]);
     }
    }
   }
   power+=lanePower;loudest=std::max(loudest,lanePower);
  }
  // One control tick to make space; smoothstep back to unity within 0.55 wall seconds.
  // A quiet repeated key cannot pin an earlier loud key at full depth.
  focus=std::max(transient,std::max(0.f,focus-dt/.55f));
  // Budget the sustained voices independently. One lane's gear accent must not
  // enlarge the allowance for other motors. Keep solo catch dynamics and spatial loss.
  const float allowance=std::max(.055f*.055f,loudest),duck=1-.30f*focus*focus*(3-2*focus);
  const float crowd=power>allowance?std::sqrt(allowance/power):1.f,scale=crowd*duck;
  const float catchScale=accentPower>loudestAccent*loudestAccent?duck*std::min(crowd,loudestAccent/std::sqrt(accentPower)):scale;
  for(int i=0;i<loopCount;++i)if(ops[i]!=LoopOp::Silent){
   auto m=loops[i].current;if(groundMotor(i))m.gain*=scale;sendLoop(i,ops[i],loops[i],m);
  }
  for(int k=0;k<motorCount;++k)if(motors[k].accentLeft>0){
   auto m=motors[k].accent;m.gain*=catchScale;sendAccent(k,onset[k],m);
  }
 }
};
template<class Slots,class Queued> float takeFocus(Slots& slots,Queued queued){
 float hit=0;for(int i=0;i<int(slots.size());++i)if(slots[i].pending>0){
  if(queued(i))hit=std::max(hit,slots[i].pending);
  slots[i].pending=0;
 }
 return hit;
}
// Shared by the endpoint and the PCM audition: the key belongs to an admitted, submitted
// voice, not to a simulation event. A replacement discards any unconsumed key in its slot.
template<class Slots,class Queued,class Play>
void admit(const Sound& sound,const Camera& camera,AudioMode mode,Slots& slots,uint32_t& rng,uint64_t& counter,Queued queued,Play play){
 const int id=key(sound.cue);if(id>=Wind)return;const bool ui=interfaceCue(sound.cue);
 const Stereo s=ui?Stereo{1,0}:Field(camera).from(sound.pos);
 const float volume=std::clamp(sound.gain,0.f,1.5f)*s.gain*levels[id]*clipTrim(mode,id);if(volume<.008f)return;
 const float score=volume*(sound.cue==Cue::Victory||sound.cue==Cue::Defeat?4.f:1.f);
 int empty=-1,weak=-1,same=-1,active=0,sameCount=0;
 auto weaker=[&](int i,int j){return j<0||slots[i].score<slots[j].score||(slots[i].score==slots[j].score&&slots[i].stamp<slots[j].stamp);};
 for(int i=ui?0:uiVoices;i<(ui?uiVoices:eventVoices);++i){
  if(!queued(i)){if(empty<0)empty=i;continue;}++active;if(weaker(i,weak))weak=i;
  if(slots[i].clip==id){++sameCount;if(weaker(i,same))same=i;}
 }
 int i=sameCount>=(ui?2:4)?same:(empty>=0?empty:weak);if(i<0||(i!=empty&&score<slots[i].score*.78f))return;
 Mix m{volume/(1.f+.064f*active),s.pan,ui?1.f:.955f+.09f*float(advance(rng)>>8)/16777216.f};
 auto& slot=slots[i];slot.pending=0;
 if(play(i,id,m)){
  slot.clip=id;slot.score=score;slot.stamp=++counter;
  const bool transient=ui||sound.cue<Cue::Rotor||sound.cue>Cue::Drone;
  if(transient&&s.gain>.22f)slot.pending=sat((m.gain-.055f)/.15f);
 }
}
void clearVoice(IXAudio2SourceVoice* v){if(v){v->Stop();v->FlushSourceBuffers();}}
bool queuedVoice(IXAudio2SourceVoice* v){XAUDIO2_VOICE_STATE state{};v->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);return state.BuffersQueued!=0;}
void positionVoice(IXAudio2SourceVoice* v,IXAudio2Voice* bus,const Mix& mix){
 auto lr=stereo(mix.pan);v->SetOutputMatrix(bus,1,2,lr.data());v->SetVolume(mix.gain);v->SetFrequencyRatio(mix.speed);
}
HRESULT submit(IXAudio2SourceVoice* v,const Pcm& clip,bool loop,Id phase=0){
 XAUDIO2_BUFFER b{};b.pAudioData=reinterpret_cast<const BYTE*>(clip.data());b.AudioBytes=static_cast<UINT32>(clip.size()*sizeof(int16_t));
 if(loop){
  // Stagger neighbours playing the same master; the second buffer loops the entire take.
  if(phase){
   XAUDIO2_BUFFER intro=b;intro.PlayBegin=static_cast<UINT32>(loopOffset(phase,clip.size()));
   intro.PlayLength=static_cast<UINT32>(clip.size())-intro.PlayBegin;
   HRESULT hr=v->SubmitSourceBuffer(&intro);if(FAILED(hr))return hr;
  }
  b.LoopCount=XAUDIO2_LOOP_INFINITE;
 }else b.Flags=XAUDIO2_END_OF_STREAM;
 HRESULT hr=v->SubmitSourceBuffer(&b);if(SUCCEEDED(hr))hr=v->Start();if(FAILED(hr))clearVoice(v);return hr;
}
}

struct Audio::Impl {
 Bank generated,library;AudioMode selected=AudioMode::Generated;
 IXAudio2* api=nullptr;IXAudio2MasteringVoice* master=nullptr;IXAudio2SubmixVoice* bus=nullptr;
 std::array<PoolVoice,eventVoices> one{};std::array<IXAudio2SourceVoice*,loopCount> loops{};
 std::array<IXAudio2SourceVoice*,motorCount> accents{};Beds beds{};
 Scene target{};bool com=false,ready=false;float scanIn=0,mixTime=0;uint32_t rng=0x378b9fd1;uint64_t counter=0;
 const Bank& bank()const{return selected==AudioMode::Generated?generated:library;}
 ~Impl(){
  if(api)api->StopEngine();for(auto& e:one)if(e.v)e.v->DestroyVoice();
  for(auto* v:loops)if(v)v->DestroyVoice();for(auto* v:accents)if(v)v->DestroyVoice();
  if(bus)bus->DestroyVoice();if(master)master->DestroyVoice();if(api)api->Release();if(com)CoUninitialize();
 }
 bool open(std::string& error){
  const char* stage="COM initialization";auto check=[&](HRESULT h){if(SUCCEEDED(h))return true;std::ostringstream s;s<<"Audio device: "<<stage<<" failed (0x"<<std::hex<<static_cast<uint32_t>(h)<<").";error=s.str();return false;};
  HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);com=SUCCEEDED(hr);if(hr!=RPC_E_CHANGED_MODE&&!check(hr))return false;
  stage="XAudio2 engine";if(!check(XAudio2Create(&api)))return false;
  stage="default playback endpoint";if(!check(api->CreateMasteringVoice(&master)))return false;
  // Spatial matrices always target stereo; XAudio2 maps this bus to the actual endpoint layout.
  stage="stereo field bus";if(!check(api->CreateSubmixVoice(&bus,2,48000)))return false;
  WAVEFORMATEX fmt{};fmt.wFormatTag=WAVE_FORMAT_PCM;fmt.nChannels=1;fmt.wBitsPerSample=16;fmt.nSamplesPerSec=rate;fmt.nBlockAlign=2;fmt.nAvgBytesPerSec=rate*2;
  XAUDIO2_SEND_DESCRIPTOR send{0,bus};XAUDIO2_VOICE_SENDS sends{1,&send};
  stage="source voice pool";auto make=[&](IXAudio2SourceVoice** out){return check(api->CreateSourceVoice(out,&fmt,0,2.f,nullptr,&sends));};
  for(auto& e:one)if(!make(&e.v))return false;
  for(auto& v:loops)if(!make(&v))return false;for(auto& v:accents)if(!make(&v))return false;
  bus->SetVolume(busGain);ready=true;return true;
 }
 void quiet(){
  beds.quiet([&](int i){clearVoice(loops[i]);},[&](int k){clearVoice(accents[k]);});
  for(auto& e:one)e.pending=0;target={};scanIn=0;mixTime=0;
 }
 void scene(const Game& g,const Camera& camera){
  auto& motors=beds.motors;
  target={};Field field(camera);climate(target,g.air,field);Picks picks{};
  for(const Unit& u:g.units){
   if(u.hp<=0)continue;const auto pose=g.pose(u);
   if(u.kind==Kind::Rifle||u.kind==Kind::AntiTank){
    if(!g.presentVisible(0,u,pose))continue;
    for(int i=0;i<u.members;++i){
     const auto foot=g.memberPose(u,i);if(foot.speed<=.02f)continue;
     const auto place=field.from(foot.pos);if(place.gain<.035f||!g.presentMemberVisible(0,u,i,foot))continue;
     footsteps(target,foot,g.world.conditions(foot.pos),place); // strongest audible sole per surface
    }
    continue;
   }
   Stereo s=field.from(pose.pos);if(s.gain<.035f||!g.presentVisible(0,u,pose))continue;
   if(u.kind==Kind::Tank){
    bool kept=std::any_of(motors.begin(),motors.end(),[&](const MotorLane& l){return l.goal.id==u.id;});
    nominate(picks,motorSource(u,g.players[u.owner].faction,s),kept);
   }else{
    vehicle(target,u,s);
   }
  }
  // Stable lanes prevent phase restarts and phantom gear changes when scores cross.
  for(auto& lane:motors){
   auto p=std::find_if(picks.begin(),picks.end(),[&](const Pick& q){return q.source.id&&q.source.id==lane.goal.id;});
   if(p!=picks.end()){lane.goal=p->source;p->source={};}else lane.goal={};
  }
  for(const Pick& p:picks)if(p.source.id)for(auto& lane:motors)if(!lane.goal.id){lane.goal=p.source;break;}
 }
 void mixBeds(float dt){
  beds.step(bank(),selected,target,dt,takeFocus(one,[&](int i){return queuedVoice(one[i].v);}),
   [&](int i,LoopOp op,LoopState& state,const Mix& m){
    auto* v=loops[i];if(op==LoopOp::Stop){clearVoice(v);return;}
    positionVoice(v,bus,m);
    if(op==LoopOp::Start&&FAILED(submit(v,bank()[state.clip],true,state.emitter)))state.clip=-1;
   },[&](int k,bool start,const Mix& m){
    auto* v=accents[k];if(start){clearVoice(v);positionVoice(v,bus,m);if(FAILED(submit(v,bank()[TrackCatch],false)))beds.motors[k].accentLeft=0;}
    else v->SetVolume(m.gain);
   });
 }
 void event(const Sound& sound,const Camera& camera){
  admit(sound,camera,selected,one,rng,counter,[&](int i){return queuedVoice(one[i].v);},
   [&](int i,int id,const Mix& m){auto* v=one[i].v;clearVoice(v);positionVoice(v,bus,m);return SUCCEEDED(submit(v,bank()[id],false));});
 }
};
Audio::Audio():p(std::make_unique<Impl>()){} Audio::~Audio()=default;
bool Audio::init(const std::wstring& root,std::string& error){
 auto selected=p->selected;p=std::make_unique<Impl>();p->selected=selected;error.clear();
 if(!loadLibrary(root,p->library,error))return false;generateBank(p->generated);return p->open(error);
}
void Audio::mode(AudioMode mode){p->selected=mode;} // Queued one-shots finish; sustained voices fade onto the new bank.
void Audio::play(const Sound& sound,const Camera& c){if(p->ready)p->event(sound,c);}
void Audio::ambience(const Game& g,const Camera& c,float wallDt){
 if(!p->ready)return;if(wallDt<=0){p->quiet();return;}p->scanIn-=wallDt;
 if(p->scanIn<=0){p->scene(g,c);p->scanIn=.10f;}
 p->mixTime+=wallDt;if(p->mixTime>=1.f/35.f){p->mixBeds(std::min(.25f,p->mixTime));p->mixTime=0;}
}

namespace {
bool writeReel(const std::filesystem::path& path,const Pcm& stereoPcm){
 std::ofstream f(path,std::ios::binary);uint32_t size=static_cast<uint32_t>(stereoPcm.size()*2);
 auto u32=[&](uint32_t n){f.write(reinterpret_cast<const char*>(&n),4);};
 auto u16=[&](uint16_t n){f.write(reinterpret_cast<const char*>(&n),2);};
 f.write("RIFF",4);u32(size+36);f.write("WAVEfmt ",8);u32(16);u16(1);u16(2);u32(rate);u32(rate*4);u16(4);u16(16);
 f.write("data",4);u32(size);f.write(reinterpret_cast<const char*>(stereoPcm.data()),size);f.close();return bool(f);
}
#include "audio_balance_check.inl"
}
bool testAudio(const std::wstring& root,std::ostream& out){
 Bank library,generated;std::string error;if(!loadLibrary(root,library,error)){out<<error<<'\n';return false;}generateBank(generated);
 // Test decoded samples, not file names or metadata: a silent/DC buffer, a stub tone
 // copied across the catalog, and a generated bank accidentally substituted for disk all fail.
 std::array<uint64_t,2*Total> signatures{};int used=0;
 for(const auto* b:{&generated,&library})for(int i=0;i<Total;++i){const Pcm& clip=(*b)[i];
  if(clip.empty()){out<<"Empty audio: "<<names[i]<<'\n';return false;}
  double energy=0,mean=0;uint64_t h=14695981039346656037ull;int lo=32767,hi=-32768;
  for(auto s:clip){mean+=s;energy+=double(s)*s;lo=std::min(lo,int(s));hi=std::max(hi,int(s));h=(h^static_cast<uint16_t>(s))*1099511628211ull;}
  mean/=clip.size();if(hi-lo<1200||energy/clip.size()-mean*mean<3200){out<<"Inaudible audio: "<<names[i]<<'\n';return false;}
  if(std::find(signatures.begin(),signatures.begin()+used,h)!=signatures.begin()+used){out<<"Duplicate waveform: "<<names[i]<<'\n';return false;}signatures[used++]=h;
 }
 Camera cam;cam.center={0,2,0};cam.yaw=Pi*.5f;Field field(cam);Stereo right=field.from({0,-9}),left=field.from({0,9});auto lr=stereo(right.pan);
 if(!(lr[1]>lr[0]&&left.pan<0&&right.gain>field.from({0,-32}).gain&&field.from({0,-80}).gain==0)){out<<"Listener rotation or distance mix failed\n";return false;}
 Atmos air;air.weather=Weather::Rain;air.intensity=.9f;Scene scene{};climate(scene,air,field);if(scene[Rain-Wind].gain<=0||scene[Snow-Wind].gain!=0){out<<"Rain scene routing failed\n";return false;}
 air.weather=Weather::Snow;scene={};climate(scene,air,field);MemberPose boot;boot.speed=1;Surface surface;surface.snow=1;footsteps(scene,boot,surface,right);
 if(scene[Snow-Wind].gain<=0||scene[Rain-Wind].gain!=0||scene[Crunch-Wind].gain<=0||scene[Steps-Wind].gain!=0){out<<"Snow motion routing failed\n";return false;}
 wchar_t dest[MAX_PATH];DWORD pathLen=GetEnvironmentVariableW(L"FIELDGLASS_MOTOR_REEL",dest,MAX_PATH);
 if(pathLen>=MAX_PATH){out<<"Motor reel destination path too long\n";return false;}
 Pcm reel;if(pathLen)reel.reserve(8*224*(rate/40)*2);
 wchar_t mixDir[MAX_PATH];DWORD mixLen=GetEnvironmentVariableW(L"FIELDGLASS_MIX_DIR",mixDir,MAX_PATH);
 std::array<BattleTake,2> takes{};
 if(mixLen>=MAX_PATH){out<<"Battle mix destination path too long\n";return false;}
 for(const Bank* b:{&generated,&library}){
  const auto mode=b==&generated?AudioMode::Generated:AudioMode::Library;
  if(!checkBattleMix(*b,mode,mixLen?mixDir:nullptr,takes[b==&library],out))return false;
  double fanColour=0;
  for(Faction faction:{Faction::NATO,Faction::China,Faction::Russia,Faction::Iran}){
   auto mix=audition(*b,mode,faction,pathLen?&reel:nullptr);
   if(!(mix.idle>0&&mix.drive>mix.idle*1.2&&mix.heavyPull>mix.lightPull*1.35&&mix.left>mix.right*2&&mix.coast>mix.lateTrack*8&&
        mix.departClick>mix.idle*.001&&mix.brakeClick>mix.idle*.001&&mix.exit<mix.idle*.0001)){
    out<<"Motor audition failed bank="<<(b==&library?"Library":"Generated")<<" faction="<<int(faction)
       <<" idle/drive/light-load/heavy-load/coast/settled track/catches/exit="<<mix.idle<<'/'<<mix.drive<<'/'<<mix.lightPull<<'/'<<mix.heavyPull<<'/'<<mix.coast<<'/'<<mix.lateTrack
       <<'/'<<mix.departClick<<'/'<<mix.brakeClick<<'/'<<mix.exit<<'\n';return false;
   }
   double colour=mix.bright/mix.idle;
   if(faction==Faction::NATO)fanColour=colour;
   else if(fanColour<=colour*1.15){out<<"Turbine lost its brighter idle against a diesel in the rendered samples\n";return false;}
  }
 }
 auto comparable=[](double a,double b){return std::max(a,b)<std::min(a,b)*3.55;}; // within 5.5 dB across different takes
 if(!comparable(takes[0].idle,takes[1].idle)||!comparable(takes[0].group,takes[1].group)){
  out<<"Switching banks changes the sustained motor perspective\n";return false;
 }
 if(pathLen&&!writeReel(dest,reel)){out<<"Could not write motor audition WAV\n";return false;}
 scene={};Unit u;u.kind=Kind::Jammer;vehicle(scene,u,right);
 if(scene[Engine-Wind].gain<=0||scene[Treads-Wind].gain!=0){out<<"Wheeled jammer engine/tread routing failed\n";return false;}
 out<<"Audio: "<<Total<<" distinct audible clips per bank. Eight stereo motor takes checked: steady idle, rolling, load, two motion accents, coast to idle, loss of emitter and turbine/diesel colour. Weather, infantry, listener rotation and attenuation checked.";
 if(pathLen)out<<" Wrote 44.8 s motor audition (Generated then Library; NATO, China, Russia, Iran in each).";out<<'\n';return true;
}
} // namespace vf
