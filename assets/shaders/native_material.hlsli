// Native material stage. The caller owns visibility, geometry, paint, deposits
// and illumination. Only paired, immutable stocks are read here, even on cuts.
inline SurfaceResponse nfPlane(uint stock,float3 p,Footprint f,float3 u,float3 v,float pitch){
    float k=3.25*pitch/PhotoMeters[stock];
    float2 uv=float2(dot(p,u),dot(p,v))*k;
    float2 gx=float2(dot(f.dx,u),dot(f.dx,v))*k,gy=float2(dot(f.dy,u),dot(f.dy,v))*k;
    return samplePlane(stock,uv,gx,gy,u,v);
}

// Box projections are for the shell and freshly exposed strata, never the
// continuous ground sheet. A flat face only needs its own pair of samples.
inline SurfaceResponse nfShell(uint stock,float3 p,float3 n,Footprint f,float pitch){
    float3 R=float3(f.right.x,0,f.right.y),F=float3(-f.right.y,0,f.right.x);
    float3 local=float3(dot(n,R),n.y,dot(n,F)),w=local*local;
    w*=w;w=max(0,w*w-.005);
    SurfaceResponse s=(SurfaceResponse)0;
    [branch] if(w.x>0)s=nfPlane(stock,p,f,local.x>0?-F:F,float3(0,-1,0),pitch);
    [branch] if(w.z>0){
        SurfaceResponse t=nfPlane(stock,p,f,local.z<0?-R:R,float3(0,-1,0),pitch);
        s=mixResponse(s,t,w.z/(w.x+w.z));
    }
    [branch] if(w.y>0){
        float3 u=R,v=n.y<0?-F:F;
        if(stock==11 || stock==17){
            if(f.ridgeAlongF){u=F;v=R;}
            if(dot(n,v)<0)v=-v;
        }
        SurfaceResponse t=nfPlane(stock,p,f,u,v,pitch);
        s=mixResponse(s,t,w.y/(w.x+w.y+w.z));
    }
    return s;
}

// The same saw cut has a dark core and two opposing bevel normals. Filter
// the core as coverage; opposing slopes cancel once the lip is unresolved.
inline void nfPour(inout SurfaceResponse s,float3 p,Footprint f,float macro){
    float3 u=float3(f.right.x,0,f.right.y),v=float3(-f.right.y,0,f.right.x);
    float2 xy=3.25*float2(dot(p,u),dot(p,v));
    float2 px=3.25*float2(abs(dot(f.dx,u))+abs(dot(f.dy,u)),abs(dot(f.dx,v))+abs(dot(f.dy,v)));
    float2 span=f.land?float2(5.4,4.8):float2(3.32,2.81);
    int2 slab=(int2)floor(xy/span);
    float age=random1(asuint(slab.x)*0x9e3779b9u^asuint(slab.y)*0x85ebca6bu);
    age=lerp(age,.5,smoothstep(.28,.95,max(px.x/span.x,px.y/span.y)));
    float2 cut=float2(joint(xy.x,span.x,.012,px.x),joint(xy.y,span.y,.010,px.y));
    float seam=1-(1-cut.x)*(1-cut.y);
    float2 bevel=cut*sign(.5-frac(xy/span+.5))*(1-smoothstep(.012,.076,px));
    s.bump+=.32*(u*bevel.x+v*bevel.y);
    s.base*=lerp(float3(.70,.74,.78),float3(1.01,.98,.94),.68*age+.32*macro)*(1-.46*seam);
    s.ao*=1-.23*seam;s.rough+=.11*(age-.5)-.10*seam;
}

