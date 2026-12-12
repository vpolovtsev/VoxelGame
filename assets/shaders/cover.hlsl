#include "scene.hlsli"
#include "trace.hlsli"
#include "landscape_volume.hlsli"
#include "solar_transport.hlsli"
// Scatter once per spatial cell on the GPU, not once per blade vertex on the CPU. Occupied roads,
// floors, water, excavated soil and a deep tire rut cannot continue growing their old grass.
struct Growth {float4 rootHeight;float4 colorPhase;float4 exposure;};
AppendStructuredBuffer<Growth> newGrowth:register(u0);
StructuredBuffer<Growth> growth:register(t11);
Buffer<float> surveySnow:register(t24);
cbuffer CoverGrid:register(b2){int2 gridOrigin;uint2 gridExtent;uint gridStride;float patchPitch;}
uint groundWord(int2 cell,bool surveyOnly){
    int size=(int)bounds.x*8;cell=clamp(cell,0,size-1);
    uint id=cell.x+cell.y*size,value=0;
    [branch] if(surveyOnly||!columnKnown(cell>>3))value=surveyLand[id];
    else value=liveLand[id];
    return value;
}
float altitude(uint sky){return float(sky&65535)/1024;}
[numthreads(8,8,1)]
void coverCS(uint3 tid:SV_DispatchThreadID){
    if(any(tid.xy>=gridExtent))return;
    int2 cell=gridOrigin*4+int2(tid.xy*gridStride);
    uint variant=(cell.x|cell.y)&3;
    float weight=1;
    if(variant&1u)weight=(1-smoothstep(.004,.009,lightCenter.w))*(1-smoothstep(7,12,centerSpan.w));
    else if(variant)weight=(1-smoothstep(.010,.024,lightCenter.w))*(1-smoothstep(15,30,centerSpan.w));
    if(weight<=0)return;
    uint seed=scramble(asuint(cell.x)*9511261u ^ asuint(cell.y)*32000857u);
    float3 r=float3(random1(seed),random1(seed+3),random1(seed+7));
    float2 xz=((cell>>2)+.01+.98*r.xy)*patchPitch;
    if(any(xz<0)||any(xz>=bounds.x))return;
    // The camera has no roll. Reject off-width roots before any map read,
    // particularly the many candidates under the full-height prism at zoom.
    float2 clipXY;
    clipXY.x=abs(dot(xz-centerSpan.xz,cameraRight.xz))-.5*centerSpan.w*cameraRight.w;
    if(clipXY.x>1.1)return;
    int2 coarseCell=(int2)xz;bool surveyed=!columnKnown(coarseCell);
    int2 owner=(int2)(xz*8);uint raw=groundWord(owner,surveyed),m=landMat(raw);
    if(raw&LandTraffic)return; // cart ruts and desert wheelways share mineral caps with planted land
    if(!surveyed && ((raw^groundWord(owner,true))&0xffffffu)!=0)return;
    bool arid=bounds.z==1,woodland=bounds.z==2,tundra=bounds.z==3,farm=bounds.z==4;
    bool sand=m==5,grass=m==4,earth=m==3;
    bool stubble=farm&&sand;
    if(!(grass||(arid&&(sand||m==6))||((woodland||tundra)&&earth)||stubble))return;
    float2 uv=xz*8-.5,fr=frac(uv);int2 a=(int2)floor(uv);
    float4 heights=float4(altitude(groundWord(a,surveyed)),altitude(groundWord(a+int2(1,0),surveyed)),
                          altitude(groundWord(a+int2(0,1),surveyed)),altitude(groundWord(a+1,surveyed)));
    float hi=max(max(heights.x,heights.y),max(heights.z,heights.w)),lo=min(min(heights.x,heights.y),min(heights.z,heights.w));
    if(hi-lo>.30)return;
    float3 root=float3(xz.x,lerp(lerp(heights.x,heights.y,fr.x),lerp(heights.z,heights.w,fr.x),fr.y),xz.y);
    clipXY.y=abs(dot(root-centerSpan.xyz,cameraUp.xyz))-.5*centerSpan.w;
    if(clipXY.y>4.2)return; // largest clump incl. wind and bank
    float3 samplePos=root+float3(0,.17,0);uint above=materialAtScene(samplePos,surveyed);if(above!=0)return;
    int tile=coarseCell.x+coarseCell.y*(int)bounds.x;
    Skin coat=(Skin)0;if(surveyed)coat.deposit.y=surveySnow[tile];else coat=skins[tile];
    float region=noise2(xz*.21+3),thicket=noise2(xz*.48+16);
    float patch=smoothstep(.28,.74,thicket*.58+region*.42);
    float density=arid?lerp(.012,.43,patch):woodland?lerp(.10,.83,patch):tundra?lerp(.06,.45,patch):lerp(.24,.93,patch);
    if(stubble)density*=.53;
    float nativeArea=lightCenter.w;
    density*=1-smoothstep(.074,.15,nativeArea);
    density*=1-saturate(coat.tread.x*2+coat.tread.w*.60+coat.deposit.w*4+coat.deposit.y*1.8);
    if(r.z>density)return;
    // Fine grass fills in between established plants, not twelve extra
    // full-size yuccas. Stagger emergence without moving a single root.
    float size=arid?lerp(.08,.25,patch):woodland?lerp(.075,.30,patch):tundra?lerp(.055,.16,patch):farm?lerp(.042,.171,patch):lerp(.035,.114,patch);
    // Species form local populations, not a uniform confetti mix. The entire
    // stand uses the same 72-vertex indirect instance budget as a grass tuft.
    float pick=random1(seed+53);uint form=0; // grass, seed heads, rosette, fallen leaves, arid spear
    if(stubble){form=1;size=lerp(.06,.12,patch);}
    else if(arid)form=pick<.50+.35*thicket?4:1;
    else if(woodland&&earth&&pick<.62-.29*region){form=3;size=lerp(.042,.102,thicket);}
    else if(pick<(woodland?.69:tundra?.44:.32)*(.48+.64*thicket)){form=2;size*=woodland?1.13:.91;}
    else if(pick>.91-.18*patch)form=1;
    if(variant){
        size*=lerp(.48,.86,random1(seed+94))*smoothstep(0,.42,weight-.58*random1(seed+17));
        if(!arid && form==2 && pick>.10)form=0;
    }
    size*=lerp(.53,1.17,random1(seed+31))*(1-.7*coat.tread.x);
    if(size<.025)return;
    float2 slope=8*float2(lerp(heights.y-heights.x,heights.w-heights.z,fr.y),lerp(heights.z-heights.x,heights.w-heights.y,fr.x));
    // The root can be off screen while a wind-bent blade crosses the edge.
    // Orthographic extents include the sideways reach translated up the bank.
    float reach=.01+2.55*size,rise=.012+1.29*size;
    if(any(clipXY>float2(reach,reach*length(cameraUp.xz)+abs(cameraUp.y)*(rise+length(slope)*reach))))return;
    float illum=1;
    [branch] if(sun.w!=0){float3 start=root+float3(0,.20,0);Contact hit=smoothTraceWorld(start,sun.xyz,sunRayReach(start),surveyed);
        if(hit.mat!=0)illum=hit.mat==11?.36:.12;
        if(!surveyed)illum*=modelLight(samplePos);}
    uint photo=form==3?13u:arid||stubble?14u:12u;
    float3 pigment=photoBase.SampleLevel(photoSampler,float3(xz*.88,photo),3.8).rgb;
    float val=clamp(dot(pigment,float3(.2126,.7152,.0722))+.065,.065,.38);
    float3 green=lerp(float3(.32,.52,.19),float3(.58,.75,.30),region);
    float3 dry=lerp(float3(.88,.64,.33),float3(.80,.75,.39),thicket);
    float dryShare=woodland?.12:tundra?.57:farm?.29:.56;
    float3 color=val*(arid?dry:lerp(green,dry,saturate(dryShare+.54*(.5-thicket))));
    if(form==2)color*=float3(.79,.96,.87);
    if(form==3)color=lerp(float3(.073,.047,.024),float3(.21,.126,.054),r.y)*(.76+.75*val);
    if(stubble)color=val*float3(1.22,.86,.45);
    color*=lerp(1,.69,coat.deposit.x)*lerp(.84,1.14,random1(seed+43));
    LocalIrradiance local=localIrradiance(samplePos,float3(0,1,0),surveyed);
    color*=diffuseSky(float3(0,1,0))*local.openSky+local.bounced+keyIrradiance()*(.19+.50*sun.y)*illum;
    Growth g;g.rootHeight=float4(root,size);g.colorPhase=float4(color,random1(seed+71));
    uint2 grade=(uint2)round(clamp(slope*63+127,0,254));
    uint surfaceKey=grade.x|(grade.y<<8)|((uint)round(saturate(coat.deposit.x)*31)<<16);
    g.exposure=float4(illum,observation(xz),form,surfaceKey);newGrowth.Append(g);
}
struct Stem {float4 sv:SV_Position;float3 color:COLOR;};
Stem coverVS(uint vertex:SV_VertexID,uint id:SV_InstanceID){
    Growth g=growth[id];uint form=(uint)g.exposure.z;
    uint surfaceKey=(uint)g.exposure.w;
    float2 grade=(float2(surfaceKey&255,(surfaceKey>>8)&255)-127)/63;
    float wet=(surfaceKey>>16)/31.;
    uint blade=form==0?vertex/9u:vertex/12u,corner=vertex-blade*(form==0?9u:12u);
    float seed=g.colorPhase.w+blade*.618034,turn=6.283185*frac(seed);float sn,cs;sincos(turn,sn,cs);
    float2 lean=float2(cs,sn),side=float2(-sn,cs);float h=g.rootHeight.w*lerp(.64,1.28,frac(seed*47.13));
    float2 air=windWeather.xy*rsqrt(1+dot(windWeather.xy,windWeather.xy));
    float wave=sin(cameraBack.w*1.74+dot(g.rootHeight.xz,float2(.96,.68)))+.28*sin(cameraBack.w*3.12+g.colorPhase.w*21);
    float2 breeze=air*(.31+.23*wave)*(1-.48*wet);
    float2 local;float y,t,vein=0;float3 pigment=g.colorPhase.rgb;
    if(form==0){
        static const float2 strip[9]={float2(-1,0),float2(1,0),float2(-1,.56),float2(-1,.56),float2(1,0),float2(1,.56),float2(-1,.56),float2(1,.56),float2(0,1)};
        float2 v=strip[corner];t=v.y;
        local=lean*(.006+(.15+.48*frac(seed*29.3))*h)+h*(lean*(.12*t+.56*t*t)+breeze*t*t);
        local+=side*v.x*h*lerp(.025,.047,frac(seed*31.41))*(1-.69*t);
        y=h*(t-.13*t*t)-min(.009,.10*h);
    }else if(form==1){
        // A narrow culm and a distinct pointed ear, bent from one rooted stem.
        static const float2 ear[12]={float2(-.13,0),float2(.13,0),float2(-.13,.74),float2(-.13,.74),float2(.13,0),float2(.13,.74),
            float2(0,.70),float2(-1,.84),float2(1,.84),float2(-1,.84),float2(0,1),float2(1,.84)};
        float2 v=ear[corner];t=v.y;
        local=h*(lean*(.20+.39*t*t)+breeze*t*t+side*v.x*.075);
        y=h*t*(1-.16*wet*t)-.005;
        if(corner>=6)pigment=lerp(pigment,pigment*float3(1.64,1.19,.69),.78);
    }else{
        // Four triangles fold a broad leaf around its midrib. Needle/yucca
        // spears stand upright, rosettes arc outward, dry forest litter curls
        // close to the grade. Upper and lower halves do not face the camera.
        static const float2 leaf[12]={float2(0,0),float2(-1,.48),float2(0,.52),float2(0,0),float2(0,.52),float2(1,.48),
            float2(-1,.48),float2(0,1),float2(0,.52),float2(0,.52),float2(0,1),float2(1,.48)};
        float2 v=leaf[corner];t=v.y;bool shed=form==3,spear=form==4;float mid=4*t*(1-t);
        float span=shed?1.18:spear?.57:1.02;
        float width=spear?.090:shed?.24:.20+.09*frac(seed*15.4);
        local=h*(lean*((shed?.63:.055)+span*t)+side*(v.x*width+.11*mid*(frac(seed*4.2)-.5))+breeze*t*t*(shed?.08:spear?.40:.75));
        y=shed?h*(.050+.15*mid+.09*t*(1-wet)):
                    h*((spear?.94:.37)*t+(spear?.12:.35)*mid)*(1-(spear?.09:.24)*wet);
        y-=h*(shed?.07:.12)*abs(v.x);vein=mid*(1-abs(v.x));
    }
    float3 p=g.rootHeight.xyz+float3(local.x,y+dot(grade,local),local.y);
    float orient=.45+.55*abs(dot(lean,sun.xz));float3 diffuse=pigment*lerp(.82,1.18,frac(seed*15.43))*(.42+.65*t+.14*vein)*(.87+.16*orient);
    diffuse+=keyIrradiance()*float3(.030,.039,.017)*t*t*g.exposure.x*(form==3?.16:.68);
    float3 encoded=displayColor(fieldRadiance(diffuse,p));
    Stem o;o.sv=project(p);o.color=lerp(surveyMist(encoded,.39),encoded,g.exposure.y);return o;
}
float4 coverPS(Stem v):SV_Target {return float4(v.color,1);}
