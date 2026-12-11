// Same terrain pass, including all camera, sun and indirect rays. The renderer
// selects this entry only when both packed pools fit the prefix and edit bank.
#define FIELD_LOCAL_BANKS
#include "terrain.hlsl"
Traced terrainLocalPS(float4 sv:SV_Position){return terrainPS(sv);}
