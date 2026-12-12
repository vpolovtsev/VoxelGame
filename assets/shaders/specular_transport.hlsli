#ifndef FIELD_SPECULAR_TRANSPORT
#define FIELD_SPECULAR_TRANSPORT
#include "mirror_view.hlsli"

// Both primary fabric and the abbreviated sender use the same stock IDs.
uint surfaceStock(uint m,bool roof,bool bark,bool land,bool exposed,bool wheelway){
    static const uint stock[28]={3,3,3,1,12,2,1,4,6,5,7,12,9,9,2,10,8,3,7,9,9,9,9,0,16,17,11,3};
    if(land && exposed && m==7)return 3;
    if(land && !exposed){
        uint region=(uint)bounds.z;
        if(m==27 || (region==1 && (m==3 || m==6)) || (region==3 && (m==3 || m==5 || m==6)))return 15;
        if(region==2 && m==3 && !wheelway)return 13;
        if(region==2 && m==4)return 0;
        if(region==4 && m==5)return wheelway?1u:14u;
    }
    return roof && m==8?11u:roof && m==12?17u:m==18?14u:m==10 && bark?8u:stock[m];
}
float3 enamelStock(uint m){
    static const float3 paint[4]={float3(.086,.238,.323),float3(.35,.086,.058),float3(.46,.32,.091),float3(.105,.235,.136)};
    return paint[m-19u];
}

// Only indexed neighborhoods with potential print stock need exact finish
// ownership. This is a broad phase, NOT a choice of winning shape.
bool trayNeighborhood(int3 brick,bool surveyOnly){
    uint link=firstShape(brick);
    [loop] while(link!=0){
        uint2 r=shellLinks[link-1];link=r.y;ShellShape s=shellShapes[r.x];
        float finish=frac(s.axisXMat.w);
        if(finish>=1./4096 && finish<=4./4096 && (!surveyOnly || s.axisYSurvey.w>.5))return true;
    }
    return false;
}
bool senderPrint(uint marked,float3 hit,float3 n,float3 ray,float width,out float3 ink){
    ink=0;if(!marked)return false;
    ShellShape s=shellShapes[marked-1];uint stock=(uint)round(frac(s.axisXMat.w)*4096);
    if(stock<1u || stock>4u)return false;
    float3x3 basis=inverseShape(s);float3 front=normalize(basis[2]),delta=hit-s.centerKind.xyz;
    float3 e=(uint)s.centerKind.w==5u?insetExtent(s.centerKind.w):float3(1,1,1);
    float facing=-dot(ray,front);
    if(facing<=.001 || dot(n,front)<.998 || abs(dot(delta-e.z*s.axisZ.xyz,front))>.00025)return false;
    float3 across=(.5/e.x)*basis[0],down=(-.5/e.y)*basis[1];
    float2 uv=.5+float2(dot(delta,across),dot(delta,down));
    if(any(uv<-.00001) || any(uv>1.00001))return false;
    across+=front*(dot(across,ray)/facing);down+=front*(dot(down,ray)/facing);
    float2 span=width*float2(length(across),length(down)),margin=min(.5,.5*span+.5/1024.);
    ink=photoBase.SampleGrad(photoSampler,float3(clamp(uv,margin,1-margin),PairedStocks+stock),float2(span.x,0),float2(0,span.y)).rgb;
    return true;
}

