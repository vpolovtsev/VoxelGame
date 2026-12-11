#ifndef FIELD_CAMERA_DEPTH
#define FIELD_CAMERA_DEPTH
#ifdef __cplusplus
#define FIELD_DEPTH_CONST inline constexpr
#else
#define FIELD_DEPTH_CONST static const
#endif
FIELD_DEPTH_CONST int MaxTheaterEdge = 1280;
// The ortho rays start at this horizontal plane, above the 32-unit field,
// flyers and launch ascent. Their travel through terrain is independent of
// the camera's distance from the opposite corner.
FIELD_DEPTH_CONST float CameraRayRoof = 96.0f;
// Upper bound for general CPU scene queries, including arbitrary horizontal
// rays. This is NOT the depth encoding or the origin offset of a camera ray.
FIELD_DEPTH_CONST float CameraDepthRange = 2.0f * MaxTheaterEdge + CameraRayRoof;
#ifdef __cplusplus
inline constexpr
#endif
float fieldDepthSpan(float span,float backY){
    // |axis*backY| <= |height-focus.y| + |up.y*screenY|. Fit the full
    // visible vertical slab, including the apron, without paying a 1280-field
    // quantization penalty on every close-up. Independent of aspect and yaw.
    return (2.0f*CameraRayRoof+span)/backY;
}
#undef FIELD_DEPTH_CONST
#endif
