#define FIELD_LOCAL_BANKS
#define FIELD_QUICK_PRIMARY
#include "native_hit.hlsl"

uint4 nativeQuickHitPS(float4 pixel:SV_Position):SV_Target { return nativeHitPS(pixel); }
