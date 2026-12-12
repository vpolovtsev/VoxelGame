#define FIELD_LOCAL_BANKS
#include "native_surface.hlsl"
[numthreads(8,8,1)]
void nativeLocalSurfaceCS(uint3 id:SV_DispatchThreadID){nativeSurfaceCS(id);}
