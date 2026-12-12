#define FIELD_LOCAL_BANKS
#define FIELD_QUICK_SURFACE
#include "native_surface.hlsl"
Traced nativeQuickSurfacePS(float4 pixel:SV_Position) { return nativeSurfacePS(pixel); }
