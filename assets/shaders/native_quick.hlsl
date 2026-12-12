#define FIELD_LOCAL_BANKS
#define FIELD_QUICK_PRIMARY
#include "native_hit.hlsl"

[numthreads(8,8,1)]
void nativeQuickHitCS(uint3 id:SV_DispatchThreadID){nativeHitCS(id);}
