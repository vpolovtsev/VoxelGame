// Original authoring coordinates survive clipping: a breach does not acquire
// another window frame. Only the live (or surveyed) surface can receive a finish.
float bandCoverage(float dist,float radius,float px){
    return saturate(min(2*radius,radius+.5*px-abs(dist))/px);
}

float sash(inout SurfaceResponse r,ShellShape s,float3 p,float3 n,Footprint f,uint code){
    bool side=(code&16u)!=0;
    float3 axis=side?s.axisZ.xyz:s.axisXMat.xyz;
    float w=length(axis);float3 across=axis/w;
    if(abs(n.y)>.01 || abs(dot(across,n))>.01)return 0;
    // A pane built in independent lifts still uses one window opening. The
    // three byte fields are the omitted margins, in units of 1/128 brick.
    uint clipCode=(uint)(s.centerKind.w*16777216.);
    float xTrim=float(clipCode&127u)/128.;
    float2 margin=float2((clipCode>>8)&255u,clipCode>>16)/128.;
    float2 extent=float2(w,s.axisYSurvey.y)+.5*float2(xTrim,margin.x+margin.y);
    float3 center=s.centerKind.xyz;
    center+=across*((clipCode&128u)?.5:-.5)*xTrim;
    center.y+=.5*(margin.y-margin.x);
    float2 q=float2(dot(p-center,across),p.y-center.y);
    float2 aa=max(.0001,float2(abs(dot(f.dx,across))+abs(dot(f.dy,across)),abs(f.dx.y)+abs(f.dy.y)));
    float2 edge=extent-abs(q);
    float gauge=min(.036,.19*min(extent.x,extent.y));
    float2 surround=saturate(.5+(gauge-edge)/aa);
    // The broad architectural posts are actual steel. Narrow opening vents,
    // transoms, beading and the putty shadow are part of the glazed stock.
    float transom=extent.y>.27?bandCoverage(q.y-.43*extent.y,.015,aa.y):0;
    float stile=extent.x>.36?bandCoverage(q.x,.013,aa.x):0;
    float frame=1-(1-surround.x)*(1-surround.y)*(1-stile)*(1-transom);
    float2 seal=saturate(.5+(gauge+.013-edge)/aa);
    float gasket=max(seal.x,seal.y);
    float bevel=bandCoverage(edge.y-gauge+.005,.006,aa.y)*sign(q.y);
    uint room=code&15u;
    // 16 individual interiors on one plate. Parallax runs behind the putty,
    // not with the reflected street. Never filter across apartment boundaries.
    float2 slope=float2(dot(cameraBack.xyz,across),cameraBack.y)/max(.35,dot(n,cameraBack.xyz));
    float2 uv=saturate(.5+float2(.5,-.5)*(q-.078*slope)/extent);
    float2 cell=float2(room&3u,room>>2);
    float lod=clamp(log2(max(.5,112*max(aa.x/extent.x,aa.y/extent.y))),0,4);
    float3 cloth=photoBase.SampleLevel(photoSampler,float3((cell*256+16.5+223*uv)/1024,PairedStocks+5u),lod).rgb;
    float under=smoothstep(0,.18,extent.y-q.y);
    float3 pane=lerp(float3(.009,.016,.018),cloth,.47+.34*under);
    float paneFog=noise2(p.xz*2.3+p.y*.55);
    float3 wood=(code&32u)?float3(.39,.363,.29):float3(.238,.254,.239);
    if((code&96u)==64u)wood=float3(.12,.153,.151);
    r.base=lerp(lerp(pane,float3(.013,.014,.013),gasket),wood*(.87+.19*paneFog+.35*bevel),frame);
    r.rough=lerp(.108+.11*paneFog,.61,frame);
    r.ao=1-.26*saturate(gasket-frame);r.bump*=1-frame;
    // Warm indirect room light on a minority of occupied curtains at dusk.
    return room<5u?(1-daylight())*(1-gasket)*(1-frame)*(.026+.6*cloth.g):0;
}

