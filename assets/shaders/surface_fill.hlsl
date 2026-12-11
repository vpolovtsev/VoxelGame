// Byte-identical Surface replication. No FP arithmetic on CPU simulation bits.
struct TileSurface {uint4 deposits;uint4 tracks;};
RWStructuredBuffer<TileSurface> surfaces:register(u0);
cbuffer SurfaceFill:register(b0){uint4 deposits;uint4 tracks;uint beginRow;uint endRow;};
[numthreads(128,1,1)]
void surfaceFillCS(uint3 id:SV_DispatchThreadID){
    uint row=beginRow+id.x;
    if(row<endRow){TileSurface value;value.deposits=deposits;value.tracks=tracks;surfaces[row]=value;}
}
