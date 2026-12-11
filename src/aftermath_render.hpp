#pragma once
#include "front.hpp"
#include "unit_shapes.hpp"
#include "aftermath_state.hpp"

namespace vf {
namespace afx {
inline bool sourceVisible(const Game& g,const FxSource& s){
    if(!s.actor)return true;
    if(!s.witnessed||!g.visibleTo(0,s.release))return false;
    auto* u=g.unit(s.actor);
    if(!u)return true;
    if(!g.presentVisible(0,*u,g.pose(*u)))return false;
    if(s.member>=0)for(int i=0;i<u->members;++i)if(u->squadState.walk.identity(i)==s.member)
        return g.presentMemberVisible(0,*u,i,g.memberPose(*u,i));
    return true; // detached release from a figure that has since fallen
}
// Returns false only in the original FGA1 art audition (no source bindings).
bool sourceRemnant(const Casualty&,V3 pos,float pitch,float bank,float time,bool inbound,std::vector<Part>&,
                   float unitsPerPixel=0,const World* settledBed=nullptr);
void departingMember(const Game&,const Casualty&,const MemberPose&,float time,std::vector<Part>&);
using Shape=art::Shape;
// Miniatures share the production atlas, shadow caster and terrain depth. This
// is a stripped-down damaged assembly, not the many moving parts of a live unit.
struct RemnantFrame {
    std::vector<Part>& dst;V3 root;float yaw,s,c,bank,sb,cb,dive,sd,cd;
    RemnantFrame(std::vector<Part>& out,V3 p,float heading,float list,float pitch=0):dst(out),root(p),yaw(heading),s(std::sin(yaw)),c(std::cos(yaw)),bank(list),sb(std::sin(list)),cb(std::cos(list)),dive(pitch),sd(std::sin(pitch)),cd(std::cos(pitch)){}
    void put(Shape sh,V3 offset,V3 size,uint32_t ink,Finish finish=Finish::Metal,float turn=0,float pitch=0,float roll=0)const {
        float x=cb*offset.x-sb*offset.y,y=sb*offset.x+cb*offset.y;
        float z=sd*y+cd*offset.z;
        V3 p=root+V3{c*x+s*z,cd*y-sd*offset.z,-s*x+c*z};
        dst.push_back({p,size*.5f,yaw+turn,dive+pitch,bank+roll,ink,uint16_t(sh),finish});
    }
    void seam(Shape sh,V3 a,V3 b,float w,float d,uint32_t ink,Finish f)const{
        auto v=b-a;float flat=len(xz(v));put(sh,(a+b)*.5f,{w,d,len(v)},ink,f,std::atan2(v.x,v.z),-std::atan2(v.y,flat));
    }
};
inline void bodyParts(const RemnantFrame& f,const Casualty& c,bool distant){
    using S=Shape;constexpr uint32_t uniforms[]={0x6b705a,0x5a6c58,0x75745c,0x8a785c};
    constexpr S helmets[]={S::Helmet,S::HelmetB,S::HelmetC,S::HelmetD};
    const uint32_t cloth=uniforms[int(c.faction)],vest=0x525548,boot=0x363933;
    float s=(c.seed&1)?1.f:-1.f,bend=.8f+.2f*((c.seed>>8)&3);
    // Side/prone rest: the far knee folds toward the hip, the near boot
    // extends behind it; one forearm crosses the sling, one rests by the head.
    f.put(S::Body,{0,.094f,.105f},{.186f,.236f,.132f},cloth,Finish::Cloth,0,1.47f,s*.24f);
    if(!distant){
        f.put(S::Jerkin,{s*.012f,.136f,.11f},{.173f,.178f,.085f},vest,Finish::Cloth,0,1.53f);
        f.put(S::Pack,{s*.012f,.182f,.104f},{.119f,.151f,.079f},cloth,Finish::Cloth,0,1.54f);
        f.put(S::Pack,{0,.070f,-.021f},{.151f,.105f,.11f},vest,Finish::Cloth,0,1.56f);
        f.put(S::Head,{-s*.019f,.084f,.246f},{.10f,.107f,.092f},0x947f69,Finish::Skin,s*.58f,1.3f);
    }
    f.put(helmets[int(c.faction)],{-s*.021f,.102f,.273f},{.138f,.087f,.143f},vest,Finish::Cloth,s*.57f,1.24f);
    for(float side:{-1.f,1.f}){
        bool bent=side==s;
        V3 hip{side*.043f,.069f,-.04f},knee{side*(bent?.143f*bend:.06f),.054f,bent?-.115f:-.174f};
        V3 ankle{side*(bent?.225f*bend:.072f),.039f,bent?-.026f:-.301f};
        if(distant&&!bent)f.seam(S::Trouser,hip,ankle,.079f,.078f,cloth,Finish::Cloth);
        else{f.seam(S::Trouser,hip,knee,.083f,.084f,cloth,Finish::Cloth);f.seam(S::Trouser,knee,ankle,.067f,.071f,cloth,Finish::Cloth);}
        if(!distant)f.put(S::Boot,ankle+V3{side*.024f,-.006f,-.02f},{.072f,.061f,.116f},boot,Finish::Rubber,bent?side*1.2f:side*.48f);
        V3 shoulder{side*.074f,.108f,.173f},elbow{side*(bent?.155f:.139f),.057f,bent?.124f:.231f};
        V3 hand{side*(bent?.142f:.073f),.043f,bent?.038f:.276f};
        if(distant)f.seam(S::Sleeve,shoulder,hand,.067f,.067f,cloth,Finish::Cloth);
        else{
            f.seam(S::Sleeve,shoulder,elbow,.071f,.073f,cloth,Finish::Cloth);f.seam(S::Sleeve,elbow,hand,.058f,.056f,cloth,Finish::Cloth);
            f.put(S::Glove,hand,{.046f,.039f,.058f},boot,Finish::Cloth);
        }
    }
}
inline void airframe(const RemnantFrame& f,Kind k,bool burned){
    using S=Shape;const uint32_t panel=burned?0x5c5247:0x757f69,soot=burned?0x313538:0x464f4b;
    if(k==Kind::FPV){
        f.put(S::Pack,{0,.067f,0},{.174f,.115f,.242f},panel,Finish::Cloth);
        for(float x:{-1.f,1.f})for(float z:{-1.f,1.f}){
            bool snapped=burned&&x<0&&z>0;V3 motor{x*(snapped?.11f:.182f),snapped?.038f:.082f,z*.152f};
            f.seam(S::Boom,{x*.036f,.057f,z*.039f},motor,.043f,.039f,soot,Finish::Metal);
            if(!snapped)f.put(S::Blade,motor,{.047f,.020f,.193f},panel,Finish::Blade,x*z*.74f);
        }
    }else{
        bool scout=k==Kind::Recon;
        f.put(S::Pod,{0,.081f,.038f},{.159f,.15f,.54f},soot);
        f.put(scout?S::Glider:S::Crank,{-.045f,.113f,-.031f},{scout?1.02f:.87f,.065f,scout?.22f:.44f},panel,Finish::Metal,burned?-.12f:0,0,burned?.11f:0);
        if(scout){f.put(S::Boom,{.099f,.084f,-.244f},{.046f,.059f,.405f},soot);f.put(S::Tailplane,{.03f,.097f,-.399f},{.38f,.037f,.159f},panel);}
        else f.put(S::Tailfin,{-.39f,.131f,-.192f},{.041f,.10f,.151f},soot,Finish::Metal,0,.12f,.19f);
    }
}
inline void hullParts(const RemnantFrame& f,const Casualty& c){
    using S=Shape;constexpr uint32_t scale=0x534b43,charcoal=0x313437,oxidized=0x705b48,ash=0x827b6c,edge=0x444c4e;
    auto family=[&](S sh){return art::family(sh,c.faction);};
    switch(c.kind){
    case Kind::Tank:case Kind::Artillery:{
        bool high=c.kind==Kind::Artillery;
        // Spalled flanks, one thrown track, sunk roadwheels, open hatch.
        f.put(family(S::HullA),{0,.263f,0},{.99f,.329f,high?2.03f:1.92f},scale,Finish::Metal,0,.025f,-.074f);
        for(float s:{-1.f,1.f})f.put(S::Track,{s*.443f,.154f,s*.031f},{.194f,.274f,1.64f},charcoal,Finish::Rubber,.04f*s,0,.04f*s);
        f.put(S::TrackRail,{-.574f,.069f,.103f},{.188f,.086f,1.32f},edge,Finish::Metal,-.22f);
        float z=high?-.223f:.126f,turn=high?-.16f:.31f;
        f.put(family(high?S::HouseA:S::TurretA),{-.037f,high?.554f:.476f,z},{.792f,high?.349f:.198f,high?1.08f:.98f},oxidized,Finish::Metal,turn,.082f,-.16f);
        f.seam(S::Tube,{-.011f,.514f,z+.25f},{high?-.25f:.33f,high?.674f:.281f,high?1.46f:1.17f},.091f,.092f,edge,Finish::Metal);
        f.put(S::Hatch,{-.148f,high?.741f:.631f,z-.117f},{.198f,.046f,.209f},ash,Finish::Metal,turn,-.86f);
        break;
    }
    case Kind::Plane:
        f.put(family(S::JetA),{0,.161f,.02f},{.382f,.25f,2.45f},scale,Finish::Metal,0,.067f,.23f);
        f.put(family(S::WingA),{-.16f,.105f,-.16f},{1.97f,.076f,.99f},edge,Finish::Metal,-.079f,.024f,.068f);
        f.put(S::CanopyBow,{.034f,.301f,.44f},{.224f,.159f,.072f},ash,Finish::Metal,-.07f,.27f);
        f.put(S::Fin,{.153f,.263f,-.76f},{.073f,.36f,.61f},oxidized,Finish::Metal,0,.07f,-.73f);
        f.put(S::Nozzle,{-.079f,.118f,-1.201f},{.217f,.181f,.241f},charcoal,Finish::Metal,Pi+.25f);
        break;
    case Kind::Heli:
        f.put(family(S::HeliA),{0,.205f,.18f},{.43f,.346f,1.32f},scale,Finish::Metal,0,.10f,-.42f);
        f.put(S::TandemGlass,{.047f,.272f,.447f},{.294f,.171f,.557f},charcoal,Finish::Metal,0,.115f,-.41f);
        f.put(S::Boom,{-.079f,.154f,-.738f},{.205f,.168f,1.08f},oxidized,Finish::Metal,.176f,-.074f);
        f.put(S::Tailfin,{-.169f,.23f,-1.177f},{.082f,.32f,.248f},edge,Finish::Metal,.17f,-.27f,.65f);
        f.put(S::Hatch,{.069f,.395f,-.035f},{.165f,.082f,.17f},ash,Finish::Metal,0,.15f,-.34f);
        f.seam(S::Blade,{.069f,.398f,-.036f},{1.012f,.071f,.288f},.126f,.042f,edge,Finish::Blade);
        f.seam(S::Blade,{.069f,.398f,-.036f},{-.54f,.08f,.618f},.143f,.043f,scale,Finish::Blade);
        break;
    case Kind::Jammer:
        f.put(S::Carrier,{0,.186f,0},{.75f,.276f,1.64f},charcoal);
        f.put(S::Cab,{-.037f,.428f,.459f},{.638f,.423f,.609f},scale,Finish::Metal,0,.067f,-.16f);
        f.put(S::Shelter,{.041f,.377f,-.297f},{.662f,.393f,.84f},oxidized,Finish::Metal,0,-.046f,.162f);
        f.seam(S::Mast,{.092f,.586f,-.273f},{.56f,.149f,-.574f},.061f,.061f,edge,Finish::Metal);
        f.put(S::Dish,{.542f,.179f,-.547f},{.518f,.138f,.51f},ash,Finish::Metal,.33f,.53f,.53f);
        for(float s:{-1.f,1.f})for(float z:{-.52f,.51f})f.put(S::Wheel,{s*.311f,.13f,z},{.142f,.261f,.261f},charcoal,Finish::Rubber);
        break;
    case Kind::Recon:case Kind::Loiter:case Kind::FPV:airframe(f,c.kind,true);break;
    default:break;
    }
}
} // namespace afx

template<class Covers>void appendAftermathParts(const Game& g,float t,std::vector<Part>& out,Covers covers,float unitsPerPixel=0){
    const float blend=sat(1+(t-g.time)/SimulationStep);
    for(const auto& c:g.casualties){
        if(c.loss.member>=0){
            const auto& loss=c.loss;
            const float fraction=std::min(c.arrival,blend);
            const auto member=afx::memberAt(loss.previous,loss.current,fraction);
            if(c.watchAnchor&&(!g.visibleTo(0,loss.previousAnchor)||!g.visibleTo(0,c.lossAnchor)||
               !g.visibleTo(0,loss.previous.pos)||!g.visibleTo(0,loss.current.pos)||!g.visibleTo(0,member.pos)||
               !g.visibleTo(0,loss.previousAnchor+(c.lossAnchor-loss.previousAnchor)*fraction)))continue;
            if(blend<c.arrival){
                if(covers({member.pos.x,member.y,member.pos.z}))afx::departingMember(g,c,member,t,out);
                continue;
            }
        }
        float travel=c.arrival>0?sat(blend/c.arrival):1.f;
        V3 d=c.pos-c.previous,p=c.previous+d*travel;
        if(!covers(p)||!g.visibleTo(0,xz(c.pos))||!g.visibleTo(0,xz(p))||
           (c.watchAnchor&&!g.visibleTo(0,c.lossAnchor)))continue;
        if(c.inbound&&blend<c.arrival){
            const float pitch=-std::atan2(d.y,len(xz(d)));
            if(!afx::sourceRemnant(c,p,pitch,.14f,t,true,out))
                afx::airframe({out,p,c.yaw,.14f,pitch},c.kind,false);
            continue;
        }
        const float bank=c.previousBank+(c.bank-c.previousBank)*(c.landed?travel:blend);
        const bool supported=c.landed&&(travel>=1||dot(d,d)==0);
        if(afx::sourceRemnant(c,p,0,bank,t,false,out,unitsPerPixel,supported?&g.world:nullptr))continue;
        afx::RemnantFrame f(out,p,c.yaw,bank);
        if(afx::infantry(c.kind))afx::bodyParts(f,c,unitsPerPixel>.031f);else afx::hullParts(f,c);
    }
    // These two fire events replace their actor with a body in flight, never a
    // yellow gun tracer. Both current and interpolated positions require sight.
    for(const Shot& shot:g.shots)if(afx::drone(shot.source)){
        auto d=shot.pos-shot.prev,p=shot.prev+d*blend;
        if(!covers(p)||!g.visibleTo(0,xz(shot.pos))||!g.visibleTo(0,xz(p)))continue;
        Casualty token;token.kind=shot.source;token.faction=g.players[shot.owner].faction;
        token.yaw=std::atan2(d.x,d.z);const float pitch=-std::atan2(d.y,len(xz(d)));
        if(!afx::sourceRemnant(token,p,pitch,.14f,t,true,out))
            afx::airframe({out,p,token.yaw,.14f,pitch},shot.source,false);
    }
}
} // namespace vf
