#pragma once
#include "core.hpp"

namespace vf {
// Fixed-tick soles in world coordinates. The phase advances by distance walked,
// not elapsed time, so pausing or losing a station cannot slide planted feet.
struct SolePlant {V2 root{};float yaw=0,travel=-1;};
struct MemberPose {
    V2 pos{};
    float y=0, yaw=0, travelPhase=0, speed=0, cover=0;
    std::array<SolePlant,2> soles{};
};
namespace gait {
// Physical distance per full gait cycle and phase offsets used by both the
// fitted soles and fixed-tick heel strikes (identity survives station loss).
inline float actorOffset(Id id){return float((id*2654435761u)>>22)*(.919f/1024.f);}
inline float memberOffset(float actor,int identity){
    // Seed the first weight-bearing leg, not an arbitrary instant with a
    // heel about to land. Every wearer needs room for a real first swing.
    // Keep the half-step order and variation for both the feet and marks.
    const float raw=actor+identity*.397f,beat=.5f*int(raw*2);
    return beat+.125f+.46f*(raw-beat);
}
inline float stride(int identity,bool loaded){
    constexpr float distances[]={.754f,.712f,.775f,.736f,.793f};
    return distances[identity]*(loaded?.89f:1.f);
}
inline float stance(bool loaded){return loaded?.62f:.55f;}
// Crossings are (start,end]. Use double for the floor at long distances.
// A contact's frame survives even on ground that takes no imprint.
template<class Visit>
inline void eachHeel(Id actor,Kind kind,int identity,const MemberPose& a,const MemberPose& b,Visit visit){
    if(b.travelPhase<=a.travelPhase||(a.pos.x==b.pos.x&&a.pos.z==b.pos.z))return;
    const bool loaded=kind==Kind::AntiTank&&identity==0;
    const float period=stride(identity,loaded),seed=memberOffset(actorOffset(actor),identity);
    const double first=2*(double(a.travelPhase)/period+seed),last=2*(double(b.travelPhase)/period+seed);
    for(int beat=int(std::floor(first))+1;beat<=last;++beat){
        const float t=float((beat-first)/(last-first));
        visit(beat%2?0:1,t,SolePlant{a.pos+(b.pos-a.pos)*t,a.yaw+t*std::remainder(b.yaw-a.yaw,2*Pi),
              a.travelPhase+t*(b.travelPhase-a.travelPhase)},.5f*period*stance(loaded));
    }
}
}
struct MemberWalk {
    MemberPose previous{},current{};
    V3 shelter{};
    unsigned pauseEnd=0, nextPause=0;
    int8_t identity=-1; // original figure; living stations compact when one falls
};
struct SquadWalk {
    static constexpr int Capacity=5;
    std::array<MemberWalk,Capacity> members{};
    V2 anchor{};
    Kind kind=Kind::Count;
    int count=0;
    float spread=0;
    int8_t identity(int slot)const{return members[slot].identity>=0?members[slot].identity:int8_t(slot);}
};
// Counts are squad volleys and game tokens, not individual weapon specifications.
struct SquadState {
    static constexpr int Magazine = 4;
    static constexpr float ReloadTime = 1.6f, Windup = .5f, ThrowPoseTime = .9f;
    int volleys = Magazine, grenadeStock = 2;
    Id windingAt = 0;
    float nextThrow = 0;
    V3 coverCell{};       // Center of a live solid voxel, not a building reservation.
    V2 pauseGoal{};
    float pauseUntil = 0, nextPause = 0;
    SquadWalk walk{};
};

struct GameGrenade {
    V3 pos{}, previous{};
    int owner = 0;
    float age = 0;
    V3 origin{}, destination{}; // Frozen on release. No target handle or tracking.
    V3 handOffset{}; // Presentation only: converge from the witnessed hand to the existing game arc.
};
} // namespace vf
