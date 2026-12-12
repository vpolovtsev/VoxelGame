// Same physical residuals as the ordinary Fast path, with spill-bank access.
#define FIELD_QUICK_PRIMARY
#include "native_hit.hlsl"
[numthreads(8,8,1)]
void nativeQuickAllCS(uint3 id:SV_DispatchThreadID){nativeHitCS(id);}
