#pragma once
#include "front.hpp"

namespace vf {
namespace siteworks {
void appendRig(const Game&,const Building&,V3 origin,float radius,float time,std::vector<Part>&);
}
// Construction gear is presentation-only; the actual growing structure lives in World.
// Cull the entire caster before posing its individual joints, including its moving shadow.
template<class Covers>
void appendSiteWorksParts(const Game& g,const View& v,float time,std::vector<Part>& out,const Covers& covers){
    if(g.players.empty()||v.screen==Screen::Setup)return;
    for(const auto& b:g.buildings){
        if(b.progress>=1||b.health<=0||!g.players[b.owner].alive||!g.visibleTo(0,b.pos))continue;
        V3 o{b.pos.x,g.world.ground(b.pos),b.pos.z};auto h=spec(b.kind).half;
        float radius=std::hypot(h.x,h.z)+3.6f;
        if(covers(o+V3{0,1.7f,0},radius)&&g.world.integrity(b.stamp)>.19f)
            siteworks::appendRig(g,b,o,radius,time,out);
    }
}
inline void appendSiteWorksParts(const Game& g,const View& v,float time,std::vector<Part>& out){
    appendSiteWorksParts(g,v,time,out,[](V3,float){return true;});
}
} // namespace vf
