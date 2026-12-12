// Continuous natural top skin. Authored and broken solids have separate ray contacts.
// Packed samples are at the centers of 1/8-unit columns, not their corners.
struct LandPatch { float4 height; uint4 mat,traffic; float2 f; };
#include "landscape_volume.hlsli"
LandPatch landPatch(float2 xz,bool surveyed) {
    float2 uv=xz*8-.5; int2 a=(int2)floor(uv);
    uint4 v=uint4(landAt(a,surveyed),landAt(a+int2(1,0),surveyed),
                  landAt(a+int2(0,1),surveyed),landAt(a+1,surveyed));
    LandPatch l;l.height=(v&65535u)/1024.;l.mat=(v>>16)&127u;l.traffic=(v&LandTraffic)>>16;l.f=frac(uv);return l;
}
float4 areaWeights(float2 f){return float4((1-f.x)*(1-f.y),f.x*(1-f.y),(1-f.x)*f.y,f.x*f.y);}
float2 landSlope(LandPatch l){return 8*float2(lerp(l.height.y-l.height.x,l.height.w-l.height.z,l.f.y),
                                              lerp(l.height.z-l.height.x,l.height.w-l.height.y,l.f.x));}
float2 smoothSlope(float2 xz,LandPatch l,bool surveyed){
    // The intersection is bilinear. Shade with its vertex-centered gradients,
    // not patch-constant derivatives that outline every coarse control point.
    int2 a=(int2)floor(xz*8-.5);
    float4 h=l.height;
    float2 west=float2(landHeight(landAt(a+int2(-1,0),surveyed)),landHeight(landAt(a+int2(-1,1),surveyed)));
    float2 east=float2(landHeight(landAt(a+int2(2,0),surveyed)),landHeight(landAt(a+int2(2,1),surveyed)));
    float2 south=float2(landHeight(landAt(a+int2(0,-1),surveyed)),landHeight(landAt(a+int2(1,-1),surveyed)));
    float2 north=float2(landHeight(landAt(a+int2(0,2),surveyed)),landHeight(landAt(a+int2(1,2),surveyed)));
    // Do not pull a boundary vertex normal towards the bottom of a hole.
    west=abs(west-h.xz)<.222?west:2*h.xz-h.yw;
    east=abs(east-h.yw)<.222?east:2*h.yw-h.xz;
    south=abs(south-h.xy)<.222?south:2*h.xy-h.zw;
    north=abs(north-h.zw)<.222?north:2*h.zw-h.xy;
    float2 gx=lerp(h.yw-west,east-h.xz,l.f.x),gz=lerp(h.zw-south,north-h.xy,l.f.y);
    return 4*float2(lerp(gx.x,gx.y,l.f.y),lerp(gz.x,gz.y,l.f.x));
}
bool gentlePatch(LandPatch l) {
    float4 edges=abs(l.height.xzyw-l.height.ywxz); // X differences, both rows
    float2 rises=abs(l.height.xy-l.height.zw);
    return all(edges<.222) && all(rises<.222) && all(l.mat!=0);
}
bool landFabric(uint m){return (m>=1 && m<=7) || m==9 || (m>=14 && m<=17) || (m>=19 && m<=22) || m==27;}
// Advance along the view ray, not just along Y. This keeps depth and texturing
// registered with units and holes as the camera rotates. Never substitute the
// upper surface for a cavern ceiling, sheer cut, or an elevated stamped floor.
bool refineLand(float3 d,uint m,bool surveyed,inout float3 p,inout float3 n,out LandPatch l) {
    l=(LandPatch)0;if(!landFabric(m)||n.y<0)return false;
    float3 inset=p-n*.0015;int3 owner=(int3)floor(inset*8);
    uint col=landAt(owner.xz,surveyed);
    if(landMat(col)!=m || abs((owner.y+1)*.125-landHeight(col))>.063)return false;
    float3 raw=p,q=p;
    // A Newton step is exact on a plane. Re-evaluate if the step crossed into
    // another bilinear patch; discard grazing or discontinuous solutions.
    [loop] for(uint i=0;i<4;++i){
        l=landPatch(q.xz,surveyed);if(!gentlePatch(l))return false;
        float2 g=landSlope(l);float residual=q.y-dot(l.height,areaWeights(l.f));
        float denom=d.y-dot(d.xz,g);
        if(denom>=-.055)return false;
        if(abs(residual)<.0015){
            if(!surveyed && !columnKnown(clamp((int2)floor(q.xz),0,(int)bounds.x-1)))return false;
            // A cover crossing can dip below the first step. Do not project a
            // slope through a curb, stamped wall, or other non-ground solid.
            if(abs(q.y-raw.y)>.008){
                float support=landHeight(landAt((int2)floor(q.xz*8),surveyed));
                float3 probe=q+float3(0,.078,0);
                if(probe.y>=floor(support*8+.5)*.125 && materialAtScene(probe,surveyed)!=0)return false;
            }
            g=smoothSlope(q.xz,l,surveyed);p=q;n=normalize(float3(-g.x,1,-g.y));return true;
        }
        q-=d*(residual/denom);
        if(any(q.xz<0)||any(q.xz>=bounds.x)||dot(q-raw,q-raw)>.25*.25)return false;
    }
    return false;
}
// Fresh stock and an intact finish can share a material ID (e.g. asphalt
// section versus road seal). Tag only the local shading key, never world data.
static const uint RoadStock=LandTraffic>>16,FreshStock=256u;
struct Cover {uint4 mat,fine,chipped;float4 weight,detail,chips;bool exposed;};
Cover singleCover(uint m){Cover c=(Cover)0;c.mat.x=m;c.weight.x=1;c.exposed=true;return c;}
float extractWeight(inout Cover c,uint id){
    float w=dot(c.weight,(float4)(c.mat==id))+dot(c.detail,(float4)(c.fine==id));
    if(id&FreshStock){w=dot(c.chips,(float4)(c.chipped==id));c.chipped=c.chipped==id?0u:c.chipped;}
    else {c.mat=c.mat==id?0u:c.mat;c.fine=c.fine==id?0u:c.fine;}
    return w;
}
// Wear follows soil, not the edges of the map generator's columns. The survey
// is the only source for the wider footprint: a live cut must never colour
// the opposite bank or announce itself to an observer outside visibility.
bool looseCoat(uint m){
    return (m>=3 && m<=6) || m==27 || (bounds.z!=0 && (m==2 || m==7));
}
uint fieldKey(uint packed){
    uint m=landMat(packed);
    return m|((m==3 || m==5 || m==6)?(packed&LandTraffic)>>16:0u);
}
float2 bankDrift(float2 p,float traffic){
    // Displacement in survey columns. Keep the long and short axes unrelated;
    // the last octave is integrated away before it can crawl during a pan.
    float2 q=float2(dot(p,float2(.81,.59)),dot(p,float2(-.59,.81)));
    float2 shelf=float2(noise2(q*.58),noise2(q*.61+19))-.5;
    float2 clump=float2(noise2(p*2.39+3),noise2(p*2.12-7))-.5;
    float2 grain=float2(noise2(q*8.1-5),noise2(q*8.7+11))-.5;
    float resolved=1-smoothstep(.026,.097,centerSpan.w/cameraUp.w);
    return lerp(3.9,.58,traffic)*shelf+lerp(2.05,.75,traffic)*clump+.68*resolved*grain;
}
// Count categories, not the order in which the window encountered them.
// At a multi-way junction keep the four strongest at the displaced point.
// The unrepresented fraction keeps its undisplaced local material.
float vergeVotes(float2 p,out uint4 keys,out float4 votes){
    const uint4 field=uint4(3,4,5,6),lane=uint4(27,3|RoadStock,5|RoadStock,6|RoadStock);
    const uint2 bound=uint2(2,7);
    float4 fields=0,lanes=0;float2 stones=0;
    int2 center=(int2)floor(p);float2 f=frac(p)-.5;
    [loop] for(int j=0;j<25;++j){
        int2 off=int2(j%5,j/5)-2;
        uint key=fieldKey(landAt(center+off,true));
        float2 d=off-f;float k=saturate(1-.16*dot(d,d));k*=k;
        fields+=k*float4(field==key);
        lanes+=k*float4(lane==key);
        stones+=k*float2(bound==key);
    }
    if(bounds.z==0)stones=0;
    float mass=dot(fields+lanes,1)+stones.x+stones.y;
    keys=0;votes=0;
    [unroll] for(int i=0;i<4;++i){
        uint4 ids=fields>=lanes?field:lane;
        float4 w=max(fields,lanes);
        ids.xy=stones>w.xy?bound:ids.xy;w.xy=max(w.xy,stones);
        float peak=max(max(w.x,w.y),max(w.z,w.w));
        if(peak<.001)break;
        uint key=w.x==peak?ids.x:w.y==peak?ids.y:w.z==peak?ids.z:ids.w;
        keys[i]=key;votes[i]=peak;
        fields=field==key?0:fields;lanes=lane==key?0:lanes;stones=bound==key?0:stones;
    }
    return mass;
}
// A sealed street is straight even when it crosses the sample lattice at a
// shallow angle. Fit an oriented line to neighbouring survey crossings, not
// to the corners of individual voxels. Opposed crossings (narrow kerbs)
// cancel, leaving the true area of the strip.
void crossing(float2 mid,float2 axis,int a,int b,inout float2 grad,inout float2 moment,inout float mass){
    if(a==b || a<0 || b<0)return;
    float k=saturate(1-dot(mid,mid)*.26);k*=k;
    moment+=mid*k;mass+=k;grad+=axis*((b-a)*k);
}
float4 streetWeights(float2 xz,uint4 mat,float4 area){
    uint a=mat.x,b=mat.y!=a?mat.y:(mat.z!=a?mat.z:mat.w);
    bool4 side=mat==b;
    if(a==b || !all((mat==a)||side) || !any(mat==7 || mat==9) || any(mat==14 || mat==15))return area;
    float wa=dot(area,float4(!side)),wb=dot(area,float4(side));
    if(min(wa,wb)<.0001)return area;
    float2 uv=xz*8;int2 center=(int2)floor(uv);float2 f=frac(uv)-.5;
    int row[5]={-1,-1,-1,-1,-1};float2 grad=0,moment=0;float mass=0;
    [loop] for(int j=0;j<5;++j){
        int prev=-1;
        [unroll] for(int i=0;i<5;++i){
            int2 off=int2(i,j)-2;
            uint id=landMat(landAt(center+off,true));
            int label=id==a?0:(id==b?1:-1);float2 pos=off-f;
            if(i!=0)crossing(pos-float2(.5,0),float2(1,0),prev,label,grad,moment,mass);
            if(j!=0)crossing(pos-float2(0,.5),float2(0,1),row[i],label,grad,moment,mass);
            row[i]=label;prev=label;
        }
    }
    if(mass>.05){
        float g=length(grad);
        float confidence=smoothstep(.52,.70,g/mass)*smoothstep(0,.15,min(wa,wb));
        float d=-dot(moment,grad)/(mass*max(.0001,g));
        float right=lerp(wb,(wa+wb)*smoothstep(-.54,.54,d),confidence);
        area*=side?right/wb:max(0,wa+wb-right)/wa;
    }
    return area;
}
Cover landCover(float2 xz,LandPatch l,bool surveyed) {
    Cover cover=(Cover)0;
    float4 fine=areaWeights(l.f),survives=1;
    if(!surveyed && any((l.mat>=2 && l.mat<=7) || l.mat==9 || l.mat==27)){
        // The live taps already substituted survey data for every hidden
        // column. Compare like-for-like controls, never sample a hidden edit.
        LandPatch old=landPatch(xz,true);
        float4 dz=l.height-old.height;
        if(any(l.mat!=old.mat) || any(dz!=0)){
            // A shallow cut abrades the finish; a thin fill buries only part
            // of it. A newly opened stratum or same-level replacement has no
            // surviving finish. A quarter course completely covers the seal.
            float4 fresh=saturate(abs(dz)*32.);
            fresh=(dz<=0 && l.mat!=old.mat)?1.:fresh;
            cover.chips=fine*fresh;cover.chipped=l.mat|FreshStock;
            if(all(fresh==1)){cover.mat=l.mat;cover.weight=fine;cover.chips=0;cover.exposed=true;return cover;}
            survives=1-fresh;l=old;
        }
    }
    // Preserve kerbs, water, ice, rubble and the exact physical area of new
    // stock. Don't infer the entire neighbourhood from a nearest material.
    float4 area=streetWeights(xz,l.mat,fine*survives);
    uint4 m=l.mat;
    m|=(m==3 || m==5 || m==6)?l.traffic:0u;
    cover.mat=m;cover.weight=area;
    float4 soft=area*(float4)((l.mat>=3 && l.mat<=6) || l.mat==27 ||
                              (bounds.z!=0 && (l.mat==2 || l.mat==7)));
    [branch] if(dot(soft,1)>.001){
        float travel=dot(fine,(float4)((l.traffic!=0u) || l.mat==27 || l.mat==7));
        float2 p=xz*8+bankDrift(xz,travel);
        uint4 keys;float4 votes;float mass=vergeVotes(p,keys,votes);
        // The laid seal is much less mobile than screenings. Leave the two
        // narrow wheelways in a field lane separate even at one column wide.
        float4 share=soft*(l.mat==7?.26:(m&RoadStock)!=0u?.59:l.mat==27?.80:.96);
        if(mass>.001 && !(all(m==m.x) && keys.x==m.x && votes.y==0)){
            // Never wash out a thin wheel trace omitted from this palette.
            if(votes.w>0){
                [unroll] for(int k=0;k<4;++k)if(!any(m[k]==keys))share[k]=0;
            }
            cover.weight-=share*(dot(votes,1)/mass);cover.fine=keys;
            cover.detail=votes*(dot(share,1)/mass);
        }
    }
    return cover;
}
// Classify the two measured top chords of the editable roof in its authored
// frame. Averaging over a width several times the stair pitch avoids a coating
// change at each axial riser. Empty samples at a gable end are not low roofs.
float chordHeight(float3 c,float2 delta,uint m,bool surveyed,out float valid){
    float top=0;valid=0;
    [loop] for(int j=4;j>=-4;--j){
        if(materialAtScene(c+float3(delta.x,j*.125,delta.y),surveyed)==m){top=j*.125;valid=1;break;}
    }
    return top;
}
float2 frameRight(uint code){float s,c;sincos(max(0.,float(code)-1)*(6.2831853/255.),s,c);return float2(c,-s);}
float3 structuralNormal(float3 n,float3 src,float2 right,uint code,uint m,bool surveyed,out bool pitched,out bool ridgeAlongF){
    float2 forward=float2(-right.y,right.x);float3 R=float3(right.x,0,right.y),F=float3(forward.x,0,forward.y);
    pitched=false;ridgeAlongF=false;
    if((m==25 || m==26 || m==18 || (!code && (m==8 || m==12))) && n.y>.16){
        float va,vb,vc,vd;
        float a=chordHeight(src,.5*right,m,surveyed,va),b=chordHeight(src,-.5*right,m,surveyed,vb);
        float c=chordHeight(src,.5*forward,m,surveyed,vc),d=chordHeight(src,-.5*forward,m,surveyed,vd);
        float2 slope=2*float2((a-b)/max(1.,va+vb),(c-d)/max(1.,vc+vd));
        if(code){ridgeAlongF=abs(slope.x)>abs(slope.y);slope*=ridgeAlongF?float2(1,0):float2(0,1);}
        pitched=dot(slope,slope)>.022 || m==25 || m==26;
        if(pitched){float3 plane=normalize(float3(0,1,0)-slope.x*R-slope.y*F);n=normalize(lerp(n,plane,smoothstep(.46,.85,dot(n,plane))));}
    }
    if(code && !pitched && !(m==2 || m==17 || m==23)){
        float3 local=float3(dot(n,R),n.y,dot(n,F)),v=abs(local);
        float3 plane=v.x>max(v.y,v.z)?sign(local.x)*R:v.y>v.z?float3(0,sign(local.y),0):sign(local.z)*F;
        n=normalize(lerp(n,plane,smoothstep(.81,.96,dot(n,plane))));
    }
    return n;
}
Buffer<float> surveySnow:register(t24);
Skin sampleDeposit(int2 tile,bool surveyed) {
    int i=tile.x+tile.y*(int)bounds.x;Skin s=(Skin)0;
    [branch] if(!surveyed && columnKnown(tile))s=skins[i];else s.deposit.y=surveySnow[i];
    return s;
}
Skin surfaceDeposit(float2 xz,bool surveyed,float staticSnow) {
    Skin s=(Skin)0;
    if(any(xz<0) || any(xz>=bounds.x)){s.deposit.y=staticSnow;return s;}
    float2 q=clamp(xz-.5,0,bounds.x-1);int2 a=(int2)q,b=min(a+1,(int)bounds.x-1);float4 w=areaWeights(frac(q));
    Skin s0=sampleDeposit(a,surveyed),s1=sampleDeposit(int2(b.x,a.y),surveyed),s2=sampleDeposit(int2(a.x,b.y),surveyed),s3=sampleDeposit(b,surveyed);
    s.deposit=s0.deposit*w.x+s1.deposit*w.y+s2.deposit*w.z+s3.deposit*w.w;
    s.tread=s0.tread*w.x+s1.tread*w.y+s2.tread*w.z+s3.tread*w.w;return s;
}
struct Apron {float h;float distance;float2 surveyXZ;float blend;};
Apron apron(float2 xz) {
    Apron a;float2 edge=clamp(xz,.0625,bounds.x-.0625);float2 outside=xz-edge;a.distance=length(outside);
    // Reflect a short piece of the actual unmoving boundary, then let the land
    // roll away into its surrounding biome. No curtain over the boundary cut.
    a.surveyXZ=clamp(edge-outside/(1+a.distance/14),.0625,bounds.x-.0625);
    a.blend=smoothstep(.8,12,a.distance);
    float hills=2.7+4.3*(noise2(xz*.036)-.46)+1.65*(noise2(xz*.094+31)-.45);
    a.h=hills;
    [branch] if(a.distance<18){LandPatch l=landPatch(a.surveyXZ,true);a.h=lerp(dot(l.height,areaWeights(l.f)),hills,smoothstep(.6,18,a.distance));}
    return a;
}
