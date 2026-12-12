#ifndef FIELD_LANDSCAPE_VOLUME
#define FIELD_LANDSCAPE_VOLUME
// Include after trace.hlsli. DDA is the broad phase; retained solids are the
// ONLY support of the reconstructed shell. No object proxy survives demolition.
uint landAt(int2 c,bool surveyed) {
    int w=(int)bounds.x*8;c=clamp(c,0,w-1);uint i=c.x+c.y*w,word;
    [branch] if(surveyed || !columnKnown(c>>3))word=surveyLand[i];else word=liveLand[i];return word;
}
static const uint LandTraffic=0x00800000u;
uint landMat(uint packed){return (packed>>16)&127u;}
float landHeight(uint packed){return (packed&65535u)/1024.;}
bool rigidID(uint m){return m==2 || (m>=7 && m<=10) || m==12 || m==13 || (m>=16 && m<=27);}
bool rigidCell(uint m,int3 cell,bool surveyed){
    bool rigid=rigidID(m);
    if(rigid && (m==2 || m==7 || m==9 || m==16 || m==17 || (m>=19 && m<=22) || m==27)){
        uint l=landAt(cell.xz,surveyed);if((cell.y+.5)*.125<landHeight(l)+.001)rigid=false;
    }
    return rigid;
}
bool soilID(uint m){return (m>=1 && m<=7) || m==9 || m==16 || m==17 || m==27;}
bool cutBank(uint m,int3 c,bool surveyed){
    if(!soilID(m))return false;
    float h=landHeight(landAt(c.xz,surveyed)),y=(c.y+.5)*.125;
    if(y>h+.08)return false;
    if(y<h-.177)return true;
    float4 neighbor=float4(landHeight(landAt(c.xz+int2(1,0),surveyed)),landHeight(landAt(c.xz-int2(1,0),surveyed)),
                           landHeight(landAt(c.xz+int2(0,1),surveyed)),landHeight(landAt(c.xz-int2(0,1),surveyed)));
    return any(abs(neighbor-h)>.205);
}
uint readCell(int3 c,bool surveyed){
    int3 b=c>>3;uint m=0;
    if(all(b>=0) && all(b<int3(bounds.x,bounds.y,bounds.x))){uint word=coarse(b,surveyed);m=word<mixed?word:fine(word,c&7);}
    return m;
}
// A C1 quadratic B-spline over fine-cell centres. The entire local polynomial
// (and its analytic gradient) needs 27 occupancy bits. Cache them once for the
// ray's whole interval in this cell, including all root-finder evaluations.
uint shellBits(int3 c,bool surveyed,bool bank,uint extra,int3 shift,uint prior){
    int3 b=c>>3,dim=int3(bounds.x,bounds.y,bounds.x);uint packed=0,here=0;
    if(all(b>=0) && all(b<dim))here=coarse(b,surveyed);
    // Bit index = x + 3*y + 9*z. On a single face crossing keep two
    // planes, masking the outgoing one before shifting so rows can't wrap.
    // A corner crossing, skipped interval or new ray starts with all 27.
    int3 axis=abs(shift);
    bool slide=axis.x+axis.y+axis.z==1;
    int3 layer=slide?axis:int3(0,0,1),column=layer.zxy,row=layer.yzx;
    if(slide){
        int stride=layer.x?1:layer.y?3:9;
        uint lowPlane=layer.x?0x1249249u:layer.y?0x1c0e07u:0x1ffu;
        packed=any(shift>0)?(prior&~lowPlane)>>stride:(prior&~(lowPlane<<(2*stride)))<<stride;
    }
    [loop] for(int k=slide?1:-1;k<=1;++k){
        int3 plane=slide?shift:k*layer;
        [unroll] for(int j=-1;j<=1;++j){
            [unroll] for(int i=-1;i<=1;++i){
                int3 offset=plane+i*column+j*row;
                int3 other=c+offset,brick=other>>3;uint word=here;
                if(any(brick!=b)){word=0;if(all(brick>=0)&&all(brick<dim))word=coarse(brick,surveyed);}
                uint id=word<mixed?word:fine(word,other&7);
                bool occupied=bank?soilID(id) && (other.y+.5)*.125<=landHeight(landAt(other.xz,surveyed))+.08:rigidID(id) || (extra!=0 && id==extra);
                packed|=uint(occupied)<<(13+offset.x+3*offset.y+9*offset.z);
            }
        }
    }
    return packed;
}
float3 spline(float f){return float3(.5*(1-f)*(1-f),.5+f-f*f,.5*f*f);}
float3 splineD(float f){return float3(f-1,1-2*f,f);}
#include "landscape_shapes.hlsli"
float4 shellField(uint bits,float3 f){
    float3 X=spline(f.x),Y=spline(f.y),Z=spline(f.z),DX=splineD(f.x),DY=splineD(f.y),DZ=splineD(f.z);
    float4 sum=0;
    [unroll] for(uint z=0;z<3;++z){
        float3 rows,dx;
        [unroll] for(uint y=0;y<3;++y){uint row=(bits>>(9*z+3*y))&7u;float3 v=float3(row&1u,(row>>1)&1u,(row>>2)&1u);rows[y]=dot(v,X);dx[y]=dot(v,DX);}
        float slice=dot(rows,Y);sum+=float4(dot(dx,Y)*Z[z],dot(rows,DY)*Z[z],slice*DZ[z],slice*Z[z]);
    }
    return sum;
}
// Identify the occupied control which supplies paint/authority/UV basis, even
// if the actual isosurface contact lies just outside its collision cube.
int3 shellSource(float3 p,float3 n,int3 c,uint bits){
    float3 q=p*8-.5-n*.31;float best=1.e20;int3 winner=c;
    [loop] while(bits!=0){uint i=firstbitlow(bits);bits&=bits-1;
        int3 pos=c+int3(i%3,(i/3)%3,i/9)-1;float3 d=q-pos;float score=dot(d,d);if(score<best){best=score;winner=pos;}
    }
    return winner;
}
// A raw axial entry is only a candidate. If the ray merely grazes its corner,
// continue through the cell and on to the next real roof, wall or ground hit.
// Starting the narrow band slightly before the DDA entry admits a shallow
// concave blend; it cannot place a surface out in unrelated empty space.
Contact smoothTraceWorld(float3 o,float3 d,float maximum,bool surveyOnly,out float3 source,out uint mode,out uint printed){
    Contact authored=authoredTrace(o,d,maximum,surveyOnly,source,printed);
    maximum=authored.distance;float cursor=0;Contact result=contact(maximum,0,0);mode=authored.mat!=0?3:0;
    int3 stepDir=(int3)sign(d);float3 inv=1/(d+float3(d==0));
    [loop] while(cursor<maximum){
        Contact raw=traceWorldScene(o+d*cursor,d,maximum-cursor,surveyOnly);
        if(raw.mat==0)break;
        raw.distance+=cursor;float3 at=o+d*raw.distance;
        int3 owner=entryCell(o,d,inv,stepDir,raw.distance,.125);bool owned;
        if(!useResidual(owner,raw.mat,at,surveyOnly,false,owned)){
            cursor=max(raw.distance+.00012,least(nextPlane(owner,.125,o,inv,stepDir))+.00012);continue;
        }
        bool bank=!owned && cutBank(raw.mat,owner,surveyOnly);
        if(any(at.xz<.0001) || any(at.xz>bounds.x-.0001))bank=false;
        if(!owned && !bank && !rigidCell(raw.mat,owner,surveyOnly)){result=raw;source=(owner+.5)*.125;mode=0;break;}
        uint extra=owned?raw.mat:0;
        float t=max(cursor,raw.distance-.082),stop=min(maximum,raw.distance+.26);
        int3 cell=entryCell(o,d,inv,stepDir,t,.125);float3 face=raw.n;
        int3 shift=0;uint bits=0;
        [loop] for(int k=0;k<14;++k){
            float3 next=nextPlane(cell,.125,o,inv,stepDir);float end=least(next);
            uint center=readCell(cell,surveyOnly);
            bool scan=end>t+.00001;
            if(scan){
                // Never march over an unrelated unsmoothed contact while
                // continuing past a rejected silhouette or through a window.
                if(t>=raw.distance-.0001 && center!=0 && center!=extra && !(bank && soilID(center)) && !rigidCell(center,cell,surveyOnly)){
                    Contact other=contact(t,face,center);
                    if(center==11)other=leafCluster(o,d,cell,t,min(end,maximum));
                    if(other.mat!=0){result=other;source=(cell+.5)*.125;mode=0;break;}
                }
                bits=shellBits(cell,surveyOnly,bank,extra,shift,bits);
                if(bits!=0){
                    // A 1-cell rod/cable retains its core; a 1-cell-wide open
                    // slot stays below threshold. A uniform threshold across
                    // patches is essential: adjacent patches share one surface.
                    const float iso=.385;
                    float lo=t,edge=min(end,maximum);float3 a=o*8-cell,b=d*8;
                    float4 field=shellField(bits,saturate(a+b*lo));float val=field.w;
                    [loop] for(int j=0;j<3;++j){
                        float endpoint=lerp(t,edge,(j+1)/3.),hi=endpoint;float4 g=shellField(bits,saturate(a+b*endpoint));
                        if(g.w>=iso || val>=iso){
                            if(val<iso){
                                [loop] for(int r=0;r<4;++r){float mid=.5*(lo+hi);float w=shellField(bits,saturate(a+b*mid)).w;if(w>=iso)hi=mid;else lo=mid;}
                            }else hi=lo;
                            field=shellField(bits,saturate(a+b*hi));float3 n=-field.xyz;
                            n=dot(n,n)>.00001?normalize(n):raw.n;
                            int3 src=shellSource(o+d*hi,n,cell,bits);uint mat=readCell(src,surveyOnly);
                            bool contained;
                            if(bank || useResidual(src,mat,o+d*hi,surveyOnly,true,contained)){
                                result=contact(hi,n,mat);source=(src+.5)*.125;mode=bank?2:1;break;
                            }
                        }
                        lo=endpoint;val=g.w;
                    }
                    if(result.mat!=0)break;
                }
            }
            t=end;if(t>=stop)break;
            int3 advance=stepDir*int3(next<=end);
            shift=scan?advance:0;
            cell+=advance;face=entryNormal(next,end,stepDir);
        }
        if(result.mat!=0)break;
        cursor=max(t+.00012,raw.distance+.00012);
    }
    if(result.mat==0)result=authored;else printed=0; // no lettering ever floats over a new cut face
    return result;
}
Contact smoothTraceWorld(float3 o,float3 d,float maximum,bool surveyOnly){float3 source;uint mode,unused;return smoothTraceWorld(o,d,maximum,surveyOnly,source,mode,unused);}
#endif
