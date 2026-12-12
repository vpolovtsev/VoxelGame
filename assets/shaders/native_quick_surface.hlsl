#define FIELD_LOCAL_BANKS
#define FIELD_QUICK_SURFACE
#include "native_surface.hlsl"
[numthreads(8,8,1)]
void nativeQuickSurfaceCS(uint3 id:SV_DispatchThreadID){nativeSurfaceCS(id);}
