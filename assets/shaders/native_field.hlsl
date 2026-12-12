#include "scene.hlsli"
// Prove a tile's entire possible blending footprint has one immutable
// material. One group per 2x2 world units, reading 16x16 fine controls +
// a six-control halo (ceil(3.9/2+2.05/2+.68/2) displacement + 2 votes).
// Every thread tests one row. No heights, visibility or lighting are cached.
RWBuffer<uint> uniformField:register(u0);
groupshared uint rows[28];
[numthreads(28,1,1)]
void nativeFieldCS(uint3 tile:SV_GroupID,uint row:SV_GroupIndex){
    int side=(int)bounds.x*8;
    int2 corner=int2(tile.xy)*16-6;
    int y=clamp(corner.y+int(row),0,side-1);
    int x0=max(0,corner.x),x1=min(side,corner.x+28);
    uint id=(surveyLand[x0+y*side]>>16)&255u;
    [loop] for(int x=x0+1;x<x1;++x){
        if(((surveyLand[x+y*side]>>16)&255u)!=id){ id=0; break; }
    }
    rows[row]=id;GroupMemoryBarrierWithGroupSync();
    if(!row){
        [unroll] for(int r=1;r<28;++r)if(rows[r]!=id)id=0;
        uniformField[tile.x+tile.y*(((uint)bounds.x+1)>>1)]=id;
    }
}