// One close exposure and one 15-30 m photograph. Both maps of a pair
// undergo the same continuous distortion, including the gradient ellipse
// and normal basis. The long shear breaks up runs of repeated field tiles.
inline SurfaceResponse nfGround(uint m,uint stock,float3 p,float3 n,Footprint f,float macro,float var,bool high){
    uint region=(uint)bounds.z;
    bool grass=m==4,street=m==7 || m==9,sand=stock==2;
    bool mineral=stock==3 || stock==15;
    uint wide=grass?18u:street?22u:sand?21u:mineral?20u:19u;
    float k=3.25/PhotoMeters[wide];
    float sn,cs;sincos(.71*k*(p.x+p.z),sn,cs);
    float2 drift=float2(.34,-.34),shear=(.71*cs)*drift;
    const float3 X=float3(1,0,0),Z=float3(0,0,1);
    SurfaceResponse a=companionPhoto(wide,p.xz*k+sn*drift,
        (f.dx.xz+shear*(f.dx.x+f.dx.z))*k,(f.dy.xz+shear*(f.dy.x+f.dy.z))*k,
        X+shear.x*(X+Z),Z+shear.y*(X+Z),.37,.63);
    float tone=luminanceOf(a.base);
    float relief=clamp(tone/(grass?.127:street?.130:sand?.176:mineral?.159:.138),.35,1.93);
    float climate=.58*macro+.42*var;
    k=3.25/PhotoMeters[stock];
    // Two low-frequency shears keep a distinctive rock or leaf from
    // stamping out a grid. Transform the slope and pixel footprint with
    // the photograph; neither its lighting nor its mip phase should slide.
    float2 uv=p.zx;float3 u=Z,v=X;
    if(!street){
        float2 wav,dw;sincos(p.xz*float2(.87,1.12)+float2(4.2,1.6),wav,dw);
        uv+=wav*float2(.39,.29);
        u+=.3393*dw.x*X;v+=.3248*dw.y*Z;
    }
    SurfaceResponse s=companionPhoto(stock,uv*k,float2(dot(f.dx,u),dot(f.dx,v))*k,
        float2(dot(f.dy,u),dot(f.dy,v))*k,u,v,.81,.23);
    if(stock==12)s.base=turfPigment(s.base);
    if(stock==0)s.base*=float3(.31,.46,.50);
    [branch] if(high){
        // Let the aerial exposure choose broken areas of the companion, not
        // a tile index. Cavity differences keep stems and granules in relief.
        GroundStock g=groundStock(stock,false);
        bool grit=stock==1 && (f.wheelway || region==0);
        if(grit){g.other=15;g.share=.16;}
        SurfaceResponse b=nfPlane(g.other,p,f,float3(.923,0,-.385),float3(.385,0,.923),g.other==stock?.89:grit?1.86:1);
        float patch=saturate(.5+1.17*(relief-1)+.65*(var-.5)-.48*(macro-.5));
        float w=g.other==stock?smoothstep(.21,.79,patch):saturate(g.share+.62*(patch-.5));
        if(grass){
            if(g.other==14)b.base*=float3(.52,.50,.45);
            else if(g.other==0)b.base*=float3(.31,.46,.50);
            else if(g.other==15)b.base*=float3(.54,.52,.49);
            else b.base*=.71;
            w*=1-.39*smoothstep(-.015,.066,s.base.g-s.base.r);
        }else if(grit){
            b.base=(.026+.24*luminanceOf(b.base))*float3(1.14,1,.83);
            w*=smoothstep(.55,.89,b.ao);
        }
        w=saturate(w+1.45*w*(1-w)*(b.ao-s.ao));
        float3 delta=s.bump-b.bump;
        s=mixResponse(s,b,w);
        s.rough+=.12*w*(1-w)*dot(delta,delta);
    }
    float y=luminanceOf(s.base);
    float open=smoothstep(.61,.91,s.ao);
    float broad=1;
    [branch] if(grass){
        // Chlorophyll in the pasture sets colony size. The finer sward
        // decides which tips are still green and where dry litter shows.
        float colony=.78,fieldGain=1;
        [branch] if(high){
            SurfaceResponse field=fieldPhoto(24,p.xz,n,f);
            colony=(field.base.g-field.base.b)/max(.025,field.base.r);
            fieldGain=clamp(.47+.53*luminanceOf(field.base)/.074,.67,1.52);
            s.bump+=.34*field.bump;
        }
        float green=(a.base.g-a.base.b)/max(.04,a.base.r);
        float growth=smoothstep(.26,.74,green+.29*(colony-.78)+.36*(climate-.5)+.84*(s.base.g-s.base.r));
        float3 live=region==2?float3(.035,.083,.033):region==4?float3(.059,.118,.036):float3(.062,.109,.046);
        float3 straw=region==2?float3(.121,.090,.049):float3(.159,.128,.074);
        float3 stand=lerp(straw,live,growth)*lerp(float3(1.21,1.09,.94),float3(.77,.91,1.02),climate);
        float grain=clamp(y/.128,.36,1.97);
        float dry=smoothstep(.39,.87,.7*climate+.30*open+.19*(relief-.91));
        stand=lerp(stand,float3(.125,.102,.064),dry*(region==2?.27:.41));
        s.base=lerp(s.base,stand*(.24+.76*grain),.78)*fieldGain*(.52+.48*relief);
        s.rough=lerp(s.rough,.86-.20*growth,.57);s.bump*=1.12;
    }else if(m==7){
        // Polished aggregate shows through blue-black binder. Leave the
        // cavities of the close exposure dark, including the real cracks.
        float chalk=smoothstep(.22,.78,climate+.39*(relief-1));
        float polish=(1-chalk)*open;
        s.base*=lerp(float3(.42,.47,.54),float3(.91,.91,.89),chalk)*(.29+.71*relief);
        s.rough=lerp(.78*s.rough+.03,.88,chalk)-.13*polish;s.bump*=1.31-.37*polish;
    }else if(m==9){
        broad=.42;s.base*=.61+.39*relief;s.bump*=1.37;
        s.rough+=.11*(relief-1)-.10*(1-var);
    }else if(m==27){
        // Screenings sit in compacted fines. A pale chip is a protruding
        // face of the stone capture, not a white pixel sprinkled on the rut.
        float chip=open*smoothstep(.14,.48,y);
        float3 dust=region==2?float3(.081,.063,.046):float3(.114,.094,.070);
        float3 face=lerp(y.xxx,s.base,.54)*float3(.43,.42,.40);
        s.base=lerp(dust*(.72+.46*climate),face,.14+.60*chip)*(.45+.55*relief);
        s.bump*=.34+.37*chip;s.rough=lerp(.87,.64,chip);broad=.74;
    }else if(mineral){
        float3 tint=region==1?float3(.80,.63,.48):region==3?float3(.75,.78,.80):float3(.97,.99,1);
        if(m==1)tint*=.48;
        s.base=lerp(s.base,y.xxx,region==3?.53:.15)*tint*(.37+.63*relief)*(.72+.44*climate);
        s.bump*=stock==15?.71:1.12;s.rough=lerp(s.rough,.86-.21*open,.34);
    }else if(sand){
        s.base=lerp(s.base,a.base*float3(1.21,1.12,1.03)*(.56+1.40*y),.64);
        s.base*=lerp(float3(.84,.70,.57),float3(1.13,1.08,.94),climate);
        s.rough-=.085*open;s.bump*=.77;
    }else if(stock==13 || stock==14){
        // Keep individual leaves and cut straw distinct from the humus.
        s.base*=(.38+.62*relief)*(stock==13?float3(.70,.76,.72):float3(.78,.73,.59));
        s.bump*=.83;s.rough=lerp(s.rough,.90,.28);
    }else{
        // Clay bed flanks bleach before the pores. Use the actual field
        // slope, never a second stripe pattern across the authored furrows.
        float flank=region==4?saturate(3.9*length(n.xz)):0;
        float crust=saturate(.51*open+.26*flank+.34*climate+.43*(relief-1));
        float3 flour=(.026+1.39*y)*float3(1.18,1,.78);
        float3 earth=lerp(s.base,y.xxx,.20);
        s.base=lerp(earth,flour,crust*(region==0?.92:.63));
        s.base=lerp(s.base,a.base*float3(.74,.82,.87)*(.40+9.8*y),f.wheelway?.42:.21);
        float loam=smoothstep(.26,.82,.44*climate+.32*open+.24*relief);
        s.base*=(.45+.55*relief)*(.60+.35*crust+.24*loam);
        s.ao*=.77+.23*open;
        if(m==6)s.base*=float3(1.09,.94,.83);
        s.rough=lerp(s.rough,.57+.36*crust,.69);s.bump*=.85+.31*flank;
    }
    s.bump+=broad*a.bump;
    s.ao=lerp(.58,1,s.ao)*lerp(1,a.ao,.29*broad);
    s.rough=lerp(s.rough,a.rough,.21*broad);
    [branch] if(m==7 && n.y>.68)repairedPavement(s,p,f,macro,var);
    else if(m==9 && n.y>.68)nfPour(s,p,f,macro);
    else if(f.wheelway && m>=3 && m<=6){
        float packed=saturate(.68*open+.32*(1-climate));
        s.base*=lerp(float3(.84,.79,.73),float3(1.14,1.13,1.09),packed);
        s.bump*=.46+.23*(1-packed);s.rough=lerp(s.rough,.79-.19*packed,.63);
    }else if(sand && region==1)windRipples(s,p,n,f,macro,var);
    return s;
}

