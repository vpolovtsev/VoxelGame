#pragma once
#include "core.hpp"

namespace vf {
// Fixed-tick soles in world coordinates. The phase advances by distance walked,
// not elapsed time, so pausing or losing a station cannot slide planted feet.
struct MemberPose {
    V2 pos{};
    float y=0, yaw=0, travelPhase=0, speed=0, cover=0;
};
namespace gait {
// Physical distance per full gait cycle and phase offsets used by both the
// fitted soles and fixed-tick heel strikes (identity survives station loss).
inline float actorOffset(Id id){return float((id*2654435761u)>>22)*(.919f/1024.f);}
inline float memberOffset(float actor,int identity){return actor+identity*.397f;}
inline float stride(int identity,bool loaded){
    constexpr float distances[]={.754f,.712f,.775f,.736f,.793f};
    return distances[identity]*(loaded?.89f:1.f);
}
inline float stance(bool loaded){return loaded?.62f:.55f;}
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
