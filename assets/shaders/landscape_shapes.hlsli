// Exact parametric skins follow the editable brick scene. The spatial list is
// independent of voxel DDA: even a ray that fully misses the axial voxel hull
// can hit the real, oriented eave. Per-cell support keeps holes and demolition.
struct ShellShape {float4 centerKind,axisXMat,axisYSurvey,axisZ;};
StructuredBuffer<ShellShape> shellShapes:register(t15);
Buffer<uint> shellHeads:register(t16);
StructuredBuffer<uint2> shellLinks:register(t17);
Buffer<uint> shellLossHeads:register(t18);
Buffer<uint> surveyLossHeads:register(t20);
Buffer<uint> shellBlocks:register(t21); // 4x4 columns; one conservative bit per four brick layers
// Loss records remember removals, even if a later deposit has the same Mat.
// The frozen and live directories share immutable payload until a live write.
uint cellLoss(int3 c,int3 b,bool surveyed){
    uint width=(uint)bounds.x,index=b.x+width*(b.z+width*b.y),head,cutoff=0;
    [branch] if(surveyed)head=surveyLossHeads[index];else head=shellLossHeads[index];
    [branch] if(head!=0){uint3 local=(uint3)c&7u;
        cutoff=lossWord(head-1u,4u*(local.x+8u*(local.z+8u*local.y)));
    }
    return cutoff;
}
bool supportsShape(ShellShape s,int3 c,uint mat,bool forced){
    int3 b=c>>3;bool retained=false;
    if(all(b>=0) && all(b<int3(bounds.x,bounds.y,bounds.x))){
        bool surveyed=forced || !columnKnown(b.xz);
        if(!surveyed || s.axisYSurvey.w>.5){
            uint w=(uint)bounds.x,i=b.x+w*(b.z+w*b.y),word;
            [branch] if(surveyed)word=surveyDirectory[i];else word=directory[i];
            uint current=word<mixed?word:fine(word,c&7);
            if(current==mat){
                uint cutoff=cellLoss(c,b,surveyed);retained=cutoff==0 || asuint(s.axisZ.w)>cutoff;
            }
        }
    }
    return retained;
}
uint firstShape(int3 b){return shellHeads[b.x+(uint)bounds.x*(b.z+(uint)bounds.x*b.y)];}
float3x3 inverseShape(ShellShape s){
    float3 u=cross(s.axisYSurvey.xyz,s.axisZ.xyz),v=cross(s.axisZ.xyz,s.axisXMat.xyz),w=cross(s.axisXMat.xyz,s.axisYSurvey.xyz);
    return float3x3(u,v,w)/dot(u,s.axisXMat.xyz);
}
bool shapeLocalInside(float3 q,uint kind){
    if(kind==1)return dot(q,q)<=1.000002;
    if(kind==4)return q.x>=-1.000002 && all(q<1.) && dot(q.yz,q.yz)<=1.000002;
    return all(q>=-1.000002) && all(q<1.) && (kind!=3 || q.x+q.z<=.000002);
}
bool shapeContains(ShellShape s,float3x3 inv,float3 position){
    float3 q=position-s.centerKind.xyz;uint kind=(uint)s.centerKind.w;
    if(kind==2){float3 a=s.axisYSurvey.xyz;q-=a*clamp(dot(q,a)/max(1.e-12,dot(a,a)),-1,1);return dot(q,q)<=dot(s.axisXMat.xyz,s.axisXMat.xyz)+1.e-8;}
    return shapeLocalInside(mul(inv,q),kind);
}
float3 insetExtent(float code){
    uint bits=(uint)((code-5.)*4096.);
    return float3((bits&15u)+1u,((bits>>4)&15u)+1u,((bits>>8)&15u)+1u)*.0625;
}
bool shapeIncludesRoot(ShellShape s,float3x3 inv,float3 p){
    uint kind=(uint)s.centerKind.w;
    if(kind==5)return all(abs(mul(inv,p-s.centerKind.xyz))<=insetExtent(s.centerKind.w)+.000002);
    if(kind==4){float3 q=mul(inv,p-s.centerKind.xyz);return abs(q.x)<=1.000002 && dot(q.yz,q.yz)<=1.000002;}
    return shapeContains(s,inv,p);
}
float enterSphere(float3 origin,float3 dir,float radius2){
    float b=dot(origin,dir),c=dot(origin,origin)-radius2,h=b*b-c;return h<0?1.e30:-b-sqrt(max(0,h));
}
// Relative origin is near the current brick, avoiding cancellation in the
// quadratic for a narrow handrail seen across the full orthographic ray.
Contact shapeEntry(ShellShape s,float3x3 inv,float3 o,float3 d,float limit){
    float3 q=o-s.centerKind.xyz,n=0;float hit=1.e30;uint kind=(uint)s.centerKind.w;
    if(kind==2){
        float3 a=s.axisYSurvey.xyz;float r2=dot(s.axisXMat.xyz,s.axisXMat.xyz),length2=dot(a,a);
        float3 axis=a*rsqrt(max(1.e-12,length2));float cy=dot(q,axis),dy=dot(d,axis),len=sqrt(length2);
        float3 off=q-axis*cy,tan=d-axis*dy;float A=dot(tan,tan),B=dot(tan,off),C=dot(off,off)-r2;
        float det=B*B-A*C;
        if(A>1.e-9 && det>=0){float t=(-B-sqrt(det))/A;if(abs(cy+t*dy)<=len){hit=t;n=off+t*tan;}}
        [unroll] for(int j=-1;j<=1;j+=2){float3 rel=q-a*j;float t=enterSphere(rel,d,r2);
            if(t<hit && (cy+t*dy)*j>=len-.000002){hit=t;n=rel+d*t;}}
    }else{
        float3 u=mul(inv,q),v=mul(inv,d);
        if(kind==1){float A=dot(v,v),B=dot(v,u),C=dot(u,u)-1,disc=B*B-A*C;
            if(disc>=0){hit=(-B-sqrt(disc))/A;n=mul(u+v*hit,inv);}
        }else if(kind==4){
            // Entry through the rim barrel or the near disc. A ray along the
            // axle sees a flat head, never the pole of an ellipsoid.
            float A=dot(v.yz,v.yz),B=dot(u.yz,v.yz),C=dot(u.yz,u.yz)-1,disc=B*B-A*C;
            if(A>0 && disc>=0){
                float root=sqrt(disc),t=B<0?C/(-B+root):(-B-root)/A;
                if(abs(u.x+v.x*t)<=1){hit=t;n=mul(float3(0,u.yz+v.yz*t),inv);}
            }
            if(v.x!=0){
                float side=-sign(v.x),t=(side-u.x)/v.x;float2 r=u.yz+v.yz*t;
                if(t<hit && dot(r,r)<=1){hit=t;n=side*inv[0];}
            }
        }else{
            // Canonical cube; a triangular gable adds x+z<=0. General
            // inverse-transpose gradients also handle a vertically sheared roof.
            // Keep full-size support/control cells; contract only the visible
            // slabs of a backed pressing. The dual face normals do not change.
            float3 halfSize=kind==5?insetExtent(s.centerKind.w):1;
            float nearT=-1.e30,farT=1.e30;float3 plane=0;bool ok=true;
            [unroll] for(int i=0;i<3;++i){
                if(abs(v[i])<1.e-8){if(abs(u[i])>halfSize[i])ok=false;}
                else {float a=(-halfSize[i]-u[i])/v[i],b=(halfSize[i]-u[i])/v[i];float t=min(a,b);farT=min(farT,max(a,b));
                    if(t>nearT){nearT=t;plane=0;plane[i]=-sign(v[i]);}}
            }
            if(kind==3){float g=u.x+u.z,speed=v.x+v.z;
                if(abs(speed)<1.e-8){if(g>0)ok=false;}
                else {float t=-g/speed;if(speed<0 && t>nearT){nearT=t;plane=float3(1,0,1);}else if(speed>0)farT=min(farT,t);}}
            if(ok && nearT<=farT){hit=nearT;n=mul(plane,inv);}
        }
    }
    Contact c=contact(limit,0,0);
    if(hit>=-.000025 && hit<=limit+.000025)c=contact(max(0,hit),normalize(n),(uint)s.axisXMat.w);
    return c;
}
bool shapeSupport(ShellShape s,float3x3 inv,float3 hit,uint mat,bool forced,out float3 source){
    int3 center=(int3)floor(hit*8),chosen=center;float3 f=frac(hit*8);
    float3 wx=spline(f.x),wy=spline(f.y),wz=spline(f.z);float expected=0,retained=0,closest=1.e20;
    bool staticOnly=forced || !columnKnown(clamp((int2)floor(hit.xz),0,(int)bounds.x-1));
    if(!staticOnly || s.axisYSurvey.w>.5){
        [loop] for(int z=0;z<3;++z){[loop] for(int y=0;y<3;++y){[unroll] for(int x=0;x<3;++x){
            int3 c=center+int3(x,y,z)-1;float3 p=(c+.5)*.125;float w=wx[x]*wy[y]*wz[z];
            if(w>0 && shapeContains(s,inv,p)){
                expected+=w;
                if(supportsShape(s,c,mat,staticOnly)){
                    retained+=w;float d=dot(p-hit,p-hit);if(d<closest){closest=d;chosen=c;}
                }
            }
        }}}
    }
    source=(chosen+.5)*.125;
    // Intact thin oblique sheets retain 100% of their expected material.
    // At a breach the retained fraction is continuous across fine-cell faces.
    return expected>.000001 && retained>=.5*expected;
}
Contact authoredTrace(float3 o,float3 d,float limit,bool surveyOnly,out float3 source,out uint printed){
    Contact result=contact(limit,0,0);source=o;printed=0;int3 dim=int3(bounds.x,bounds.y,bounds.x),stepDir=(int3)sign(d);
    bool3 parallel=d==0;if(any(parallel && (o<0 || o>=dim)))return result;
    float3 inv=1/(d+float3(parallel)),a=planeTime(0,1,o,inv),b=planeTime(dim,1,o,inv);
    float t=max(0,greatest(parallel?-1.e30:min(a,b))),last=min(limit,least(parallel?1.e30:max(a,b)));
    if(t>=last)return result;
    int3 brick=clamp(entryCell(o,d,inv,stepDir,t,1),0,dim-1);
    [loop] for(int k=0;k<dim.x+dim.y+dim.z;++k){
        int3 block=brick>>2;uint span=((uint)bounds.x+3)/4;
        if((shellBlocks[block.x+span*block.z]&(1u<<block.y))==0){
            float edge=least(nextPlane(block,4,o,inv,stepDir));if(edge>=last)break;
            t=edge;brick=entryCell(o,d,inv,stepDir,t,1);
            if(any(brick<0)||any(brick>=dim))break;
            continue;
        }
        float3 next=nextPlane(brick,1,o,inv,stepDir);float edge=least(next),end=min(edge,last);
        uint link=firstShape(brick);float3 start=mad(t,d,o);
        [loop] while(link!=0){uint2 entry=shellLinks[link-1];link=entry.y;ShellShape s=shellShapes[entry.x];
            if(surveyOnly && s.axisYSurvey.w<.5)continue;
            float3x3 basis=(float3x3)0;if(s.centerKind.w!=2)basis=inverseShape(s);
            Contact h=shapeEntry(s,basis,start,d,min(result.distance,end)-t);
            // Links are newest first. Preserve that winner on coincident faces.
            if(h.mat!=0 && (result.mat==0 || t+h.distance<result.distance-.000025)){float3 src;float3 hit=start+d*h.distance;
                if(shapeSupport(s,basis,hit,h.mat,surveyOnly,src)){
                    result=h;result.distance+=t;source=src;
                    printed=frac(s.axisXMat.w)>0?entry.x+1u:0u;
                }
            }
        }
        if(result.mat!=0 || edge>=last)break;
        brick+=stepDir*int3(next<=edge);if(any(brick<0)||any(brick>=dim))break;t=max(t,edge);
    }
    return result;
}
// Suppress only intact collision facets that belong to a parametric solid.
// Real internal cut faces (a neighbor originally inside is now absent) use
// the measured occupancy shell and are clipped to the original solid bounds.
bool useResidual(int3 cell,uint m,float3 at,bool forced,bool clipRoot,out bool covered){
    covered=false;int3 brick=cell>>3;if(any(brick<0) || any(brick>=int3(bounds.x,bounds.y,bounds.x)))return true;
    float3 c=(cell+.5)*.125;bool cut=false;
    bool surveyed=forced || !columnKnown(brick.xz);uint link=firstShape(brick);
    uint cutoff=0;[branch] if(link!=0)cutoff=cellLoss(cell,brick,surveyed);
    [loop] while(link!=0){uint2 record=shellLinks[link-1];link=record.y;ShellShape s=shellShapes[record.x];
        if((uint)s.axisXMat.w!=m || (surveyed && s.axisYSurvey.w<.5) || (cutoff!=0 && asuint(s.axisZ.w)<=cutoff))continue;
        float3x3 basis=(float3x3)0;if(s.centerKind.w!=2)basis=inverseShape(s);
        if(!shapeContains(s,basis,c))continue;covered=true;
        if(clipRoot && !shapeIncludesRoot(s,basis,at))continue;
        [loop] for(uint i=0;i<27u;++i){int3 off=int3(i%3u,(i/3u)%3u,i/9u)-1;
            if(shapeContains(s,basis,c+off*.125) && !supportsShape(s,cell+off,m,forced)){cut=true;break;}}
        if(cut)break;
    }
    return !covered || cut;
}
