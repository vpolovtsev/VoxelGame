#pragma once
#include "game.hpp"

namespace vf::freight {
inline float ease(float a,float b,float t){float u=sat((t-a)/(b-a));return u*u*(3-2*u);}
inline constexpr float BayStandoff=4.8f;
inline constexpr float SidingDistance=1.97f, SidingStart=.79f;
inline float sidingOffset(float progress){return SidingDistance*(1-ease(SidingStart,1,progress));}
inline float raised(float countdown){return ease(.035f,.53f,countdown);}
inline V3 hoist(V3 pickup,V3 seat,float progress){
    V3 high=pickup+V3{0,2.30f*ease(.15f,.35f,progress),0};
    V3 over=seat+V3{0,1.67f,0};
    V3 moving=high+(over-high)*ease(.34f,.62f,progress);
    return moving+(seat-moving)*ease(.62f,.76f,progress);
}
struct Volume {
    V3 center,across,up,along,half;
    // Return first segment fraction, or >1 if the shot misses. Covered freight must never beat a wall hit.
    float intersect(V3 start,V3 delta) const {
        auto local=[&](V3 p){return V3{dot(p,across)/half.x,dot(p,up)/half.y,dot(p,along)/half.z};};
        V3 o=local(start-center),d=local(delta);
        float cc=dot(o,o)-1.f,aa=dot(d,d),bb=dot(o,d);
        if(cc<=0)return 0;
        if(aa<=1.e-8f||bb>=0)return 2;
        float disc=bb*bb-aa*cc;
        return disc<0?2:cc/(-bb+std::sqrt(disc));
    }
};
// The destructible object is the freight and its current carrier, not the empty return vehicle.
// Phase clocks and positions can be sampled at physics time or at interpolated display time.
inline Volume volume(const Game& g,V2 cargo,float progress){
    const auto phase=g.orbit.phase;
    V2 axis=norm(g.map.launchPad-g.map.satelliteWorks),side{axis.z,-axis.x};
    V3 along{axis.x,0,axis.z},across{side.x,0,side.z},up{0,1,0};
    auto ground=[&](V2 at){return V3{at.x,g.world.ground(at),at.z};};
    if(phase<LaunchPhase::Loading)return {ground(cargo)+up*.77f,across,up,along,{.74f,.71f,1.32f}};
    float rise=phase==LaunchPhase::Countdown?raised(progress):0;
    float pitch=.105f+(Pi*.5f-.105f)*rise,cs=std::cos(pitch),sn=std::sin(pitch);
    V3 spine=along*cs+up*sn,normal=up*cs-along*sn;
    V2 launcher=phase==LaunchPhase::Loading?cargo+side*sidingOffset(progress):cargo;
    V3 foot=ground(launcher)+up*(1.59f-.68f*rise)-along*(1.43f*(1-rise));
    if(phase==LaunchPhase::Loading && progress<.76f){
        auto p=hoist(ground(cargo)+up*1.07f-along*.22f,foot+spine*3.47f,progress);
        return {p,across,up,along,{.74f,.55f,.68f}};
    }
    return {foot+spine*2.14f,across,normal,spine,{.57f,.57f,2.2f}};
}
inline Volume current(const Game& g){return volume(g,g.orbit.cargo,g.orbit.duration>0?sat(g.orbit.elapsed/g.orbit.duration):0.f);}
struct Sample { V2 cargo; float progress; };
inline Sample sample(const Game& g,float time){
    const auto& o=g.orbit;float lag=std::clamp(g.time-time,0.f,SimulationStep);
    bool running=o.phase==LaunchPhase::Ascent || (o.duration>0 && !o.laneBlocked && o.owner>=0 && spaceportTeam(g)==g.players[o.owner].team);
    return {o.cargo+(o.previousCargo-o.cargo)*(lag/SimulationStep),o.duration>0?sat((o.elapsed-(running?lag:0.f))/o.duration):0};
}
// Both ticks must be observable: a visible chassis must not disclose a hidden moving hoist or rocket.
inline bool visible(const Game& g,int viewer,const Sample& s){
    const auto& o=g.orbit;if(o.phase==LaunchPhase::Idle||o.owner<0)return false;
    if(g.players[o.owner].team==g.players[viewer].team)return true;
    if(!g.visibleTo(viewer,o.cargo)||!g.visibleTo(viewer,s.cargo))return false;
    return !cargoExposed(o)||(g.visibleTo(viewer,xz(current(g).center))&&g.visibleTo(viewer,xz(volume(g,s.cargo,s.progress).center)));
}
}
