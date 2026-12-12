#include "front.hpp"
#include "unit_shapes.hpp"
#include "aftermath_state.hpp"
#include "tank_secondary.hpp"
#include <atomic>
#include <map>

namespace vf {
namespace {
using S=art::Shape;
using F=Finish;
using Ink=uint32_t;
constexpr Ink rubber=0x292c2c, gunmetal=0x41484a, recess=0x253031, glass=0x3c555b,
              lens=0x799c9e, steel=0x747c79, dirt=0x76604b;
Ink blend(Ink a,Ink b,float t) {
    if(t==0) return a;
    auto c=[&](unsigned n){int x=(a>>n)&255,y=(b>>n)&255;return Ink(x+(y-x)*t+.5f)<<n;};
    return c(16)|c(8)|c(0);
}
float spring(float swing,float phase){return swing==0 ? 0.f : swing*std::sin(phase);}
struct Livery {Ink paint,shadow,panel,cloth,jet,underside;};
constexpr Livery liveries[]={
    {0x858270,0x515b58,0xa39a7e,0x757663,0x939faa,0xbfc5c3},
    {0x687c70,0x3f5352,0x909b80,0x617565,0xa4b0ad,0xc9d0c6},
    {0x74805f,0x50574b,0x969675,0x686c4f,0x8297aa,0xb3c1c7},
    {0xae926a,0x665a4d,0xbea784,0x887657,0xa8987c,0xc2beb0}
};
struct Paint {
    Faction f; int index; const Livery& l;
    Ink mark,tire,hub,lower,boot,trouser;
    Paint(Faction faction,Ink id,float mud) : f(faction),index(int(faction)),l(liveries[index]),mark(blend(id,l.panel,.52f)),
        tire(blend(rubber,dirt,mud*.94f)),hub(blend(l.panel,dirt,mud*.85f)),lower(blend(l.paint,dirt,mud*.74f)),
        boot(blend(0x373932,dirt,mud)),trouser(blend(l.cloth,dirt,mud*.56f)) {}
};
uint16_t surfaceTile(S s,F finish,int family,Kind kind){
    if(s>=S::HullA && s<=S::HullD)return 9;
    if(s>=S::TurretA && s<=S::TurretD)return 10;
    if(s>=S::HouseA && s<=S::HouseD)return 12;
    if(s>=S::JetA && s<=S::WingD)return uint16_t(1+family);
    if(s>=S::HeliA && s<=S::HeliD)return uint16_t(5+family);
    switch(s){
    case S::Glider:case S::Crank:return 15;
    case S::Strake:case S::Tailplane:case S::Canard:case S::Droop:case S::Fin:case S::Tailfin:return uint16_t(1+family);
    case S::Carrier:return 11;
    case S::SkirtPanel:case S::Hub:case S::Sprocket:return 9;
    case S::Cheek:return 10;
    case S::Spine:case S::Nacelle:case S::Jerkin:return 16;
    // Shared livery sheets, quadrant two: the identity marks are painted
    // on an airframe but stitched onto the cloth of a fitted sleeve.
    case S::Roundel:return 10;
    case S::SleevePatch:return kind==Kind::Rifle||kind==Kind::AntiTank?13:11;
    case S::Bedroll:return 12;
    case S::Cab:case S::Shelter:case S::Dish:case S::ArrayPanel:return 13;
    case S::Body:case S::Sleeve:case S::Trouser:case S::Helmet:
    case S::HelmetB:case S::HelmetC:case S::HelmetD:return 14;
    case S::Pack:return finish==F::Cloth?14:16;
    case S::Blade:return uint16_t(5+family);
    case S::Stow:return kind==Kind::Tank?10:(kind==Kind::Artillery?12:0);
    case S::Pod:return (finish==F::Paint && (kind==Kind::Recon || kind==Kind::Loiter))?15:0;
    default:return 0;
    }
}
struct Frame {
    std::vector<Part>& out; V3 p; float yaw,s,c;int family;Kind role;
    Frame(std::vector<Part>& dst,V3 o,float y,int skin,Kind k):out(dst),p(o),yaw(y),s(std::sin(y)),c(std::cos(y)),family(skin),role(k){}
    V3 world(V3 v) const {return {p.x+c*v.x+s*v.z,p.y+v.y,p.z-s*v.x+c*v.z};}
    Frame at(V3 q,float turn=0) const {
        Frame f=*this;f.p=world(q);
        if(turn!=0){float h=std::cos(turn),k=std::sin(turn);f.c=c*h-s*k;f.s=s*h+c*k;f.yaw+=turn;}
        return f;
    }
    void put(S shape,V3 q,V3 size,Ink color,F finish=F::Paint,float turn=0,float pitch=0,float roll=0) const {
        out.push_back({world(q),size*.5f,yaw+turn,pitch,roll,color,uint16_t(shape),finish,surfaceTile(shape,finish,family,role)});
    }
    void link(S shape,V3 a,V3 b,float width,float thickness,Ink color,F finish) const {
        auto d=b-a;float flat=std::sqrt(d.x*d.x+d.z*d.z);
        put(shape,(a+b)*.5f,{width,thickness,std::sqrt(flat*flat+d.y*d.y)},color,finish,std::atan2(d.x,d.z),-std::atan2(d.y,flat));
    }
    void hatch(V3 q,float diameter,float thick,Ink color) const {
        put(S::Hatch,q,{diameter,thick,diameter},color,F::Paint);
    }
};
void insignia(const Frame& f,const Paint& p,V3 q,float scale) {
    f.put(S::Roundel,q,{scale,.002f,scale},p.mark,F::Marking,p.index*.25f);
}

#include "actor_pose.inl"
void squad(const Frame& f,const Paint& p,const Unit& u,float now,float offset) {
    // Canonical still/asset audition; a running formation uses squadParts.
    bool support=u.kind==Kind::AntiTank; int count=std::clamp(u.members,0,support?3:5);
    // Pull small aim errors into the stride. Subtract a periodic correction,
    // rather than scaling a wrapped angle: a glance past the back seam must
    // not turn a half-speed soldier through half a circle in one frame.
    float heading=u.turret-u.yaw;
    if(u.motion>0 && heading!=0)heading-=u.motion*std::sin(heading);
    for(int i=0;i<count;++i) {
        V2 slot=formationSlot(u.kind,count,i);
        float aim=heading+(1.f-u.motion)*(i%2?.053f*i:-.059f*i);
        soldier(f.at({slot.x,0,slot.z},aim),p,SoldierCues(u,i),i,now,gait::memberOffset(offset,i),support,u.travelPhase,u.motion,u.cover);
    }
}

// Rotate an emitted rigid subtree about its socket in the parent's axes.
// Centers, paint, hardware and arbitrary child joint orientations all follow.
// The common case (aligned shell panels) needs no Euler decomposition.
void incline(const Frame& f,size_t first,V3 pivot,float pitch,float roll) {
    if(pitch==0 && roll==0)return;
    float c=std::cos(roll),s=std::sin(roll),h=std::cos(pitch),k=std::sin(pitch);
    auto rotate=[&](V3 q){
        float y=s*q.x+c*q.y;
        return V3{c*q.x-s*q.y,h*y-k*q.z,k*y+h*q.z};
    };
    const V3 origin=f.world(pivot);
    for(size_t j=first;j<f.out.size();++j){
        Part& p=f.out[j];V3 d=p.center-origin;
        p.center=f.world(pivot+rotate({f.c*d.x-f.s*d.z,d.y,f.s*d.x+f.c*d.z}));
        if(p.yaw==f.yaw && (p.pitch==0 || roll==0)){p.pitch+=pitch;p.roll+=roll;continue;}
        float ry=p.yaw-f.yaw,cy=std::cos(ry),sy=std::sin(ry),cp=std::cos(p.pitch),sp=std::sin(p.pitch);
        float cr=std::cos(p.roll),sr=std::sin(p.roll);
        V3 z=rotate({sy*cp,-sp,cy*cp});
        V3 x=rotate({cy*cr+sy*sp*sr,cp*sr,-sy*cr+cy*sp*sr});
        V3 y=rotate({-cy*sr+sy*sp*cr,cp*cr,sy*sr+cy*sp*cr});
        float flat=std::sqrt(z.x*z.x+z.z*z.z);
        p.yaw=f.yaw+(flat>.00001f?std::atan2(z.x,z.z):std::atan2(-x.z,x.x));
        p.pitch=std::atan2(-z.y,flat);p.roll=flat>.00001f?std::atan2(x.y,y.y):0.f;
    }
}

// Unlike a squad, a vehicle only needs these sampled scalars. Never copy the
// per-person route/pose state from a live Unit into a render temporary.
struct Vehicle {
    Kind kind;Id id;
    float yaw,turret,travelPhase,motion,turnBlend,mud,firedAt,secondaryYaw,secondaryPitch,secondaryFiredAt;
    VehicleFlex flex;
    V2 tread,steerTravel,discDrive;
    Vehicle(const Unit& u,const Pose& p):kind(u.kind),id(u.id),yaw(p.yaw),turret(p.turret),
        travelPhase(p.travelPhase),motion(p.driveBlend),turnBlend(p.turnBlend),mud(u.mud),firedAt(u.firedAt),
        secondaryYaw(p.secondaryYaw),secondaryPitch(p.secondaryPitch),secondaryFiredAt(u.secondaryFiredAt),
        flex(p.flex),
        tread{p.travelPhase+p.treadBias.x,p.travelPhase+p.treadBias.z},
        steerTravel{p.travelPhase+p.steerBias.x,p.travelPhase+p.steerBias.z},discDrive(p.discDrive){}
};
// The low half is independent of the high bits used for actorOffset.
float motorTrim(Id id){return float((id*2654435761u)&65535u)*(1.f/32768.f)-1.f;}
V2 localDrive(V2 v,float c,float s){return {c*v.x-s*v.z,s*v.x+c*v.z};}
struct Ride {float heave,pitch,roll,whip;};
Ride ride(const Frame& f,const Vehicle& u,float time,float scale,float settled=1.f){
    const float rest=1.f-u.motion,t=time*(1.f+.037f*motorTrim(u.id))+float(u.id%31)*.263f;
    const float motor=spring(rest,12.4f*t),sway=spring(rest,5.2f*t);
    const auto& load=u.flex.load;const auto& rate=u.flex.rate;
    const bool truck=u.kind==Kind::Jammer;
    // Project the lurch into the cab *after* sampling the world-space
    // spring. A sideways start loads the outside tires, not the tail.
    // The shorter steering response can outlast that initial weight shift.
    const V2 impulse=localDrive(u.flex.acceleration,f.c,f.s);
    const float corner=std::clamp(.17f*u.turnBlend*u.motion+.30f*load.x+.07f*rate.x+.92f*impulse.x,-1.f,1.f);
    const float thrust=std::clamp(impulse.z,-1.f,1.f);
    const float squat=(truck?.018f:.010f)*std::abs(thrust)+(truck?.029f:.017f)*rate.y;
    const float pitch=.0044f*motor-(truck?.093f:.068f)*thrust+.022f*rate.y;
    const float roll=(truck?.101f:.062f)*corner+.0032f*sway;
    return {scale*(.0035f*motor-squat)*settled,scale*pitch*settled,scale*roll*settled,
            .035f*sway*settled-.098f*corner-.11f*thrust-.061f*rate.x};
}
void aerialWhip(const Frame& a,V3 base,V3 tip,float flex,float width){
    V3 elbow=base+(tip-base)*.55f+V3{flex*.17f,0,0};
    a.link(S::Mast,base,elbow,width,width,gunmetal,F::Metal);
    a.link(S::Mast,elbow,tip+V3{flex,0,-.24f*flex},width*.83f,width*.83f,gunmetal,F::Metal);
}
V2 steeringLine(float turn,float x,float wheelbase){
    // Both front tires describe the same bend about a common turning centre.
    const float tangent=.5f*turn;
    return {tangent,1.f-tangent*x/wheelbase};
}
float steering(float turn,float x,float wheelbase){
    if(turn==0)return 0;
    const V2 line=steeringLine(turn,x,wheelbase);
    return std::atan2(line.x,line.z);
}
void runningGear(const Frame& f,const Paint& p,const Vehicle& u,float length,float width) {
    float x=width*.402f, tireWidth=width*.178f;
    int wheels=u.kind==Kind::Artillery?6:(p.index==2 || p.index==1?6:7);
    float pitch=length*.81f/18;
    Ink shoe=blend(p.tire,p.hub,.29f);
    for(int s : {-1,1}) {
        const float travel=s<0?u.tread.x:u.tread.z,shift=std::remainder(travel,pitch);
        float facing=s<0?Pi:0;
        f.put(S::Track,{s*x,.170f,0},{tireWidth,.325f,length},p.tire,F::Rubber);
        for(int top:{-1,1})
            f.put(S::TrackRail,{s*x,.170f+top*.159f,top*shift},{tireWidth*1.055f,.024f,length*.81f},shoe,F::Metal,0,0,top<0?Pi:0);
        for(int j=0;j<wheels;++j) {
            float z=(float(j)/(wheels-1)-.5f)*length*.674f;
            float edge=(j==0 || j==wheels-1)?1.f:0.f;
            float dia=length*(wheels==7?.110f:.127f);
            float y=dia*.5f+.027f+edge*.006f;
            float spin=s*travel*(2.f/dia)+j*.83f;
            f.put(S::Wheel,{s*x,y,z},{tireWidth*1.02f,dia,dia},p.tire,F::Rubber,facing,spin);
            f.put(S::Hub,{s*(x+.495f*tireWidth),y,z},{tireWidth*.27f,dia*.86f,dia*.86f},p.hub,F::Paint,facing,spin);
        }
        for(int e : {-1,1}) {
            float z=e*length*.402f, dia=.270f;
            f.put(e<0?S::Sprocket:S::Hub,{s*(x+tireWidth*.113f),.176f,z},{tireWidth*.94f,dia,dia},p.hub,F::Metal,facing,s*travel*(2.f/dia));
        }
    }
}
void deckDetail(const Frame& f,const Paint& p,float y,float z,float wide) {
    f.put(S::Stow,{0,y-.001f,z},{wide+.036f,.037f,.272f},p.l.shadow);
    f.put(S::Grating,{0,y+.022f,z},{wide,.032f,.244f},gunmetal,F::Metal);
}
void trackedBody(const Frame& d,const Paint& p,float len,float width,bool art) {
    d.put(art?S::Carrier:art::family(S::HullA,p.f),{0,.330f,0},{width*(art?.92f:.87f),.336f,len},p.l.paint);
    int panels=p.index==2 ? 3 : p.index==3 ? 4 : 5;
    for(int s : {-1,1}) {
        d.put(S::Fender,{s*width*.402f,.360f,-.013f},{width*.215f,.084f,len*.94f},p.lower);
        for(int j=0;!art && j<panels;++j) {
            float z=(float(j)+.5f-panels*.5f)*len*.81f/panels;
            float h=.153f+.038f*(p.index==2 || j>panels/2);
            d.put(S::SkirtPanel,{s*width*.487f,.350f-h*.11f,z},{.066f,h,len*.78f/panels},p.lower,F::Paint,0,j==panels-1?.07f:0,-s*.055f);
        }
        if(art){
            d.put(S::Stow,{s*width*.405f,.421f,-.515f},{.173f,.124f,.409f},p.l.panel);
            d.put(S::SkirtPanel,{s*width*.470f,.379f,.552f},{.047f,.099f,.430f},p.lower,F::Paint);
        }
        d.put(S::Pod,{s*width*.335f,.409f,len*.382f},{.070f,.064f,.105f},p.l.shadow);
        d.put(S::Plate,{s*width*.335f,.419f,len*.402f},{.055f,.033f,.034f},lens,F::Glass);
    }
}
V3 yawed(V3 v,float yaw){
    const float s=std::sin(yaw),c=std::cos(yaw);
    return {c*v.x+s*v.z,v.y,-s*v.x+c*v.z};
}
#include "roster_motion.inl"
#include "figure_pose.inl"
void studioTank(const Frame& f,const Paint& p,const Vehicle& u,float clock,const StudioTankRig& rig,const RailPair& rails){
    using J=StudioJoint;
    const float age=clock-u.firedAt,recoil=kick(age,.30f);
    const Ride rideState=ride(f,u,clock,.85f,age<0?1.f:ease((age-.30f)/.18f));
    // Imported sRGB paint and material detail already carry their own livery.
    // Neutral instance dye preserves it; only the ground train picks up clay.
    constexpr Ink neutral=0x8c8c8c;
    const Ink stain=blend(neutral,0xd99444,sat(u.mud));
    const StudioMount* hull=nullptr;bool gear=false;
    for(const auto& m:rig.mounts){
        if(m.joint==J::Hull){hull=&m;continue;}
        if(m.joint!=J::Wheel && m.joint!=J::Belt)continue;
        gear=true;
        const float travel=m.side<0?u.tread.x:u.tread.z;
        const auto& rail=rails[m.side>0];
        if(m.joint==J::Belt){
            if(!beltFrame(travel,m))continue;
            rail.then(RigidPose::hinge(m.center,{0,1,0},m.yaw)).put(f,m.mesh,m.center,m.size,stain,F::Rubber);
        }else{
            rollingWheel(f,rail,m.mesh,m.center,m.size,m.pivot,m.yaw,m.spinSign*travel*(2.f/m.size.y),stain,F::Paint);
        }
    }
    // A photo kit may supply a clean hull above the skirt but no recoverable
    // wheels or tread. Fit only the missing ground train, never another hull.
    if(!gear && hull)runningGear(f,p,u,hull->size.z,hull->size.x);
    const size_t shell=f.out.size();
    Frame a(f.out,f.world(rig.turretPivot),u.turret,p.index,u.kind);
    for(const auto& m:rig.mounts){
        if(m.joint==J::Wheel || m.joint==J::Belt)continue;
        if(m.joint==J::Hull){f.put(S(m.mesh),m.center,m.size,neutral,F::Paint,m.yaw);continue;}
        V3 q=m.center-rig.turretPivot;
        if(m.joint==J::Gun)q.z-=.177f*recoil;
        const size_t first=f.out.size();
        a.put(S(m.mesh),q,m.size,neutral,F::Paint,m.yaw);
        if(m.joint==J::Aerial)
            incline(a,first,m.pivot-rig.turretPivot,0,-.84f*rideState.whip);
    }
    insignia(a,p,rig.markPoint-rig.turretPivot,rig.markSize);
    incline(f,shell,roofSeat(roofs[p.index],u.turret-u.yaw),rideState.pitch,rideState.roll);
}
void tank(const Frame& f,const Paint& p,const Vehicle& u,float clock) {
    constexpr float lengths[]={1.94f,1.89f,1.81f,1.89f},widths[]={1.10f,1.06f,1.07f,1.08f};
    constexpr float turretL[]={1.076f,.99f,.77f,.96f},turretW[]={.849f,.783f,.798f,.795f};
    float t=auditionRoofH[p.index],l=turretL[p.index],w=turretW[p.index];
    float age=clock-u.firedAt,recoil=kick(age,.30f);
    Ride r=ride(f,u,clock,.85f,age<0?1.f:ease((age-.30f)/.18f));
    runningGear(f,p,u,lengths[p.index],widths[p.index]);
    size_t shell=f.out.size();auto d=f;
    trackedBody(d,p,lengths[p.index],widths[p.index],false);
    deckDetail(d,p,.497f,-.609f,.561f);
    d.hatch({-.188f,.489f,.482f},.155f,.027f,p.l.panel);
    Frame a(f.out,d.world({0,.490f,auditionRingZ[p.index]}),u.turret,p.index,u.kind);
    a.put(S::Mast,{0,.024f,0},{.602f,.602f,.083f},p.l.shadow,F::Paint,0,-Pi*.5f);
    a.put(art::family(S::TurretA,p.f),{0,t*.48f,-.059f},{w,t,l},p.l.paint);
    if(p.index!=2) {
        a.put(S::Stow,{0,t*.46f,-l*.49f},{w*.64f,t*.53f,.165f},p.l.shadow);
        a.put(S::Basket,{0,t*.52f,-l*.526f},{w*.92f,.137f,.234f},gunmetal,F::Metal);
        for(int s:{-1,1}){
            a.put(S::Pack,{s*w*.218f,t*.57f,-l*.518f},{.145f,.111f,.163f},s>0?p.l.cloth:p.l.panel,F::Cloth);
            a.put(S::Cheek,{s*w*.380f,t*.50f,l*.090f},{.170f,.176f,.366f},p.l.panel,F::Paint,-s*.32f,.03f,-s*.14f);
        }
    } else {
        for(int s:{-1,1}) {
            a.put(S::Cheek,{s*.227f,t*.57f,.134f},{.216f,.115f,.276f},p.l.panel,F::Paint,-s*.51f,.17f,-s*.23f);
            a.put(S::Stow,{s*.325f,t*.43f,-.140f},{.112f,.101f,.193f},p.l.shadow,F::Paint,s*.26f);
        }
    }
    float muzzle=1.23f+(p.index==3?.055f:0.f);
    a.put(S::Pod,{0,t*.42f,l*.335f},{.241f,.164f,.219f},p.l.shadow);
    auto slide=a.at({0,-.006f*recoil,-.177f*recoil});
    slide.link(S::Tube,{0,t*.46f,l*.37f},{0,t*.60f,muzzle},.091f,.094f,p.l.shadow,F::Paint);
    slide.link(S::Jacket,{0,t*.46f,l*.36f},{0,t*.55f,.882f},.121f,.117f,p.l.panel,F::Paint);
    slide.put(S::Bell,{0,t*.60f,muzzle-.019f},{.073f,.073f,.071f},gunmetal,F::Metal,0,-.035f);
    a.hatch({-.151f,t+.010f,-.116f},.201f,.083f,p.l.shadow);
    a.hatch({.140f,t*.993f,-.124f},.146f,.047f,p.l.panel);
    auto lensMount=a.at({-.132f,t+.035f,-.051f},spring((1.f-u.motion)*.73f,clock*.98f+float(u.id%13)));
    lensMount.put(S::Stow,{0,0,0},{.103f,.066f,.080f},p.l.shadow);
    lensMount.put(S::Plate,{0,.008f,.039f},{.083f,.027f,.017f},lens,F::Glass);
    if(p.index==0 || p.index==1){
        a.put(S::Stow,{.166f,t+.056f,.062f},{.111f,.111f,.119f},p.l.shadow);
        a.put(S::Plate,{.166f,t+.069f,.117f},{.084f,.045f,.022f},0x64858a,F::Glass);
    }
    aerialWhip(a,{-.236f,t*.67f,-.316f},{-.250f,t+.235f,-.343f},r.whip,.014f);
    if(p.index==0 || p.index==3)
        a.put(S::Bedroll,{.045f,t*.83f,-l*.547f},{w*.61f,.133f,.152f},p.l.cloth,F::Cloth);
    insignia(a,p,{.025f,t+.004f,.022f},.090f);
    incline(d,shell,auditionSwivel(p.index,u.turret-u.yaw),r.pitch,r.roll);
}
void artillery(const Frame& f,const Paint& p,const Vehicle& u,float clock) {
    float age=clock-u.firedAt,recoil=kick(age,.30f);
    Ride r=ride(f,u,clock,.94f,age<0?1.f:ease((age-.30f)/.18f));
    const float l[]={2.05f,2.09f,2.08f,1.99f}, h[]={.492f,.438f,.493f,.434f}, house[]={1.072f,1.042f,1.123f,.989f};
    runningGear(f,p,u,l[p.index],1.04f);
    size_t shell=f.out.size();auto d=f.at({0,r.heave-.018f*recoil,0});
    trackedBody(d,p,l[p.index],1.04f,true);
    auto bonnet=d.at({.102f,0,0});deckDetail(bonnet,p,.487f,.575f,.391f);
    d.hatch({-.255f,.500f,.521f},.207f,.074f,p.l.panel);
    for(int s:{-1,1}){
        d.put(S::Fender,{s*.323f,.307f,-.924f},{.194f,.188f,.287f},p.lower,F::Metal,0,-.48f);
        d.link(S::Mast,{s*.321f,.381f,-.954f},{s*.303f,.435f,-.733f},.059f,.063f,gunmetal,F::Metal);
    }
    Frame a(f.out,d.world({0,.481f,-.255f}),u.turret,p.index,u.kind);
    float roof=h[p.index];
    a.put(S::Mast,{0,.017f,0},{.621f,.621f,.072f},p.l.shadow,F::Paint,0,-Pi*.5f);
    a.put(art::family(S::HouseA,p.f),{0,roof*.5f,-.031f},{.788f,roof,house[p.index]},p.l.paint);
    a.hatch({.176f,roof+.012f,-.139f},.201f,.080f,p.l.shadow);
    a.put(S::Stow,{-.151f,roof+.016f,-.185f},{.206f,.050f,.256f},p.l.panel);
    a.put(S::Grating,{-.132f,roof+.030f,.041f},{.164f,.029f,.119f},gunmetal,F::Metal);
    aerialWhip(a,{-.266f,roof*.79f,-.309f},{-.301f,roof+.244f,-.369f},r.whip,.016f);
    a.put(S::Pod,{0,roof*.57f,.323f},{.292f,.223f,.295f},p.l.shadow);
    float rise=.359f+p.index*.018f;
    V3 hinge{0,roof*.57f,.304f}, axis{0,rise,std::sqrt(1-rise*rise)};
    auto barrel=[&](S sh,float start,float end,float width,float thick,Ink ink,F finish){
        a.link(sh,hinge+axis*(start-.235f*recoil),hinge+axis*(end-.235f*recoil),width,thick,ink,finish);
    };
    barrel(S::Jacket,-.052f,.511f,.181f,.181f,p.l.shadow,F::Paint);
    barrel(S::Tube,.437f,1.482f,.102f,.103f,p.l.panel,F::Paint);
    barrel(S::Bell,1.379f,1.546f,.143f,.145f,gunmetal,F::Metal);
    a.link(S::Pod,hinge+V3{0,-.083f,-.025f},hinge+axis*.45f+V3{0,-.078f,0},.127f,.090f,p.l.shadow,F::Paint);
    if(p.index==2 || p.index==1){
        for(int side:{-1,1})
            a.put(S::Bedroll,{side*.377f,roof*.64f,-.135f},{house[p.index]*.59f,.151f,.156f},p.l.cloth,F::Cloth,Pi*.5f);
    }else{
        a.put(S::Basket,{0,roof*.60f,-house[p.index]*.525f},{.703f,.188f,.273f},gunmetal,F::Metal);
        a.put(S::Bedroll,{.012f,roof*.73f,-house[p.index]*.553f},{.603f,.166f,.171f},p.l.cloth,F::Cloth);
    }
    insignia(a,p,{-.032f,roof+.005f,.166f},.101f);
    incline(d,shell,{0,.34f,0},r.pitch,r.roll);
}

void jammer(const Frame& f,const Paint& p,const Vehicle& u,float clock) {
    bool longCab=p.index==0 || p.index==2;
    Ride r=ride(f,u,clock,1.45f);
    for(int s:{-1,1}) for(int j=0;j<3;++j) {
        float z=j==2?.565f:-.592f+j*.359f;
        // Tire patch stays on the support plane; the spring carries the cab,
        // not the road. Steer rim and tire together about the front knuckle.
        float y=.183f;
        const auto travel=j==2?u.steerTravel:u.tread;
        float spin=s*(s<0?travel.x:travel.z)*(2.f/.366f)+j*.73f;
        auto axle=f.at({s*.396f,y,z},j==2?steering(u.turnBlend,s*.396f,1.157f):0.f);
        axle.put(S::Wheel,{},{.174f,.366f,.366f},p.tire,F::Rubber,s<0?Pi:0,spin);
        axle.put(S::Hub,{s*.082f,0,0},{.049f,.259f,.259f},p.hub,F::Metal,s<0?Pi:0,spin);
    }
    size_t shell=f.out.size();auto d=f.at({0,r.heave,0});
    d.put(S::Plate,{0,.280f,-.02f},{.716f,.169f,1.668f},p.lower);
    d.put(S::Cab,{0,.440f,.462f},{.746f,.291f,longCab?.70f:.59f},p.l.paint);
    d.put(S::Windscreen,{0,.571f,.435f},{.706f,.145f,longCab?.624f:.520f},glass,F::Glass);
    d.put(S::Plate,{0,.663f,.379f},{.685f,.046f,.417f},p.l.panel);
    d.put(S::Plate,{0,.405f,.791f},{.438f,.115f,.041f},recess,F::Rubber);
    for(int s:{-1,1}) {
        d.put(S::Fender,{s*.371f,.369f,.554f},{.190f,.091f,.481f},p.lower);
        d.put(S::Fender,{s*.381f,.371f,-.421f},{.215f,.083f,.923f},p.lower);
        d.link(S::Mast,{s*.312f,.579f,.526f},{s*.421f,.611f,.531f},.024f,.024f,gunmetal,F::Metal);
        d.put(S::Stow,{s*.429f,.612f,.518f},{.036f,.075f,.056f},p.l.shadow);
        d.link(S::Mast,{s*.268f,.511f,longCab?.727f:.680f},{s*.225f,.644f,longCab?.582f:.559f},.022f,.024f,p.l.paint,F::Paint);
        d.put(S::Plate,{s*.273f,.414f,.793f},{.103f,.049f,.034f},lens,F::Glass);
    }
    d.put(S::Shelter,{0,.525f,-.346f},{.767f,.411f,.927f},p.l.paint);
    for(int s:{-1,1}){
        d.put(S::Grating,{s*.383f,.542f,-.488f},{.139f,.028f,.273f},gunmetal,F::Metal,0,0,-s*Pi*.5f);
        d.link(S::Mast,{s*.397f,.431f,-.092f},{s*.397f,.620f,-.092f},.018f,.018f,steel,F::Metal);
    }
    d.put(S::Plate,{0,.735f,-.322f},{.493f,.043f,.455f},p.l.shadow);
    auto a=d.at({0,.739f,-.328f},clock*.53f+.32f);
    a.link(S::Mast,{0,0,0},{0,.237f,0},.084f,.084f,gunmetal,F::Metal);
    if(p.index==0 || p.index==3) {
        a.put(S::Dish,{0,.363f,0},{.602f,.419f,.133f},p.l.panel,F::Paint,0,-.26f);
        for(int s:{-1,1})a.link(S::Mast,{s*.178f,.291f,.011f},{0,.395f,.154f},.015f,.015f,gunmetal,F::Metal);
        a.link(S::Mast,{0,.291f,.049f},{0,.395f,.154f},.030f,.030f,steel,F::Metal);
    } else {
        a.put(S::ArrayPanel,{0,.343f,0},{.591f,.336f,.103f},p.l.panel,F::Metal,0,-.18f);
    }
    aerialWhip(d,{-.277f,.68f,-.56f},{-.30f,1.10f,-.61f},r.whip,.019f);
    insignia(d,p,{.121f,.687f,.384f},.131f);
    incline(d,shell,{0,.32f,0},r.pitch,r.roll);
}

void recon(const Frame& f,const Paint& p,float phase) {
    f.put(S::Pod,{0,.151f,.078f},{.137f,.144f,.552f},p.l.underside);
    f.put(S::Pod,{0,.070f,.207f},{.110f,.103f,.114f},gunmetal,F::Metal);
    f.put(S::Bubble,{0,.064f,.245f},{.080f,.074f,.061f},glass,F::Glass);
    f.put(S::Glider,{0,.207f,.034f},{1.039f,.048f,.206f},p.l.jet);
    float separation=p.index==2?.145f:p.index==3?.207f:.175f;
    for(int s:{-1,1}) {
        f.link(S::Boom,{s*separation,.166f,-.405f},{s*separation,.179f,.092f},.043f,.049f,p.l.jet,F::Paint);
        f.put(S::Tailfin,{s*separation,.227f,-.350f},{.030f,.157f,.133f},p.l.jet,F::Paint,0,0,-s*.13f);
    }
    f.put(S::Tailplane,{0,.260f,-.364f},{separation*2.44f,.030f,.146f},p.l.underside);
    f.put(S::Hub,{0,.161f,-.204f},{.041f,.056f,.056f},gunmetal,F::Metal,Pi*.5f);
    for(int j=0;j<2;++j){float a=phase+j*Pi;
        V3 root{0,.161f,-.224f},tip{.099f*std::sin(a),.161f+.099f*std::cos(a),-.227f};
        f.link(S::Blade,root,tip,.028f,.018f,gunmetal,F::Blade);
    }
    insignia(f,p,{.068f,.226f,.065f},.084f);
}
Ink beacon(float clock){
    float t=std::fmod(clock,2.4f);
    return blend(glass,0xffe5bd,window(t,0,.10f,.20f,.38f)+window(t,.45f,.53f,.59f,.73f));
}
void loiter(const Frame& f,const Paint& p,float clock) {
    f.put(S::Pod,{0,.103f,.026f},{.150f,.147f,.537f},p.l.jet);
    f.put(S::Crank,{0,.130f,-.046f},{.937f,.059f,.471f},p.l.underside);
    for(int s:{-1,1}) f.put(S::Tailfin,{s*.429f,.156f,-.228f},{.030f,.097f+.012f*p.index,.146f},p.l.jet,F::Paint,0,0,-s*(.19f+.09f*p.index));
    f.put(S::Bell,{0,.097f,-.222f},{.074f,.071f,.082f},gunmetal,F::Metal,Pi);
    f.put(S::Bubble,{0,.159f,-.115f},{.040f,.026f,.051f},beacon(clock),F::Glass);
    insignia(f,p,{0,.177f,.032f},.078f);
}
void fpv(const Frame& f,const Paint& p,float clock,V2 velocity,float turn) {
    f.put(S::Plate,{0,.074f,0},{.167f,.066f,.232f},recess,F::Metal);
    f.put(S::Pack,{0,.116f,-.026f},{.112f,.089f,.142f},p.l.shadow,F::Cloth);
    f.put(S::Pod,{0,.099f,.089f},{.096f,.088f,.115f},p.l.jet);
    f.put(S::Bubble,{0,.108f,.129f},{.074f,.061f,.046f},glass,F::Glass);
    for(int s:{-1,1}) {
        f.put(S::Fender,{s*.058f,.031f,-.002f},{.036f,.054f,.144f},rubber,F::Rubber);
        for(int e:{-1,1}) {
            V3 motor{s*(.187f+e*.014f),.115f,e*.159f};
            f.link(S::Mast,{s*.040f,.075f,e*.044f},motor,.039f,.034f,gunmetal,F::Metal);
            f.put(S::Mast,motor,{.061f,.061f,.060f},p.l.shadow,F::Metal,0,-Pi*.5f);
            auto r=f.at(motor+V3{0,.038f,0},quadPhase(clock,s,e,velocity,turn)*s*e);
            for(int j=0;j<2;++j) r.at({},j*Pi).put(S::Blade,{0,0,.055f},{.036f,.015f,.133f},j?p.l.jet:gunmetal,F::Blade);
        }
    }
    insignia(f,p,{0,.161f,-.023f},.072f);
}

void plane(const Frame& f,const Paint& p,const Vehicle& u,float clock) {
    size_t first=f.out.size();
    const auto attitude=airAngles(u.kind,u.motion,u.turnBlend,u.flex,localFlight(u.discDrive,u.flex,f.c,f.s));
    int i=p.index; bool twin=i>=2;
    constexpr float span[]={2.21f,2.02f,2.40f,2.22f},length[]={2.47f,2.49f,2.66f,2.53f};
    float body=i==2?.427f:i==3?.405f:.337f;
    f.put(art::family(S::JetA,p.f),{0,.205f,.025f},{body,.303f,length[i]},p.l.jet);
    constexpr float spineH[]={.127f,.092f,.178f,.150f};
    f.put(S::Spine,{0,.323f,-.218f},{body*(twin?.69f:.55f),spineH[i],i==1?1.13f:1.39f},p.l.jet);
    float wingZ=i==1?-.126f:i==2?-.076f:-.103f, chord=i==1?1.27f:1.02f;
    f.put(art::family(S::WingA,p.f),{0,.204f,wingZ},{span[i],i==3?.182f:.084f,chord},p.l.jet);
    if(i!=1)f.put(S::Strake,{0,.222f,.214f},{i==2?.996f:.742f,.093f,.823f},p.l.jet);
    // Canopy frame, transparencies and radome follow the narrow forward spine.
    float cockpit=i==3?.388f:i==2?.497f:.426f, canopyL=i==3?.665f:.496f;
    f.put(S::Bubble,{0,.325f,cockpit},{body*.70f,.185f,canopyL},p.l.shadow);
    f.put(S::Bubble,{0,.337f,cockpit+.004f},{body*.65f,.182f,canopyL*.91f},glass,F::Glass);
    f.put(S::CanopyBow,{0,.333f,cockpit-.101f},{body*.60f,.181f,.026f},p.l.jet);
    f.put(S::CanopyBow,{0,.314f,cockpit+.129f},{body*.49f,.144f,.022f},p.l.jet,F::Paint,0,.13f);
    Ink lamp=beacon(clock);
    for(int s:{-1,1}) {
        if(twin) {
            float x=s*(i==2?.168f:.134f);
            f.put(S::Nacelle,{x,.181f,-.451f},{i==2?.279f:.256f,.252f,1.348f},p.l.jet);
            f.put(S::Intake,{x,.166f,i==2?.067f:.175f},{.221f,.175f,.309f},p.l.jet,F::Paint,0,-.044f);
            f.put(S::Nozzle,{x,.163f,-1.071f},{.184f,.185f,.237f},0x646762,F::Metal,Pi);
        }
        float x=s*span[i]*.294f;
        f.put(S::Plate,{x,.150f,wingZ-.041f},{.065f,.107f,.317f},p.l.underside);
        f.put(S::Pod,{x,.102f,wingZ-.070f},{.135f,.131f,.621f},p.l.underside);
        f.put(S::Mast,{s*span[i]*.480f,.200f,wingZ-.31f},{.036f,.033f,.198f},p.l.shadow,F::Metal);
        f.put(S::Bubble,{s*span[i]*.480f,.208f,wingZ-.222f},{.039f,.034f,.049f},lamp,F::Glass);
        if(i==2 || s>0) {
            float x=i==2?s*.172f:0;
            f.put(S::Fin,{x,.382f,-.769f},{.075f,i==2?.420f:.471f,.636f},p.l.jet,F::Paint,0,0,i==2?-s*.22f:0);
        }
    }
    if(!twin) {
        f.put(S::Intake,{0,.094f,.268f},{.300f,.189f,.526f},p.l.underside);
        f.put(S::Nozzle,{0,.194f,-1.133f},{.203f,.199f,.232f},0x646762,F::Metal,Pi);
    }
    float hinge=.38f*std::abs(attitude.bank);
    if(i==1) f.put(S::Canard,{0,.260f,.412f},{.862f,.048f,.380f},p.l.jet,F::Paint,0,-hinge);
    else f.put(i==3?S::Droop:S::Tailplane,{0,.219f,-.888f},{i==2?1.208f:1.096f,i==3?.164f:.062f,.549f},p.l.jet,F::Paint,0,hinge);
    // Printed wing roundel and fin serial are in the livery; the team tampo is
    // deliberately smaller and nearer the root.
    insignia(f,p,{-.330f,.230f,wingZ+.025f},.092f);
    incline(f,first,{0,.205f,0},attitude.pitch,attitude.bank);
}

void helicopter(const Frame& f,const Paint& p,const Vehicle& u,float clock) {
    size_t first=f.out.size();
    int i=p.index; const bool cabin=i==2, skids=i==3;
    float width=cabin?.503f:i==3?.276f:i==1?.317f:.349f, len=cabin?1.453f:i==1?1.323f:1.276f;
    f.put(art::family(S::HeliA,p.f),{0,.386f,.192f},{width,.400f,len},p.l.paint);
    f.put(S::Boom,{0,.438f,-.727f},{width*.66f,.213f,1.122f},p.l.paint,F::Paint,0,.102f);
    f.put(S::Tailfin,{0,.582f,-1.187f},{.078f,.367f,.249f},p.l.shadow,F::Paint,0,-.21f);
    f.put(S::Tailplane,{0,.462f,-.938f},{.529f,.042f,.187f},p.l.panel);
    float canopyWidth=width*(cabin?.79f:.85f);
    S canopy=i<2?S::TandemGlass:S::Bubble;
    for(int j=0;j<2;++j) {
        float x=cabin?(j?.051f:-.023f):0, y=j?.527f:.450f,z=j?.284f:.542f;
        if(cabin) z+=.042f;
        f.put(canopy,{x,y,z},{canopyWidth,.200f,j?.423f:.359f},p.l.shadow,F::Paint,0,.10f);
        f.put(canopy,{x,y+.012f,z+.004f},{canopyWidth*.92f,.196f,j?.380f:.323f},glass,F::Glass,0,.10f);
        f.put(S::CanopyBow,{x,y+.009f,z-.035f},{canopyWidth*.93f,.201f,.023f},p.l.shadow,F::Paint,0,.10f);
    }
    if(cabin)for(int s:{-1,1}){
        f.put(S::Nacelle,{s*.230f,.328f,-.070f},{.157f,.174f,.678f},p.l.paint);
        f.put(S::Visor,{s*width*.487f,.454f,-.012f},{.224f,.094f,.032f},glass,F::Glass,Pi*.5f);
    }
    float arm=cabin?.912f:i==3?.680f:.784f;
    f.put(cabin?S::Droop:S::Tailplane,{0,.387f,-.054f},{arm,cabin?.123f:.063f,.287f},p.l.paint);
    f.put(S::Pod,{0,.296f,.739f},{.132f,.126f,.146f},p.l.shadow);
    f.put(S::Bubble,{.014f,.305f,.799f},{.079f,.069f,.046f},glass,F::Glass);
    for(int s:{-1,1}) {
        if(i!=3) {
            f.put(S::Nacelle,{s*width*.43f,.523f,-.129f},{.195f,.186f,cabin?.643f:.568f},p.l.panel);
            f.put(S::Intake,{s*width*.432f,.534f,.068f},{.146f,.128f,.180f},p.l.shadow);
            f.put(S::Nozzle,{s*width*.432f,.520f,-.352f},{.129f,.128f,.142f},gunmetal,F::Metal,Pi);
        }
        f.put(S::Pod,{s*arm*.394f,.338f,-.047f},{.116f,.116f,.304f},p.l.shadow);
        if(skids) {
            f.put(S::Pod,{s*.202f,.032f,.137f},{.044f,.048f,.825f},gunmetal,F::Metal,0,-.02f);
            for(int e:{-1,1}) f.link(S::Mast,{s*.201f,.048f,.115f+e*.231f},{s*.104f,.242f,.105f+e*.210f},.034f,.034f,steel,F::Metal);
        } else {
            f.link(S::Mast,{s*.216f,.111f,.146f},{s*width*.331f,.287f,.100f},.039f,.042f,steel,F::Metal);
            f.put(S::Wheel,{s*.219f,.080f,.157f},{.067f,.156f,.156f},rubber,F::Rubber,s<0?Pi:0);
            f.put(S::Hub,{s*.250f,.080f,.157f},{.020f,.084f,.084f},p.l.panel,F::Metal,s<0?Pi:0);
        }
    }
    if(skids) f.put(S::Pod,{0,.534f,-.122f},{.251f,.192f,.606f},p.l.panel);
    else {
        f.link(S::Mast,{0,.302f,-.440f},{0,.087f,-.563f},.038f,.043f,gunmetal,F::Metal);
        f.put(S::Wheel,{0,.071f,-.563f},{.057f,.137f,.137f},rubber,F::Rubber);
    }
    f.link(S::Mast,{0,.490f,-.023f},{0,.727f,-.023f},.069f,.069f,steel,F::Metal);
    auto rotor=f.at({0,.728f,-.023f},headPhase(clock,p.f));
    int blades=i==3?2:(i==0?4:5);
    size_t disc=f.out.size();
    rotor.put(S::Hatch,{0,0,0},{.181f,.081f,.181f},gunmetal,F::Metal);
    rotor.put(S::Pod,{0,.028f,0},{.122f,.072f,.116f},steel,F::Metal);
    for(int j=0;j<blades;++j) {
        auto b=rotor.at({},j*(2.f*Pi/blades));
        b.link(S::Mast,{0,0,.031f},{.006f,.024f,.181f},.047f,.041f,steel,F::Metal);
        b.link(S::Mast,{-.038f,-.041f,.046f},{.012f,.022f,.142f},.019f,.021f,p.l.panel,F::Metal);
        b.put(S::Blade,{.032f,.033f,.668f},{i==3?.159f:.133f,.040f,1.108f},gunmetal,F::Blade,.051f,-.019f);
    }
    const auto flight=localFlight(u.discDrive,u.flex,f.c,f.s);
    const V2 lead=discLead(flight,u.turnBlend*u.motion-u.flex.load.x);
    incline(f,disc,{0,.728f,-.023f},.080f*lead.z,-.080f*lead.x);
    if(skids)f.put(S::Shroud,{.038f,.628f,-1.184f},{.085f,.346f,.346f},p.l.panel);
    int vanes=skids?6:3;float radius=skids?.117f:.168f;
    for(int j=0;j<vanes;++j){
        float a=tailPhase(clock,p.f)+j*2*Pi/vanes;
        // Tail fan blade width runs in the YZ disc, not along the axle.
        f.put(S::Blade,{.057f,.628f-radius*.5f*std::sin(a),-1.184f+radius*.5f*std::cos(a)},
              {.043f,.022f,radius},p.l.shadow,F::Blade,0,a,Pi*.5f);
    }
    f.put(S::Hub,{.061f,.628f,-1.184f},{.059f,.061f,.061f},steel,F::Metal);
    float cover=skids?.624f:.565f;
    f.put(S::Plate,{.020f,cover,-.167f},{.125f,.027f,.149f},p.l.paint);
    insignia(f,p,{.020f,cover+.014f,-.167f},.101f);
    const auto attitude=airAngles(u.kind,u.motion,u.turnBlend,u.flex,flight);
    incline(f,first,{0,.49f,-.023f},attitude.pitch,attitude.bank);
}
} // namespace

GroundStride sampleGroundStride(const World& w,const Unit& u,Faction faction,float distance){
    const auto& p=u.previous;
    const auto* rig=rosterRig(u.kind,faction);
    const V2 lo=rig?rig->supportMin:V2{-.42f,-.68f},hi=rig?rig->supportMax:V2{.42f,.68f};
    // Use exactly the chassis support, not the ground below its centre.
    // Both ends see the same live road, including the newly pressed marks.
    auto height=[&](V2 pos,float yaw,float drive){
        const float travel=rig&&!rig->tracked?tireCompression(drive):0.f;
        return roadPlane(w,{pos.x,0,pos.z},std::cos(yaw),std::sin(yaw),lo,hi,travel).t.y;
    };
    GroundStride step;
    step.rise=height(u.pos,u.yaw,u.driveBlend)-height(p.pos,p.yaw,p.driveBlend);
    if(u.kind!=Kind::Jammer)return step;

    V2 left{-.396f,.565f},right{.396f,.565f};
    if(rig)for(const auto& m:rig->mounts)if(m.joint==RJ::Steer)
        (m.side<0?left:right)=xz(m.pivot);
    const float wheelbase=rig?hi.z-lo.z:1.157f;
    const V2 chord=u.pos-p.pos;
    const float sweep=u.yaw-p.yaw;
    // The chassis follows a chord while its heading and steering blend
    // change. Project each rotating hub's velocity onto its own tire line.
    auto rates=[&](float t){
        const float yaw=p.yaw+sweep*t,c=std::cos(yaw),s=std::sin(yaw);
        const V2 local{c*chord.x-s*chord.z,s*chord.x+c*chord.z};
        const float turn=p.turnBlend+(u.turnBlend-p.turnBlend)*t;
        auto rolling=[&](V2 hub){
            const V2 velocity{local.x+sweep*hub.z,local.z-sweep*hub.x};
            const V2 line=steeringLine(turn,hub.x,wheelbase);
            return dot(velocity,line)/len(line)-distance;
        };
        return V2{rolling(left),rolling(right)};
    };
    // Integrate a quadratic through the start, midpoint and end rates.
    // At a full tick this is Simpson's rule; a partial turn need not have
    // the same direction of rotation as the complete stride.
    const V2 a=rates(0),b=rates(.5f),c=rates(1);
    step.linear=a;
    step.quadratic=b*2.f-a*1.5f-c*.5f;
    step.cubic=(a+c-b*2.f)*(2.f/3.f);
    return step;
}

float tankSecondaryReach(Faction faction){return roofs[int(faction)].reach;}
V3 tankSecondaryPivot(const Pose& at,Faction faction,const World& ground){
    const auto& fit=roofs[int(faction)];
    V3 root{at.pos.x,at.y,at.pos.z},seat=roofSeat(fit,at.turret-at.yaw);
    auto grade=roadPlane(ground,root,std::cos(at.yaw),std::sin(at.yaw),fit.low,fit.high);
    return root+yawed(grade.point(seat),at.yaw);
}

V3 tankDischargeSocket(const Unit& u,Faction faction,const World* ground){
    V3 pivot{0,.64f,.08f},exit{0,0,1.23f};
    V2 low{-.42f,-.68f},high{.42f,.68f};
    if(const auto* rig=rosterRig(u.kind,faction)){
        pivot=rig->turretPivot;exit=rig->barrelTip-pivot;
        low=rig->supportMin;high=rig->supportMax;
    }else if(u.kind==Kind::Artillery){
        pivot={0,1.33f,-.255f};exit={0,0,1.73f};
    }else if(faction==Faction::NATO)if(const auto* rig=studioTankRig()){
        pivot=rig->turretPivot;exit=rig->barrelTip-pivot;
    }
    const auto& at=u.previous; // release is stamped at the start of the completed fixed tick
    const V3 root{at.pos.x,at.y,at.pos.z};
    V3 local=pivot+yawed(exit,at.turret-at.yaw);
    if(ground)local=roadPlane(*ground,root,std::cos(at.yaw),std::sin(at.yaw),low,high).point(local);
    return root+yawed(local,at.yaw);
}
V3 airDischargeSocket(const Unit& u,Faction faction,bool wing){
    const auto& at=u.previous;
    V3 cue;
    if(const auto* rig=rosterRig(u.kind,faction)){
        const auto flight=localFlight(at.discDrive,at.flex,std::cos(at.yaw),std::sin(at.yaw));
        auto body=airAttitude(u.kind,(rig->lo+rig->hi)*.5f,at.driveBlend,at.turnBlend,at.flex,flight);
        cue=body.point(wing?rig->wingCue:rig->noseCue);
    }else if(u.kind==Kind::Heli)cue=wing?V3{.31f,.34f,.12f}:V3{0,.27f,.82f};
    else cue={.63f,.10f,.13f};
    return V3{at.pos.x,at.y,at.pos.z}+yawed(cue,at.yaw);
}

uint32_t teamColor(int owner,int team,int myTeam) {
    constexpr Ink friendly[]={0x42d8ff,0x55e8a9,0x81a9ff,0xabf1e5,0x70dc63,0x89c5eb,0x38d1ad,0x91bdfd,0xc1ecaf,0x6fc9ce};
    constexpr Ink hostile[]={0xb995ff,0xff6265,0xffaf43,0xf88ed5,0xe3df59,0xd56eb6,0xff9c91,0xffdfb0,0xce995a,0xef854a};
    return (team==myTeam?friendly:hostile)[static_cast<unsigned>(owner)%10];
}
static void vehicleAt(const Frame& f,const Paint& p,const Vehicle& u,float time,const World* world){
    // Separate the initial azimuth and the small persistent speed spread.
    // Only accepted distance winds extra phase: no time * changing throttle.
    float clock=time+gait::actorOffset(u.id);
    if(u.kind==Kind::Heli||u.kind==Kind::FPV||u.kind==Kind::Recon||u.kind==Kind::Loiter){
        clock+=time*motorTrim(u.id)*(u.kind==Kind::Heli?.021f:.039f)+.004f*u.travelPhase+.005f*u.flex.load.y;
    }else if(u.kind==Kind::Jammer){
        clock=time*(1.f+.045f*motorTrim(u.id))+12.9f*gait::actorOffset(u.id);
    }
    if(const auto* rig=rosterRig(u.kind,p.f)){
        fittedVehicle(f,p,*rig,driveSample(f,u,time,clock),world);return;
    }
    const auto* studio=u.kind==Kind::Tank&&p.f==Faction::NATO?studioTankRig():nullptr;
    RigidPose grade;RailPair rails;
    if(world&&carrier(u.kind)){
        constexpr V2 low{-.42f,-.68f},high{.42f,.68f};
        RailTravel travel;
        grade=roadPlane(*world,f.p,f.c,f.s,low,high,0,studio?&travel:nullptr);
        if(studio)seatRails(*world,f,grade,low,high,studio->mounts,StudioJoint::Wheel,travel,rails);
    }
    size_t first=f.out.size();
    switch(u.kind) {
    case Kind::Tank:
        if(studio)studioTank(f,p,u,time,*studio,rails);else tank(f,p,u,time);
        break;
    case Kind::Artillery:artillery(f,p,u,time);break;
    case Kind::Recon:case Kind::Loiter:case Kind::FPV:{
        const auto flight=localFlight(u.discDrive,u.flex,f.c,f.s);
        const auto attitude=airAngles(u.kind,u.motion,u.turnBlend,u.flex,flight);
        const auto air=f.at({0,heldLift(u.kind,u.flex),0});
        if(u.kind==Kind::Recon)recon(air,p,propPhase(clock,u.kind));
        else if(u.kind==Kind::Loiter)loiter(air,p,clock);
        else fpv(air,p,clock,flight.velocity,u.turnBlend);
        incline(air,first,{0,u.kind==Kind::Recon?.17f:u.kind==Kind::Loiter?.12f:.09f,0},attitude.pitch,attitude.bank);
        break;
    }
    case Kind::Plane:plane(f,p,u,clock);break;
    case Kind::Heli:helicopter(f.at({0,heldLift(u.kind,u.flex),0}),p,u,clock);break;
    case Kind::Jammer:jammer(f,p,u,clock);break;
    default:break;
    }
    if(world&&carrier(u.kind)){
        const float pitch=std::atan2(-grade.z.y,grade.z.z),roll=std::atan2(-grade.y.x,grade.x.x);
        incline(f,first,{},pitch,roll);
        if(grade.t.y!=0)for(size_t j=first;j<f.out.size();++j)f.out[j].center.y+=grade.t.y;
    }
    if(u.kind==Kind::Tank){
        V3 seat=roofSeat(roofs[p.index],u.turret-u.yaw);
        // The optional original-atlas audition has different sculpted roofs.
        if(!studio)seat=auditionSwivel(p.index,u.turret-u.yaw);
        studioRoof(f,p,grade.point(seat),u.secondaryYaw,u.secondaryPitch,.032f*kick(time-u.secondaryFiredAt,.125f));
    }
}
void vehicleParts(const World& world,const Unit& u,const Pose& pose,Faction faction,uint32_t mark,float time,std::vector<Part>& out){
    Frame f(out,{pose.pos.x,pose.y,pose.pos.z},pose.yaw,int(faction),u.kind);
    vehicleAt(f,Paint(faction,mark,sat(u.mud)),Vehicle(u,pose),time,&world);
}
void unitParts(const Unit& u,Faction faction,uint32_t mark,float time,std::vector<Part>& out){
    Frame f(out,{u.pos.x,u.y,u.pos.z},u.yaw,int(faction),u.kind);
    Paint paint(faction,mark,sat(u.mud));
    if(afx::infantry(u.kind)){squad(f,paint,u,time,gait::actorOffset(u.id));return;}
    vehicleAt(f,paint,Vehicle(u,{u.pos,u.y,u.yaw,u.turret,u.travelPhase,u.cover,u.motion,u.turnBlend,u.secondaryYaw,u.secondaryPitch,u.treadBias,u.discDrive,{},u.steerBias(1.f)}),time,nullptr);
}
void squadParts(const Game& g,const Unit& u,Faction faction,uint32_t mark,float time,std::vector<Part>& append,bool preview){
    const bool support=u.kind==Kind::AntiTank;
    const int count=std::clamp(u.members,0,support?3:5);
    Paint paint(faction,mark,sat(u.mud));const float offset=gait::actorOffset(u.id);
    for(int i=0;i<count;++i){
        const auto member=g.memberPose(u,i);
        if(!preview && !g.presentMemberVisible(0,u,i,member))continue;
        Frame f(append,{member.pos.x,member.y,member.pos.z},member.yaw,int(faction),u.kind);
        const auto& stride=u.squadState.walk.members[i];
        const int identity=stride.identity<0?i:stride.identity;
        soldier(f,paint,SoldierCues(u,i),identity,time,gait::memberOffset(offset,identity),support,member.travelPhase,member.speed,member.cover,&g.world,
                loadAccent(stride.previous.speed,stride.current.speed,member.speed),member.soles.data());
    }
}


namespace {
struct RestKit {
    std::vector<Part> near,far;
    V2 low{},high{};
    std::array<V3,15> contacts{};
    size_t count=0;
};
struct RestLibrary {
    std::array<std::array<std::array<uint8_t,2>,size_t(Faction::Count)>,size_t(Kind::Count)> slots{};
    std::vector<RestKit> kits;
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<MeshRange> ranges;
};
std::atomic<const RestLibrary*> publishedRest{};
RigidPose orientation(const Part& p){
    return RigidPose::hinge({}, {0,1,0},p.yaw).then(RigidPose::hinge({}, {1,0,0},p.pitch)).then(RigidPose::hinge({}, {0,0,1},p.roll));
}
V3 scaledBy(V3 a,V3 b){return {a.x*b.x,a.y*b.y,a.z*b.z};}

void restPieces(const Casualty& c,std::vector<Part>& out){
    Frame f(out,{},0,int(c.faction),c.kind);
    if(const auto* rig=rosterRig(c.kind,c.faction)){
        Paint p(c.faction,0x8c8c8c,0);
        if(afx::infantry(c.kind))fallenSoldier(f,p,c);
        else{
            RigSample s;s.wreck=true;s.time=(c.seed&1)?.673f:1.19f;s.turret=(c.seed&1)?-.32f:.41f;
            fittedVehicle(f,p,*rig,s);
        }
    }else if(c.kind==Kind::Tank && c.faction==Faction::NATO && studioTankRig()){
        const auto& rig=*studioTankRig();
        auto turret=RigidPose::hinge(rig.turretPivot,{0,1,0},c.seed&1?-.32f:.41f);
        for(const auto& m:rig.mounts){
            if(m.frame)continue;
            auto base=m.joint==StudioJoint::Turret||m.joint==StudioJoint::Gun||m.joint==StudioJoint::Aerial?turret:RigidPose{};
            base=base.then(RigidPose::hinge(m.center,{0,1,0},m.yaw));
            base.put(f,m.mesh,m.center,m.size,0x898682,F::Charred);
        }
        studioRoof(f,Paint(c.faction,0,0),turret.point(roofs[0].swivel),c.seed&1?.71f:-.58f,0,0,true);
    }
}

// Build a coarser topology in *posed* game space. UVs stay on their source
// corners; a material seam isn't averaged into a neighbour's paint. The cell
// diagonal is less than one pixel at the switch distance. Eliminate collapsed
// micro-triangles, never replace the uniform with a generic coloured body.
void skinLod(RestLibrary& lib,RestKit& kit,const std::vector<MeshVertex>& vertices,const std::vector<uint32_t>& indices,
             const std::vector<MeshRange>& ranges,V3 centre,float half){
    std::map<uint16_t,std::vector<const Part*>> pages;
    for(const auto& p:kit.near){
        if(p.mesh<uint16_t(S::Count))kit.far.push_back(p); // separate cloth roll / shoulder wrap
        else pages[ranges[p.mesh].importTile].push_back(&p);
    }
    constexpr float cell=.017f;
    for(auto& page:pages){
      MeshRange result=ranges[page.second.front()->mesh];result.first=uint32_t(indices.size()+lib.indices.size());result.count=0;
      for(const Part* part:page.second){
        const Part& p=*part;const auto r=ranges[p.mesh];
        auto begin=indices.begin()+r.first,end=begin+r.count;
        const auto bounds=std::minmax_element(begin,end);const uint32_t first=*bounds.first,last=*bounds.second;
        const auto pose=orientation(p);
        std::vector<MeshVertex> points(last-first+1);
        struct Cell {V3 sum{};unsigned count=0;};
        std::map<std::array<int,3>,Cell> cells;
        std::vector<Cell*> cluster(points.size());
        for(uint32_t i=first;i<=last;++i){
            auto v=vertices[i];v.pos=p.center+pose.dir(scaledBy(v.pos,p.half));
            v.normal=norm(pose.dir({v.normal.x/p.half.x,v.normal.y/p.half.y,v.normal.z/p.half.z}));
            points[i-first]=v;
            auto& bin=cells[{int(std::floor(v.pos.x/cell)),int(std::floor(v.pos.y/cell)),int(std::floor(v.pos.z/cell))}];
            bin.sum=bin.sum+v.pos;++bin.count;cluster[i-first]=&bin;
        }
        for(auto& entry:cells)entry.second.sum=entry.second.sum*(1.f/entry.second.count);
        for(size_t i=0;i<points.size();++i)points[i].pos=(cluster[i]->sum-centre)*(1.f/half);
        std::vector<uint32_t> used(points.size(),UINT32_MAX);
        for(auto t=begin;t!=end;t+=3){
            uint32_t id[3]={t[0]-first,t[1]-first,t[2]-first};
            const auto& a=points[id[0]];const auto& b=points[id[1]];const auto& c=points[id[2]];
            if(dot(cross(b.pos-a.pos,c.pos-a.pos),a.normal+b.normal+c.normal)<=1.e-10f)continue;
            for(uint32_t n:id){
                auto& dest=used[n];if(dest==UINT32_MAX){dest=uint32_t(vertices.size()+lib.vertices.size());lib.vertices.push_back(points[n]);}
                lib.indices.push_back(dest);
            }
            result.count+=3;
        }
      }
      const uint16_t mesh=uint16_t(ranges.size()+lib.ranges.size());lib.ranges.push_back(result);
      kit.far.push_back({centre,{half,half,half},0,0,0,figure::Whole,mesh,F::Cloth});
    }
}

void measureRest(RestLibrary& lib,RestKit& kit,bool figure,const std::vector<MeshVertex>& vertices,
                 const std::vector<uint32_t>& indices,const std::vector<MeshRange>& ranges){
    std::vector<V3> points;
    for(const Part& p:kit.near){
        const auto r=ranges[p.mesh];const auto basis=orientation(p);
        const auto span=std::minmax_element(indices.begin()+r.first,indices.begin()+r.first+r.count);
        for(uint32_t j=*span.first;j<=*span.second;++j)points.push_back(p.center+basis.dir(scaledBy(vertices[j].pos,p.half)));
    }
    V3 lo=points.front(),hi=lo;
    for(auto q:points){lo={std::min(lo.x,q.x),std::min(lo.y,q.y),std::min(lo.z,q.z)};hi={std::max(hi.x,q.x),std::max(hi.y,q.y),std::max(hi.z,q.z)};}
    kit.low=xz(lo);kit.high=xz(hi);
    for(auto& p:kit.near)p.center.y-=lo.y;
    std::array<V3,15> lower;for(auto& p:lower)p.y=1.e5f;
    for(V3 p:points){
        const int col=std::min(2,int(3*(p.x-lo.x)/(hi.x-lo.x))),row=std::min(4,int(5*(p.z-lo.z)/(hi.z-lo.z)));
        p.y-=lo.y;auto& support=lower[col+3*row];if(p.y<support.y)support=p;
    }
    for(auto p:lower)if(p.y<1.e5f)kit.contacts[kit.count++]=p;
    if(figure){V3 extent=hi-lo,centre=(hi+lo)*.5f;centre.y-=lo.y;
        skinLod(lib,kit,vertices,indices,ranges,centre,.5f*std::max({extent.x,extent.y,extent.z}));}
}
RestLibrary makeRests(const std::vector<MeshVertex>& v,const std::vector<uint32_t>& i,const std::vector<MeshRange>& r){
    RestLibrary lib;
    struct Key {const RosterRig* rig;Kind role;Faction clothing;unsigned side;};
    std::vector<Key> keys;
    // An AT and rifle casualty use the same unarmed artist's uniform. Reuse
    // their frozen bones *and* their far range; don't solve per casualty.
    for(size_t k=0;k<size_t(Kind::Count);++k)for(size_t f=0;f<size_t(Faction::Count);++f)for(unsigned side=0;side<2;++side){
        auto kind=Kind(k);auto faction=Faction(f);
        auto& slot=lib.slots[k][f][side];
        bool figure=afx::infantry(kind);Key key{rosterRig(kind,faction),figure?Kind::Rifle:kind,figure?faction:Faction::NATO,side};
        auto same=std::find_if(keys.begin(),keys.end(),[&](const Key& j){return key.rig==j.rig&&key.role==j.role&&key.clothing==j.clothing&&key.side==j.side;});
        if(same!=keys.end()){slot=uint8_t(same-keys.begin());continue;}keys.push_back(key);
        Casualty c;c.kind=kind;c.faction=faction;c.seed=side;
        slot=uint8_t(lib.kits.size());auto& kit=lib.kits.emplace_back();restPieces(c,kit.near);
        if(!kit.near.empty())measureRest(lib,kit,figure,v,i,r);
    }
    return lib;
}
RigidPose restingBed(const Frame& f,const RestKit& kit,const World& world){
    // Keep the casualty's actual support layer. Sampling the highest column
    // would put a body *under* a bridge on its deck; sampling just ground
    // would pull a roof casualty through the building. At a deck edge let the
    // rigid wreck overhang unsupported space, not tilt towards the basement.
    const bool deck=f.p.y>world.ground(xz(f.p))+.27f;
    auto bed=[&](float x,float z){V3 q=f.world({x,0,z});
        return deck?afx::supportBelow(world,q+V3{0,.015f,0})-f.p.y:figureSupportHeight(world,xz(q))-f.p.y;};
    auto grade=contactPlane(kit.low,kit.high,[&](float x,float z){float h=bed(x,z);return deck&&std::abs(h)>.25f?0.f:h;});
    float lift=-1.e5f;
    for(size_t i=0;i<kit.count;++i){V3 q=grade.dir(kit.contacts[i]);float h=bed(q.x,q.z);
        if(!deck||std::abs(h)<=.25f)lift=std::max(lift,h-q.y);}
    grade.t.y=lift> -1.e4f?lift:0;
    return grade;
}
} // namespace

void bakeRestingRoster(std::vector<MeshVertex>& v,std::vector<uint32_t>& i,std::vector<MeshRange>& r){
    if(!rosterRig(Kind::Rifle,Faction::NATO))return;
    static const RestLibrary lib=makeRests(v,i,r);
    v.insert(v.end(),lib.vertices.begin(),lib.vertices.end());i.insert(i.end(),lib.indices.begin(),lib.indices.end());
    r.insert(r.end(),lib.ranges.begin(),lib.ranges.end());publishedRest.store(&lib,std::memory_order_release);
}

namespace afx {
void departingMember(const Game& g,const Casualty& c,const MemberPose& member,float time,std::vector<Part>& out){
    const auto& loss=c.loss;
    Frame f(out,{member.pos.x,member.y,member.pos.z},member.yaw,int(c.faction),c.kind);
    const auto mark=teamColor(loss.owner,g.players[loss.owner].team,g.players[0].team);
    soldier(f,Paint(c.faction,mark,sat(loss.mud)),SoldierCues{c.kind,loss.actor,loss.weapon,loss.radio,loss.mud,loss.firedAt,loss.reloadAt,loss.throwAt},
            loss.member,time,gait::memberOffset(gait::actorOffset(loss.actor),loss.member),c.kind==Kind::AntiTank,member.travelPhase,member.speed,member.cover,&g.world,
            loadAccent(loss.previous.speed,loss.current.speed,member.speed),member.soles.data());
}
bool sourceRemnant(const Casualty& c,V3 at,float pitch,float bank,float time,bool inbound,std::vector<Part>& out,float unitsPerPixel,const World* bed){
    Frame f(out,at,c.yaw,int(c.faction),c.kind);const size_t first=out.size();
    if(inbound){
        auto* rig=rosterRig(c.kind,c.faction);if(!rig)return false;
        RigSample s;s.time=time;fittedVehicle(f,Paint(c.faction,0x8c8c8c,0),*rig,s);
    }else{
        auto* lib=publishedRest.load(std::memory_order_acquire);if(!lib)return false;
        const auto& kit=lib->kits[lib->slots[size_t(c.kind)][size_t(c.faction)][c.seed&1]];
        if(kit.near.empty())return false;
        if(bed){
            auto grade=restingBed(f,kit,*bed);f.p.y+=grade.t.y;
            pitch=std::atan2(-grade.z.y,grade.z.z);bank=std::atan2(-grade.y.x,grade.x.x);
        }
        const auto& parts=unitsPerPixel>.031f&&!kit.far.empty()?kit.far:kit.near;
        for(const auto& p:parts){Part& b=out.emplace_back(p);b.center=f.world(p.center);b.yaw+=f.yaw;}
        if(afx::infantry(c.kind)){
            const auto dye=figure::colors(liveries[int(c.faction)],c.seed,c.loss.mud);
            // Cloth rolls and shoulder wraps are separate fixed-color props.
            for(size_t i=first;i<out.size();++i)if(out[i].mesh>=uint16_t(S::Count)){
                const auto channel=out[i].color;
                out[i].color=dye[channel];
                if(channel==figure::Portrait)figure::fitHead(out[i]);
            }
        }
    }
    incline(f,first,{},pitch,bank);return true;
}
} // namespace afx
} // namespace vf
