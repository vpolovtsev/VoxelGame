#include "scene.hlsli"
#include "trace.hlsli"
#include "landscape.hlsli"

// The resolve leaves the completed opaque D32 surface in t1 (including models).
// Sample it in place: a native swap-chain pixel need not have the same dimensions
// as the world depth surface on the supersampling presets.
Texture2D<float> opaqueDepth : register(t1);
cbuffer Resolve : register(b1) { float4 clientSize; }
struct Ring {
    float4 sv : SV_Position;
    float2 plane : TEXCOORD0;
    nointerpolation float4 foot : TEXCOORD1;
    nointerpolation float relief : TEXCOORD2;
    nointerpolation float3 color : COLOR;
};
Ring selectionVS(float4 foot : FOOT, float relief : RELIEF, uint id : SV_VertexID) {
    Ring r;r.foot=foot;r.relief=relief;
    float radius=abs(foot.w);
    r.plane=quadCorner(id)*(float2(radius,radius*length(cameraUp.xz)+relief*cameraUp.y)+2*lightCenter.w);
    r.sv=project(foot.xyz+cameraRight.xyz*r.plane.x+cameraUp.xyz*r.plane.y);
    // The backbuffer view encodes linear RGB to sRGB, unlike the world MRT.
    r.color=foot.w>0 ? pow((rgb24(0x8fdbc4)+.055)/1.055,2.4) : pow((rgb24(0xeac486)+.055)/1.055,2.4);
    return r;
}
float4 selectionPS(Ring r) : SV_Target {
    float radius=abs(r.foot.w),pixelSize=lightCenter.w;
    uint w,h;opaqueDepth.GetDimensions(w,h);
    float2 scale=float2(w,h)*clientSize.zw,texel=r.sv.xy*scale;
    int2 p=int2(texel);
    float3 shift=(cameraRight.xyz*((p.x+.5-texel.x)/scale.x)-cameraUp.xyz*((p.y+.5-texel.y)/scale.y))*pixelSize;
    float z=opaqueDepth.Load(int3(p,0));
    float3 hit=cameraRight.xyz*r.plane.x+cameraUp.xyz*r.plane.y+shift+cameraBack.xyz*((r.sv.z-z)*fieldDepthSpan(centerSpan.w,cameraBack.y));
    // Reconstruct the opaque hit, not a decal plane extrapolated from the foot.
    // On natural ground compare with the SAME bilinear height at the hit's XZ
    // that terrainPS traced. Raised boards/steps stay on their own tread.
    clip(r.relief+.031-abs(hit.y));
    float support=r.foot.y;float2 slope=0;
    if(r.relief>0){
        LandPatch l=landPatch(r.foot.xz+hit.xz,false);
        if(gentlePatch(l)){
            float h=dot(l.height,areaWeights(l.f));
            // Don't project across a sheer land cut onto its opposite terrace.
            if(abs(h-support)<.10 || (gentlePatch(landPatch(r.foot.xz,false)) && gentlePatch(landPatch(r.foot.xz+.5*hit.xz,false)))){
                support=h;slope=landSlope(l);
            }
        }
    }
    float3 normal=float3(-slope.x,1,-slope.y);
    float facing=dot(normal,cameraBack.xyz);clip(facing-.055);
    float gap=(support-(r.foot.y+hit.y))/facing;
    clip(min(gap+.004,.030-gap));
    // Evaluate the rim at the native pixel center. A supersampled depth tap
    // may be offset from it; project that offset onto the local tangent.
    float2 rim=hit.xz-shift.xz+cameraBack.xz*(gap+dot(normal,shift)/facing);
    float d=length(rim);float3 radial=float3(rim.x,0,rim.y)/max(d,.000001);
    float pixel=pixelSize*length(radial-normal*(dot(radial,cameraBack.xyz)/facing));
    float coverage=saturate(1.15-abs(d-radius)/max(.000001,pixel));
    clip(coverage-.001);
    return float4(r.color,coverage);
}
