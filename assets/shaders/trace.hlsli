#include "voxel_banks.hlsli"
static const uint mixed=0x80000000u;
uint coarse(int3 b,bool surveyOnly) {
    uint s=(uint)bounds.x,idx=b.x+s*(b.z+s*b.y);
    uint word;
    [branch] if(surveyOnly || !columnKnown(b.xz))word=surveyDirectory[idx];
    else word=directory[idx];
    return word;
}
uint fine(uint brick,int3 c) {
    uint i=(uint)c.x+8*((uint)c.z+8*(uint)c.y);
    uint w=brickWord(brick&0x7fffffffu,i&~3u); return (w>>((i&3u)*8))&255;
}
uint materialAtScene(float3 p,bool surveyOnly) {
    int3 b=(int3)floor(p);
    if(any(b<0)||any(b>=int3(bounds.x,bounds.y,bounds.x)))return 0;
    uint entry=coarse(b,surveyOnly);
    [branch] if(entry<mixed) return entry;
    return fine(entry,(int3)floor(p*8)-b*8);
}
uint materialAt(float3 p){return materialAtScene(p,false);}
struct Contact {float distance; float3 n; uint mat;};
Contact contact(float t,float3 n,uint m) { Contact h; h.distance=t; h.n=n; h.mat=m; return h; }
float least(float3 v){return min(v.x,min(v.y,v.z));}
float greatest(float3 v){return max(v.x,max(v.y,v.z));}
float3 entryNormal(float3 next,float t,int3 stepDir) {
    return next.x==t?float3(-stepDir.x,0,0):(next.y==t?float3(0,-stepDir.y,0):float3(0,0,-stepDir.z));
}
// Parameterize all crossings from the original origin, not a biased sample
// or an accumulated stride. At grid planes the forward side owns the ray.
float3 planeTime(int3 face,float pitch,float3 o,float3 inv) {
    precise float3 crossing=(face*pitch-o)*inv;
    return crossing;
}
int3 entryCell(float3 o,float3 d,float3 inv,int3 stepDir,float t,float pitch) {
    int3 c=(int3)floor(mad(d,t,o)/pitch);
    // Reconstructing a point near a plane can round to the other side.
    // Classify by representable parametric intervals; never advance t to
    // resolve ownership (a short first interval may contain a solid).
    float3 lo=planeTime(c,pitch,o,inv),hi=planeTime(c+1,pitch,o,inv);
    return c+max(stepDir,0)*(int3(t>=hi)-int3(t<lo))
            +max(-stepDir,0)*(int3(t<hi)-int3(t>=lo));
}
float3 nextPlane(int3 c,float pitch,float3 o,float3 inv,int3 stepDir) {
    return stepDir==0?1.e30:planeTime(c+max(stepDir,0),pitch,o,inv);
}
// Each occupied fine leaf cell carries a wind-bent lamina, or a paired
// needle spray. Intersect in the leaf's local frame so crown gaps, normals
// and sunlight all agree. None of the cell's six box faces is rendered.
Contact lamina(float3 local,float3 d,float t,float end,float3 u,float3 v,float3 w,float3 radius,bool broad) {
    float3 scale=rcp(radius);
    float3 q=float3(dot(local,u),dot(local,v),dot(local,w))*scale;
    float3 dir=float3(dot(d,u),dot(d,v),dot(d,w))*scale;
    float a=dot(dir,dir),b=dot(q,dir),c=dot(q,q)-1,disc=b*b-a*c;
    if(disc<0 || (b>=0 && c>=0))return contact(end,0,0);
    // A broad leaf has a raised rib and pointed ends. In leaf coordinates
    // X² + Y²/8 + 7|Y|/8 + Z² = 1. The original ellipsoid bounds both wings
    // and coincides with them at Y=0, so its entry selects just one to solve.
    // Keep this intersection and its gradient paired with view_foliage.inl.
    float rib=0;
    [branch] if(broad){
        rib=(q.y*a+dir.y*max(0,-b-sqrt(disc))<0)?-.4375:.4375;
        a-=.875*dir.y*dir.y;
        b+=dir.y*(rib-.875*q.y);
        c+=q.y*(2*rib-.875*q.y);
        disc=b*b-a*c;
        if(disc<0 || (b>=0 && c>=0))return contact(end,0,0);
    }
    float dt=max(0,c/(sqrt(max(0,disc))-b+1.e-9));
    if(t+dt>=end)return contact(end,0,0);
    float3 grad=q+dt*dir;
    if(grad.y*rib<0)return contact(end,0,0); // extension past the rib is not a leaf
    if(broad)grad.y=.125*grad.y+rib;
    grad*=scale;
    float3 n=u*grad.x+v*grad.y+w*grad.z;
    return contact(t+dt,n*rsqrt(max(1.e-9,dot(n,n))),11);
}
Contact leafCluster(float3 o,float3 d,int3 cell,float t,float end) {
    uint key=scramble(asuint(cell.x)*1597334677u^asuint(cell.y)*3812015801u^asuint(cell.z)*2798796415u);
    float3 r=float3(key&1023u,(key>>10)&1023u,key>>20)*float3(1./1023,1./1023,1./4095);
    float3 ctr=(cell+.5)*.125;
    // Most leaflets are unconditionally retained or absent. Resolve the
    // fine crown mask only in its narrow transition (same test as CPU picks).
    if(r.y<.035)return contact(end,0,0);
    [branch] if(r.y<.33){
        float cluster=noise2(ctr.xz*1.23+ctr.y*float2(.52,-.36));
        if(r.y<lerp(.035,.33,smoothstep(.40,.78,cluster)))return contact(end,0,0);
    }
    float gust=sin(dot(ctr,float3(.84,.52,.65))+cameraBack.w*1.61)+.34*sin(ctr.z*2.37-cameraBack.w*2.08);
    float2 bend=windWeather.xy*rsqrt(1+dot(windWeather.xy,windWeather.xy))*gust;
    float sn,cs;sincos(6.283*r.x,sn,cs);
    float3 stem=normalize(float3(cs+.48*bend.x,r.y*.96-.38,sn+.48*bend.y));
    float3 side=normalize(cross(float3(0,1,0),stem)),up=cross(stem,side);
    float twist=(r.z-.5)*1.9+.39*gust,s,c;sincos(twist,s,c);
    float3 v=side*c+up*s,w=up*c-side*s;
    bool needles=bounds.z==3 || ((key>>4)&7u)==0;
    float3 radius=(needles?float3(.047,.012,.009):float3(.052,.029,.012))*(.87+.13*r.y);
    // Randomize centres across the free space in each cell rather than
    // leaving rows of identical centred leaflets on the crown surface.
    float3 halfBounds=sqrt(stem*stem*radius.x*radius.x+v*v*radius.y*radius.y+w*w*radius.z*radius.z);
    float3 room=needles?.009:max(0,.0622-halfBounds);
    ctr+=room*((r*2-1)*.78+float3(bend.x,0,bend.y)*.14);
    float3 local=mad(d,t,o)-ctr;
    Contact h=lamina(local,d,t,end,stem,v,w,radius,!needles);
    [branch] if(needles){
        float3 tip=stem*.8+v*.6,wing=v*.8-stem*.6;
        Contact second=lamina(local-wing*.010,d,t,h.mat==0?end:h.distance,tip,wing,w,float3(.042,.009,.007),false);
        if(second.mat!=0)h=second;
    }
    return h;
}
Contact walkBrick(float3 o,float3 d,float3 inv,int3 stepDir,int3 b,uint entry,float t,float end,float3 n,bool fineLeaves) {
    int3 base=b*8;
    int3 c=clamp(entryCell(o,d,inv,stepDir,t,.125)-base,0,7);
    [loop] for(int k=0;k<24;++k) {
        float3 next=nextPlane(base+c,.125,o,inv,stepDir);float crossing=least(next);
        uint m=entry==11?11:fine(entry,c);
        if(m!=0 && crossing>t) {
            if(m!=11 || !fineLeaves)return contact(t,n,m);
            Contact leaf=leafCluster(o,d,base+c,t,min(crossing,end));
            if(leaf.mat!=0)return leaf;
        }
        if(crossing>=end)break;
        int3 axes=int3(next<=crossing); c+=stepDir*axes;
        if(any(c<0)||any(c>7))break;
        n=entryNormal(next,crossing,stepDir);
        t=max(t,crossing);
    }
    return contact(end,0,0);
}
Contact traceMaterialVolume(float3 o,float3 dir,float maximum,bool surveyOnly,bool fineLeaves) {
    float3 d=dir;int3 stepDir=(int3)sign(d),dim=int3(bounds.x,bounds.y,bounds.x);
    bool3 parallel=d==0;
    if(any(parallel && (o<0 || o>=dim)))return contact(maximum,0,0);
    float3 inv=1/(d+float3(parallel));
    float3 a=planeTime(0,1,o,inv),b=planeTime(dim,1,o,inv);
    float3 enter=parallel?-1.e30:min(a,b),leave=parallel?1.e30:max(a,b);
    float nearT=greatest(enter),t=max(0,nearT),end=min(maximum,least(leave));
    if(t>=end)return contact(maximum,0,0);
    int3 cell=clamp(entryCell(o,d,inv,stepDir,t,1),0,dim-1);
    float3 n=entryNormal(enter,nearT,stepDir);
    [loop] for(int k=0;k<dim.x+dim.y+dim.z;++k) {
        float3 next=nextPlane(cell,1,o,inv,stepDir);float crossing=least(next);
        uint entry=coarse(cell,surveyOnly);
        if(entry!=0 && crossing>t) {
            if(entry<mixed && (entry!=11 || !fineLeaves))return contact(t,n,entry);
            Contact h=walkBrick(o,d,inv,stepDir,cell,entry,t,min(crossing,end),n,fineLeaves);
            if(h.mat!=0)return h;
        }
        if(crossing>=end)break;
        int3 axes=int3(next<=crossing); cell+=stepDir*axes;
        if(any(cell<0)||any(cell>=dim))break;
        n=entryNormal(next,crossing,stepDir);t=max(t,crossing);
    }
    return contact(maximum,0,0);
}
Contact traceWorldScene(float3 o,float3 dir,float maximum,bool surveyOnly){
    return traceMaterialVolume(o,dir,maximum,surveyOnly,true);
}
