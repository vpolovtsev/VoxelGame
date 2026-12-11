#pragma once
#include "game.hpp"

namespace vf {
// The swivel follows the supported turret roof; the barrel has its own world bearing.
// Rest geometry is shared with simulation, independent of render detail or asset loading.
V3 tankSecondaryPivot(const Pose&,Faction,const World&);
float tankSecondaryReach(Faction);
inline V3 tankSecondaryAxis(float yaw,float pitch) {
    const float c=std::cos(pitch);
    return {c*std::sin(yaw),std::sin(pitch),c*std::cos(yaw)};
}
inline V3 tankSecondaryMuzzle(V3 pivot,float yaw,float pitch,Faction family) {
    return pivot+tankSecondaryAxis(yaw,pitch)*tankSecondaryReach(family);
}
inline V3 tankSecondaryMuzzle(const Pose& at,Faction family,const World& world) {
    return tankSecondaryMuzzle(tankSecondaryPivot(at,family,world),at.secondaryYaw,at.secondaryPitch,family);
}
} // namespace vf