// The coarse hit already supplies the foreground. Only refine the skin in
// its short voxel uncertainty interval, not the full primary spline trace.
// authoredTrace orders ALL shapes (including plain/newer sheets) and uses
// primary support/loss tests. An exposed raw cut before that skin wins.
uint trayFace(inout Contact raw,inout int3 cell,float3 o,float3 d,float skip,float reach,bool survey){
    float begin=max(skip,raw.distance-.29),end=min(reach,raw.distance+.29);
    float3 src;uint marked;
    Contact skin=authoredTrace(mad(d,begin,o),d,end-begin,survey,src,marked);
    if(skin.mat==0)return 0;
    skin.distance+=begin;
    if(raw.distance<skin.distance-.000025){
        float3 n=raw.n,inv=1/(d+float3(d==0));int3 c=cell,dir=(int3)sign(d);
        float t=raw.distance;uint m=raw.mat;
        // A .29-unit segment crosses at most seven fine grid planes.
        [loop] for(int i=0;i<8;++i){
            if(m!=0){bool owned;
                if(useResidual(c,m,mad(d,t,o),survey,true,owned)){raw=contact(t,n,m);cell=c;return 0;}
            }
            float3 next=nextPlane(c,.125,o,inv,dir);t=least(next);
            if(t>=skin.distance-.000025)break;
            c+=dir*int3(next<=t);n=entryNormal(next,t,dir);m=readCell(c,survey);
        }
    }
    raw=skin;cell=(int3)floor(src*8);return marked;
}

// Filter a cone on the sending surface. Its long axis is the incident ray
// projected onto the face. Empty support around a silhouette or a notch
// admits the sky; a broad intact wall keeps its full integrated radiance.
float senderCoverage(float3 p,float3 n,float3 ray,int3 cell,float width,bool survey){
    if(width<=.035)return 1;
    float3 tangent=ray-n*dot(ray,n);
    if(dot(tangent,tangent)<.001)tangent=cross(n,abs(n.y)<.94?float3(0,1,0):float3(1,0,0));
    tangent=normalize(tangent);float r=min(.34,.50*width);
    float3 side=cross(n,tangent)*r,along=tangent*min(.44,r/max(.35,abs(dot(n,ray))));
    float3 anchor=clamp(p-n*.012,cell*.125+.002,(cell+1)*.125-.002);
    float count=1;
    [loop] for(int i=0;i<4;++i){
        float3 offset=i==0?along:i==1?-along:i==2?side:-side;
        count+=materialAtScene(anchor+offset,survey)!=0;
    }
    return lerp(1,.2*count,smoothstep(.035,.105,width));
}