inline SurfaceResponse nfCrown(float3 p,Footprint f,float macro,float var,bool high){
    SurfaceResponse s=(SurfaceResponse)0;
    float bud=noise2(p.xz*1.8+p.y*float2(.47,-.63));
    float pigmentShift=0;
    [branch] if(high){
        // Use only fine pigment and cuticle variation from the live blade
        // capture; the actual lamina supplies its own shape and orientation.
        SurfaceResponse leaf=nfPlane(12,p,f,float3(.8,.41,.6),float3(-.6,-.53,.8),.71);
        pigmentShift=clamp(4.1*(leaf.base.g-leaf.base.r-.050),-.21,.21);
        s.bump=.12*leaf.bump;
    }
    float flush=smoothstep(.21,.79,.38*macro+.31*var+.31*bud+pigmentShift);
    bool evergreen=bounds.z==2 || bounds.z==3;
    float3 old=evergreen?float3(.019,.047,.026):float3(.033,.064,.026);
    float3 tip=evergreen?float3(.093,.157,.049):float3(.122,.183,.044);
    if(bounds.z==1){old=float3(.065,.082,.042);tip=float3(.178,.177,.082);}
    s.base=lerp(old,tip,flush)*(.76+.48*bud);
    s.rough=.76-.19*flush+.09*bud;s.ao=.93+.07*bud;return s;
}

