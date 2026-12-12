#define FIELD_LOCAL_BANKS
#include "native_hit.hlsl"
[numthreads(8,8,1)]
void nativeLocalHitCS(uint3 id:SV_DispatchThreadID){nativeHitCS(id);}
