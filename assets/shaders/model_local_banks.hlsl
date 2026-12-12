// Use the same pool bounds as terrainLocalPS for actor shadows and reflections.
#define FIELD_LOCAL_BANKS
#include "model.hlsl"
float4 modelLocalPS(ModelPixel input):SV_Target{return modelPS(input);}
