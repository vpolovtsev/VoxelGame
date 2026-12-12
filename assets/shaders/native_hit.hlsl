#include "terrain.hlsl"
#include "native_sample.hlsli"
#ifdef FIELD_QUICK_PRIMARY
#include "native_quick_trace.hlsli"
#endif

uint4 nativeHit(float2 pixel){
    float3 o=rayOrigin(pixel),d=-cameraBack.xyz;
    Receiver r=(Receiver)0;
#ifdef FIELD_QUICK_PRIMARY
    Contact h=quickTrace(o,d,CameraDepthRange,r.src,r.mode,r.printed);
#else
    Contact h=smoothTraceWorld(o,d,CameraDepthRange,false,r.src,r.mode,r.printed);
#endif
    r.mat=h.mat;r.p=mad(d,h.distance,o);r.n=h.n;
    r.outside=h.mat==0 || outerCut(r.p,r.n);r.surveyed=true;
    if(!r.outside){
        r.surveyed=!columnKnown(clamp((int2)floor(r.src.xz),0,(int)bounds.x-1)) ||
                   !columnKnown(clamp((int2)floor(r.p.xz),0,(int)bounds.x-1));
        LandPatch controls;
        if(r.mode==0)r.ground=refineLand(d,h.mat,r.surveyed,r.p,r.n,controls);
    }
    // An interpolated lip can rise above the first occupied control voxel.
    // This is the same analytic root as the reference view and picking path.
    float t=r.ground?(r.p.y-o.y)/d.y:h.distance;
    bool frozen;
    Contact cap=firstRelief(o,d,min(t,h.distance),frozen);
    if(cap.mat){
        t=cap.distance;r.p=mad(d,t,o);r.mat=cap.mat;
        float2 g=smoothSlope(r.p.xz,landPatch(r.p.xz,frozen),frozen);
        r.n=normalize(float3(-g.x,1,-g.y));r.src=r.p;
        r.ground=true;r.outside=false;r.surveyed=frozen;r.mode=0;r.printed=0;
    }
    if(r.outside){
        t=(3-o.y)/d.y;
        [loop] for(int i=0;i<5;++i){
            r.p=mad(d,t,o);float e=r.p.y-apron(r.p.xz).h;
            if(abs(e)<.002 || i==4)break;
            t-=e/d.y;
        }
        if(t<=0 || t>=CameraDepthRange || (!h.mat && all(r.p.xz>=0) && all(r.p.xz<bounds.x)))return 0;
        float2 step=float2(.16,0);
        float2 g=float2(apron(r.p.xz+step).h-apron(r.p.xz-step).h,apron(r.p.xz+step.yx).h-apron(r.p.xz-step.yx).h)/.32;
        r.n=normalize(float3(-g.x,1,-g.y));r.mat=4;r.printed=0;r.mode=0;r.ground=true;r.src=r.p;
    }
    r.ground=r.ground || r.mode==2;
    r.p=mad(d,t,o);
    return saveReceiver(r,t);
}

// Adjacent rays stay together as the wave enters a tree or window.
// A compute thread is one actual client pixel, including edge tiles.
RWTexture2D<uint4> hits:register(u0);
[numthreads(8,8,1)]
void nativeHitCS(uint3 id:SV_DispatchThreadID){
    if(all(id.xy<nativeSize))hits[id.xy]=nativeHit(float2(id.xy)+.5);
}

// D3D11 cannot bind a depth-stencil texture for unordered writes. Transfer
// the recorded distance without resolving or sampling adjacent pixels.
Texture2D<uint4> cameraHits:register(t48);
float nativeDepthPS(float4 pixel:SV_Position):SV_Depth {
    uint bits=cameraHits.Load(int3(int2(pixel.xy),0)).x;
    return bits ? saturate(depthOf(mad(-cameraBack.xyz,asfloat(bits),rayOrigin(pixel.xy)))) : 1;
}
