// Shared by the voxel, model and effects passes. Axes, depth and pixel centers
// match Camera::project/ray. One brick = one world unit; Y points up.
#include "camera_depth.hlsli"
cbuffer Frame : register(b0) {
    float4 centerSpan;
    float4 cameraRight;     // .w = viewport aspect
    float4 cameraUp;        // .w = viewport height in pixels
    float4 cameraBack;      // .w = animation time
    float4 solarKey;        // clear-sky linear key irradiance; .w = intensifier mix
    float4 solarSky;        // ambient spectral multiplier; .w = indirect ray count
    float4 sun;             // toward dominant sun/moon; .w enables transport
    float4 windWeather;     // wind X,Z, precip intensity, Weather
    float4 bounds;          // map X extent, map height, biome, temperature
    float4 lightRight;      // unit shadow camera basis, .w = half extent
    float4 lightUp;         // .w = reciprocal fitted D16 depth span, zero when no models cast
    float4 lightCenter;     // .w = native world units per vertical pixel, independent of supersampling
    uint visionWidth;       // Intel cells are 3 x 3 world columns.
    uint viewerBit;         // Zero only in the public setup preview.
    float invRasterWidth;
    float roadMask;
    float4 activityPos[4],activityColor[4];
    float4 skyDome[5],airLight; // cosine irradiance coefficients; linear air RGB and extinction per world unit
};
struct Skin {float4 deposit;float4 tread;}; // wet/snow/C/fire; track/dirX/dirZ/scuff
Buffer<uint> directory : register(t0);
ByteAddressBuffer payload : register(t1);
StructuredBuffer<Skin> skins : register(t2);
Texture2D<float> modelShadow : register(t3);
Buffer<uint> intel : register(t4);
Buffer<uint> surveyDirectory : register(t5);
Texture2DArray<float4> photoBase : register(t6);
Texture2DArray<float4> photoDetail : register(t7);
// First unpaired slice: wreck pigment / optical clouds. Prints follow in albedo only.
static const uint PairedStocks=25u;
Buffer<uint> liveLand : register(t8);
Buffer<uint> surveyLand : register(t9);
SamplerComparisonState shadowSampler : register(s0);
SamplerState photoSampler : register(s1);
#include "fieldsky.hlsli"
bool columnKnown(int2 column) {
    if(viewerBit==0)return true;
    uint2 tile=(uint2)column/3u;
    return (intel[tile.x+visionWidth*tile.y]&viewerBit)!=0;
}
float observation(float2 worldXZ) {
    if(viewerBit==0)return 1;
    // Filter coverage, never source data. Directory and deposit selection
    // remain binary, so a feathered display boundary cannot expose edits.
    float2 p=clamp(worldXZ/3-.5,0,(float)visionWidth-1);
    uint2 a=(uint2)p,b=min(a+1,visionWidth-1);float2 f=smoothstep(0,1,frac(p));
    float c00=(intel[a.x+a.y*visionWidth]&viewerBit)!=0,c10=(intel[b.x+a.y*visionWidth]&viewerBit)!=0;
    float c01=(intel[a.x+b.y*visionWidth]&viewerBit)!=0,c11=(intel[b.x+b.y*visionWidth]&viewerBit)!=0;
    return lerp(lerp(c00,c10,f.x),lerp(c01,c11,f.x),f.y);
}
float depthOf(float3 p) { return .5-dot(p-centerSpan.xyz,cameraBack.xyz)/fieldDepthSpan(centerSpan.w,cameraBack.y); }
float4 project(float3 p) {
    float3 d=p-centerSpan.xyz;
    return float4(2*dot(d,cameraRight.xyz)/(centerSpan.w*cameraRight.w),
                  2*dot(d,cameraUp.xyz)/centerSpan.w,depthOf(p),1);
}
float3 rayOrigin(float2 pixel) {
    // Use the native projection aspect, even when a 1.5x render of an odd
    // sized client has independently rounded internal dimensions.
    float2 xy=(float2(pixel.x*invRasterWidth,pixel.y/cameraUp.w)-.5)*float2(cameraRight.w,1)*centerSpan.w;
    float3 plane=centerSpan.xyz+cameraRight.xyz*xy.x-cameraUp.xyz*xy.y;
    float2 xz=plane.xz+cameraBack.xz*((CameraRayRoof-plane.y)/cameraBack.y);
    return float3(xz.x,CameraRayRoof,xz.y);
}
// Separate D16 light camera. Keep its world-space precision and compare bias
// independent of the D32 player-view clip planes and temporal reconstruction.
// The occupied volume clips horizontal exits in its DDA. Bound the upward
// segment equally for leaves, grass, ground, actors and the diffuse sender.
float sunRayReach(float3 p){return max(0,(bounds.y+.125-p.y)/sun.y);}
float4 sunProject(float3 p) {
    float3 d=p-lightCenter.xyz;
    return float4(dot(d,lightRight.xyz)/lightRight.w,dot(d,lightUp.xyz)/lightRight.w,.5-dot(d,sun.xyz)*lightUp.w,1);
}
float modelLight(float3 p) {
    if(lightUp.w==0)return 1;
    float3 q=sunProject(p).xyz;
    float2 uv=q.xy*float2(.5,-.5)+.5;
    // At inspection zoom a fixed .045-unit offset can clear an entire
    // boot sole. Track the PCF footprint, with a floor for D16 rounding.
    uint w,h;modelShadow.GetDimensions(w,h);
    float bias=max(1./65535.,min(.045,1.6*lightRight.w/w)*lightUp.w);
    return modelShadow.SampleCmpLevelZero(shadowSampler,uv,q.z-bias);
}
uint scramble(uint x) { x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16); }
float random1(uint x) { return (scramble(x)>>8)*(1.0/16777216.0); }
float hash3(int3 p) { return random1(asuint(p.x)*1597334677u ^ asuint(p.y)*3812015801u ^ asuint(p.z)*2798796415u); }
float hash2(float2 p) {
    float3 q=frac(float3(p.xyx)*float3(.1031,.1030,.0973)); q+=dot(q,q.yzx+33.33);
    return frac((q.x+q.y)*q.z);
}
float noise2(float2 p) {
    float2 i=floor(p), f=frac(p); f=f*f*(3-2*f);
    return lerp(lerp(hash2(i),hash2(i+float2(1,0)),f.x),lerp(hash2(i+float2(0,1)),hash2(i+1),f.x),f.y);
}
// Authored display-space pigment values; darks keep chroma in cool skylight.
float3 pigment(uint m) {
    static const float3 lut[28]={
        float3(0,0,0),float3(.23,.25,.27),float3(.52,.53,.50),float3(.50,.37,.26),
        float3(.47,.56,.31),float3(.81,.69,.48),float3(.67,.41,.30),float3(.29,.32,.34),
        float3(.65,.40,.31),float3(.67,.68,.62),float3(.58,.42,.28),float3(.32,.49,.30),
        float3(.48,.55,.55),float3(.37,.56,.61),float3(.24,.48,.51),float3(.68,.82,.82),
        float3(.22,.23,.22),float3(.56,.51,.43),float3(.51,.55,.40),float3(.23,.62,.75),
        float3(.78,.32,.26),float3(.91,.72,.32),float3(.39,.70,.45),float3(.295,.390,.320),
        float3(.72,.70,.65),float3(.39,.44,.45),float3(.53,.32,.246),float3(.28,.275,.26)
    }; return lut[min(m,27u)];
}
float3 rgb24(uint c) { return float3((c>>16)&255,(c>>8)&255,c&255)/255.; }
float3 keyIrradiance(){return solarKey.rgb*lerp(1,float3(.16,.18,.21),windWeather.z);}
float3 diffuseSky(float3 n){
    // Broad sky light has an azimuth even out of direct sun. The coefficients
    // rotate with the reflection probe; the overcast dome is nearly symmetric.
    float toward=dot(n.xz,float2(-lightRight.z,lightRight.x));
    return skyDome[0].rgb+n.y*skyDome[1].rgb+toward*(skyDome[2].rgb+n.y*skyDome[4].rgb)
         +(1.5*n.y*n.y-.5)*skyDome[3].rgb;
}
float3 solarEnvironment(float3 dir,float roughness){
    // Rotate the calibrated sky photograph's azimuth with the luminary.
    float f=dot(dir.xz,float2(-lightRight.z,lightRight.x)),r=dot(dir.xz,lightRight.xz);
    dir.xz=f*float2(-.84646,.53244)+r*float2(.53244,.84646);
    return fieldSky(dir,roughness)*solarSky.rgb;
}
float3 solarParticleTint(){return sqrt(.70*solarSky.rgb+.30*keyIrradiance());}
float3 surveyMist(float3 color,float haze){
    float l=dot(color,float3(.2126,.7152,.0722));
    return lerp(lerp(l.xxx,color,.36)*float3(.84,.94,1.02),float3(.46,.541,.60)*sqrt(solarSky.rgb),haze);
}
float3 pigmentLinear(float3 c){return c<=.04045?c/12.92:pow((c+.055)/1.055,2.4);}
// Only for scene radiance written to the UNORM world target (read later as
// sRGB). Increase daylight separation around middle grey before the shoulder.
// One luminance gain preserves hue; the peak rolls off without clipping a
// single channel. The night intensifier still sees the original linear toe.
float3 displayColor(float3 c){
    c=max(0,c);
    float y=dot(c,float3(.2126,.7152,.0722));
    // Hold detail in shaded walls while giving the middle of the daylight
    // exposure more contrast. Bleach the brightest reflections toward the
    // illuminant, not toward an artificially clipped primary.
    float day=daylight();
    float highlight=smoothstep(.48,1.8,y);
    c=lerp(c,y.xxx,.24*day*highlight);
    c*=1+day*(.58-.157/(.176+y));
    float excess=max(0,max(c.r,max(c.g,c.b))-.5);
    c*=(.25+excess)/(.25+excess+excess*excess);
    return c<=.0031308?12.92*c:1.055*pow(c,1/2.4)-.055;
}
float3 fieldRadiance(float3 c,float3 p){
    // A 42-degree equivalent vertical lens places the optical centre about
    // 1.3 spans back from focus. Ortho ray launch height is NOT lens distance.
    // Limit the veil at theater scale so a distant silhouette stays readable.
    float path=max(0,1.3*centerSpan.w-dot(p-centerSpan.xyz,cameraBack.xyz));
    float tau=path*airLight.w;
    // Clear daytime air scatters less skylight than the rain-filled dome.
    // Preserve the path gradient and the separate survey/visibility mask.
    float veil=(1-.46*daylight()*(1-windWeather.z))*tau/(1+3.8*tau);
    return lerp(c,airLight.rgb,veil);
}
float2 quadCorner(uint id) {
    static const float2 corners[6]={float2(-1,-1),float2(1,-1),float2(-1,1),float2(-1,1),float2(1,-1),float2(1,1)};
    return corners[id%6];
}
