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
// The renderer submits 24 triangles per root. A plant can spend them on
// six pairs of grass blades, six leaves/culms, or three branched fronds.
static const uint Grass=0,Headed=1,Herb=2,Litter=3,Spear=4,Frond=5,Stubble=6;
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
    float2 grid=xz*8;int2 owner=(int2)grid;uint raw=landAt(owner,surveyed),m=landMat(raw);
    if(raw&LandTraffic)return; // cart ruts and desert wheelways share mineral caps with planted land
    if(!surveyed && ((raw^landAt(owner,true))&0xffffffu)!=0)return;
    bool arid=bounds.z==1,woodland=bounds.z==2,tundra=bounds.z==3,farm=bounds.z==4;
    bool sand=m==5,grass=m==4,earth=m==3;
    bool stubble=farm&&sand;
    if(!(grass||(arid&&(sand||m==6))||((woodland||tundra)&&earth)||stubble))return;
    // Express the same bilinear patch as the land receiver, starting at
    // the owning centre. Reuse its four taps for the grazed edge of a stand.
    float2 delta=frac(grid)-.5,fr=abs(delta);int2 stepDir=int2(delta.x<0?-1:1,delta.y<0?-1:1);
    uint4 words=uint4(raw,landAt(owner+int2(stepDir.x,0),surveyed),
                      landAt(owner+int2(0,stepDir.y),surveyed),landAt(owner+stepDir,surveyed));
    float4 heights=(words&65535u)/1024.;
    float hi=max(max(heights.x,heights.y),max(heights.z,heights.w)),lo=min(min(heights.x,heights.y),min(heights.z,heights.w));
    if(hi-lo>.30)return;
    float3 root=float3(xz.x,lerp(lerp(heights.x,heights.y,fr.x),lerp(heights.z,heights.w,fr.x),fr.y),xz.y);
    clipXY.y=abs(dot(root-centerSpan.xyz,cameraUp.xyz))-.5*centerSpan.w;
    if(clipXY.y>4.2)return; // largest clump incl. wind and bank
    float4 same=(float4)(((words^raw)&0xff0000u)==0);
    float margin=1-lerp(lerp(same.x,same.y,fr.x),lerp(same.z,same.w,fr.x),fr.y);
    int tile=coarseCell.x+coarseCell.y*(int)bounds.x;
    Skin coat=(Skin)0;if(surveyed)coat.deposit.y=surveySnow[tile];else coat=skins[tile];
    float region=noise2(xz*.21+3),thicket=noise2(xz*.48+16);
    float colony=noise2(xz*1.82+float2(2.3*thicket,-1.6*region));
    float patch=smoothstep(.25,.75,thicket*.43+region*.34+colony*.23);
    float density=arid?lerp(.012,.43,patch):woodland?lerp(.10,.83,patch):tundra?lerp(.06,.45,patch):lerp(.24,.93,patch);
    if(stubble)density*=.53;
    density*=1-smoothstep(.074,.15,lightCenter.w);
    density*=1-saturate(coat.tread.x*2+coat.tread.w*.60+coat.deposit.w*4+coat.deposit.y*1.8);
    if(r.z>density)return;
    // An established plant survives all three grids. The two finer cohorts
    // are shorter, and emerge between those plants without moving any root.
    float size=arid?lerp(.086,.25,patch):woodland?lerp(.10,.30,patch):tundra?lerp(.062,.16,patch):
               farm?lerp(.082,.196,patch):lerp(.064,.139,patch);
    float pick=random1(seed+53);uint form=Grass;
    if(stubble){form=Stubble;size=lerp(.048,.116,patch);}
    else if(arid)form=pick<.28+.53*thicket?Spear:Headed;
    else if(woodland&&earth&&pick<.68-.48*patch){form=Litter;size=lerp(.036,.082,colony);}
    else if(woodland&&!variant&&.61*thicket+.39*pick>.60)form=Frond;
    else if(pick<(woodland?.64:tundra?.43:.29)*(.25+1.3*colony))form=Herb;
    else if(pick>.95-.26*region)form=Headed;
    if(variant){
        size*=lerp(.52,.87,random1(seed+94))*smoothstep(0,.42,weight-.58*random1(seed+17));
        if(form==Herb && pick>.13)form=Grass;
    }
    size*=lerp(.63,1.17,random1(seed+31))*(1-.7*coat.tread.x)*(1-.73*margin);
    if(size<.025)return;
    float2 slope=8*stepDir*float2(lerp(heights.y-heights.x,heights.w-heights.z,fr.y),lerp(heights.z-heights.x,heights.w-heights.y,fr.x));
    // The root can be off screen while a wind-bent blade crosses the edge.
    // Orthographic extents include the sideways reach translated up the bank.
    float reach=.01+2.55*size,rise=.012+1.29*size;
    if(any(clipXY>float2(reach,reach*length(cameraUp.xz)+abs(cameraUp.y)*(rise+length(slope)*reach))))return;
    float3 samplePos=root+float3(0,.17,0);if(materialAtScene(samplePos,surveyed)!=0)return;
    float illum=1;
    [branch] if(sun.w!=0){float3 start=root+float3(0,.20,0);Contact hit=smoothTraceWorld(start,sun.xyz,sunRayReach(start),surveyed);
        if(hit.mat!=0)illum=hit.mat==11?.31:.08;
        if(!surveyed)illum*=modelLight(samplePos);}

    // Meadow, forest debris and withered grass share the receiver's physical
    // scan scales. Separate live tissue from bleached ends within each stand.
    uint photo=form==Litter?13u:arid||stubble?14u:12u;
    float metres=photo==13?1.5:photo==14?2.:2.51;
    float3 stock=photoBase.SampleLevel(photoSampler,float3(xz*(3.25/metres),photo),4).rgb;
    float val=clamp(.065+.88*dot(stock,float3(.2126,.7152,.0722)),.095,.36);
    float3 green=lerp(float3(.24,.47,.17),float3(.57,.75,.25),.63*region+.37*colony);
    float3 dry=lerp(float3(1.14,.72,.32),float3(.98,.88,.46),thicket);
    float straw=woodland?.11:tundra?.58:farm?.31:.42;
    straw=saturate(straw+.68*(.5-thicket)+.50*margin-.9*(stock.g-stock.r));
    float3 color=val*lerp(green,dry,arid?1:straw);
    if(form==Spear)color=val*lerp(float3(.36,.49,.31),dry,.81-.7*thicket);
    if(form==Herb||form==Frond)color=val*green*float3(.85,1.03,.93);
    if(form==Litter)color=lerp(float3(.072,.042,.024),float3(.25,.142,.051),r.y)*(.78+.73*val);
    if(stubble)color=val*float3(1.24,.86,.43);
    float wet=saturate(coat.deposit.x);
    color*=lerp(1,.69,wet)*lerp(.82,1.18,random1(seed+43));
    float3 up=normalize(float3(-slope.x,1,-slope.y));
    LocalIrradiance local=localIrradiance(samplePos,up,surveyed);
    float3 direct=keyIrradiance()*(.20+.55*saturate(dot(up,sun.xyz)))*illum;
    float3 light=diffuseSky(up)*local.openSky+local.bounced+direct;
    // Wind crosses a swath coherently. Compute the two wave phases once,
    // not 72 times; the spring response of each leaf follows in the VS.
    float air=rsqrt(1+dot(windWeather.xy,windWeather.xy));
    float gust=dot(xz,windWeather.xy*air+float2(.28,.14))-cameraBack.w*1.89;
    float sway=air*(.26+.18*sin(gust)+.065*sin(2.43*gust+4*colony))*(1-.46*wet);
    Growth g;g.rootHeight=float4(root,size);g.colorPhase=float4(color*light,random1(seed+71));
    // 8+8 grade, 5 wetness and 3 habit bits are exact in the float lane.
    uint2 grade=(uint2)round(clamp(slope*63+127,0,254));
    uint surfaceKey=grade.x|(grade.y<<8)|((uint)round(wet*31)<<16)|(form<<21);
    g.exposure=float4(direct.g/max(.001,light.g),observation(xz),sway,surfaceKey);newGrowth.Append(g);
}

