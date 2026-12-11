#pragma once
#include "world.hpp"

namespace vf::afx {
// Surface supporting a point, not the topmost roof over it. The column top
// handles open terrain and roof decks without a ray; beneath an overhang a
// short voxel walk finds the actual lower floor. Restore an embedded point
// to the top of its *contiguous* fabric when a new solid is installed there.
inline float supportBelow(const World& w,V3 p){
    float upper=w.height(xz(p));if(upper<=p.y+.0001f)return upper;
    auto h=w.cast({p,{0,-1,0}},std::max(0.f,p.y+.001f));if(!h.hit)return 0;
    int x=int(h.cellCenter.x/Pitch),z=int(h.cellCenter.z/Pitch),y=int(h.cellCenter.y/Pitch)+1;
    while(y<WorldHeight*BrickEdge&&w.get(x,y,z)!=Mat::Air)++y;
    return y*Pitch;
}
}
