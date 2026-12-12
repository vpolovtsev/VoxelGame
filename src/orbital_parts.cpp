#include "front.hpp"
#include "freight_pose.hpp"
#include "solar.hpp"
#include "unit_shapes.hpp"

namespace vf {
namespace {
using S=art::Shape;
using F=Finish;
using L=LaunchPhase;
using Ink=uint32_t;
constexpr Ink ivory=0xcac9bd, slate=0x737e7a, deep=0x4b544f, orange=0xc39755,
              metal=0x919390, dark=0x343b3c, tire=0x2f3030, glass=0x526367,
              foil=0xb89d72, cellBlue=0x394c64;
using freight::ease;
V3 blend(V3 a,V3 b,float u){return a+(b-a)*u;}
V2 blend(V2 a,V2 b,float u){return a+(b-a)*u;}

// Local +Z is along the road, +X toward the hall. Positive rise raises the
// model nose. Half extents, finishes and stock hulls go to the same renderer
// as moving units; the animation never writes voxels, vision or sim state.
struct Rig {
    std::vector<Part>& out;
    V3 origin;
    V2 forward;
    float yaw,rise=0,s=0,c=1;
    V3 point(V3 v) const {
        float z=c*v.z-s*v.y;
        return origin+V3{forward.z*v.x+forward.x*z,c*v.y+s*v.z,-forward.x*v.x+forward.z*z};
    }
    Rig at(V3 p) const {Rig r=*this;r.origin=p;return r;}
    Rig tilted(float angle) const {Rig r=*this;r.rise=angle;r.s=std::sin(angle);r.c=std::cos(angle);return r;}
    void put(S shape,V3 p,V3 half,Ink ink,F finish=F::Paint,float pitch=0,float roll=0,uint16_t tile=0) const {
        out.push_back({point(p),half,yaw,pitch-rise,roll,ink,uint16_t(shape),finish,tile});
    }
    // World endpoints; the unbent link always reaches BOTH moving sockets.
    void rod(V3 a,V3 b,float r,Ink color,S shape=S::Mast) const {
        V3 d=b-a;float n=len(d);if(n<.008f)return;
        out.push_back({(a+b)*.5f,{r,r,n*.5f},std::atan2(d.x,d.z),-std::atan2(d.y,std::hypot(d.x,d.z)),0,color,uint16_t(shape),F::Metal});
    }
};

void roadGear(const Rig& r,bool heavy,float travel) {
    const float wheel=heavy?.32f:.235f,track=heavy?.74f:.55f;
    const int axles=heavy?4:2;
    float extent=heavy?1.49f:.78f;
    for(int j=0;j<axles;++j)for(int i:{-1,1}) {
        float z=heavy?(j<2?-1.f:1.f)*(j==0||j==3?extent:extent-.67f):(j?extent:-extent);
        // Rotation about the wheel mesh's own X axle, by travelled distance;
        // wheels do not spin in place while the road is blocked or paused.
        r.put(S::Wheel,{i*track,wheel,z},{.13f,wheel,wheel},tire,F::Rubber,-travel/wheel);
        r.put(S::Hub,{i*(track+.12f),wheel,z},{.063f,wheel*.71f,wheel*.71f},0xa5a398,F::Metal,-travel/wheel,i<0?Pi:0,9);
    }
    r.put(S::Carrier,{0,wheel+.105f,0},{track*.88f,.155f,extent+.32f},deep,F::Paint,0,0,11);
}
void payloadDolly(const Rig& r,float slide,float travel) {
    roadGear(r,false,travel);
    r.put(S::Carrier,{0,.53f,0},{.66f,.095f,1.19f},slate,F::Paint,0,0,11);
    r.put(S::Cab,{0,.78f,.76f},{.51f,.25f,.40f},0xb0b2a7,F::Paint,0,0,13);
    r.put(S::Windscreen,{0,.91f,.79f},{.50f,.10f,.37f},glass,F::Glass);
    r.put(S::Fender,{0,1.038f,.70f},{.525f,.033f,.36f},0x93978d,F::Paint,0,0,13);
    for(float z:{-.63f,.21f}) {
        r.put(S::Box,{slide*.5f,.67f,z},{.50f+slide*.5f,.045f,.063f},metal,F::Metal);
    }
    r.put(S::Shelter,{slide,.764f,-.22f},{.56f,.064f,.60f},0x858b83,F::Paint,0,0,11);
    for(int i:{-1,1})r.put(S::Plate,{slide+i*.48f,.855f,-.22f},{.047f,.041f,.49f},0x9e9074,F::Metal);
}

// Long, flat survey wings + a dark optical eye vs. a high-gain white bowl
// and short gold cheeks. The large-scale negative spaces differ even without
// color. The solar leaves retract into their bus before it enters the jacket.
void satellite(const Rig& r,SatKind kind,float assembly,float packed) {
    auto grow=[&](float a,float b){return ease(a,b,assembly);};
    float core=grow(0,.42f),fit=grow(.23f,.65f),sail=grow(.46f,.78f);
    if(core<=0)return;
    float y=.22f*(core-1);
    r.put(S::Stow,{0,y,0},{.32f*core,.22f*core,.35f*core},foil,F::Metal);
    if(fit>.003f){
        r.put(S::Plate,{0,.17f*core,0},{.335f*fit,.060f*fit,.36f*fit},ivory,F::Paint,0,0,13);
        if(kind==SatKind::Recon){
            r.put(S::Intake,{0,y,.29f*fit},{.235f*fit,.22f*fit,.23f*fit},metal,F::Metal);
            r.put(S::Mast,{0,y,.514f*fit},{.155f*fit,.15f*fit,.015f*fit},0x193c48,F::Glass);
        }else{
            float stow=1-.54f*packed, h=fit*stow;
            r.put(S::Dish,{0,.37f*h+.11f,.015f},{.455f*h,.455f*h,.22f*h},ivory,F::Paint,-1.16f,0,13);
            r.put(S::Mast,{0,.60f*h+.11f,.12f*h},{.029f*h,.029f*h,.22f*h},dark,F::Metal,-1.16f);
        }
    }
    if(sail<=.002f)return;
    float spread=(1-packed)*sail;
    // Slide out independent leaves, with three cell bays per long wing. At
    // stow the leaves stack; no part scales through zero at a phase change.
    for(int side:{-1,1}) {
        int count=kind==SatKind::Recon?3:1;
        for(int j=0;j<count;++j){
            float x=side*(.19f+spread*(.30f+.295f*j));
            float size=sail*(1-.42f*packed);
            float h=.027f*j*packed;
            r.put(S::ArrayPanel,{x,.14f+h,0},{.165f*size,(kind==SatKind::Recon?.287f:.37f)*size,.032f*size},cellBlue,F::Paint,-Pi*.5f,0,13);
            r.put(S::Box,{x,.17f+h,0},{.148f*size,.012f*size,.014f*size},metal,F::Metal);
        }
    }
}

constexpr float stowed=.105f, noseStation=3.47f;
void heavyDeck(const Rig& r,float travel,float hingeZ,float trussRise) {
    roadGear(r,true,travel);
    r.put(S::Carrier,{0,.65f,.02f},{.86f,.128f,1.91f},0x83867a,F::Paint,0,0,11);
    r.put(S::Cab,{.49f,.92f,1.42f},{.35f,.28f,.47f},0xa3a79b,F::Paint,0,0,13);
    r.put(S::Windscreen,{.49f,1.08f,1.47f},{.34f,.115f,.43f},glass,F::Glass);
    r.put(S::Grating,{-.38f,.82f,-1.02f},{.32f,.041f,.56f},metal,F::Metal);
    r.put(S::Hatch,{0,.85f,0},{.51f,.12f,.51f},metal,F::Metal);
    Rig bed=r.at(r.point({0,1.03f,hingeZ})).tilted(trussRise);
    for(int i:{-1,1}) {
        float x=i*.57f;
        bed.put(S::Fender,{x,0,1.32f},{.079f,.086f,1.41f},0x7d8277,F::Paint,0,0,13);
        for(float z:{.29f,2.31f})bed.put(S::Plate,{i*.47f,.112f,z},{.15f,.12f,.17f},z>1?0x887957:dark,F::Rubber);
    }
    bed.put(S::Box,{0,0,.13f},{.57f,.065f,.075f},metal,F::Metal);
}
void courier(const Rig& r,float open,Ink mark) {
    r.put(S::Nozzle,{0,0,.22f},{.40f,.40f,.23f},dark,F::Metal,Pi);
    // A warm satin centre section, cooler stepped cuff and a narrow join.
    // The curved skin uses a wrapped aircraft service chart: seams, witness
    // marks and roughness remain attached to the stage when it tips upright.
    r.put(S::Jacket,{0,0,.73f},{.505f,.505f,.43f},0x929a96,F::Paint,Pi,0,5);
    r.put(S::Mast,{0,0,1.89f},{.493f,.493f,1.04f},ivory,F::Paint,0,0,5);
    r.put(S::Mast,{0,0,1.15f},{.502f,.502f,.030f},0x838b88,F::Metal);
    r.put(S::Jacket,{0,0,2.80f},{.525f,.525f,.215f},0xafb5b1,F::Paint,0,0,5);
    r.put(S::Mast,{0,0,2.98f},{.486f,.486f,.032f},mark);
    for(int i:{-1,1}) {
        float roll=-i*Pi*.5f;
        r.put(S::Spine,{i*.456f,0,1.40f},{.127f,.122f,.84f},0x999e96,F::Paint,0,roll,1);
        r.put(S::Hatch,{i*.480f,0,2.28f},{.131f,.031f,.167f},0xb4b6aa,F::Paint,0,roll);
        // Pivot two curved, tapered cheeks on a short rolled collar. Their
        // tips meet on the centreline when closed; the cheeks themselves
        // remain attached to their roots through the entire handoff.
        r.put(S::CanopyBow,{i*.035f*open,0,3.02f},{.514f,.505f,.111f},0xb7b9b0,F::Metal,0,roll);
        const float bend=i*.99f*open,sb=std::sin(bend),cb=std::cos(bend);
        V3 local{i*.41f-i*.28f*cb+.82f*sb,0,2.82f+.82f*cb+i*.28f*sb};
        Ink finish=i>0?0xc1c3ba:0xc8c7ba;
        if(!open)r.put(S::Nacelle,local,{.534f,.425f,.835f},finish,F::Paint,0,roll,5);
        else {
            // Compose body incline, lateral hinge and mirrored cheek roll.
            float pitch=-std::asin(r.s*cb),yaw=r.yaw+std::atan2(sb,r.c*cb);
            r.out.push_back({r.point(local),{.534f,.425f,.835f},yaw,pitch,
                std::atan2(-i*r.c,-i*r.s*sb),finish,uint16_t(S::Nacelle),F::Paint,5});
        }
    }
}
void liftArm(const Rig& deck,V3 hook,float reach) {
    V3 foot=deck.point({-.69f,.81f,.44f});
    V3 shoulder=foot+V3{0,.61f+reach*.70f,0};
    V3 parked=deck.point({-.65f,1.64f,-.46f});
    V3 wrist=blend(parked,hook+V3{0,.50f,0},reach);
    V3 elbow=blend(shoulder,wrist,.43f)+V3{0,.19f+reach*.45f,0};
    deck.rod(foot,shoulder,.10f,slate);deck.rod(shoulder,elbow,.105f,0x918a78,S::Boom);
    deck.rod(elbow,wrist,.074f,metal);deck.rod(wrist,blend(parked,hook,reach),.030f,dark);
    deck.at(wrist).put(S::Stow,{},{.094f,.098f,.094f},orange);
}
float liftHeight(float p){return p*p*(38.f+10.f*p);}
bool allied(const Game& g,int owner){return owner>=0&&owner<int(g.players.size())&&g.players[owner].team==g.players.front().team;}
bool observed(const Game& g,const View& v,bool friendly,V2 live,V2 display) {
    return v.screen==Screen::Setup||friendly||(g.visibleTo(0,live)&&g.visibleTo(0,display));
}
}

void appendOrbitalParts(const Game& g,const View& v,float presentationTime,std::vector<Part>& out) {
    // `time` is the end of the latest tick. Match Game::pose's preceding ->
    // current interval; never extrapolate either a freight vehicle or a throw.
    const bool preview=v.screen==Screen::Setup;
    float lag=std::clamp(g.time-presentationTime,0.f,SimulationStep),alpha=1-lag/SimulationStep;
    if(!preview)for(const GameGrenade& item:g.grenades) {
        V3 p=blend(item.previous,item.pos,alpha)+item.handOffset*(1-sat((item.age-lag)/.22f));
        if(!observed(g,v,allied(g,item.owner),xz(item.pos),xz(p)))continue;
        Rig token{out,p,{0,1},0};float spin=std::max(0.f,item.age-lag)*6.f;
        auto tumble=token.tilted(spin);
        tumble.put(S::Pod,{},{.105f,.105f,.152f},0x57634e,F::Metal);
        tumble.put(S::Mast,{0,0,.037f},{.108f,.108f,.026f},0xe1c796,F::Marking);
    }
    const auto& o=g.orbit;
    V2 works=g.map.satelliteWorks,pad=g.map.launchPad,axis=pad-works;
    float span=len(axis);
    if(span<.01f)return; // Asset studies without an orbital site.
    V2 mid=works+axis*.5f;
    auto intersects=[&](V3 a,V3 b,float radius){
        Pixel p=v.camera.project(a,v.width,v.height),q=v.camera.project(b,v.width,v.height);
        float margin=radius*v.height/v.camera.span;
        return std::min(p.x,q.x)<=v.width+margin && std::max(p.x,q.x)>=-margin &&
               std::min(p.y,q.y)<=v.height+margin && std::max(p.y,q.y)>=-margin;
    };
    V2 f=axis*(1.f/span),right{f.z,-f.x},stage=pad-f*freight::BayStandoff;
    Rig field{out,{},f,std::atan2(f.x,f.z)};
    auto ground=[&](V2 p){return field.at({p.x,preview?g.world.surveyedGround(p):g.world.ground(p),p.z});};
    bool friendLine=allied(g,o.owner);
    auto sample=freight::sample(g,presentationTime);V2 cargo=sample.cargo;
    // The setup preview is a survey, not a second observer.
    bool known=!preview&&freight::visible(g,0,sample);
    float p=known?sample.progress:0.f;
    L phase=known?o.phase:L::Idle;
    const V3 site={mid.x,preview?g.world.surveyedGround(mid):g.world.ground(mid),mid.z};
    if(!intersects(site,site,span*.5f+8)){
        V3 sun=v.shadows?solarAt(g.presentationTime(),g.config.startHour).direction:V3{0,1,0};
        auto castVisible=[&](V3 origin,float radius,float top){
            V3 end=v.shadows?origin-sun*((origin.y+top)/sun.y):origin;
            return intersects(origin,end,radius);
        };
        if(!castVisible(site,span*.5f+8,8)){
            if(phase!=L::Ascent)return;
            // The rocket can be out of the color view while projecting a long
            // shadow into it. Sweep the actual interpolated flight, not a pad
            // bounding sphere with a fixed maximum camera-space margin.
            V3 rocket={pad.x,g.world.ground(pad)+.91f+liftHeight(p)+2.1f,pad.z};
            if(!castVisible(rocket,3,3))return;
        }
    }
    if(!known&&!preview&&!g.visibleTo(0,works)&&!g.visibleTo(0,stage+right*freight::SidingDistance))return;
    float build=phase==L::Fabricating?p:1.f;
    float load=phase==L::Loading?p:phase>L::Loading?1.f:0.f;
    float count=phase==L::Countdown?p:phase==L::Ascent?1.f:0.f;
    float up=freight::raised(count);
    V2 layby=stage-f*2.65f;
    V2 truck=works,truckLive=works;
    if(phase==L::Transferring){truck=cargo;truckLive=o.cargo;}
    else if(phase==L::Loading){truck=blend(cargo,layby,ease(.36f,.78f,load));truckLive=blend(o.cargo,layby,ease(.36f,.78f,load));}
    else if(phase==L::Rollout){truck=blend(layby,works,p);truckLive=truck;}
    float slide=phase==L::Fabricating?1.60f*(1-ease(.76f,.99f,build)):phase==L::Idle?1.60f:
                phase==L::Countdown?1.60f*ease(.02f,.65f,count):phase==L::Ascent?1.60f:0;
    Rig light=ground(truck);
    bool seeLight=observed(g,v,friendLine,truckLive,truck);
    if(seeLight)payloadDolly(light,slide,dot(truck-works,f));
    V3 clampPoint=light.point({slide,1.07f,-.22f});
    if(phase!=L::Idle&&phase<L::Loading&&seeLight && observed(g,v,friendLine,truckLive,xz(clampPoint)))
        satellite(light.at(clampPoint),o.payload,build,0);

    // The payload dolly and the long erector are two separate road vehicles.
    // They meet side by side; only after the handoff does the loaded erector
    // take the centre of the lane and become the simulated rollout chassis.
    float flight=phase==L::Ascent?p:0.f;
    V2 heavy=phase<=L::Loading?stage+right*freight::sidingOffset(load):
             phase==L::Rollout?cargo:pad;
    // Leave the support under the capsule through ignition. Once it is clear
    // the empty vehicle reverses down the road, then parks beside its mate.
    if(phase==L::Ascent)heavy=blend(pad,stage,ease(.08f,.71f,flight))+right*(freight::SidingDistance*ease(.70f,1.f,flight));
    V2 heavyLive=phase==L::Rollout?o.cargo:heavy;
    bool seeHeavy=observed(g,v,friendLine,heavyLive,heavy);
    Rig deck=ground(heavy);
    float hingeZ=-1.43f*(1-up),incline=stowed+(Pi*.5f-stowed)*up;
    float reset=ease(.18f,.81f,flight);
    float truss=incline*(1-ease(.54f,.90f,count))+stowed*reset;
    if(seeHeavy){
        heavyDeck(deck,dot(heavy-stage,f),hingeZ-1.43f*reset,truss);
        // Three flag tabs sink into their sleeves in sequence. The count
        // remains legible in silhouette, not just as a change of lamp color.
        for(int i=0;i<3;++i){
            float z=-.74f+i*.42f;
            deck.put(S::Shelter,{-.80f,.73f,z},{.098f,.14f,.185f},slate,F::Paint,0,0,13);
            if(phase==L::Countdown){
                float a=.52f+.15f*i,h=.48f*ease(.35f,.50f,count)*(1-ease(a,a+.10f,count));
                if(h>.01f)deck.put(S::Plate,{-.81f,.86f+h*.5f,z},{.056f,.5f*h,.111f},orange,F::Marking);
            }
        }
    }
    V2 rocketPos=phase>=L::Countdown?pad:heavy;
    Rig base=phase==L::Ascent?ground(pad):deck;
    // The next courier grows on the service carriage while a new lot is
    // being fabricated. An idle or freshly vacated pad has no spare rocket.
    float assembled=phase==L::Idle?0.f:phase==L::Fabricating?ease(0,.22f,build):1.f;
    float h=1.02f+.57f*assembled-.68f*up+liftHeight(flight);
    Rig ship=base.at(base.point({0,h,hingeZ})).tilted(incline);
    bool seeShip=observed(g,v,friendLine,phase==L::Rollout?o.cargo:rocketPos,xz(ship.origin));
    float open=ease(.015f,.25f,load)*(1-ease(.76f,.95f,load));
    Ink mark=slate;
    if(load>.95f&&o.owner>=0)mark=teamColor(o.owner,g.players[o.owner].team,g.players.front().team);
    if(seeShip&&assembled>.002f){
        const size_t first=out.size();courier(ship,open,mark);
        if(assembled<1)for(size_t j=first;j<out.size();++j){
            auto& part=out[j];part.center=blend(ship.origin,part.center,assembled);part.half=part.half*assembled;
        }
    }
    V3 hook=deck.point({-.65f,1.64f,-.46f});
    float reach=0;
    if(phase==L::Loading){
        // Rise clear of the dolly, travel above the open jacket, then lower
        // inside. The trolley holds still under the cable until it is clear.
        V3 pickup=ground(stage).point({0,1.07f,-.22f}),seat=ship.point({0,0,noseStation});
        V3 center=freight::hoist(pickup,seat,load);
        float fold=ease(.39f,.70f,load);
        if(load<.94f&&observed(g,v,friendLine,stage,xz(center)))satellite(field.at(center).tilted(incline*fold),o.payload,1.f,fold);
        hook=center+V3{0,.32f,0};
        reach=ease(0,.15f,load)*(1-ease(.76f,.94f,load));
    }
    if(seeHeavy && observed(g,v,friendLine,heavyLive,xz(hook)))liftArm(deck,hook,reach);
}

// Stateless samples of the ordinary translucent effect vocabulary. The
// renderer depth-tests and sorts these with the other smoke, flame and dust.
// Reconstruct release positions from the same lift curve as the model, so a
// still, a resumed game and a high-speed match all show the same wake.
void visitLaunchExhaust(const Game& g,const View& v,float time,void* context,
                        void (*visit)(void*,const Fx&,float,float)) {
    if(v.screen==Screen::Setup||g.orbit.phase!=L::Ascent)return;
    auto sample=freight::sample(g,time);
    if(!freight::visible(g,0,sample))return;
    const float p=sample.progress,light=ease(0,.065f,p);
    if(light<=.001f)return;
    const V2 pad=g.map.launchPad,wind=g.air.wind;
    const float floor=g.world.ground(pad)+.018f;
    const bool friendly=allied(g,g.orbit.owner);
    const V3 right=v.camera.right(),up=v.camera.up(),origin{pad.x,floor+.89f,pad.z};
    const float halfY=v.camera.span*.5f,halfX=halfY*v.width/v.height;
    float windSpeed=len(wind);
    auto puff=[&](FxKind kind,V3 pos,V3 velocity,float strength,uint32_t seed,float age) {
        // Account for the complete footprint, including shader wind drift,
        // not just the emitter centre. Cargo visibility already tests the
        // authoritative and presented samples; no enemy clouds cross an
        // adjacent unknown vision tile, even if their source is visible.
        float radius=(kind==FxKind::Flash?.8f:kind==FxKind::Flame?1.8f:3.8f)*std::sqrt(std::max(.12f,strength))
                     +windSpeed*age+.28f;
        V3 delta=pos-v.camera.center;
        if(std::abs(dot(delta,right))>halfX+radius||std::abs(dot(delta,up))>halfY+radius)return;
        if(!friendly){
            if(pos.x-radius<0||pos.z-radius<0||pos.x+radius>=g.world.size||pos.z+radius>=g.world.size)return;
            for(int z=int((pos.z-radius)/3);z<=int((pos.z+radius)/3);++z)
                for(int x=int((pos.x-radius)/3);x<=int((pos.x+radius)/3);++x)
                    if(!g.visibleTo(0,{3.f*x+.5f,3.f*z+.5f}))return;
        }
        visit(context,{kind,Mat::Concrete,pos,velocity,strength,seed},age,floor);
    };
    const float film=p*5.f;
    V3 tail=origin+V3{0,liftHeight(p),0};
    const float length=(.46f+1.48f*ease(.04f,.33f,p))*light;
    // A short high-key throat runs into two warmer translucent tongues.
    // Vary their phase, not their identity; nothing blinks between frames.
    for(int i=0;i<2;++i){
        float d=(i?.77f:.25f)*length,j=.035f*std::sin(film*15.f+2.f*i);
        V3 pos=tail+V3{wind.x*d*.058f+j,-d,wind.z*d*.058f-j};
        puff(FxKind::Flame,pos,{wind.x*.16f,-2.8f,wind.z*.16f},(.59f-.18f*i)*light,
             0x54a127u+347u*i,.080f+.025f*std::sin(11.f*film+i));
    }
    puff(FxKind::Flash,tail-V3{0,.12f*light,0},{},.25f*light,0x72ac11u,.054f);
    // Older steam first detaches below the moving nozzle and then rolls
    // sideways under the existing optically lit, wind-advected cloud shader.
    constexpr float spacing=.16f,life=.86f;
    for(int k=int(film/spacing);k>=0;--k){
        float born=k*spacing,age=film-born;if(age>=life)break;
        float at=born*.20f,amount=ease(0,.055f,at);
        if(amount<=.002f)continue;
        float curl=.11f*std::sin(1.71f*k);
        V3 pos=origin+V3{curl,liftHeight(at)-(.42f+.58f*at)*amount,-curl};
        puff(FxKind::Smoke,pos,{wind.x*.20f,-1.48f,wind.z*.20f},(.58f+.19f*at)*amount,
             0x4d9201u+uint32_t(k)*2654435761u,age*(3.8f/life));
    }
    // Dust only while the plume is close to the apron. Individual fans
    // dilute and leave in the wind; there is no residual launch-pad prop.
    for(int k=0;k<5;++k){
        float age=film-(.08f+.19f*k);if(age<=0||age>=2.45f)continue;
        float a=.47f+2.38f*k,dx=std::cos(a),dz=std::sin(a);
        puff(FxKind::Dust,{pad.x+dx*.38f,floor+.12f,pad.z+dz*.38f},
             {dx*2.18f+wind.x*.28f,.09f,dz*2.18f+wind.z*.28f},
             .66f+.11f*(k%3),0x6166a3u+uint32_t(k)*8741u,age);
    }
}
} // namespace vf
