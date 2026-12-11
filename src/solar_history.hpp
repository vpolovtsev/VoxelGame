#pragma once
#include "core.hpp"

namespace vf {
// Little-endian D3D constant layout: each pair of 32-bit words is a screen
// row, packed as sixteen uint4's. No history texture or per-edit allocation.
using HistoryTiles=std::array<uint64_t,32>;
struct HistoryProjection {
    V3 center,right,down,light;
    float haloX,haloY;
    bool shadows;
    HistoryProjection(const Camera& c,float aspect,int w,int h,V3 sun,bool cast)
        :center(c.center),right(c.right()*(64/(c.span*aspect))),down(c.up()*(-32/c.span)),light(sun),
         haloX(128.f/w),haloY(64.f/h),shadows(cast){}
    // The source brick, its surface footprint, the down-sun segment all the
    // way to the lowest receiver, and indirect transfer around that segment.
    // Projection is affine; no sampling along a possibly long shadow is needed.
    void mark(HistoryTiles& grid,V3 middle,V3 half)const{
        V3 d=middle-center;float x=32+dot(d,right),y=16+dot(d,down);
        float reach=shadows?(middle.y+half.y+.15f)/light.y:0;
        float sx=-reach*dot(light,right),sy=-reach*dot(light,down);
        float halo=shadows?3.12f:.30f;
        float ex=std::abs(right.x)*(half.x+halo)+std::abs(right.z)*(half.z+halo)+haloX;
        float ey=std::abs(down.x)*(half.x+halo)+std::abs(down.y)*(half.y+halo)+std::abs(down.z)*(half.z+halo)+haloY;
        int x0=std::max(0,int(std::floor(x+std::min(0.f,sx)-ex))),x1=std::min(63,int(std::floor(x+std::max(0.f,sx)+ex)));
        int y0=std::max(0,int(std::floor(y+std::min(0.f,sy)-ey))),y1=std::min(31,int(std::floor(y+std::max(0.f,sy)+ey)));
        if(x0>x1||y0>y1)return;
        uint64_t bits=(~uint64_t(0)<<x0)&(~uint64_t(0)>>(63-x1));
        for(int row=y0;row<=y1;++row)grid[row]|=bits;
    }
};
}