struct Stem {float4 sv:SV_Position;float3 color:COLOR;float3 leaf:TEXCOORD0;};
Stem coverVS(uint vertex:SV_VertexID,uint id:SV_InstanceID){
    Growth g=growth[id];uint key=(uint)g.exposure.w,form=key>>21;
    float2 grade=(float2(key&255,(key>>8)&255)-127)/63;
    float wet=((key>>16)&31)/31.;
    uint blade=form==Frond?vertex/24u:vertex/12u,corner=vertex-blade*(form==Frond?24u:12u);
    uint hsh=scramble(asuint(g.colorPhase.w)+blade*2654435761u);
    float4 r=float4(hsh&255u,(hsh>>8)&255u,(hsh>>16)&255u,hsh>>24)/255.;
    float sn,cs;sincos(6.283185*g.colorPhase.w+blade*2.39996+1.24*(r.x-.5),sn,cs);
    float2 lean=float2(cs,sn),side=float2(-sn,cs);
    float h=g.rootHeight.w*(.63+.55*r.y);
    float2 breeze=windWeather.xy*(g.exposure.z*(.77+.42*r.z));
    float3 tint=g.colorPhase.rgb*(.79+.41*r.w);
    float2 local;float y,t,u,roll,rise,reach,rib=0;
    // rise and reach are the tangent along the blade; roll turns its sides
    // into the light. No camera-facing quads or artificial contact planes.
    if(form==Grass || (form==Headed && blade>=2)){
        // A curved ribbon and a low, diverging new shoot share a buried base.
        static const float2 pair[12]={
            float2(-.78,0),float2(.78,0),float2(-1,.52),float2(-1,.52),float2(.78,0),float2(1,.52),
            float2(-1,.52),float2(1,.52),float2(0,1),float2(-.85,0),float2(.85,0),float2(0,1)};
        bool shoot=corner>=9;float2 v=pair[corner];u=v.x;t=v.y;
        float bend=.23+.49*r.z,drop=.17+.23*r.z+.10*wet;
        float width=.044+.023*r.x+min(.044,.37*lightCenter.w/h);
        float2 base=lean*(.045+.24*r.w);
        float2 curve=lean*(.09+bend*t)+breeze*t;
        if(shoot)curve=.59*curve+side*(.61*r.y-.49);
        local=h*(base+curve*t+side*(width*u+(.19*r.w-.095)*t*(1-t)));
        float lift=shoot?.57+.17*r.x:1.12;
        y=h*t*(lift-drop*t)-min(.010,.11*h);
        reach=.09+2*bend*t;rise=lift-2*drop*t;
        roll=.47*u+.85*(r.x-.5);
        if(shoot)tint*=float3(.79,.87,.72);
        else tint*=lerp(1,float3(1.35,1.12,.87),t*t*r.w);
    }else if(form==Headed || form==Stubble){
        // The ear meets the top of the culm. On harvested ground that last
        // pair of triangles instead carries a kink and a ragged cut end.
        static const float2 spike[12]={
            float2(-.31,0),float2(.31,0),float2(-.22,.69),float2(-.22,.69),float2(.31,0),float2(.22,.69),
            float2(0,.69),float2(-.82,.82),float2(1,.86),float2(-.82,.82),float2(0,1),float2(1,.86)};
        static const float2 straw[12]={
            float2(-.76,0),float2(.76,0),float2(-.61,.57),float2(-.61,.57),float2(.76,0),float2(.61,.57),
            float2(-.61,.57),float2(.61,.57),float2(-.46,.92),float2(-.46,.92),float2(.61,.57),float2(.38,1)};
        bool cut=form==Stubble;float2 v=cut?straw[corner]:spike[corner];u=v.x;t=v.y;
        float bend=cut?.13+.45*r.w:.12+.24*r.w;
        local=h*(lean*(.05+.33*r.z+bend*t*t)+breeze*t*t*(cut?.36:1)+side*(.086*u+.12*t*(r.x-.5)));
        y=h*t*(1-.13*wet*t)-.006;
        reach=2*bend*t;rise=1;roll=.33*u+.7*(r.y-.5);
        if(!cut && corner>=6){tint*=float3(1.89,1.36,.84);rib=.76;}
    }else if(form==Frond){
        // A bent rachis carries five alternating leaflets. Interpolate their
        // joins along the same two straight segments, even at full deflection.
        static const float2 fern[24]={
            float2(-.034,0),float2(.034,0),float2(-.032,.5),float2(-.032,.5),float2(.034,0),float2(.032,.5),
            float2(-.032,.5),float2(.032,.5),float2(0,1),
            float2(0,.16),float2(-.32,.40),float2(0,.43),float2(0,.21),float2(.30,.47),float2(0,.48),
            float2(0,.41),float2(-.28,.68),float2(0,.67),float2(0,.51),float2(.25,.78),float2(0,.76),
            float2(0,.66),float2(-.17,.91),float2(0,.88)};
        float2 v=fern[corner];u=v.x;t=v.y;
        float arc=1-abs(2*t-1),flex=t-.25*arc;
        float span=.87+.35*r.x,lift=.28+.28*r.y-.16*wet;
        local=h*(lean*span*t+side*(u+.13*arc*(r.w-.5))+.67*breeze*flex);
        y=h*(lift*t+.34*arc-(corner<9?0:.41*abs(u))-.032);
        rise=lift+.68*(1-2*t);reach=span;roll=2.4*u;
        if(corner<9)tint*=float3(1.15,1.09,.83);
    }else{
        // Two unequal shoulders give a rolling, six-point leaf outline.
        // Shed leaves settle in broken drifts instead of a radial flower.
        static const float2 leaf[12]={
            float2(0,0),float2(-1,.36),float2(.84,.30),float2(-1,.36),float2(.84,.30),float2(-.69,.71),
            float2(-.69,.71),float2(.84,.30),float2(.80,.66),float2(-.69,.71),float2(0,1),float2(.80,.66)};
        float2 v=leaf[corner];u=v.x;t=v.y;rib=1;
        bool shed=form==Litter,spear=form==Spear;
        float arc=4*t*(1-t),span=shed?1:spear?.28+.45*r.x:.63+.54*r.x;
        float width=spear?.084:shed?.27:.15+.11*r.z;
        float lift=shed?.036:spear?.86:.19+.45*r.w;
        float arch=shed?.10:spear?.16:.24+.12*r.y;
        float twist=(r.w-.5)*(shed?.13:.32);
        float2 base=shed?lean*(r.w-.61)+side*(1.64*r.z-.82):lean*.032;
        local=h*(base+lean*span*t+side*(u*width+.22*arc*(r.x-.5))+breeze*t*t*(shed?0:spear?.29:.68));
        y=h*((lift*t+arch*arc)*(1-.22*wet)+twist*u-(shed?.05:.067));
        reach=span;rise=lift+4*arch*(1-2*t);roll=.41*u-2*twist;
        if(shed)tint*=lerp(float3(.67,.72,.75),float3(1.3,1.11,.92),r.x);
    }
    float3 p=g.rootHeight.xyz+float3(local.x,y+dot(grade,local),local.y);
    float2 slope=side*roll-lean*rise;
    float3 n=normalize(float3(slope.x-reach*grade.x,reach,slope.y-reach*grade.y));
    float ndl=dot(n,sun.xyz),keyShare=g.exposure.x;
    // Wrap transmitted light through the back of a thin blade, but let the
    // overhead canopy, actors and local sky still determine its actual energy.
    float wrap=.44+.81*saturate(ndl)+.55*saturate(-ndl);
    float occlusion=form==Litter?.72+.24*t:.30+.76*saturate(1.47*t);
    float3 diffuse=tint*(occlusion*lerp(.87+.15*abs(n.y),wrap,keyShare));
    float glint=saturate(dot(n,normalize(sun.xyz+cameraBack.xyz)));
    glint*=glint;glint*=glint;glint*=glint;
    diffuse+=tint*((.09+.53*wet)*glint*t*keyShare);
    float3 encoded=displayColor(fieldRadiance(diffuse,p));
    Stem o;o.sv=project(p);o.color=lerp(surveyMist(encoded,.39),encoded,g.exposure.y);
    o.leaf=float3(u,t,rib*g.exposure.y);return o;
}
float4 coverPS(Stem v):SV_Target {
    float3 color=v.color;float2 footprint=fwidth(v.leaf.xy);
    [branch] if(v.leaf.z>0 && lightCenter.w<.012){
        // Filter the midrib and oblique secondary veins as soon as their
        // projected footprint becomes subpixel. No cutouts or depth bias.
        float u=abs(v.leaf.x),t=v.leaf.y,phase=t*6-1.45*u;
        float rib=saturate(1-11*u)*saturate(1-4*footprint.x);
        float veins=saturate(1-8*abs(frac(phase)-.5))*saturate(1-12*footprint.y-2.9*footprint.x);
        color*=1+v.leaf.z*(.16*rib+.081*veins-.049*u)*(1-smoothstep(.005,.012,lightCenter.w));
    }
    return float4(color,1);
}