SurfaceResponse nativeFabric(uint m,float3 p,float3 n,Footprint f,float macro,float var,bool roof,bool bark,float3 stemAxis,bool high){
    SurfaceResponse s=(SurfaceResponse)0;s.ao=1;s.rough=1;
    [branch] if(m==11)s=nfCrown(p,f,macro,var,high);
    else if(m==13)glassBacking(s,p,n,f,macro);
    else if(m==14){
        float2 u=normalize(float2(.83,.55)+.13*windWeather.xy),v=float2(-u.y,u.x);
        float2 q=float2(dot(p.xz,u),dot(p.xz,v));
        float t=cameraBack.w;
        float2 w=.034*u*cos(7.9*q.x-1.1*t+3.1*macro)+.017*v*cos(12.2*q.y+.82*t+2.7*var);
        float detail=1-smoothstep(.024,.103,max(length(f.dx.xz),length(f.dy.xz)));
        w+=detail*.013*(.8*u-.6*v)*cos(21.4*q.x-16.05*q.y-1.77*t+4.6*var);
        s.base=lerp(float3(.018,.054,.050),float3(.035,.084,.073),macro);
        s.rough=.115+.07*windWeather.z+.023*(1-detail);s.bump=float3(w.x,0,w.y);
    }else if(m==23){
        float3 u=abs(stemAxis.y)>.5?float3(1,0,0):float3(0,1,0),v=cross(stemAxis,u);
        float2 radial=float2(dot(n,u),dot(n,v));float side=dot(radial,radial);
        float3 tangent=(v*radial.x-u*radial.y)*rsqrt(max(.001,side));
        float px=max(abs(dot(f.dx,tangent)),abs(dot(f.dy,tangent)));
        float rib=smoothstep(.08,.64,side)*(1-smoothstep(.018,.068,px));
        float sn,cs;sincos(10*atan2(radial.y,radial.x+1.e-7)+.16*sin(dot(p,stemAxis)*1.7+macro*2),sn,cs);
        s.base=lerp(float3(.073,.122,.083),float3(.174,.211,.139),.64*macro+.36*var)*(1+.048*cs*rib);
        s.bump=tangent*(.15*sn*rib);s.rough=.46+.13*var-.033*cs*rib;
    }else if(m!=0){
        uint stock=surfaceStock(m,roof,bark,f.land,f.exposed,f.wheelway);
        [branch] if(f.land && !f.exposed && (m<=7 || m==9 || m==27)){
            s=nfGround(m,stock,p,n,f,macro,var,high);
        }else{
            bool crushed=m==27 || (m==7 && f.land);
            bool roofing=!f.land && n.y>.50 && (m==25 || m==26 || m==7 || (roof && (m==8 || m==12 || m==18)));
            [branch] if(!(roofing && m==18))s=nfShell(stock,p,n,f,crushed?2.35:1);
            float y=luminanceOf(s.base);
            s.base=lerp(s.base,y.xxx,.08)*(.88+.21*macro);s.ao=lerp(.62,1,s.ao);s.bump*=.78;
            [branch] if(roofing)roofStock(s,m,p,n,f,macro,var);
            else if(crushed){
                float chip=smoothstep(.19,.55,y)*(.39+.16*var);
                s.base=lerp((.012+.059*y)*float3(.98,.98,1),(.105+.17*y)*float3(.86,.85,.82),chip);
                s.rough=.57+.38*s.rough;
            }else if(!f.land && n.y<.48 && (m==8 || m==9 || m==24)){
                facadeFinish(s,m,p,n,f,macro,var);
                [branch] if(high){
                    // Tall weather stains cross repeated courses, collecting
                    // in the photographed mortar rather than imaginary seams.
                    SurfaceResponse wash=nfPlane(16,p,f,facadeTangent(f,n),float3(0,-.19,0),.81);
                    float run=1-smoothstep(.341,.398,luminanceOf(wash.base)+.026*(var-.5));
                    float pore=saturate(4.8*(1-s.ao));
                    s.base*=lerp(float3(1.05,1.04,1.02),float3(.76,.77,.73),run*(.68+.32*pore));
                    s.rough+=.044-.13*run;s.bump+=.71*wash.bump;
                }
            }else if(m==9 && !f.land && n.y>.72)nfPour(s,p,f,macro);
            else if(m==1)s.base*=.48;
            else if(m==10){
                float fissure=saturate(4*(1-s.ao));
                s.base=lerp(s.base,y*float3(1.12,1,.87),.32*var)*(1-.26*fissure);
                s.bump*=bark?1.24:.86;s.rough+=.14*fissure;
            }else if(m==12 || m==25){
                float oxide=saturate(8*(s.base.r-s.base.b)+.39*var-.24);
                s.base=lerp(y*float3(1.25,1.32,1.36),s.base,.32+.68*oxide);
                s.metal=lerp(.62,.08,oxide);s.rough=lerp(.73*s.rough,.87,oxide);
            }else if(m==15){
                s.base=lerp(float3(.052,.115,.119),float3(.23,.32,.31),saturate(y*.6+var*.26));
                s.rough=.15+.22*s.rough;s.bump*=.20;
            }else if(m==16){
                s.base=lerp(float3(.015,.012,.010),float3(.046,.041,.034),saturate(2*y));s.rough=max(s.rough,.78);
            }else if(m==18){
                s.base=lerp(s.base,y*float3(1.36,1.19,.71),.63);s.rough=max(.77,s.rough);s.bump*=.48;
            }else if(m>=19 && m<=22){
                s.base=enamelStock(m)*(.76+.56*saturate(y));s.rough=max(.49,s.rough);s.metal=.08;
            }
        }
    }
    s.bump-=n*dot(n,s.bump);
    s.rough=clamp(s.rough,.07,1);
    return s;
}
