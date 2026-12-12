#pragma once
#include "aftermath_surface.hpp"
#include "squad_state.hpp"

namespace vf {
#include "../assets/shaders/pulse_timing.hlsli"
struct Unit;
// Shared presentation key. A person's finishes follow the wearer, not
// the formation station, and survive the handover to a resting pose.
inline uint32_t cueSeed(Id id,unsigned frame){return (id*2654435761u)^(frame*2246822519u);}
// Release-time presentation only. The optional ground sampler follows the
// drawn chassis grade. Neither the fitted nor the canonical socket aims a ray.
V3 tankDischargeSocket(const Unit&,Faction,const World* ground=nullptr);
V3 airDischargeSocket(const Unit&,Faction,bool wing);
// A removed member can still be mid-stride in the displayed interval, even
// when its entire squad has retired. Keep only the live figure's draw inputs.
struct LossStride {
    MemberPose previous{},current{};
    V2 previousAnchor{};
    Id actor=0;
    int member=-1,owner=0,weapon=0,radio=0;
    float mud=0,firedAt=-100,reloadAt=-100,throwAt=-100;
};
// Presentation-only remains. There is deliberately no selectable/targetable ID,
// controller, sight, hit volume or inventory attached to a casualty.
struct Casualty {
    Kind kind{};
    Faction faction{};
    V3 previous{}, pos{}, velocity{};
    float yaw=0, previousBank=0, bank=0;
    uint32_t seed=0;
    bool landed=false,touchedDown=false;
    float arrival=1; // fraction of this display tick spent travelling to pos
    bool inbound=false; // unspent drone until arrival, then the broken airframe
    bool watchAnchor=false; V2 lossAnchor{}; // sight boundary of an enemy member's loss
    LossStride loss{}; // active only in the loss tick; arrival then denotes live -> prone
};
inline constexpr size_t CasualtyLimit=144;
inline V2 formationSlot(Kind kind,int count,int i){
    constexpr V2 line[]={{.02f,.37f},{-.34f,.08f},{.41f,.026f},{-.62f,-.40f},{.55f,-.43f}};
    constexpr V2 pod[]={{0,.32f},{-.46f,-.22f},{.48f,-.24f}};
    return count==1?V2{}:kind==Kind::AntiTank?pod[i]:line[i];
}
namespace afx {
inline MemberPose memberAt(const MemberPose& a,const MemberPose& b,float t){
    MemberPose p{a.pos+(b.pos-a.pos)*t,a.y+(b.y-a.y)*t,a.yaw+t*std::remainder(b.yaw-a.yaw,2*Pi),
                 a.travelPhase+(b.travelPhase-a.travelPhase)*t,a.speed+(b.speed-a.speed)*t,a.cover+(b.cover-a.cover)*t};
    for(int k=0;k<2;++k)p.soles[k]=p.travelPhase>=b.soles[k].travel?b.soles[k]:a.soles[k];
    return p;
}
constexpr bool drone(Kind k){return k==Kind::FPV||k==Kind::Loiter;}
constexpr bool infantry(Kind k){return k==Kind::Rifle||k==Kind::AntiTank;}
constexpr float duration(FxKind k){
    switch(k){
    case FxKind::Casing:return 1.18f;
    case FxKind::Fuel:return 5.2f;
    case FxKind::Pressure:return .64f;
    case FxKind::Slipstream:case FxKind::RotorWash:return 1.15f;
    case FxKind::Exhaust:return .48f;
    case FxKind::Burst:return .20f;
    case FxKind::RoofPulse:return BurstLife; // one actual fixed-tick release, never a scheduled volley
    default:return 0;
    }
}
}
} // namespace vf
