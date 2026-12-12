#define FIELD_LOCAL_BANKS
#include "native_hit.hlsl"
uint4 nativeLocalHitPS(float4 pixel:SV_Position):SV_Target { return nativeHitPS(pixel); }
