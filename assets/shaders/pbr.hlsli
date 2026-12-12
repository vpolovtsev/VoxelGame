// Base library samples are converted to linear by the sRGB SRV. Only the last
// camera transform below encodes for the UNORM desktop backbuffer.
struct SurfaceResponse {float3 base;float3 bump;float rough,ao,metal;};
SurfaceResponse mixResponse(SurfaceResponse a,SurfaceResponse b,float w){
    a.base=lerp(a.base,b.base,w);a.bump=lerp(a.bump,b.bump,w);a.rough=lerp(a.rough,b.rough,w);
    a.ao=lerp(a.ao,b.ao,w);a.metal=lerp(a.metal,b.metal,w);return a;
}
struct Footprint {float3 dx,dy;float2 right;bool ridgeAlongF,land,exposed,wheelway;};
Footprint pixelFootprint(float3 n){
    // Ray-plane differentials instead of neighboring pixels' hit points. At a
    // silhouette the neighbor may be many meters farther down the ray.
    float3 d=-cameraBack.xyz;float nd=dot(n,d);nd=(nd<0?-1:1)*max(abs(nd),.10);
    float meters=centerSpan.w/cameraUp.w;Footprint f=(Footprint)0;
    f.dx=meters*(cameraRight.xyz-d*(dot(cameraRight.xyz,n)/nd));
    f.dy=meters*(-cameraUp.xyz+d*(dot(cameraUp.xyz,n)/nd));return f;
}
SurfaceResponse samplePlane(uint slice,float2 uv,float2 dx,float2 dy,float3 u,float3 v){
    SurfaceResponse s;s.base=photoBase.SampleGrad(photoSampler,float3(uv,slice),dx,dy).rgb;
    float4 pack=photoDetail.SampleGrad(photoSampler,float3(uv,slice),dx,dy);
    float2 xy=pack.rg*2-1;float z=sqrt(max(.16,1-dot(xy,xy)));
    s.bump=(u*xy.x+v*xy.y)/z;s.rough=pack.b;s.ao=pack.a;s.metal=0;return s;
}
#include "ground_skin.hlsli"
#include "specular_transport.hlsli"
SurfaceResponse photograph(uint slice,float3 p,float3 n,Footprint f,float macro,float var,bool organic,bool crushed){
    // The photographs give physical metres per tile; one world unit is about
    // 3.25 metres, not one metre. All poses of one stamped facade share a frame.
    float freq=(crushed?2.35:1)*3.25/PhotoMeters[slice];float3 R=float3(f.right.x,0,f.right.y),F=float3(-f.right.y,0,f.right.x);
    bool quilt=crushed || slice==3 || (f.land && (organic || slice==4 || slice==5));
    GroundStock stock=groundStock(slice,f.exposed);
    float3 local=float3(dot(n,R),n.y,dot(n,F)),wn=local*local;wn*=wn;wn*=wn;
    wn=max(0,wn-.005);wn/=max(.0001,wn.x+wn.y+wn.z);
    SurfaceResponse total=(SurfaceResponse)0;
    [loop] for(int axis=0;axis<3;++axis){
        float w=wn[axis];if(w<=0)continue;
        float3 u=axis==0?F*(local.x>0?-1:1):R*(axis==2 && local.z<0?-1:1);
        float3 v=axis==1?F*(n.y<0?-1:1):float3(0,-1,0);
        if(axis==1 && f.ridgeAlongF && (slice==11 || slice==17)){u=F;v=R;}
        // The slate courses and metal ribs follow the eave/ridge, not the
        // camera. Both faces of a pitched roof lap towards their own eaves.
        if(axis==1 && (slice==11 || slice==17) && dot(n,v)<0)v=-v;
        float2 uv=float2(dot(u,p),dot(v,p))*freq;
        float2 gx=float2(dot(u,f.dx),dot(v,f.dx))*freq,gy=float2(dot(u,f.dy),dot(v,f.dy))*freq;
        SurfaceResponse s;
        [branch] if(quilt)s=groundPhoto(slice,stock,uv,gx,gy,u,v,macro,var);
        else{
            if(organic)uv+=float2(macro-.5,var-.5)*.68;
            s=samplePlane(slice,uv,gx,gy,u,v);
        }
        [branch] if(organic && !quilt){
            float blend=smoothstep(.27,.75,var);
            [branch] if(blend>.002){
                float2x2 r=float2x2(.80,.60,-.60,.80);
                const float pitch=.77;
                SurfaceResponse b=samplePlane(slice,mul(r,uv)*pitch+float2(.41,.69),mul(r,gx)*pitch,mul(r,gy)*pitch,.80*u+.60*v,-.60*u+.80*v);
                s=mixResponse(s,b,blend);
            }
        }
        total.base+=s.base*w;total.bump+=s.bump*w;total.rough+=s.rough*w;total.ao+=s.ao*w;
    }
    // Project the unpacked tangent slopes onto the actual shading plane: a
    // neutral normal map always reproduces n, including triplanar blends.
    total.bump-=n*dot(total.bump,n);return total;
}
// Box-filter a physical lap/groove in metres. A seam becomes partial coverage
// instead of growing to a one-screen-pixel line as the commander zooms out.
float joint(float x,float spacing,float radius,float footprint){
    float d=abs(frac(x/spacing+.5)-.5)*spacing,h=max(.001,.5*footprint);
    return min(saturate((radius+h-d)/(2*h)),radius/h);
}
float3 facadeTangent(Footprint f,float3 n){
    float3 R=float3(f.right.x,0,f.right.y),F=float3(-f.right.y,0,f.right.x);
    return abs(dot(n,R))>abs(dot(n,F))?F:R;
}
void roofStock(inout SurfaceResponse s,uint m,float3 p,float3 n,Footprint f,float macro,float var){
    float3 u=float3(f.right.x,0,f.right.y),v=float3(-f.right.y,0,f.right.x);
    if(f.ridgeAlongF){float3 tmp=u;u=v;v=tmp;}
    float2 uv=3.25*float2(dot(p,u),dot(p,v));
    float2 pixel=3.25*float2(abs(dot(f.dx,u))+abs(dot(f.dy,u)),abs(dot(f.dx,v))+abs(dot(f.dy,v)));
    if(m==26 || m==8){
        // Slate has no painted-on sheet divisions: lichen sits in the joints
        // of the capture. Weathered faces bleach but stay matte, not metallic.
        float patina=smoothstep(.27,.76,.65*macro+.35*var);
        float recess=saturate((1-s.ao)*3.6);
        s.base*=lerp(float3(.60,.67,.76),float3(1.18,1.08,.97),patina);
        s.base=lerp(s.base,float3(.11,.113,.063),patina*recess*.46);
        s.bump*=1.26;s.rough=clamp(s.rough+.15*patina,.53,.98);return;
    }
    bool felt=m==7,canvas=m==18;
    float width=canvas?1.48:felt?1.03:1.11,lengthM=canvas?5.7:felt?7.4:2.94;
    int strip=(int)floor(uv.x/width);float along=uv.y+((asuint(strip)&1u)*.46)*lengthM;
    float batch=random1(asuint(strip)*1597334677u^asuint((int)floor(along/lengthM))*3812015801u);
    float sideLap=joint(uv.x,width,canvas?.025:.032,pixel.x);
    float endLap=joint(along,lengthM,felt?.044:.027,pixel.y);
    float lap=max(sideLap,endLap),wear=saturate(.52*macro+.23*var+.41*batch-.08);
    if(felt){
        float grit=dot(s.base,float3(.21,.72,.07));
        s.base=(.019+.42*grit)*lerp(float3(.72,.78,.81),float3(1.48,1.38,1.20),wear)*(1-.50*lap);
        s.rough=lerp(.71+.16*wear,.48,lap);s.bump*=.46;
    }else if(canvas){
        float tension=1-2*abs(frac(uv.x/width)-.5);
        s.base=lerp(float3(.084,.083,.056),float3(.226,.214,.155),wear)*(.89+.11*tension-.28*lap);
        s.bump=u*((tension-.5)*.085);s.ao=1-.16*lap;s.rough=.88-.07*wear;
    }else{
        // Read iron oxide from the colour capture itself. Galvanized faces
        // are cooler and reflective; oxide and overlapping edges are rough.
        float oxide=saturate((s.base.r-s.base.b)*8+.73*wear-.21+.42*endLap);
        s.base*=lerp(float3(.86,1.02,1.11),float3(1.36,.88,.68),oxide)*(.73+.47*batch);
        s.base*=1-.34*lap;s.metal=lerp(.72,.035,oxide);
        s.rough=lerp(clamp(s.rough*.77,.36,.74),.88,oxide);s.bump*=1.29;
    }
    float2 side=sign(frac(float2(uv.x/width,along/lengthM)+.5)-.5);
    float3 fold=.16*(u*side.x*sideLap+v*side.y*endLap);
    s.bump+=fold-n*dot(n,fold);
    s.ao*=1-.16*lap;
}
void facadeFinish(inout SurfaceResponse s,uint m,float3 p,float3 n,Footprint f,float macro,float var){
    float u=dot(p,facadeTangent(f,n))*3.25;
    // Wind-driven rain leaves tall broken washes rather than painting a
    // horizontal "foundation" stripe at an invented ground height.
    float run=noise2(float2(u*.51+.29*var,p.y*.31+macro));
    float wash=smoothstep(.38,.81,.61*run+.39*macro);
    if(m==8){
        float salts=wash*saturate(.31+1.7*(1-s.ao));
        s.base=lerp(s.base*lerp(float3(.82,.69,.62),float3(1.17,1.04,.94),var),float3(.34,.31,.263),salts);
        s.bump*=1.18;s.rough=clamp(s.rough+.10*salts,.59,.99);
    }else{
        float3 chalk=m==24?float3(.48,.445,.377):float3(.315,.306,.274);
        s.base=lerp(s.base*(.83+.18*var),chalk,.25*(1-wash));
        s.base*=lerp(1,float3(.56,.60,.57),wash);
        s.rough=clamp(s.rough+.08-.17*wash,.49,.99);
    }
}
void glassBacking(inout SurfaceResponse s,float3 p,float3 n,Footprint f,float macro){
    // Look through the pane to a shaded backing plane. The view-dependent
    // offset is bounded at glancing angles; mullions and actual open bays
    // remain geometry. Local incident specular light is resolved separately.
    float3 u=facadeTangent(f,n),eye=cameraBack.xyz;
    float2 at=3.25*float2(dot(p,u),p.y)-float2(dot(eye,u),eye.y)*(.65/max(.27,dot(eye,n)));
    float shade=noise2(at*float2(.42,.27));
    float backed=smoothstep(.37,.70,shade+.08*(macro-.5));
    s.base=lerp(float3(.012,.027,.031),float3(.093,.090,.072),backed);
    s.bump=u*((shade-.5)*.013);s.rough=.074+.086*macro;s.ao=1;
}
void landFinish(inout SurfaceResponse s,uint m,float3 p,float3 n,Footprint f,float macro,float var,uint region){
    if(f.exposed)return; // only the actual surviving upper coat has a field lay, seal or joints
    if(region==0 && m==3){
        // On disturbed verge soil the exposed clods dry a pale mineral colour;
        // low pockets retain the darker humus photograph. Never act on a cut.
        float open=smoothstep(.85,.97,s.ao);
        float dust=open*(.43+.36*smoothstep(.20,.80,.58*macro+.42*var));
        float grain=dot(s.base,float3(.2126,.7152,.0722));
        s.base=lerp(s.base,(.073+1.24*grain)*float3(1.09,1,.84),dust);
        s.rough=lerp(s.rough,.91,dust);
    }
    [branch] if(m<=7 || m==9 || m==27)landscapeStock(s,m,p,n,f,macro,var,region);
    if(m==7){
        // Oxidized, dusty binder lightens diffusely; recently worn aggregate
        // is darker and smoother. No added lane lines or repeating tar snakes.
        float chalk=smoothstep(.23,.78,.59*macro+.41*var);
        s.base*=lerp(float3(.44,.48,.54),float3(.96,.94,.91),chalk);
        s.rough=lerp(clamp(.75*s.rough,.45,.69),.86,chalk);s.bump*=1.20;
        if(n.y>.68)repairedPavement(s,p,f,macro,var);
    }else if(m==9 && n.y>.68){
        // The editable hardstand is a continuous pour. Fine contraction joints
        // darken a fraction of a pixel at normal zoom; they are not asphalt voxels.
        float2 axis=f.right,across=float2(-axis.y,axis.x);
        float2 uv=3.25*float2(dot(p.xz,axis),dot(p.xz,across));
        float2 footprint=3.25*float2(abs(dot(f.dx.xz,axis))+abs(dot(f.dy.xz,axis)),abs(dot(f.dx.xz,across))+abs(dot(f.dy.xz,across)));
        float2 spacing=float2(5.4,4.8);
        int2 pour=(int2)floor(uv/spacing);
        float mixAge=float(scramble(asuint(pour.x)*0x9e3779b9u^asuint(pour.y)*0x85ebca6bu)&255u)/255;
        float groove=1-(1-joint(uv.x,spacing.x,.012,footprint.x))*(1-joint(uv.y,spacing.y,.009,footprint.y));
        s.base*=lerp(float3(.72,.76,.79),float3(.97,.95,.90),.67*mixAge+.33*macro)*(1-.46*groove);
        s.rough=clamp(s.rough+.06*(mixAge-.4)-.08*groove,.52,.97);
    }else if(f.wheelway && m>=3 && m<=6){
        // Bare mineral/soil cap on traveled ground, even where the adjacent
        // field uses the same editable material for cut straw or dune ripples.
        s.bump*=.62;s.rough=lerp(s.rough,.78,.37);
    }else if(region==1 && m==5){
        windRipples(s,p,n,f,macro,var);
    }else if(region==4 && m>=3 && m<=6){
        // Parcels turn independently. The real surface carries each plough
        // direction; a second global stripe pattern would cross the beds.
        float vigor=smoothstep(.20,.79,.53*macro+.47*var);
        if(m==4){
            s.base*=lerp(float3(.74,.84,.74),float3(1.14,1.04,.94),vigor);
            s.rough=clamp(s.rough+.10*vigor-.04,.57,.99);
        }else if(m==5){
            s.base*=lerp(float3(.61,.54,.43),float3(1.07,1.02,.86),vigor);
            s.rough=lerp(s.rough,.92,.26+.20*vigor);
        }else{
            // The raised flank of a turned clay bed dries first. Read its
            // direction from the real normal, not a second set of furrows.
            float rake=length(n.xz);
            float clod=smoothstep(.042,.149,luminanceOf(s.base)+.16*rake);
            float crust=saturate(.32*vigor+.58*clod+.18*var);
            s.base*=lerp(float3(.45,.49,.47),float3(1.10,1.13,1.08),crust);
            if(m==6)s.base*=float3(1.05,.97,.92);
            s.ao*=.77+.23*clod;
            s.rough=clamp(s.rough+.15*clod-.08,.49,.98);s.bump*=1.37;
        }
    }
}
SurfaceResponse fabric(uint m,float3 p,float3 n,Footprint f,float macro,float var,bool roof,bool bark,float3 stemAxis){
    uint slice=surfaceStock(m,roof,bark,f.land,f.exposed,f.wheelway);
    uint region=(uint)bounds.z;
    bool asphaltSection=f.land && f.exposed && m==7;
    bool organic=slice<=3 || slice==8 || slice==10 || (slice>=12 && slice<=15);
    SurfaceResponse s=(SurfaceResponse)0;
    if(m==11){
        float bud=noise2(float2(p.x+.26*p.y,p.z-.35*p.y)*1.8);
        float vigor=smoothstep(.19,.78,.41*macro+.32*var+.27*bud);
        float3 dark=region==2?float3(.021,.048,.022):float3(.035,.062,.024);
        float3 flush=region==1?float3(.152,.165,.073):float3(.125,.188,.040);
        s.base=lerp(dark,flush,vigor)*(.75+.52*bud);
        s.rough=.65+.22*bud;s.ao=1;return s;
    }
    bool canvasRoof=m==18 && roof && !f.land && n.y>.50;
    [branch] if(m!=13 && m!=14 && m!=23 && !canvasRoof)s=photograph(slice,p,n,f,macro,var,organic,m==27 || asphaltSection);
    float value=dot(s.base,float3(.2126,.7152,.0722));
    s.base=lerp(s.base,value.xxx,.09);s.bump*=f.land && organic?.93:(organic?.61:.73);
    s.rough=clamp(s.rough,.16,.99);s.ao=lerp(.65,1,s.ao);
    s.base*=organic?lerp(float3(.83,.82,.79),float3(1.13,1.08,.99),macro):(.90+.17*macro);
    if(m==1)s.base*=.48;
    if(m==4 && f.land && region==2){
        s.base*=.83-.26*macro;s.rough=max(.53,s.rough-.10*macro);
    }
    if(f.land && !f.exposed && region==1 && (m==5 || m==3 || m==6)){
        // Warm iron fines between the stones; leave the faces and the
        // wind-laid sand's measured grain intact instead of flattening them.
        float3 ochre=m==5?float3(1.02,.90,.71):m==6?float3(.94,.72,.56):float3(.88,.80,.71);
        s.base*=ochre*(.84+.23*macro);
    }else if(f.land && region==1 && m==2){
        // Dark oxidised stone on the crests of fan remnants: not white snow
        // gravel and not a black stripe along the floor of every wash.
        float patina=smoothstep(.29,.72,.57*macro+.43*var);
        s.base*=lerp(float3(.48,.37,.31),float3(.80,.65,.55),patina);
    }else if(region==3 && (m==1 || m==2 || slice==15)){
        // Dark, streaked mineral outcrops alternate with paler stone banks.
        // Keep pigment and relief from the actual matched capture. Frost
        // belongs to the deposit pass, not this biome's dry diffuse colour.
        float weathering=smoothstep(.28,.73,.71*macro+.29*var);
        float luminance=dot(s.base,float3(.2126,.7152,.0722));
        if(slice==15){
            s.base=lerp(luminance.xxx,s.base,.60)*lerp(float3(.65,.68,.70),float3(.94,.92,.88),weathering);
        }else{
            s.base=lerp(luminance.xxx,s.base,.39)*lerp(float3(.46,.51,.54),float3(.78,.79,.77),weathering);
            s.bump*=1.10;s.rough=lerp(max(.46,s.rough-.12),s.rough,weathering);
        }
    }else if(f.land && (m==3 || m==6)){
        if(region==4)s.base*=lerp(float3(.89,.88,.80),float3(1.14,1.04,.92),macro);
        else if(region!=2)s.base=lerp(float3(.156,.14,.117),s.base,.91);
    }
    if(m==18&&!roof){s.base=lerp(s.base,value*float3(1.36,1.19,.71),.63);s.rough=max(.77,s.rough);}
    if(m==12 && !roof){s.metal=.46;s.base=lerp(s.base,value*float3(.94,1,1.05),.38);}
    [branch] if(!f.land && n.y>.50 && (m==25 || m==26 || m==7 || (roof && (m==8 || m==12 || m==18))))
        roofStock(s,m,p,n,f,macro,var);
    else if(!f.land && n.y<.48 && (m==8 || m==9 || m==24))facadeFinish(s,m,p,n,f,macro,var);
    else if(m==25)s.metal=.36;
    if(m==13)glassBacking(s,p,n,f,macro);
    if(m==27 && f.land && !f.exposed){
        // Compacted service tracks and private drives use a screened mineral
        // bed. Dust fills the gaps, not the faces of individual stones.
        float open=smoothstep(.36,.86,s.ao);
        float3 fines=region==2?float3(.074,.060,.046):float3(.083,.077,.061);
        float3 stone=lerp(value.xxx,s.base,.53)*float3(.45,.425,.394);
        s.base=lerp(fines*(.78+.32*macro),stone,saturate(open*(.67+.26*var)));
        s.bump*=.72;s.rough=lerp(.91,.79,open);s.metal=0;
    }else if(m==27 || asphaltSection){
        // Crushed pavement exposes fractured stone planes between tar-coated
        // chips. Use the rock scan at a finer pitch, not intact asphalt cracks
        // or a sprinkle of white river pebbles over the hole.
        float exposed=smoothstep(.19,.55,value);
        float binder=.012+.059*value;
        float3 grain=float3(.86,.85,.82)*(.105+.17*value);
        s.base=lerp(binder*float3(.98,.98,1),grain,exposed*(.39+.16*var))*(.85+.25*macro);
        s.rough=.57+.38*s.rough;s.metal=0;
    }
    if(f.land)landFinish(s,m,p,n,f,macro,var,region);
    else if(m==9 && n.y>.72){
        float3 u=float3(f.right.x,0,f.right.y),v=float3(-f.right.y,0,f.right.x);
        float cast=max(joint(3.25*dot(p,u),3.32,.023,3.25*(abs(dot(f.dx,u))+abs(dot(f.dy,u)))),
                       joint(3.25*dot(p,v),2.81,.020,3.25*(abs(dot(f.dx,v))+abs(dot(f.dy,v)))));
        s.base*=.85+.25*var-.37*cast;s.rough=clamp(s.rough-.11*macro+.08*cast,.49,.98);
    }
    if(m==14){
        float t=cameraBack.w;float2 u=normalize(float2(.83,.55)+windWeather.xy*.13),v=float2(u.y,-u.x);
        float2 w=.038*u*cos(dot(p.xz,u)*7.9-t*1.1+macro*3.1)+.018*v*cos(dot(p.xz,v)*12.2+t*.82);
        s.base=lerp(float3(.018,.054,.050),float3(.035,.084,.073),macro);s.rough=.115+.07*windWeather.z;s.bump=float3(w.x,0,w.y);s.ao=1;
    }
    if(m==15){s.base=lerp(float3(.052,.115,.119),float3(.23,.32,.31),saturate(value*.6+var*.26));s.rough=.15+.22*s.rough;s.bump*=.20;}
    if(m==16){s.base=lerp(float3(.015,.012,.010),float3(.046,.041,.034),saturate(2*value));s.rough=max(s.rough,.78);}
    if(m>=19 && m<=22){
        s.base=enamelStock(m)*(.78+.48*saturate(value));s.rough=max(.54,s.rough);s.metal=.08;
    }
    if(m==23){
        // Sage, glaucous cuticle; gentle ribs wrap the local stem, including
        // its elbows. Integrate away the ribs below the pixel footprint.
        float3 u=abs(stemAxis.y)>.5?float3(1,0,0):float3(0,1,0),v=cross(stemAxis,u);
        float2 radial=float2(dot(n,u),dot(n,v));float side=dot(radial,radial);
        float3 tangent=(v*radial.x-u*radial.y)*rsqrt(max(.001,side));
        float footprint=max(abs(dot(f.dx,tangent)),abs(dot(f.dy,tangent)));
        float relief=smoothstep(.08,.64,side)*(1-smoothstep(.018,.068,footprint));
        float phase=10*atan2(radial.y,radial.x+1.e-7)+.16*sin(dot(p,stemAxis)*1.7+macro*2);
        float sn,cs;sincos(phase,sn,cs);
        s.base=lerp(float3(.094,.148,.111),float3(.166,.218,.160),.64*macro+.36*var)*(1+.037*cs*relief);
        s.bump=tangent*(.13*sn*relief);s.rough=.43+.13*var-.022*cs*relief;s.ao=1;s.metal=0;
    }
    return s;
}
SurfaceResponse coverResponse(Cover c,float3 p,float3 n,Footprint f,float macro,float var,bool roof,bool bark,float3 stemAxis){
    // Merge equal material IDs *before* sampling the library. Interior pixels
    // take one path; different photographs are mixed only at transitions.
    SurfaceResponse outp=(SurfaceResponse)0;float sum=0;
    SurfaceResponse bank=(SurfaceResponse)0;float bankArea=0,bankMass=0;
    int count=any(c.chips>0)?12:(any(c.detail>0)?8:4);
    [loop] for(int j=0;j<count;++j){
        uint id=j<4?c.mat[j&3]:j<8?c.fine[j&3]:c.chipped[j&3];if(!id)continue;
        float w=extractWeight(c,id);
        if(w<=.001)continue;
        f.exposed=f.land && (c.exposed || (id&FreshStock)!=0);
        f.wheelway=(id&RoadStock)!=0;
        SurfaceResponse s=fabric(id&127u,p,n,f,macro,var,roof,bark,stemAxis);
        // Let outcrops and live tussocks interrupt the contact line using
        // their own registered cavities and relief. Reweight only intact
        // loose stocks. Don't dilute a fresh cut or a measured paint mask.
        if(f.land && !f.exposed && w<.999 && looseCoat(id&127u)){
            bankArea+=w;
            float rim=4*w*(1-w);
            float grain=smoothstep(.037,.19,luminanceOf(s.base));
            float height=saturate((s.ao-.83)*2.7+.47*grain+.26*length(s.bump));
            float tufts=id==4?smoothstep(-.01,.046,s.base.g-s.base.r):0;
            w*=1+rim*(1.04*(height-.52)+.33*tufts);
            // Mixed shoulders accumulate ochre fines below the higher tips.
            float fines=rim*(1-height)*(.24+.47*var);
            s.base=lerp(s.base,float3(.093,.075,.051)*(.62+.64*macro),fines);
            s.ao*=1-.16*fines;
            s.rough=lerp(s.rough,.85,fines);
            bank=mixResponse(bank,s,w/(bankMass+w));bankMass+=w;
            continue;
        }
        outp=mixResponse(outp,s,w/(sum+w));sum+=w;
    }
    // Reweight within the loose area only. An arbitrarily small chip does
    // not change the mix of the rest of the bank or the size of a kerb.
    if(bankArea>0)outp=mixResponse(outp,bank,bankArea/(sum+bankArea));
    return outp;
}
float staticSnow(uint m) {
    if(bounds.z!=3 || m==14)return 0;
    // Out-of-bounds terrain has no survey record. Within the playable square
    // both views use the initial survey deposit or observed weather instead.
    return m==15?.095:m==1 || m==2?.19:m==7 || m==9 || m==27?.20:.64;
}
// Compare the measured pavement elevation to a broader continuous support
// plane. A hollow fills before the crown: a constant slope alone has zero
// residual. Fine relief comes from the local stock and a world-locked pore
// field; neither a camera-space mask nor the outline of the deposit tile.
float pavementPool(float3 p,float3 n,float wet,float macro,float var,float ao,float track,bool surveyed){
    float2 q=(p.xz-.0625)/.75;int2 a=(int2)floor(q)*6;
    float4 rim=float4(landHeight(landAt(a,surveyed)),landHeight(landAt(a+int2(6,0),surveyed)),
                      landHeight(landAt(a+int2(0,6),surveyed)),landHeight(landAt(a+6,surveyed)));
    float depression=dot(clamp(rim-p.y,-.068,.068),areaWeights(frac(q)));
    float bed=.42*(1-var)+.24*(1-macro)+.34*noise2(p.xz*1.37+float2(2.1,.9));
    float capacity=bed+clamp(8*depression,-.37,.37)+.18*(1-ao)+.065*track;
    float head=capacity-lerp(.95,.49,wet);
    return wet*smoothstep(-.032,.106,head)*smoothstep(.983,.999,n.y);
}
// One compact ripple packet per staggered patch. Both the time envelope
// and its support reach zero before the event or patch changes. As the
// ring spacing falls below a pixel, transfer the slope variance to roughness.
void rainSkin(float2 xz,Footprint f,float rain,inout SurfaceResponse r){
    const float pitch=5.9; // ~55 cm between potential drops, not per screen pixel
    const float2 u=float2(.914,.406),v=float2(-.406,.914);
    float px=max(lightCenter.w,max(length(f.dx.xz),length(f.dy.xz)))*pitch;
    float resolved=1-smoothstep(.027,.080,px);
    r.rough=sqrt(r.rough*r.rough+.0032*rain*(1-resolved));
    [branch] if(resolved>0){
        float2 uv=pitch*float2(dot(xz,u),dot(xz,v));uv.x+=.5*(asuint((int)floor(uv.y))&1u);
        int2 cell=(int2)floor(uv);
        uint seed=scramble(asuint(cell.x)*1597334677u^asuint(cell.y)*3812015801u);
        float phase=cameraBack.w*(.89+.50*float(seed&255u)/255.)+float((seed>>8)&255u)/255.;
        uint eventKey=scramble(seed^asuint((int)floor(phase)));
        float2 jitter=float2(eventKey&255u,(eventKey>>8)&255u)/255.-.5;
        float2 delta=frac(uv)-(.5+.21*jitter);float radius=length(delta),age=frac(phase);
        float edge=(radius-.032-.28*age)/(.045+.014*age);
        float envelope=smoothstep(0,.11,age)*(1-smoothstep(.52,1,age))*(1-smoothstep(.31,.385,radius));
        float slope=.044*rain*resolved*envelope*exp2(-1.45*edge*edge)*sin(4.6*edge);
        float2 grad=(u*delta.x+v*delta.y)*(slope/max(.003,radius));
        r.bump+=float3(grad.x,0,grad.y);
    }
}
struct Condition {float pool,gloss,emissive;};
Condition weatherSurface(float3 p,float3 n,uint m,Footprint f,float macro,float var,Skin s,bool isGround,float pavement,bool surveyed,inout SurfaceResponse r){
    Condition c=(Condition)0;float catchment=smoothstep(.12,.94,n.y);
    float wet=saturate(s.deposit.x),snow=saturate(s.deposit.y),fire=saturate(s.deposit.w);
    float track=isGround?saturate(s.tread.x):0;
    if(track>.004){
        // Tile fields supply only the broad wet/compacted bed. Individual
        // pads and soles have their own contact frames in the live surface.
        float rut=track*catchment;r.base*=lerp(1,float3(.86,.81,.75),rut);
        r.rough=lerp(r.rough,.57,rut*.38);snow*=1-.46*rut;
    }
    if(isGround)r.base=lerp(r.base,r.base*float3(.64,.54,.43),saturate(s.tread.w)*catchment*.65);
    float film=wet*saturate(.29+.71*catchment)*saturate((.73-var)*2.35+.72*wet+.12);
    // A damp substrate darkens and narrows its lobe; it does not turn
    // grass, fabric or a whole rain tile into optically smooth water.
    r.base*=lerp(1,float3(.53,.57,.57),wet);
    r.rough=lerp(r.rough,min(r.rough,max(.19,.75*r.rough)),film);r.bump*=1-.24*film;
    [branch] if(pavement>.045 && wet>.12 && n.y>.983){
        c.pool=pavement*pavementPool(p,n,wet,macro,var,r.ao,track,surveyed);
        r.rough=lerp(r.rough,.102,c.pool);r.bump*=1-.95*c.pool;
    }
    [branch] if(windWeather.w==1 && windWeather.z>.015 && n.y>.983 && (m==14 || c.pool>.025))
        rainSkin(p.xz,f,windWeather.z*(m==14?1:c.pool),r);
    float exposure=.45+.64*var+.24*(1-macro);float drift=lerp(.18,.58,exposure);
    if(isGround && bounds.z==3)drift+=.28*dot(n.xz,float2(.82,.57));
    SurfaceResponse bank=(SurfaceResponse)0;
    [branch] if(isGround && m!=14 && snow>.025){
        bank=fieldPhoto(23,p.xz,n,f);
        // Windbreaks and exposed gravel from the 80 m scan control where
        // the simulated deposit first takes hold, never its actual depth.
        drift+=.58*(.27-luminanceOf(bank.base))*smoothstep(.025,.17,snow);
    }
    float snowMask=(m==14?0:smoothstep(0,.46,snow-drift*(1-.47*snow)))*catchment;
    // Classify the underlying coat BEFORE snow dilutes its metal fraction.
    // Only the uncovered area can return an image; snow itself is diffuse.
    float gloss=(m>=13 && m<=15) || r.metal>.16 || (m>=19 && m<=22)?1:c.pool;
    c.gloss=m==18?0:gloss*(1-snowMask);c.pool*=1-snowMask;
    [branch] if(snowMask>0){
        SurfaceResponse frost=photograph(10,p,n,f,macro,var,true,false);
        frost.base=lerp(frost.base,dot(frost.base,float3(.21,.72,.07)).xxx,.62)*float3(.93,.965,1)*lerp(.82,.96,windWeather.z);
        frost.bump*=.47;frost.rough=clamp(frost.rough,.57,.95);frost.ao=lerp(.76,1,frost.ao);
        if(isGround){
            float cover=smoothstep(.025,.17,snow);
            frost.base*=1+cover*.88*(luminanceOf(bank.base)-.27);
            frost.bump+=cover*bank.bump;
            frost.rough=lerp(frost.rough,bank.rough,.37*cover);
            frost.ao*=lerp(1,bank.ao,.55*cover);
        }
        float lobe=sqrt(lerp(r.rough*r.rough,frost.rough*frost.rough,snowMask));
        r=mixResponse(r,frost,snowMask);r.rough=lobe;
    }
    if(fire>0 || s.deposit.z>68){
        float scorch=smoothstep(60,155,s.deposit.z)*saturate(.45+fire);
        r.base=lerp(r.base,r.base*.17+float3(.008,.006,.004),scorch);
        c.emissive=fire*smoothstep(.5,.83,var+.09*sin(cameraBack.w*6+macro*14))*scorch;
    }
    return c;
}
float3 surveyAir(float3 display,float visibility,float extraHaze){
    return lerp(surveyMist(display,.39+extraHaze*.39),display,visibility);
}
