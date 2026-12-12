// One entry per client pixel. No jitter, temporal cache or neighbouring
// colour/depth samples. The receiver, its source and its survey status
// must all travel together, even across an edited, inclined material seam.
cbuffer Graphics : register(b6) { uint highLight,contactShade; uint2 graphicsPad; }
#ifdef FIELD_QUICK_SURFACE
// The common Fast variant compiles without any secondary reflection path.
#define highLight 0
#endif
struct Receiver {
    float3 p, n, src;
    uint mat, mode, printed;
    bool surveyed, ground, outside;
};
uint writeFace(float3 n) {
    float2 q=n.xz/max(.00001,dot(abs(n),1));
    if(n.y<0)q=(1-abs(q.yx))*(q>=0?1:-1);
    uint2 v=uint2(round(q*32767+32767));
    return v.x|(v.y<<16);
}
float3 readFace(uint bits){
    float2 q=(float2(bits&65535u,bits>>16)-32767)/32767;
    float3 n=float3(q.x,1-abs(q.x)-abs(q.y),q.y);
    if(n.y<0)n.xz=(1-abs(q.yx))*(q>=0?1:-1);
    return normalize(n);
}
uint4 saveReceiver(Receiver r,float t){
    uint flags=r.mat|(r.mode<<5)|(uint(r.ground)<<7)|(uint(r.surveyed)<<8)|(uint(r.outside)<<9);
    // Store the low bits of the source CELL. It lies within two cells of
    // the hit. Rounding the hit onto an adjacent cell in the second pass
    // must not move a seam, change the UV frame or shift an imprint.
    uint3 d=asuint(int3(floor(r.src*8)))&63u;
    return uint4(asuint(t),writeFace(r.n),flags|(d.x<<10)|(d.y<<16)|(d.z<<22),r.printed);
}
Receiver loadReceiver(float2 pixel,uint4 v){
    Receiver r;
    r.p=mad(-cameraBack.xyz,asfloat(v.x),rayOrigin(pixel));
    r.n=readFace(v.y);r.mat=v.z&31u;r.mode=(v.z>>5)&3u;r.printed=v.w;
    r.ground=(v.z&128u)!=0;r.surveyed=(v.z&256u)!=0;r.outside=(v.z&512u)!=0;
    int3 cell=int3(floor(r.p*8));
    int3 d=((int3(v.z>>10,v.z>>16,v.z>>22)-cell+32)&63)-32;
    r.src=(cell+d+.5)*.125;
    return r;
}
