// Same physical residuals as the ordinary Fast path, with spill-bank access.
#define FIELD_QUICK_PRIMARY
#include "native_hit.hlsl"
uint4 nativeQuickAllPS(float4 pixel:SV_Position):SV_Target { return nativeHitPS(pixel); }