void coachGlass(inout SurfaceResponse r,ShellShape s,float3 p,float3 n,Footprint f,bool tail){
    float3x3 basis=inverseShape(s);
    float3 q=mul(basis,p-s.centerKind.xyz),face=abs(float3(dot(n,normalize(s.axisXMat.xyz)),dot(n,normalize(s.axisYSurvey.xyz)),dot(n,normalize(s.axisZ.xyz))));
    float3 aa=max(.001,abs(mul(basis,f.dx))+abs(mul(basis,f.dy)));
    float3 trim=saturate(.5+(abs(q)-.915)/aa);
    float seal=face.x>face.z?trim.y:max(trim.y,trim.x);
    float3 color=tail?lerp(float3(.41,.025,.008),float3(.8,.22,.032),smoothstep(.35,.45,q.y)):
        lerp(float3(.012,.021,.024),float3(.047,.081,.093),saturate(.52+.5*q.y));
    r.base=lerp(color,float3(.012,.013,.013),seal);r.rough=lerp(.105,.51,seal);
    r.metal=tail?.20:0;r.bump*=.15;
}

void masonry(inout SurfaceResponse r,ShellShape s,float3 p,float3 n,Footprint f,uint code,bool surveyed){
    uint m=(uint)s.axisXMat.w;
    float vintage=float(code&15u)/15.;
    if(m==18u){
        // Woven shop blind: ecru tracing stripes run around the valance.
        // All folded panels and the individually cut tabs share one phase.
        float3 across=normalize(s.axisXMat.xyz);
        float width=.18+.018*vintage;
        float u=dot(p,across);
        float px=max(.0001,abs(dot(f.dx,across))+abs(dot(f.dy,across)));
        float stripe=joint(u,width,.037,px)+joint(u+.054,width,.005,px);
        float3 dye=(code&1u)?float3(.23,.043,.023):float3(.024,.107,.088);
        r.base=lerp(dye,float3(.66,.587,.418),saturate(stripe))*(.77+.44*r.ao);
        r.rough=.88;return;
    }
    if(m==25u || m==26u){
        // A single weathered roof belongs to one purchase batch, not a
        // checkerboard of individually randomized panels.
        float3 warm=m==26u?float3(1.90,.87,.52):float3(1.40,.97,.80);
        r.base*=lerp(float3(.62,.76,.87),warm,vintage);
        return;
    }
    if(abs(n.y)>.42)return;
    float3 along=facadeTangent(f,n);
    float u=dot(along,p);
    float grit=noise2(float2(8.6*u,1.8*p.y));
    float skirt=1-smoothstep(.0,.42,p.y-landHeight(landAt((int2)floor(p.xz*8),surveyed))+.14*grit);
    float3 batch=1;
    if(m==8u){
        // Individual lots range from dark iron red to salt-bleached buff.
        float gray=dot(r.base,float3(.26,.63,.11));
        r.base=lerp(r.base,gray*float3(1.20,1.05,.86),saturate(1.55*vintage-.58));
        batch=lerp(float3(.84,.52,.46),float3(1.41,1.33,1.18),vintage);
    }else if(m==24u){
        batch=lerp(float3(.79,.945,.93),float3(1.22,.97,.65),vintage);
    }else if(m==10u){
        float px=abs(f.dx.y)+abs(f.dy.y),lap=joint(p.y,.09,.0045,px);
        float3 lime=(code&1u)?float3(.34,.36,.335):float3(.131,.188,.183);
        r.base=lerp(r.base,lime,.49*smoothstep(.21,.66,vintage)*(.74+.26*grit))*(1-.42*lap);
    }
    r.base*=batch*(1-.32*skirt-.13*grit*grit);
    r.rough=clamp(r.rough-.17*skirt,.38,.98);
}
