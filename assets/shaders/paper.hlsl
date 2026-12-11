#include "scene.hlsli"
#include "trace.hlsli"
#include "activity_light.hlsli"

struct Leaf {float4 at:CENTER;float4 shape:SHAPE;float4 weather:WEATHER;float2 grade:GRADE;uint seed:SEED;};
struct PrintPixel {float4 sv:SV_Position;float3 world:POSITION;float2 uv:TEXCOORD0;nointerpolation float4 state:WEATHER;nointerpolation uint seed:SEED;};
float3 leafPoint(uint id,Leaf s,out float2 uv){
    uint panel=id/6;float2 grid=float2(panel%4,panel/4)+(quadCorner(id)*.5+.5);
    uv=grid*.25;
    // The open fold, dog-ear and torn fire edge are geometry in both passes.
    float burn=s.weather.y,rim=saturate(burn*(1+.085*sin(grid.y*2.7+s.seed%7)));
    uv.x=lerp(rim,1,uv.x);float2 q=2*uv-1;
    float dog=saturate((q.x+q.y-1.24)*1.32),dry=1-s.weather.x;
    float crease=s.shape.w*(.18+.82*dry)*(1-abs(q.x))*(.79+.21*q.y);
    float curl=crease+dog*(.005+.019*dry)+.016*burn*(1-abs(q.y))*(1-uv.x);
    float sn,cs,sr,cr;sincos(s.at.w,sn,cs);sincos(s.shape.z,sr,cr);
    float2 local=float2(q.x*s.shape.x*cr-curl*sr,q.y*s.shape.y);
    float2 flat=float2(cs*local.x+sn*local.y,-sn*local.x+cs*local.y);
    float y=curl*cr+q.x*s.shape.x*sr+abs(sr)*s.shape.x+max(0,-cr)*s.shape.w+dot(s.grade,flat);
    return s.at.xyz+float3(flat.x,y,flat.y);
}
PrintPixel paperVS(uint vertex:SV_VertexID,Leaf s){PrintPixel o;o.world=leafPoint(vertex,s,o.uv);o.sv=project(o.world);o.state=s.weather;o.seed=s.seed;return o;}
float4 paperCastVS(uint vertex:SV_VertexID,Leaf s):SV_Position {float2 uv;return sunProject(leafPoint(vertex,s,uv));}
float rectInk(float2 p,float2 lo,float2 hi,float2 aa){float2 c=saturate((p-lo)/aa+.5)*saturate((hi-p)/aa+.5);return c.x*c.y;}
// Original 5x7 letterpress: GAZETTE. One table of columns, low bit = top row.
float masthead(float2 uv,float2 aa){
    static const uint bits[42]={62,65,73,73,58,0,126,9,9,9,126,0,97,81,73,69,67,0,127,73,73,73,65,0,1,1,127,1,1,0,1,1,127,1,1,0,127,73,73,73,65,0};
    float2 p=(uv-float2(.08,.084))*float2(49,54);int2 c=(int2)floor(p);
    if(any(c<0)||c.x>=41||c.y>=7)return 0;
    float mark=(bits[c.x]>>c.y)&1u;
    return lerp(mark,.49,saturate(max(aa.x*49,aa.y*54)-.46));
}
float4 paperPS(PrintPixel i,bool underside:SV_IsFrontFace):SV_Target{
    float2 p=i.uv,aa=max(fwidth(p),.0005);
    if(!columnKnown((int2)i.world.xz))discard;
    float3 N=normalize(cross(ddx(i.world),ddy(i.world)));if(dot(N,cameraBack.xyz)<0)N=-N;
    // The quad winds toward local -Y. Use its actual face so a page lying
    // upside down stays on the back edition even while looking down at it.
    float2 inkUV=underside?float2(1-p.x,p.y):p;
    float ink=rectInk(inkUV,float2(.064,.055),float2(.936,.065),aa);
    if(underside){
        ink+=.84*rectInk(inkUV,float2(.067,.102),float2(.734,.138),aa);
        ink+=.56*rectInk(inkUV,float2(.068,.163),float2(.454,.187),aa);
    }else ink+=masthead(inkUV,aa);
    ink+=.85*rectInk(inkUV,float2(.06,.232),float2(.94,.249),aa);
    float2 text=(inkUV-float2(.067,.29))/float2(.875,.65);float2 column=float2(text.x*3,text.y*22);
    uint row=(uint)max(0,floor(column.y)),col=(uint)clamp(floor(column.x),0,2);
    float width=.88-.31*random1(row+col*37+i.seed)*(row%5==4?1:.27);
    float aaX=max(.004,aa.x*3.43),aaY=max(.004,aa.y*33.85);
    float2 t=frac(column);
    float stripe=saturate((.23-abs(t.y-.50))/aaY+.5),weight=saturate(1-aaY);
    stripe=lerp(.46,stripe,weight)*saturate((width-t.x)/aaX+.5)*saturate((t.x-.022)/aaX+.5);
    float textBox=rectInk(inkUV,float2(.067,.29),float2(.942,.94),aa);
    float2 photoOrigin=underside?float2(.376,.606):float2(.069,.292),photoSize=float2(.535,.304);
    float photo=rectInk(inkUV,photoOrigin,photoOrigin+photoSize,aa);
    ink+=textBox*stripe*(1-photo)*.89;
    // A halftone city skyline plate breaks up columns at normal inspection zoom.
    float2 print=(inkUV-photoOrigin)/photoSize;float tower=random1((uint)max(0,floor(print.x*13))+i.seed);
    float city=smoothstep(.77-.46*tower-.018,.77-.46*tower+.018,print.y);
    float dots=cos(print.x*129)*cos(print.y*91)*saturate(1-aa.x*68)*saturate(1-aa.y*63);
    ink+=photo*(.16+.52*city+.13*dots);
    float grain=noise2(p*58+i.seed%11)*.035;float3 stock=float3(.80,.747,.625)+grain+.055*random1(i.seed);
    float3 base=lerp(stock,float3(.065,.073,.069),saturate(ink)*.91);
    float crease=exp2(-abs(p.x-.5)*92);base*=1-.10*crease;
    base*=lerp(1,.59,i.state.x);float snow=saturate((i.state.z-.48*noise2(p*6))/.47);base=lerp(base,float3(.81,.85,.84),snow);
    float edge=p.x-i.state.y*(1+.085*sin(p.y*10.8+i.seed%7));float charred=i.state.y>.001?1-smoothstep(.012,.12,edge):0;
    base=lerp(base,float3(.049,.030,.017),charred);
    float3 start=i.world+float3(0,.067,0);float direct=1;
    [branch] if(sun.w!=0){Contact h=smoothTraceWorld(start,sun.xyz,sunRayReach(start),false);direct=(h.mat!=0?.12:1)*modelLight(i.world);}
    float3 fill=diffuseSky(N);
    float incidence=.18+.82*saturate(dot(N,sun.xyz)); // transmission through thin paper
    float3 lit=pigmentLinear(base)*(fill+keyIrradiance()*incidence*direct+activityIrradiance(i.world,N));
    lit+=i.state.w*float3(.91,.24,.039)*(1-smoothstep(.008,.037,abs(edge)));
    return float4(displayColor(fieldRadiance(lit,i.world)),1);
}
