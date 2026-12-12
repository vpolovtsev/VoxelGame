// Additional primary contacts only: a descending ray can cross a smooth
// crater lip without entering its quantized voxel hull. Each 4-unit block
// bounds the actual LIVE AND SURVEY controls including the interpolation halo.
Buffer<uint> reliefBounds:register(t45);
float2 reliefNext(int2 cell,int2 stepDir,float pitch,float2 origin,float2 inv){
    precise float2 t=((cell+max(stepDir,0))*pitch-origin)*inv;
    return stepDir==0?1.e30:t;
}
bool reliefRoot(float3 o,float3 d,float lo,float hi,int2 halfCell,out Contact hit,out bool surveyed){
    hit=(Contact)0;int2 fine=halfCell>>1,patch=(halfCell-1)>>1;
    surveyed=!columnKnown(fine>>3);
    uint4 taps=uint4(landAt(patch,surveyed),landAt(patch+int2(1,0),surveyed),landAt(patch+int2(0,1),surveyed),landAt(patch+1,surveyed));
    LandPatch l;l.height=(taps&65535u)/1024.;l.mat=(taps>>16)&127u;l.traffic=(taps&LandTraffic)>>16;l.f=0;
    if(!gentlePatch(l))return false;
    float3 p=mad(d,lo,o);float2 f=saturate(p.xz*8-.5-patch),df=d.xz*((hi-lo)*8);
    float crossTerm=l.height.x-l.height.y-l.height.z+l.height.w;
    float C=p.y-dot(l.height,areaWeights(f));
    float B=d.y*(hi-lo)-dot(float2(l.height.y,l.height.z)-l.height.x+crossTerm*f.yx,df);
    float A=-crossTerm*df.x*df.y;
    float root;
    if(A==0){if(B>=0)return false;root=-C/B;}
    else{
        float disc=B*B-4*A*C;if(disc<=0)return false;
        // The root with derivative -sqrt(discriminant) is the entrance,
        // including when both ends of this interval lie above a saddle.
        root=B<0?2*C/(-B+sqrt(disc)):(-B-sqrt(disc))/(2*A);
    }
    if(root<0 || root>1)return false;
    uint coat=taps[((~halfCell.x)&1)+2*((~halfCell.y)&1)],mat=landMat(coat);
    int3 owner=int3(fine.x,int(floor(landHeight(coat)*8+.5))-1,fine.y);
    if(!landFabric(mat)||readCell(owner,surveyed)!=mat||readCell(owner+int3(0,1,0),surveyed)!=0||cutBank(mat,owner,surveyed))return false;
    hit=contact(lerp(lo,hi,root),0,mat);return true;
}
Contact firstRelief(float3 o,float3 d,float limit,out bool frozen){
    frozen=false;Contact miss=contact(limit,0,0);int blocks=((int)bounds.x+3)>>2;
    float2 v=d.xz;int2 stepDir=(int2)sign(v);bool2 parallel=stepDir==0;
    if(any(parallel&&(o.xz<0||o.xz>=bounds.x)))return miss;
    float2 inv=1/(v+float2(parallel)),a=-o.xz*inv,b=(bounds.x-o.xz)*inv;
    float2 entry=parallel?-1.e30:min(a,b),exit=parallel?1.e30:max(a,b);
    // Camera rays always descend. A cap can rise at most half a voxel
    // above the highest quantized occupied column; no need to walk the sky.
    float t=max(max(0,(bounds.y+.0625-o.y)/d.y),max(entry.x,entry.y));
    float last=min(min(limit,-o.y/d.y),min(exit.x,exit.y));if(t>=last)return miss;
    int2 block=clamp((int2)floor(mad(v,t,o.xz)*.25),0,blocks-1);
    [loop] while(t<last && all(block>=0) && all(block<blocks)){
        float2 next=reliefNext(block,stepDir,4,o.xz,inv);float edge=min(next.x,next.y),end=min(last,edge);
        uint range=reliefBounds[block.x+blocks*block.y];
        // One outward-rounded packing quantum makes even a perfectly level
        // sheet a nonempty search interval; the returned root is NOT biased.
        float lo=max(t,(((range>>16)+1)/1024.-o.y)/d.y),hi=min(end,(((int)(range&65535)-1)/1024.-o.y)/d.y);
        if(lo<hi){
            int2 cell=clamp((int2)floor(mad(v,lo,o.xz)*16),0,(int)bounds.x*16-1);
            [loop] while(lo<hi){
                float2 boundary=reliefNext(cell,stepDir,.0625,o.xz,inv);float leave=min(boundary.x,boundary.y),stop=min(hi,leave);
                // Bounds only select candidate cells. Solve on identical grid
                // intervals even if a hidden live edit widened a block's range.
                float2 prev=parallel?-1.e30:reliefNext(cell-stepDir,stepDir,.0625,o.xz,inv);
                float begin=max(t,max(prev.x,prev.y)),finish=min(end,leave);
                Contact hit;bool surveyed;
                if(begin<finish && reliefRoot(o,d,begin,finish,cell,hit,surveyed) && hit.distance<limit){frozen=surveyed;return hit;}
                cell+=stepDir*int2(boundary<=leave);lo=max(lo,stop);
            }
        }
        block+=stepDir*int2(next<=edge);t=max(t,end);
    }
    return miss;
}