// The second surface needs outgoing radiance, not another evaluation of the
// receiver shader. Project ONE base photograph in the sender's land frame.
// The footprint grows in world space with both ray length and lobe width.
float4 senderRadiance(Contact h,float3 origin,float3 ray,float skip,float reach,float cone,float pixel,bool forced){
    float3 p=mad(h.distance,ray,origin),face=h.distance>.00001?h.n:-ray;
    int3 stepDir=(int3)sign(ray);
    int3 cell=entryCell(origin,ray,1/(ray+float3(ray==0)),stepDir,h.distance,.125);
    cell=clamp(cell,0,int3(bounds.x,bounds.y,bounds.x)*8-1);
    bool historic=forced || !columnKnown(cell.xz>>3) || !columnKnown(clamp((int2)floor(p.xz),0,(int)bounds.x-1));
    uint marked=0;
    bool exactTray=false;
    // Ink belongs to a surviving face, not a material number. Thin shop
    // timber and shelter steel use the same stock as a pressed-metal sheet.
    [branch] if(h.distance>.00001)exactTray=trayNeighborhood(cell>>3,historic);
    [branch] if(exactTray){
        marked=trayFace(h,cell,origin,ray,skip,reach,historic);
        p=mad(h.distance,ray,origin);face=h.n;
        historic=historic || !columnKnown(cell.xz>>3) || !columnKnown(clamp((int2)floor(p.xz),0,(int)bounds.x-1));
    }
    uint m=h.mat,cap=landAt(cell.xz,historic);float3 n=face;
    bool land=landFabric(m) && (cell.y+.5)*.125<landHeight(cap)+.001;
    bool top=land && landMat(cap)==m && abs((cell.y+1)*.125-landHeight(cap))<=.063 && face.y>.5;
    if(top){LandPatch l=landPatch(p.xz,historic);if(gentlePatch(l)){float2 g=landSlope(l);n=normalize(float3(-g.x,1,-g.y));}}
    bool fresh=land && !top;
    if(top && !historic){uint old=landAt(cell.xz,true);fresh=(old&0x007fffffu)!=(cap&0x007fffffu);}
    float2 right=land?float2(1,0):frameRight(cap>>24);float3 R=float3(right.x,0,right.y),F=float3(-right.y,0,right.x);
    float3 local=float3(dot(n,R),n.y,dot(n,F)),a=abs(local);
    bool floorFace=a.y>=max(a.x,a.z),side=!floorFace && a.x>a.z;
    float3 u=side?F*(local.x>0?-1:1):R*(!floorFace && local.z<0?-1:1);
    float3 v=floorFace?F*(n.y<0?-1:1):float3(0,-1,0);
    float2 plane=float2(dot(p,u),dot(p,v));
    bool roof=!land && floorFace && (m==25 || m==26 || m==8 || m==12 || m==18);
    uint slice=surfaceStock(m,roof,false,land,fresh,(cap&LandTraffic)!=0);
    float footprint=min(.95,(pixel+h.distance*cone)/max(.30,abs(dot(face,ray))));
    float broad=noise2(p.xz*.331+float2(.23,-.36)*p.y+float2(3,9));
    float3 albedo=0;bool printed=false;
    [branch] if(marked)printed=senderPrint(marked,p,n,ray,max(.002,pixel+h.distance*cone),albedo);
    if(!printed && m==13){
        float3 tangent=a.x>a.z?F:R;
        float2 backing=3.25*float2(dot(p,tangent),p.y)+float2(dot(ray,tangent),ray.y)*(.65/max(.27,-dot(ray,n)));
        albedo=lerp(float3(.012,.027,.031),float3(.093,.090,.072),smoothstep(.37,.70,noise2(backing*float2(.42,.27))));
    }else if(!printed && m==14)albedo=lerp(float3(.018,.054,.050),float3(.035,.084,.073),broad);
    else if(!printed && (m==11 || m==23))albedo=pigmentLinear(pigment(m))*(.68+.50*broad);
    else if(!printed){
        float freq=3.25/PhotoMeters[slice];
        float grad=max(.002,footprint)*freq;
        float3 scan=photoBase.SampleGrad(photoSampler,float3(plane*freq,slice),float2(grad,0),float2(0,grad)).rgb;
        float y=dot(scan,float3(.2126,.7152,.0722));albedo=lerp(scan,y.xxx,.09)*(.90+.17*broad);
        if(m>=19 && m<=22)albedo=enamelStock(m)*(.78+.48*saturate(y));
        else if(m==15)albedo=lerp(float3(.052,.115,.119),float3(.23,.32,.31),saturate(y*.6+broad*.26));
        else if(m==16)albedo=lerp(float3(.015,.012,.010),float3(.046,.041,.034),saturate(2*y));
        else if(m==1)albedo*=.48;
        else if(slice==12)albedo=turfPigment(albedo);
        else if(m==12 || m==25)albedo*=.66; // only the non-conducting/diffuse fraction returns here
    }
    Skin skin=sampleDeposit(cell.xz>>3,historic);
    albedo*=lerp(1,float3(.53,.57,.57),saturate(skin.deposit.x));
    float snow=m==14?0:smoothstep(.04,.53,skin.deposit.y-.19*broad)*smoothstep(.12,.94,n.y);
    albedo=lerp(albedo,float3(.67,.70,.72),snow);
    float incidence=saturate(dot(n,sun.xyz));
    // A short incident visibility leg, not a second primary shadow traversal.
    // A hidden sender's light cannot depend on live terrain or actor shadows.
    [branch] if(incidence>0 && sun.w!=0){
        float3 start=p+face*.008+sun.xyz*.001;
        Contact shade=traceMaterialVolume(start,sun.xyz,3.5,historic,false);
        incidence*=shade.mat==0?1:shade.mat==11?.32:.055;
        if(!historic)incidence*=modelLight(start);
    }
    float fill=(m==11?.58:1)*(1-smoothstep(.80*reach,reach,h.distance));
    fill*=senderCoverage(p,face,ray,cell,pixel+h.distance*cone,historic);
    return float4(albedo*(max(0,diffuseSky(n))+keyIrradiance()*incidence),fill);
}

