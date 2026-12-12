// Original municipal enamel and paper designs. UVs belong to the intact box
// face, not screen space, the street's world axis, or the surviving fragment's
// bounds. A cut through the sign removes the corresponding part of the print.
float civicRect(float2 uv,float2 lo,float2 hi,float2 aa){
    float2 span=max(0,min(uv+.5*aa,hi)-max(uv-.5*aa,lo));return saturate(span.x/aa.x)*saturate(span.y/aa.y);
}
float civicDot(float2 uv,float2 center,float2 r,float2 aa){
    float2 q=(uv-center)/r;float edge=max(aa.x/r.x,aa.y/r.y);return saturate((1-length(q))/max(.01,edge)+.5);
}
float civicWord(float2 uv,float2 lo,float2 extent,float2 aa){
    // TRANSIT, 5x7 stencil columns with the top row in the low bit.
    static const uint letterpress[42]={1,1,127,1,1,0,127,9,25,41,70,0,126,9,9,9,126,0,127,2,4,8,127,0,38,73,73,73,50,0,65,65,127,65,65,0,1,1,127,1,1,0};
    float2 q=(uv-lo)*float2(42,7)/extent;int2 ix=(int2)floor(q);float2 footprint=aa*float2(42,7)/extent;
    float coarse=civicRect(uv,lo,lo+extent,aa);
    if(!coarse)return 0;
    float ink=(letterpress[clamp(ix.x,0,41)]>>clamp(ix.y,0,6))&1u;
    return coarse*lerp(ink,.38,smoothstep(.5,1.6,max(footprint.x,footprint.y)));
}
float busIcon(float2 uv,float2 aa){
    float ink=civicRect(uv,float2(.18,.19),float2(.82,.72),aa);
    ink-=civicRect(uv,float2(.25,.26),float2(.75,.465),aa);
    ink-=civicRect(uv,float2(.23,.59),float2(.32,.65),aa)+civicRect(uv,float2(.68,.59),float2(.77,.65),aa);
    ink+=civicRect(uv,float2(.22,.69),float2(.36,.84),aa)+civicRect(uv,float2(.64,.69),float2(.78,.84),aa);
    return saturate(ink);
}
// The photograph stays registered across the whole car, including narrow
// posts and sheared fenders. Longitudinal stock codes are rounded: use them
// for the broad heat history only, never to start a new UV on each pressing.
float4 wreckColour(float3 p,float3 n,Footprint f,uint family,bool sheet){
    float3 across=float3(f.right.x,0,f.right.y),along=float3(-f.right.y,0,f.right.x);
    float3 face=float3(dot(n,across),n.y,dot(n,along));
    float3 w=face*face;w*=w;w*=w;w=max(0,w-.008);w/=w.x+w.y+w.z;
    float2 turn=family==0?float2(.9659,.2588):family==1?float2(.3420,-.9397):float2(-.8192,.5736);
    float2 offset=family==0?float2(.19,.73):family==1?float2(.62,.34):float2(.86,.08);
    float4 sum=0;
    [loop] for(int axis=0;axis<3;++axis){
        if(w[axis]<=0)continue;
        float3 a=axis==0?along:across,b=axis==1?along:float3(0,-1,0);
        float3 u=(turn.x*a-turn.y*b)*(3.25/1.72),v=(turn.y*a+turn.x*b)*(3.25/1.72);
        float3 uv=float3(float2(dot(p,u),dot(p,v))+offset,PairedStocks);
        float2 gx=float2(dot(f.dx,u),dot(f.dx,v)),gy=float2(dot(f.dy,u),dot(f.dy,v));
        float3 c=photoBase.SampleGrad(photoSampler,uv,gx,gy).rgb;
        float stock=0;
        [branch] if(sheet){
            // Separate local pitting from broad mineral colour, so remaining
            // enamel can carry the former without acquiring the latter.
            float span=max(.080,max(length(gx),length(gy)));
            stock=dot(photoBase.SampleGrad(photoSampler,uv,float2(span,0),float2(0,span)).rgb,float3(.2126,.7152,.0722));
        }
        sum+=w[axis]*float4(c,stock);
    }
    return sum;
}
float heatPocket(float z,float center,float width){
    float t=(z-center)/width;return exp2(-2*t*t);
}
void wreckFinish(inout SurfaceResponse r,ShellShape s,float3 p,float3 n,Footprint f){
    uint key=(uint)round((frac(s.axisXMat.w)-.5)*4096),family=key&3u;
    bool hardware=(key&128u)!=0,hub=s.centerKind.w==4,charred=(uint)s.axisXMat.w==16u;
    float3 d=p-s.centerKind.xyz;
    float4 pigment=wreckColour(p,n,f,family,!hub && !hardware && !charred);
    float3 scan=pigment.rgb;float y=dot(scan,float3(.2126,.7152,.0722));
    float rust=smoothstep(.09,.54,(scan.r-scan.b)/max(.035,y));
    r.bump=0;r.ao=1;
    float pixel=max(length(f.dx),length(f.dy));
    float3 ax=s.axisXMat.xyz,ay=s.axisYSurvey.xyz,az=s.axisZ.xyz;
    float radius=length(ay);
    if(hub){
        // A rolled bead rises above a dished stamping. Normals along BOTH
        // walls of a vent change direction with the sun; it is not a black dot.
        float2 q=float2(dot(d,ay),dot(d,az))/(radius*radius);
        float rad=length(q),aa=max(.004,pixel/radius);
        bool end=abs(dot(n,ax))>.80*length(ax),rim=radius>.116;
        float3 steel=(.169+.32*y)*float3(.945,.982,1.01);
        float3 disc=lerp(steel,scan,.10+.09*rust);
        r.base=disc*(end?.92:.68);r.rough=.62+.07*rust;r.metal=.39;
        if(end && rim){
            float fit=1-smoothstep(.07,.25,aa);
            float t=(rad-.915)/max(.046,aa),bead=exp2(-t*t)*saturate(.06/aa);
            float dish=smoothstep(.25,.52,rad)*(1-smoothstep(.75,.90,rad));
            float2 dir=q/max(.001,rad);
            float3 by=normalize(ay),bz=normalize(az);
            float3 radial=dir.x*by+dir.y*bz,tangent=-dir.y*by+dir.x*bz;
            float slope=.31*heatPocket(rad,.40,.15)-.47*heatPocket(rad,.83,.11)+1.40*t*bead;
            float vent=0,side=0;
            if(rad>.38 && rad<.90){
                float sn,cs;sincos(8*atan2(q.y,q.x)+.32,sn,cs);
                float h=(rad-.64)/.099;
                vent=exp2(-1.85*h*h-2.20*(1-cs))*fit;
                slope-=1.15*h*vent;side=-.69*sn*vent;
            }
            r.bump=(radial*slope+tangent*side)*saturate(.16/aa);
            r.base=disc*(.86-.22*dish-.07*vent+.48*bead);
            r.ao=.99-.18*vent-.08*dish;r.metal=.41+.24*bead;
            r.rough=.64+.07*rust+.08*vent-.23*bead;
        }else if(end){
            // Swept face of the brake rotor; unswept centre remains stained.
            float swept=smoothstep(.42,.76,rad);
            r.base=lerp(disc*float3(.81,.67,.58),steel*1.06,swept);
            r.rough=.67-.19*swept;r.metal=.42+.16*swept;
        }
    }else if(hardware){
        // Separate caliper, bearing nose and bead-seat solids, not carbonized
        // body sheet. A slender flange turns its reflection across its width.
        float3 e=(uint)s.centerKind.w==5?insetExtent(s.centerKind.w):float3(1,1,1);
        float ribbon=1-smoothstep(.35,.78,radius*e.y/(length(az)*e.z));
        float3 q=mul(inverseShape(s),d);
        r.base=(.147+.29*y)*float3(.936,.976,1.02)*(.92+.43*ribbon);
        r.bump=normalize(ay)*(.69*ribbon*clamp(q.y/e.y,-1,1));
        r.bump-=n*dot(r.bump,n);r.metal=.40+.19*ribbon;r.rough=.62-.17*ribbon+.045*rust;
    }else if(charred){
        // Scorched pan/tunnel and radiator sit behind real open bodywork.
        r.base=(.013+.17*y)*float3(.95,.92,.87);
        if(length(ax)>.21 && length(az)<.10 && abs(dot(n,az))>.8*length(az)){
            float fin=.5+.5*cos(235*d.y);
            r.base*=.62+.38*lerp(fin,.5,smoothstep(.008,.036,pixel));
        }
        r.metal=.09;r.rough=.91;
    }else{
        float z=float((key>>2)&31u)*.1-1.5+dot(d.xz,float2(-f.right.y,f.right.x));
        float jacket=step(1.48*max(length(ax),length(az)),ay.y); // exposed upright jambs
        float3 enamel;float loss,smoke,age;
        if(family==0){
            // Engine fire: a blued, quiet rear body, bare bonnet metal and
            // soot lifted back against the scuttle. Not a line at the cowl.
            enamel=float3(.063,.092,.108);
            loss=.095+.81*heatPocket(z,.94,.71);
            smoke=(.76+.17*jacket)*heatPocket(z,.47,.42);age=.06;
        }else if(family==1){
            // Seat/cabin fire: smoked canopy and jambs over an open dark pan;
            // the pale, formerly grey-green finish survives on the nose.
            float cabin=heatPocket(z,-.30,.88);
            enamel=float3(.19,.201,.171);loss=.15+.61*cabin;
            smoke=.08+(.75+.15*jacket)*cabin;age=.10;
        }else{
            // Long-exposed shell: warm weathered iron on the passenger cell,
            // patches of old umber finish towards the nose; soot at the tail.
            enamel=float3(.131,.102,.075);
            loss=.32+.58*heatPocket(z,-.17,1.04);
            smoke=.035+.45*heatPocket(z,-.93,.58);age=.44;
        }
        float grain=clamp((y+.045)/(pigment.a+.045),.49,1.66);
        float flake=saturate((grain-1)*1.6);
        float oxide=age+(1-age)*rust;
        float3 steel=(.025+.68*y)*float3(.95,.98,1.015);
        float3 iron=lerp(scan,scan*float3(1.19,.77,.53),.54+.32*age);
        iron=lerp(iron,(.023+.77*y)*float3(1.22,.68,.43),age);
        float3 stripped=lerp(steel,iron,oxide);
        float bare=saturate(loss+(rust-.39)*.21+(flake-.23)*.13);
        float soot=saturate(smoke*(1.05-.19*flake+.10*(1-grain)));
        r.base=lerp(enamel*(.38+.62*grain),stripped,bare);
        r.base=lerp(r.base,(.015+.054*y)*float3(.96,.94,.92)+.095*r.base,soot);
        r.base*=1-.17*smoothstep(.05,.85,-n.y);
        r.metal=lerp(lerp(.12,.42*(1-oxide)+.045,bare),.045,soot);
        r.rough=lerp(lerp(.55+.04*grain,.65+.18*oxide+.045*flake,bare),.91,soot);
        if((uint)s.centerKind.w==5){
            float3 q=mul(inverseShape(s),d);
            float wx=length(ax),wz=length(az);
            if(ay.y>.14 && ay.y<.15 && wx<.09 && wz>.14 && abs(dot(n,ax))>.82*wx){
                // Soot and oxide caught in the turned-under door hem. No trim
                // or markings across a neighbouring post, rocker or aperture.
                float hem=1-smoothstep(.035,.20,abs(q.y+.91));
                r.base*=1-hem*(.15+.17*rust)*(1-smoothstep(.75,1,abs(q.z)));
                r.bump=normalize(ay)*(.049*q.y);
            }else if(n.y>.65 && ay.y<.09 && wx>.10 && wz>.11){
                // The macro shoulder is already in the mesh. Vary the tangent
                // smoothly within each pressing; the residual goes to zero at
                // its edges, so strip joins don't acquire another crease.
                float2 t=clamp(q.xz,-1,1),weight=1-t*t;
                r.bump=(normalize(ax)*(.105*t.x)+normalize(az)*(.068*t.y))*weight.x*weight.y;
            }
            r.bump-=n*dot(n,r.bump);
        }
    }
}
// A single-sided physical print, not a projected decal. Only authored hits
// have a stamp; a parallel inner section must also miss the original plane.
void civicPrint(inout SurfaceResponse r,ShellShape s,float3 p,float3 n,Footprint f,uint stock){
    float3x3 inv=inverseShape(s);
    float3 e=(uint)s.centerKind.w==5u?insetExtent(s.centerKind.w):float3(1,1,1);
    float3 d=p-s.centerKind.xyz,front=normalize(inv[2]);
    if(dot(n,front)<.998 || abs(dot(d-e.z*s.axisZ.xyz,front))>.00025)return;

    float3 across=(.5/e.x)*inv[0],down=(-.5/e.y)*inv[1];
    float2 uv=.5+float2(dot(d,across),dot(d,down));
    float2 gx=float2(dot(f.dx,across),dot(f.dx,down)),gy=float2(dot(f.dy,across),dot(f.dy,down));
    // The shared sampler wraps for masonry. Keep its tap span inside the
    // sheet at the trim; keep the *original* derivatives for the mip choice.
    float2 radius=min(.5,.5*(abs(gx)+abs(gy))+.5/1024.);
    float3 ink=photoBase.SampleGrad(photoSampler,float3(clamp(uv,radius,1-radius),PairedStocks+stock),gx,gy).rgb;
    float2 border=min(uv,1-uv);
    float edge=1-smoothstep(0,.014,min(border.x,border.y));
    float mottling=noise2(uv*float2(6,9)+float2(stock*13,stock*3));
    bool enamel=stock==4u;
    float scuff=edge*saturate((mottling-.38)*2.2)*(enamel?.42:.30);
    float3 lip=enamel?float3(.18,.14,.106):float3(.53,.44,.31);
    r.base=lerp(ink,lip,scuff);
    r.rough=enamel?.37+.15*scuff:.80+.065*mottling;
    r.metal=enamel?.16*scuff:0;
    r.bump*=enamel?.035:.10;
}
void civicInk(inout SurfaceResponse r,ShellShape s,float3 p,float3 n,Footprint f){
    uint edition=(uint)round(frac(s.axisXMat.w)*8);
    [branch] if(edition==0){
        uint stock=(uint)round(frac(s.axisXMat.w)*4096);
        if(stock>=1u && stock<=4u)civicPrint(r,s,p,n,f,stock);
        return;
    }
    if(edition==4){wreckFinish(r,s,p,n,f);return;}
    if(edition>=5){
        float3 d=p-s.centerKind.xyz;
        float2 sheet=float2(p.x+.71*p.z,p.y-.33*p.x+.27*p.z);
        float scale=noise2(4.4*sheet),grain=noise2(34*sheet);
        if(edition==5){
            float2 q=float2(dot(d,s.axisYSurvey.xyz)/dot(s.axisYSurvey.xyz,s.axisYSurvey.xyz),dot(d,s.axisZ.xyz)/dot(s.axisZ.xyz,s.axisZ.xyz));
            float rad=length(q),lathe=atan2(q.y,q.x),aa=max(.012,3.8*(length(f.dx)+length(f.dy)));
            if((uint)s.axisXMat.w==12u){
                float slot=smoothstep(.22-aa,.33+aa,rad)*smoothstep(.91+aa,.79-aa,rad)*smoothstep(.1,.65,cos(8*lathe));
                float bolts=smoothstep(.15+aa,.052,length(float2(rad-.35,.21*sin(2.5*lathe))));
                r.base=lerp(float3(.24,.242,.223),float3(.029,.031,.028),slot)*(1-.16*scale)+.09*bolts;
                r.metal=lerp(.69,.19,slot);r.rough=.46+.22*scale;
            }else{
                float wall=smoothstep(.82,.45,rad),shoulder=smoothstep(.79,.98,rad);
                float groove=(.5+.5*cos(92*lathe+14*wall))*shoulder*(1-smoothstep(.04,.16,aa));
                r.base=float3(.027,.026,.023)*(.63+.54*scale+.34*wall-.28*groove);r.rough=.81;r.metal=0;
            }
            r.bump*=.14;
        }else if(edition==7){
            // Pressed reflector and fluted clear lens, no emission from parked cars.
            float2 q=float2(dot(d,s.axisXMat.xyz)/dot(s.axisXMat.xyz,s.axisXMat.xyz),dot(d,s.axisYSurvey.xyz)/dot(s.axisYSurvey.xyz,s.axisYSurvey.xyz));
            float aa=max(.01,(length(f.dx)+length(f.dy))/max(.05,length(s.axisYSurvey.xyz)));
            float gasket=smoothstep(.74-aa,.96+aa,max(abs(q.x),abs(q.y)));
            float flute=.5+.5*cos(34*q.x),cup=saturate(1.15-dot(q,q));
            float enamel=lerp(.26+.22*cup+.10*flute,.04,gasket);
            r.base=float3(.93,.96,1)*enamel;r.rough=.21+.29*gasket;r.metal=.55-.45*gasket;r.bump*=.09;
        }else{
            static const float3 finishes[5]={float3(.054,.125,.163),float3(.201,.064,.049),float3(.32,.24,.123),float3(.092,.139,.101),float3(.22,.234,.22)};
            uint mat=(uint)s.axisXMat.w;float3 coat=finishes[mat>=19u&&mat<=22u?mat-19u:4u];
            float dust=saturate(.15+.24*scale+.12*grain-.18*n.y);
            r.base=lerp(coat*(.88+.18*scale),float3(.21,.188,.156),dust);r.rough=.27+.30*dust;r.metal=.31;r.bump*=.10;
        }
        return;
    }
    if(dot(n,s.axisZ.xyz)<=.35*length(s.axisZ.xyz))return; // only the printed face
    float3 across=.5*s.axisXMat.xyz/dot(s.axisXMat.xyz,s.axisXMat.xyz);
    float3 down=-.5*s.axisYSurvey.xyz/dot(s.axisYSurvey.xyz,s.axisYSurvey.xyz);
    float3 d=p-s.centerKind.xyz;float2 uv=.5+float2(dot(d,across),dot(d,down));
    float2 aa=max(.0001,abs(float2(dot(f.dx,across),dot(f.dx,down)))+abs(float2(dot(f.dy,across),dot(f.dy,down))));
    const float3 stock=float3(.75,.74,.65),navy=float3(.019,.042,.050),blue=float3(.038,.17,.21),amber=float3(.73,.43,.069);
    float3 pigment=r.base;float covered=0;
    if(edition==1){
        // A light trade name, the continuous route stripe and the stop marker
        // read in that order as the camera pulls back from the shelter.
        float block=civicRect(uv,float2(.035,.08),float2(.096,.91),aa);
        pigment=lerp(pigment,amber,block);pigment=lerp(pigment,navy,busIcon((uv-float2(.035,.08))/float2(.061,.83),aa/float2(.061,.83))*block);
        float word=civicWord(uv,float2(.115,.18),float2(.345,.62),aa);
        float stripe=civicRect(uv,float2(.51,.495),float2(.956,.596),aa);
        float stop=civicDot(uv,float2(.813,.54),float2(.011,.155),aa);
        pigment=lerp(pigment,stock,saturate(word+.75*stripe+stop));covered=max(block,max(word,stripe));
    }else if(edition==2){covered=busIcon(uv,aa);pigment=lerp(pigment,navy,covered);}
    else{
        float card=civicRect(uv,float2(.058,.044),float2(.942,.957),aa);
        float3 sheet=stock*float3(.92,.91,.86);float head=civicRect(uv,float2(.058,.044),float2(.942,.22),aa);
        sheet=lerp(sheet,blue,head);sheet=lerp(sheet,stock,civicWord(uv,float2(.133,.088),float2(.70,.091),aa));
        float route=civicRect(uv,float2(.228,.29),float2(.275,.66),aa)+civicRect(uv,float2(.25,.42),float2(.645,.447),aa)+civicRect(uv,float2(.615,.36),float2(.652,.447),aa);
        route+=civicDot(uv,float2(.252,.30),float2(.067,.042),aa)+civicDot(uv,float2(.252,.48),float2(.053,.033),aa)+civicDot(uv,float2(.252,.65),float2(.067,.042),aa)+civicDot(uv,float2(.635,.34),float2(.055,.035),aa);
        sheet=lerp(sheet,blue,saturate(route));
        float notices=civicRect(uv,float2(.13,.74),float2(.87,.775),aa)+civicRect(uv,float2(.13,.824),float2(.71,.843),aa)+civicRect(uv,float2(.13,.883),float2(.81,.902),aa);
        sheet=lerp(sheet,navy,saturate(notices));pigment=lerp(pigment,sheet,card);covered=card;
    }
    // The occupied stock retains its roughness and weather film. Dulled ink is
    // part of that same face and receives the same shadows, wetness and soot.
    r.base=lerp(r.base,pigment,.92);r.metal=lerp(r.metal,.03,covered);r.rough=lerp(r.rough,.59,covered*.7);
}
