struct RoadMark{float2 center,along,halfSize;float ochre,age;};
Buffer<uint> roadBins:register(t12);
Buffer<uint> roadRefs:register(t13);
StructuredBuffer<RoadMark> roadMarks:register(t14);
// These are analytic sub-voxel footprints, not floating polygons. Losing the original road
// cap removes its paint. An unseen column retains the same civilian survey as its neighbors.
float2 streetPaint(float3 p,uint groundWord,bool surveyed,float scuff){
    if(roadMask==0 || any(p.xz<0) || any(p.xz>=bounds.x))return 0;
    int2 fine=(int2)(p.xz*8);uint n=(uint)bounds.x;
    uint original=surveyLand[fine.x+fine.y*n*8];
    if(!surveyed && ((original^groundWord)&0xffffffu)!=0)return 0;
    uint idx=(fine.x>>3)+(fine.y>>3)*n,first=roadBins[idx],end=roadBins[idx+1];
    if(end==first)return 0;
    float aa=clamp(.5*centerSpan.w/(cameraUp.w*max(.35,cameraBack.y)),.0015,.12);
    float grain=noise2(p.xz*21.3),scars=noise2(p.xz*4.12);
    float2 outMask=0;
    [loop]for(uint j=first;j<end;++j){
        RoadMark m=roadMarks[roadRefs[j]];float2 delta=p.xz-m.center;
        float2 uv=float2(dot(delta,float2(m.along.y,-m.along.x)),dot(delta,m.along));
        float2 area=saturate((min(uv+aa,m.halfSize)-max(uv-aa,-m.halfSize))/(2*aa));
        float alpha=area.x*area.y*saturate(.92-.37*m.age+.19*(grain-.5)-.50*scuff)
                    *lerp(.25,1,smoothstep(.02,.22+m.age*.16,grain*.55+scars*.45));
        outMask=max(outMask,alpha*float2(1-m.ochre,m.ochre));
    }
    return outMask;
}
