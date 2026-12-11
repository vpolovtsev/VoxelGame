#ifndef FIELD_MODEL_SURFACE
#define FIELD_MODEL_SURFACE
Texture2DArray<float4> unitLivery : register(t11);
Texture2DArray<float4> importedPaint : register(t22);
Texture2DArray<float4> importedDetail : register(t23);
SamplerState chartSampler : register(s2);

struct Vertex {float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD;float ao:OCCLUSION;};
struct Model {float4 a:AX;float4 b:AY;float4 c:AZ;float3 inverseScale2:INVSCALE;uint rgb:TINT;uint finish:FINISH;};
struct ModelPixel {
    float4 sv:SV_Position;float3 world:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;float2 chart:TEXCOORD1;float ao:OCCLUSION;
    nointerpolation float3 dye:COLOR;nointerpolation uint finish:FINISH;
};
float3 modelPoint(float3 v,Model m){return float3(m.a.w,m.b.w,m.c.w)+m.a.xyz*v.x+m.b.xyz*v.y+m.c.xyz*v.z;}
ModelPixel modelVS(Vertex v,Model m){
    ModelPixel r;r.world=modelPoint(v.pos,m);r.sv=project(r.world);
    // A=R*S; the normal matrix is R/S = A*(1/S^2), including on curved
    // mesh surfaces stretched into thin doors, windscreens and rotor blades.
    float3 k=v.n*m.inverseScale2;r.n=normalize(m.a.xyz*k.x+m.b.xyz*k.y+m.c.xyz*k.z);
    float longAxis=rsqrt(min(m.inverseScale2.x,min(m.inverseScale2.y,m.inverseScale2.z)));
    r.uv=v.uv*max(.12,longAxis*1.65);r.chart=v.uv;r.ao=v.ao;r.dye=pigmentLinear(rgb24(m.rgb));r.finish=m.finish;return r;
}
struct ModelCoat {float3 base;float rough,metalness,relief;float4 detail;};
ModelCoat modelCoat(ModelPixel input){
    const uint tile=input.finish>>16,finish=input.finish&65535u;bool glass=finish==3,rubber=finish==1,metal=finish==2,cloth=finish==4,skin=finish==5,blade=finish==7,marking=finish==6;
    float3 base=input.dye,N0=normalize(input.n);
    float2 uv=input.uv,ux=ddx(uv),uy=ddy(uv);
    float2 chart=input.chart*2,gx=ddx(chart),gy=ddy(chart);bool imported=(tile&0x8000u)!=0;
    float rough,relief,metalness;float4 detail;
    [branch] if(imported){
        float3 coord=float3(input.chart,(tile&0x3fffu)-1);
        float2 paintDx=.5*gx,paintDy=.5*gy;
        if(tile&0x4000u){
            // The 512px roster sheets share material charts on an 8px grid.
            // Beyond mip 3 a bilinear tap could read the adjacent uniform or glass.
            const float footprint=8./512.;
            float limit=footprint*rsqrt(max(footprint*footprint,max(dot(paintDx,paintDx),dot(paintDy,paintDy))));
            paintDx*=limit;paintDy*=limit;
        }
        float4 paint=importedPaint.SampleGrad(chartSampler,coord,paintDx,paintDy);
        detail=importedDetail.SampleGrad(chartSampler,coord,paintDx,paintDy);
        base=paint.rgb*lerp(float3(1,1,1),clamp(input.dye/pigmentLinear(.55.xxx),.30,2.),.45);
        rough=paint.a;relief=1;metalness=detail.b;
        if(finish==8u){
            // Char retains the donor's relief and paint wear, not its bright livery or clearcoat.
            float ash=.008+.13*dot(paint.rgb,float3(.2126,.7152,.0722));
            base=ash*float3(1,.91,.82);rough=max(.8,rough);metalness*=.16;
        }
    }else{
        float3 scan=photoBase.SampleGrad(photoSampler,float3(uv,9),ux,uy).rgb;
        detail=photoDetail.SampleGrad(photoSampler,float3(uv,9),ux,uy);
        float stock=smoothstep(.035,.5,dot(scan,float3(.2126,.7152,.0722)));
        base*=lerp(.84,1.12,stock);
        rough=glass?.145:metal?.34:rubber?.84:cloth?.91:skin?.69:blade?.45:marking?.53:.57;
        relief=glass?.012:skin?.025:cloth?.05:rubber?.07:metal?.21:.115;
        rough+=((detail.b-.55)*.24+(stock-.5)*.12)*(glass?.22:1);
        metalness=metal?.84:blade?.31:0;
        if(tile!=0){
            uint2 quadrant=min((uint2)max(chart,0),1u);uint layer=(tile-1)*4+quadrant.x+2*quadrant.y;
            float4 art=unitLivery.SampleGrad(chartSampler,float3(chart-quadrant,layer),gx,gy);
            base*=art.rgb/pigmentLinear(.67.xxx);rough=art.a;
        }
    }
    if(!imported && rubber)base=lerp(base,float3(.027,.025,.022),.22);
    if(!imported && glass)base=lerp(base*.16,float3(.014,.021,.023),.56);
    if(!imported && cloth){
        float2 freq=uv*65,band=saturate(1-fwidth(freq)*1.4);
        float weave=dot(cos(freq*6.283)*band,float2(.5,.5));base*=1+.046*weave;
    }
    float damp=(windWeather.w==1?windWeather.z:0)*saturate(.44+.56*N0.y);
    rough=clamp(rough-damp*(cloth?.07:.21),.085,.98);base*=1-damp*(cloth?.21:rubber?.15:.05);
    ModelCoat c;c.base=base;c.rough=rough;c.detail=detail;c.relief=relief;c.metalness=metalness;return c;
}
#endif