// GGX split-sum directional albedo (the environment's mips already contain
// the convolved sky, without the solar key). Use it ONCE for sky, buildings
// and actors alike; a local surface REPLACES the sky in that solid angle.
float3 specularWeight(float3 f0,float rough,float nv){
    float4 c=rough*float4(-1,-.0275,-.572,.022)+float4(1,.0425,1.04,-.04);
    float a=min(c.x*c.x,exp2(-9.28*nv))*c.x+c.y;
    float2 ab=float2(-1.04,1.04)*a+c.zw;return saturate(f0*ab.x+ab.y);
}
// A bilinear road/pond or a rounded pane can sit just INSIDE its voxel
// support. Leave only that contiguous material, along the true reflection
// ray. A blanket normal bias would displace the actor's feet or skip an
// adjacent mullion. Treat a long run as opaque rather than leak through it.
Contact glossContact(float3 origin,float3 ray,float reach,bool forced,uint launchMat,out float skip){
    skip=0;
    [branch] if(launchMat!=0){
        int3 stepDir=(int3)sign(ray);float3 inv=1/(ray+float3(ray==0));
        int3 cell=entryCell(origin,ray,inv,stepDir,0,.125);
        // A launch exactly on a cell plane belongs to the forward cell;
        // its material need not match floor(origin*8) on this tap's ray.
        bool inSupport=true;
        if(any(cell!=(int3)floor(origin*8)))inSupport=readCell(cell,forced)==launchMat;
        [loop] for(int i=0;inSupport && i<7;++i){
            float3 next=nextPlane(cell,.125,origin,inv,stepDir);float edge=least(next);
            if(edge>=reach)return contact(reach,0,0);
            if(edge>.31)return contact(0,-ray,launchMat);
            cell+=stepDir*int3(next<=edge);
            uint id=readCell(cell,forced);
            if(id!=0 && id!=launchMat){skip=edge;return contact(edge,entryNormal(next,edge,stepDir),id);}
            if(id==0){skip=min(reach,edge+.00016);break;}
        }
    }
    Contact h=traceMaterialVolume(mad(ray,skip,origin),ray,reach-skip,forced,false);
    h.distance+=skip;return h;
}
// Each filtered actor tap has its own path to the receiver: a thin upright
// can lie between taps, or cover only one at the lip of a breach. Reuse the
// measured atlas color, but never borrow a neighbor's visibility or depth.
float4 mirrorActorTransport(float3 origin,float3 geomN,float3 ray,float reach,float rough,bool surveyOnly,uint launchMat){
    if(surveyOnly)return 0;
    MirrorFootprint f=mirrorFootprint(origin,ray,reach,rough);if(f.fit<=0)return 0;
    float4 sum=0;
    float guard=max(.00003,2.384186e-7*greatest(abs(origin)));
    [loop] for(int i=0;i<4;++i){
        float3 delta;float4 tap=mirrorCandidate(f,i,reach,delta);if(tap.a<=0)continue;
        float length2=dot(delta,delta);
        if(dot(delta,geomN)<=0 || length2>=reach*reach)continue;
        int2 column=(int2)floor((origin+delta).xz);
        if(any(column<0)||any(column>=(int)bounds.x)||!columnKnown(column))continue;
        float travel=sqrt(length2);float3 d=delta/travel;
        // Conservative at coincident depths; stay inside the bounded reach.
        float limit=min(reach,travel+guard),skip;float3 source;uint printed;
        Contact raw=glossContact(origin,d,limit,surveyOnly,launchMat,skip);
        if(raw.mat!=0)continue;
        // The geometric-normal launch already clears the analytic receiver.
        // Do not skip a control interval on THIS test: it could contain a
        // real oblique lip distinct from the receiver's own raw support.
        Contact actual=authoredTrace(origin,d,limit,surveyOnly,source,printed);
        if(actual.mat==0)sum+=tap;
    }
    return float4(sum.rgb/max(1.e-5,sum.a),sum.a);
}
float3 incidentGloss(float3 origin,float3 geomN,float3 ray,float rough,float3 sky,float3 weight,float coverage,float pixel,bool forced,bool actors,uint receiverMat,out bool evaluated){
    float share=coverage*(1-smoothstep(.37,.55,rough))*(1-smoothstep(.066,.145,pixel))*smoothstep(.002,.065,dot(geomN,ray));
    float gain=share*greatest(weight);
    share*=smoothstep(.0015,.006,gain);
    evaluated=share>.012;
    [branch] if(!evaluated)return sky;
    uint launchMat=0;
    [branch] if(receiverMat!=0 && materialAtScene(origin,forced)==receiverMat)launchMat=receiverMat;
    float reach=lerp(10.,4.5,smoothstep(.21,.55,rough));
    // One centerline for geometry. The growing world-space cone controls
    // both sender texture LOD and finite silhouette coverage; no nested
    // multi-ray loop enclosing a complete static/posed visibility program.
    float cone=.58*rough*rough,skip;float3 incoming=sky;
    Contact hit=glossContact(origin,ray,reach,forced,launchMat,skip);
    [branch] if(hit.mat!=0){
        float4 sender=senderRadiance(hit,origin,ray,skip,reach,cone,pixel,forced);
        incoming=lerp(sky,sender.rgb,sender.a);
    }
    [branch] if(actors && !forced){
        float4 actor=mirrorActorTransport(origin,geomN,ray,reach,rough,forced,launchMat);
        incoming=lerp(incoming,actor.rgb,actor.a);
    }
    return lerp(sky,incoming,share);
}

