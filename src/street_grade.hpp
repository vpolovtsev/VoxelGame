#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vf {
// Positive cut below the intact street grade, in scene units. Measure inward
// from the asphalt/kerb seam, not from the outside of the sidewalk. The caller
// supplies station on this side of the lane and protects intersections/aprons.
inline float streetDepression(float distanceInsidePavedEdge,float distanceAlongLane) {
    const float d=distanceInsidePavedEdge;
    if(d<=.035f || d>=.775f)return 0.f;
    auto ease=[](float t){t=std::clamp(t,0.f,1.f);return t*t*(3.f-2.f*t);};
    // Settled runs have a level invert and feather out for several wheelbases.
    // Stagger their centres and lengths without a seam between drainage bays.
    int bay=int(std::floor(distanceAlongLane*(1.f/16.f)+.5f));
    uint32_t h=uint32_t(bay)*2654435761u;
    float station=distanceAlongLane-bay*16.f-(int(h>>24)-128)*(1.f/128.f);
    float reach=5.f+float((h>>16)&255u)*(1.f/255.f);
    float sag=ease((reach-std::abs(station))*.30f);
    return .048f*sag*ease((d-.035f)*(1.f/.24f))*ease((.775f-d)*(1.f/.35f));
}
} // namespace vf
