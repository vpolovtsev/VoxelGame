#define FIELD_LOCAL_BANKS
#include "native_surface.hlsl"
// Traced carries SV_Target and SV_Depth. A semantic on the return value
// would silently turn depth into a second color in the FXC output signature.
Traced nativeLocalSurfacePS(float4 pixel:SV_Position) { return nativeSurfacePS(pixel); }
