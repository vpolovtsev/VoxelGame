#pragma once
#include "game.hpp"

namespace vf::display {
// Command ownership stays on a formation. Picking and framing use the people
// that the player can actually see, never an invisible box between stragglers.
struct Body { V3 foot, center, half; };
template<class Visit>
int bodies(const Game& g,const Unit& u,const Pose& pose,Visit&& visit) {
    if(u.hp<=0 || !g.presentVisible(0,u,pose))return 0;
    if(!afx::infantry(u.kind)) {
        const float r=spec(u.kind).radius;
        visit(Body{{pose.pos.x,pose.y,pose.pos.z},{pose.pos.x,pose.y+.6f*r,pose.pos.z},{r,.72f*r,r}});
        return 1;
    }
    int drawn=0;
    for(int i=0;i<u.members;++i) {
        const auto p=g.memberPose(u,i);
        if(!g.presentMemberVisible(0,u,i,p))continue;
        const float half=.33f-.075f*p.cover;
        visit(Body{{p.pos.x,p.y,p.pos.z},{p.pos.x,p.y+half,p.pos.z},{.135f,half,.135f}});
        ++drawn;
    }
    return drawn;
}
// Camera projections in physical client pixels. Expand for input only (not
// world physics); exact hit testing still takes account of terrain occlusion.
struct PickLens {
    V3 x,y;
    float pixelScale;
    explicit PickLens(const Camera& c,int height):x(c.right()),y(c.up()),pixelScale(height/c.span) {
        x={std::abs(x.x),0,std::abs(x.z)}; y={std::abs(y.x),std::abs(y.y),std::abs(y.z)};
    }
    float score(const Body& box,Pixel projected,Pixel cursor) const {
        const float dx=(cursor.x-projected.x)/std::max(9.f,pixelScale*dot(box.half,x)+3.f);
        const float dy=(cursor.y-projected.y)/std::max(9.f,pixelScale*dot(box.half,y)+3.f);
        return std::max(dx*dx,dy*dy);
    }
};
} // namespace vf::display