float3 lightSurface(float3 base,float metal,float3 f0,float rough,float ao,float3 N,float3 geomN,float3 origin,
                    float visibility,float skyVis,float3 bounced,float3 lamps,float coverage,float pixel,bool forced,bool actors,uint receiverMat,out bool evaluated){
    float3 V=cameraBack.xyz,L=sun.xyz,H=normalize(V+L);
    float nv=max(.001,saturate(dot(N,V))),nl=saturate(dot(N,L)),nh=saturate(dot(N,H)),vh=saturate(dot(V,H));
    float3 fresnel=f0+(1-f0)*pow(1-vh,5),diff=base*(1-metal);
    float alpha=rough*rough,a2=alpha*alpha,den=(1-nh*nh)+nh*nh*a2;
    // GGX NDF times pi (keyIrradiance is already /pi), correlated Smith V.
    float d=a2/max(1.e-9,den*den);
    float g=.5/max(.0001,nl*sqrt(nv*nv*(1-a2)+a2)+nv*sqrt(nl*nl*(1-a2)+a2));
    float3 key=keyIrradiance()*nl*visibility*(diff*(1-fresnel)+d*g*fresnel);
    float3 weight=specularWeight(f0,rough,nv),ray=reflect(-V,N);
    float3 sky=solarEnvironment(ray,rough)*skyVis;
    float3 incoming=incidentGloss(origin,geomN,ray,rough,sky,weight,coverage,pixel,forced,actors,receiverMat,evaluated);
    return key+diff*(1-weight)*((diffuseSky(N)*skyVis+bounced)*ao+lamps)+incoming*weight*lerp(.60,1,ao);
}
#endif
