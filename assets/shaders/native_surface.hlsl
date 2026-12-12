#include "terrain.hlsl"
#include "native_sample.hlsli"
#include "native_material.hlsli"
#include "native_light.hlsli"
Texture2D<uint4> receivers:register(t48);
Buffer<uint> uniformField:register(t49);
Cover nativeCover(float2 p,bool surveyed){
    LandPatch l=landPatch(p,surveyed);
    int2 tile=(int2)floor(p*.5);uint width=((uint)bounds.x+1)>>1;
    uint key=uniformField[tile.x+width*tile.y];
    // This proof applies only to intact receivers. In particular a live
    // height change with the SAME material still exposes new stratum.
    [branch] if(key && all((l.mat|l.traffic)==key)){
        if(surveyed || all(l.height==landPatch(p,true).height)){
            Cover c=(Cover)0;c.mat.x=fieldKey(key<<16);c.weight.x=1;
            return c;
        }
    }
    return landCover(p,l,surveyed);
}

// Preserve the field's category weights, fitted seal edge, traffic tags and
// the separate strata exposed by a cut. The fast path through the loop only
// samples one photograph group in the common uniform interior.
SurfaceResponse nativeStock(Receiver r,Cover c,Footprint f,float macro,float var,bool roof,bool bark,float3 stem){
    SurfaceResponse result=(SurfaceResponse)0,shoulder=(SurfaceResponse)0;
    float total=0,area=0,mass=0;
    int count=any(c.chips>0)?12:any(c.detail>0)?8:4;
    [loop] for(int j=0;j<count;++j){
        uint id=j<4?c.mat[j&3]:j<8?c.fine[j&3]:c.chipped[j&3];
        if(!id)continue;
        float w=extractWeight(c,id);if(w<=.001)continue;
        f.exposed=f.land && (c.exposed || (id&FreshStock)!=0);
        f.wheelway=(id&RoadStock)!=0;
        SurfaceResponse layer=nativeFabric(id&127u,r.p,r.n,f,macro,var,roof,bark,stem,highLight!=0);
        if(w==1 && total==0 && area==0)return layer;
        if(f.land && !f.exposed && w<.999 && looseCoat(id&127u)){
            float rim=4*w*(1-w);
            float clod=saturate((layer.ao-.83)*2.7+.47*smoothstep(.037,.19,luminanceOf(layer.base))+.26*length(layer.bump));
            float tufts=id==4?smoothstep(-.01,.046,layer.base.g-layer.base.r):0;
            float fines=rim*(1-clod)*(.24+.47*var);
            layer.base=lerp(layer.base,float3(.093,.075,.051)*(.62+.64*macro),fines);
            layer.ao*=1-.16*fines;
            // Separate mixing within loose soil from its physical share.
            // The edge of a poured slab must not move as clods vary.
            area+=w;w*=1+rim*(1.04*(clod-.52)+.33*tufts);
            layer.rough=lerp(layer.rough,.85,fines);
            shoulder=mixResponse(shoulder,layer,w/(mass+w));mass+=w;
            continue;
        }
        result=mixResponse(result,layer,w/(total+w));total+=w;
    }
    if(area>0)result=mixResponse(result,shoulder,area/(total+area));
    return result;
}
float4 shadePixel(float2 pixel){
    uint4 record=receivers.Load(int3(int2(pixel),0));
    [branch] if(!record.x)return float4(displayColor(solarEnvironment(-cameraBack.xyz,.75)),1);
    Receiver r=loadReceiver(pixel.xy,record);
    float3 p=r.p;float macro=.68*noise2(p.xz*.105+p.y*.024)+.32*noise2(p.xz*.247+float2(5,13));
    float var=noise2(p.xz*.331+float2(.23,-.36)*p.y+float2(3,9));
    float fog,farHaze=0,canopy=0;
    float3 stem=float3(0,1,0);float2 right=float2(1,0);
    bool pitched=false,ridge=false,bark=false;
    Cover cover=singleCover(r.mat);
    [branch] if(r.outside){
        Apron a=apron(p.xz);cover=apronCover(a,macro,var);
        r.mat=cover.mat[cover.weight.x+cover.weight.y>cover.weight.z+cover.weight.w?0:2]&127u;
        fog=observation(a.surveyXZ)*(1-smoothstep(0,7,a.distance));farHaze=smoothstep(3,52,a.distance);
    }else{
        fog=observation(p.xz);
        [branch] if(r.ground){
            if(r.mode==0)cover=nativeCover(p.xz,r.surveyed);
        }else if(r.mat==11){
            float4 crown=canopyLight(p,r.n,r.surveyed);r.n=crown.xyz;canopy=crown.w;
        }else if(r.mat!=27 && rigidID(r.mat)){
            uint code=landAt((int2)floor(r.src.xz*8),r.surveyed)>>24;
            right=frameRight(code);
            if(r.mat==23){
                float3 radial=stemNormal(r.src,r.n,r.surveyed,stem);
                if(r.mode!=3)r.n=normalize(.88*r.n+.12*radial);
            }else{
                if(r.mat==10)bark=barkSurface(r.src,r.n,r.surveyed);
                pitched=r.mat==25 || r.mat==26 || (r.mat==18 && r.n.y>.6);
                ridge=abs(dot(r.n.xz,right))>abs(dot(r.n.xz,float2(-right.y,right.x)));
                if(!bark && r.mode!=3)r.n=structuralNormal(r.n,r.src,right,code,r.mat,r.surveyed,pitched,ridge);
            }
        }
    }
    Footprint f=pixelFootprint(r.n);f.right=right;f.ridgeAlongF=ridge;f.land=r.ground;
    ShellShape stamp=(ShellShape)0;
    [branch] if(r.printed)stamp=shellShapes[r.printed-1];
    SurfaceResponse coat=(SurfaceResponse)0;coat.ao=1;
    [branch] if((uint)round(frac(stamp.axisXMat.w)*8)!=4u)coat=nativeStock(r,cover,f,macro,var,pitched,bark,stem);
    float room=0;
    [branch] if(r.printed){
        uint stock=(uint)round(frac(stamp.axisXMat.w)*4096);
        if(stock==12 || stock==13)coachGlass(coat,stamp,p,r.n,f,stock==13);
        else if(stock>=128 && stock<256)room=sash(coat,stamp,p,r.n,f,stock);
        else if(stock>=16 && stock<32)masonry(coat,stamp,p,r.n,f,stock,r.surveyed);
        else civicInk(coat,stamp,p,r.n,f);
    }
    if(pitched && r.mat==18){coat.base*=float3(.684,.708,.637);coat.rough=max(.80,coat.rough);}
    Skin deposit=surfaceDeposit(p.xz,r.surveyed,staticSnow(r.mat));
    if(r.ground && !r.surveyed && r.mat!=14 && imprintSize.x)contactRelief(coat,deposit,p,r.n,f,r.mode,r.src);
    float pavement=0;
    if(r.ground && r.mode==0 && !r.outside && (r.mat==7 || r.mat==9)){
        uint cap=landAt((int2)floor(p.xz*8),r.surveyed);
        if(landMat(cap)==r.mat){
            float original=dot(cover.weight,(float4)(cover.mat==r.mat))+dot(cover.detail,(float4)(cover.fine==r.mat));
            pavement=cover.exposed?0:original;
            [branch] if(highLight && pavement>.01){
                // Dust and rain collect at the edge of a pour, especially
                // where gravel shoulders meet it. Use the baseline survey
                // for this slow weathering, never today's hidden edits.
                int2 pos=int2(floor(p.xz*8)),u=int2(2,0);
                uint4 curb=uint4(landAt(pos-u,true),landAt(pos+u,true),landAt(pos-u.yx,true),landAt(pos+u.yx,true));
                float edge=saturate(dot(float4(((curb>>16)&127u)!=r.mat),.46));
                float fleck=smoothstep(.24,.74,.67*var+.48*noise2(p.xz*4.13)+.29*(1-coat.ao));
                float burden=(1-.56*coat.ao)*pavement*(.23+edge)*fleck;
                coat.base=lerp(coat.base,float3(.099,.078,.053)*(.59+.69*macro),burden);
                coat.rough=lerp(coat.rough,.88,burden);coat.bump*=1-.25*burden;
            }
            float2 marks=.70*original*streetPaint(p,cap,r.surveyed,deposit.tread.w);
            coat.base=lerp(lerp(coat.base,float3(.60,.58,.51),marks.x),float3(.52,.35,.09),marks.y);
            coat.rough=lerp(coat.rough,.82,max(marks.x,marks.y));
        }
    }
    Condition c=weatherSurface(p,r.n,r.mat,f,macro,var,deposit,r.ground,pavement,r.surveyed,coat);
    float3 lit=nativeLighting(r,coat,c,canopy)+float3(1.0,.61,.29)*room;
    return float4(surveyAir(displayColor(fieldRadiance(lit,p)),fog,farHaze),1);
}
RWTexture2D<unorm float4> fieldColor:register(u0);
[numthreads(8,8,1)]
void nativeSurfaceCS(uint3 id:SV_DispatchThreadID){
    if(all(id.xy<nativeSize))fieldColor[id.xy]=shadePixel(float2(id.xy)+.5);
}
