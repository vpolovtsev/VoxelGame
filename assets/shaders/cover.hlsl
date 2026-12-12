#include "scene.hlsli"
#include "trace.hlsli"
#include "landscape_volume.hlsli"
#include "solar_transport.hlsli"
// Scatter once per spatial cell on the GPU, not once per blade vertex on the CPU. Occupied roads,
// floors, water, excavated soil and a deep tire rut cannot continue growing their old grass.
struct Growth {float4 rootHeight;float4 colorWind;float4 exposure;};
AppendStructuredBuffer<Growth> newGrowth:register(u0);
StructuredBuffer<Growth> growth:register(t11);
Buffer<float> surveySnow:register(t24);
cbuffer CoverGrid:register(b2){int2 gridOrigin;uint2 gridExtent;uint gridStride;float patchPitch;}
// 24 triangles per root. A grass stand has four curved blades and twelve
// finer shoots; a broadleaf can share its footprint with the fine grass.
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
    if(grass && !woodland)size*=.94+.32*colony;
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

    // Match the 90 m pasture exposure and its low-frequency warp in fieldPhoto.
    // Pale openings carry straw; the greener runs carry live, cooler tissue.
    // Duff and harvested ground still source their own close photographs.
    uint photo=form==Litter?13u:arid||stubble?14u:24u;
    float2 uv=xz*(3.25/(photo==13?1.5:2.));
    if(photo==24){
        uv=mul(float2x2(.831,.556,-.556,.831),xz*(3.25/90.));
        uv+=.231*sin(1.47*uv.yx+4.3*float2(.37,.63))+float2(.31,.67);
    }
    float3 stock=photoBase.SampleLevel(photoSampler,float3(uv,photo),photo==24?1.5:4.).rgb;
    float tone=dot(stock,float3(.2126,.7152,.0722));
    float val=photo==24?.105+.11*clamp(tone/.074,.40,2.08):clamp(.075+.88*tone,.115,.36);
    float3 green=lerp(float3(.34,.54,.22),float3(.62,.78,.35),.61*region+.39*colony);
    float3 dry=lerp(float3(1.13,.74,.36),float3(1.04,.94,.54),thicket);
    float straw=woodland?.10:tundra?.58:farm?.31:.39;
    float chlorophyll=(stock.g-stock.b)/max(.025,stock.r);
    straw=saturate(straw+.63*(.5-thicket)+.50*margin+.47*(.81-chlorophyll));
    float3 color=val*lerp(green,dry,arid?1:straw);
    if(form==Spear)color=val*lerp(float3(.36,.49,.31),dry,.81-.7*thicket);
    if(form==Herb||form==Frond)color=val*lerp(green*float3(.83,1,.88),dry,.35*straw);
    if(form==Litter)color=lerp(float3(.072,.042,.024),float3(.25,.142,.051),r.y)*(.78+.73*val);
    if(stubble)color=val*float3(1.24,.86,.43);
    float wet=saturate(coat.deposit.x);
    color*=lerp(1,.67,wet)*lerp(.88,1.12,random1(seed+43));
    float3 up=normalize(float3(-slope.x,1,-slope.y));
    LocalIrradiance local=localIrradiance(samplePos,up,surveyed);
    float3 direct=keyIrradiance()*(.19+.66*saturate(dot(up,sun.xyz)))*illum;
    float3 light=diffuseSky(up)*local.openSky+local.bounced+direct;
    // A coherent bend travels downwind; small transverse eddies flick the
    // free ends out of phase. Both waves stop with the simulation clock.
    float2 wind=windWeather.xy;
    float air=rsqrt(1+dot(wind,wind));
    float gust=dot(xz,wind*air+float2(.28,.14))-cameraBack.w*1.89;
    float eddy=3.71*gust+dot(xz,float2(-wind.y,wind.x)*air*5.7)+4*colony;
    float response=air*(1-.49*wet);
    float sway=response*(.245+.18*sin(gust)),flutter=response*.115*sin(eddy);
    Growth g;g.rootHeight=float4(root,size);g.colorWind=float4(color*light,flutter);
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
    // Spend the last eight triangles on scattered, single-triangle tillers.
    // Their seeds come from the root, never from the append order or the wind.
    bool fringe=vertex>=48 && (form==Grass || form==Headed || form==Herb);
    if(fringe){blade=4+(vertex-48)/3;corner=9+vertex%3;}
    uint seed=asuint(g.rootHeight.x)*9511261u ^ asuint(g.rootHeight.z)*32000857u;
    uint hsh=scramble(seed+blade*2654435761u);
    float4 r=float4(hsh&255u,(hsh>>8)&255u,(hsh>>16)&255u,hsh>>24)/255.;
    float sn,cs;sincos((seed&65535u)*.0000958738+blade*2.39996+1.71*(r.x-.5),sn,cs);
    float2 lean=float2(cs,sn),side=float2(-sn,cs);
    float h=g.rootHeight.w*(.58+.60*r.y);
    float2 wind=windWeather.xy;
    float2 breeze=wind*(g.exposure.z*(.76+.36*r.z)+g.colorWind.w*(r.y-.5))
                 +float2(-wind.y,wind.x)*g.colorWind.w*(1.72*r.x-.86);
    float3 tint=g.colorWind.rgb*(.80+.40*r.w);
    float2 local;float y,t,u,roll,rise,reach,rib=0;
    // rise and reach are the tangent along the blade; roll turns its sides
    // into the light. No camera-facing quads or artificial contact planes.
    if(fringe || form==Grass || (form==Headed && blade>=2)){
        static const float2 pair[12]={
            float2(-1,0),float2(1,0),float2(-.72,.5),float2(-.72,.5),float2(1,0),float2(.82,.5),
            float2(-.72,.5),float2(.82,.5),float2(0,1),float2(-1,0),float2(1,0),float2(0,1)};
        bool shoot=corner>=9;float2 v=pair[corner];u=v.x;t=v.y;
        t+=4*t*(1-t)*(.27*(r.w-.5)+.044*u);
        // Spread the lower sward over the root's patch of soil. Pull the
        // bases in on banks where extrapolating a tangent would float them.
        float spread=min(.064,g.rootHeight.w*.82)*saturate(1-2*dot(grade,grade));
        float2 base=spread*(lean*(.11+.84*r.w)+side*(r.x-.5))*(fringe?1:.35);
        float width=(shoot?.032:.044)+.024*r.x+min(.032,.24*lightCenter.w/h);
        float bend=shoot?.09+.42*r.z:.17+.46*r.z;
        float sweep=shoot?.95*(r.y-.53):.39*(r.x-.5);
        float lift=shoot?.44+.43*r.x:1.03+.14*r.w;
        float drop=shoot?.11*r.z:.13+.32*r.z+.12*wet;
        float turn=.81*(r.w-.5)+t*(1.30*(r.x-.5)+dot(side,breeze));
        float2 curve=lean*(.10+bend*t)+side*sweep+breeze*t*(shoot?.62:1);
        local=base+h*(curve*t+(side+lean*turn)*width*u);
        y=h*(t*(lift-drop*t)-.074)-.002;
        reach=.10+2*bend*t;rise=lift-2*drop*t;
        roll=.52*u+turn;
        float dryEnd=t*t*saturate(1.68*r.z-.43);
        tint*=lerp(float3(1,.99,1),float3(1.49,1.20,.91),dryEnd);
        if(shoot)tint*=lerp(float3(.83,.88,.80),float3(1.18,1.07,.93),r.y);
        rib=-1;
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
        // Narrow, unequal shoulders and a rolled edge. Vary both the widest
        // point and the trailing tip so that a rosette isn't a repeated fan.
        static const float2 leaf[12]={
            float2(0,0),float2(-.80,.34),float2(1,.40),float2(-.80,.34),float2(1,.40),float2(-1,.63),
            float2(-1,.63),float2(1,.40),float2(.54,.74),float2(-1,.63),float2(0,1),float2(.54,.74)};
        float2 v=leaf[corner];u=v.x;t=v.y;rib=1;
        bool shed=form==Litter,spear=form==Spear;
        t+=4*t*(1-t)*(.31*(r.z-.5)+.12*u*(r.y-.5));
        float arc=4*t*(1-t),span=shed?1:spear?.24+.49*r.x:.51+.60*r.x;
        float width=spear?.052+.035*r.z:shed?.23:.087+.092*r.z;
        float lift=shed?.034:spear?.78+.18*r.w:.13+.55*r.w;
        float arch=shed?.09:spear?.13:.14+.19*r.y;
        float twist=(r.w-.5)*(shed?.36:1.38)*(1-2.3*t);
        float2 base=shed?lean*(r.w-.61)+side*(1.64*r.z-.82):lean*(.026+.10*r.z);
        float2 flex=shed?0:breeze*(spear?.32:.76);
        float curl=.31*(r.z-.5)*arc+.20*dot(side,flex)*t*t;
        local=h*(base+lean*span*t+side*(u*width+curl)+flex*t*t);
        float fold=width*u*(twist-.29*u);
        y=h*((lift*t+arch*arc)*(1-.24*wet)+fold-(shed?.05:.062));
        reach=span;rise=(lift+4*arch*(1-2*t))*(1-.24*wet);roll=span*(.58*u-twist);
        if(shed)tint*=lerp(float3(.67,.72,.75),float3(1.3,1.11,.92),r.x);
        else tint*=lerp(1,float3(1.30,1.12,.86),t*t*r.z);
    }
    float3 p=g.rootHeight.xyz+float3(local.x,y+dot(grade,local),local.y);
    float2 slope=side*roll-lean*rise;
    float3 n=normalize(float3(slope.x-reach*grade.x,reach,slope.y-reach*grade.y));
    float ndl=dot(n,sun.xyz),keyShare=g.exposure.x;
    // Wrap transmitted light through the back of a thin blade, but let the
    // overhead canopy, actors and local sky still determine its actual energy.
    float wrap=.57+.69*saturate(ndl)+.49*saturate(-ndl);
    // Root cavities are narrow. Integrate them with the lit blade when the
    // whole plant is only a few pixels tall instead of leaving black dots.
    float resolved=saturate(.10*h/lightCenter.w);
    float occlusion=form==Litter?.75+.20*t:1-(.22+.30*resolved)*saturate(1-1.78*t);
    float3 diffuse=tint*(occlusion*lerp(.90+.12*abs(n.y),wrap,keyShare));
    float glint=saturate(dot(n,normalize(sun.xyz+cameraBack.xyz)));
    glint*=glint;glint*=glint;glint*=glint;
    diffuse+=tint*((.08+.39*wet)*glint*t*keyShare);
    float3 encoded=displayColor(fieldRadiance(diffuse,p));
    Stem o;o.sv=project(p);o.color=lerp(surveyMist(encoded,.39),encoded,g.exposure.y);
    o.leaf=float3(u,t,rib*g.exposure.y);return o;
}
float4 coverPS(Stem v):SV_Target {
    float3 color=v.color;float2 footprint=fwidth(v.leaf.xy);
    [branch] if(lightCenter.w<.012 && v.leaf.z!=0){
        float u=abs(v.leaf.x),t=v.leaf.y;
        float resolved=1-smoothstep(.005,.012,lightCenter.w);
        float keel=saturate(1-6*u)*saturate(1-2*footprint.x);
        if(v.leaf.z<0){
            // Folded grass has longitudinal ribs, not broadleaf veins.
            color*=1-v.leaf.z*resolved*(.14*keel-.048*u);
        }else{
            float phase=t*6-1.45*u+.35*v.leaf.x;
            float veins=saturate(1-8*abs(frac(phase)-.5))*saturate(1-12*footprint.y-3.6*footprint.x);
            color*=1+v.leaf.z*resolved*(.18*keel+.085*veins-.054*u);
        }
    }
    return float4(color,1);
}
