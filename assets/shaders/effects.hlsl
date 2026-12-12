#include "scene.hlsli"
#include "pulse_timing.hlsli"
Texture2D<float> opaqueDepth:register(t47);
struct Emitter {float4 pa:ORIGIN;float4 vs:IMPULSE;uint kind:KIND;uint mat:MAT;uint seed:SEED;float floorY:SUPPORT;};
struct Soft {
    float4 sv:SV_Position;float2 uv:TEXCOORD0;nointerpolation uint mode:KIND;
    nointerpolation float rnd:TEXCOORD1;nointerpolation float4 tint:COLOR;
    nointerpolation float4 cloud:TEXCOORD2; // atlas frame, mip, projected incident light XY
    nointerpolation float softness:TEXCOORD3;
};
Soft cloudPlane(float3 p,float2 q,float2 halfSize,float4 color,uint mode,float rnd,float angle,float2 stretch,float vertical) {
    float sn,cs;sincos(angle,sn,cs);float2 v=q*halfSize, plane=float2(cs*v.x-sn*v.y,sn*v.x+cs*v.y);
    // Symmetric extension along projected flow has no singular angle when
    // the camera looks along the wind or the impulse and wind cancel.
    plane+=stretch*dot(stretch,plane);plane.y*=vertical;
    Soft r=(Soft)0;r.sv=project(p+cameraRight.xyz*plane.x+cameraUp.xyz*plane.y);r.uv=q;r.tint=color;r.mode=mode;r.rnd=rnd;
    r.softness=.024+.36*min(halfSize.x,halfSize.y);return r;
}
Soft billboard(float3 p,float2 q,float2 halfSize,float4 color,uint mode,float rnd,float angle){
    return cloudPlane(p,q,halfSize,color,mode,rnd,angle,0,1);
}
Soft ribbon(float3 a,float3 b,float width,float2 q,float4 color,uint mode,float rnd) {
    float3 d=b-a;float2 tangent=float2(dot(d,cameraRight.xyz),dot(d,cameraUp.xyz));
    float3 p=lerp(a,b,q.y*.5+.5);
    if(mode==14){
        // Keep a round cross-section when looking straight along the fall.
        // The two shutter endpoints still supply the true depth gradient.
        float span=length(tangent);
        tangent=span>.00001?tangent/span:float2(0,-1);
        p+=(cameraRight.xyz*tangent.x+cameraUp.xyz*tangent.y)*(width*q.y);
        rnd=saturate(.32*span/width);
    }else tangent*=rsqrt(max(1e-8,dot(tangent,tangent)));
    float3 side=cameraUp.xyz*tangent.x-cameraRight.xyz*tangent.y;
    Soft r=(Soft)0;r.sv=project(p+side*q.x*width);r.uv=q;r.tint=color;r.mode=mode;r.rnd=rnd;
    r.softness=2*width;return r;
}
float3 wind3(){return float3(windWeather.x,0,windWeather.y);}
float3 threeRandom(uint q){return float3(random1(q+17),random1(q+51),random1(q+79));}
struct Shard {float4 sv:SV_Position;nointerpolation float3 color:COLOR;};
Shard fragmentVS(Emitter e,uint id:SV_VertexID){
    uint particle=id/24,face=(id%24)/3,corner=id%3,seed=e.seed+particle*2654435761u;
    float3 r=threeRandom(seed),spin=threeRandom(seed+113);
    // Two chipped ends and a sheared four-point fracture belt. The same
    // topology stretches along the grain for wood but never emits a cube.
    float3 belt[4]={float3(r.x*.45-.2,.86,-.13),float3(-.28,-.16,.74+spin.x*.26),
                    float3(.18,-.77-r.y*.22,.19),float3(r.z*.31,-.18,-.85)};
    bool left=face>=4;uint j=face&3;
    float3 tip=left?float3(-1,.31-r.z*.55,spin.x*.43-.2):float3(1,r.y*.59-.21,.21-spin.z*.53);
    float3 p1=belt[left?(j+1)&3:j],p2=belt[left?j:(j+1)&3];
    float3 q=corner==0?tip:corner==1?p1:p2,n=cross(p1-tip,p2-tip);
    float k=clamp(e.vs.w,.18,4), a=e.pa.w;bool wood=e.kind==2;
    float3 speed=(r*2-1)*float3(1.55,2.2,1.55);speed.y=1.1+abs(speed.y);
    speed=speed*sqrt(k)+e.vs.xyz*(.23+.36*spin.x);float gravity=wood?6.8:9.2;
    float fall=max(0,e.pa.y-e.floorY),land=(speed.y+sqrt(speed.y*speed.y+2*gravity*fall))/gravity;
    float flight=min(a,land),bounce=max(0,a-land);float3 p=e.pa.xyz+speed*flight+wind3()*flight*flight*(wood?.15:.035);p.y-=.5*gravity*flight*flight;
    if(bounce>0){float lift=(gravity*land-speed.y)*.24;float hop=min(bounce,2*lift/gravity);p+=float3(speed.x,0,speed.z)*(.28*hop);p.y=e.floorY+lift*hop-.5*gravity*hop*hop;}
    float theta=spin.x*6.283+min(a,land+.18)*(spin.y*13+3),phi=spin.z*6.283+a*min(1,saturate(land-a)*4);
    float sn,cs,sp,cp;sincos(theta,sn,cs);sincos(phi,sp,cp);
    float3 x=float3(cs*cp,sn,-cs*sp),y=float3(-sn*cp,cs,sn*sp),z=float3(sp,0,cp);
    float3 dims=(wood?float3(.12,.021,.026):float3(.063,.052,.068))*(.58+spin*1.1)*sqrt(k);
    n=normalize(n/dims);
    dims*=saturate((2.8-a)*3);p+=x*q.x*dims.x+y*q.y*dims.y+z*q.z*dims.z;p.y=max(e.floorY+.004,p.y);
    float3 normal=x*n.x+y*n.y+z*n.z;
    float3 lit=pigmentLinear(pigment(e.mat))*(.82+r.x*.31)*(diffuseSky(normal)+keyIrradiance()*saturate(dot(normal,sun.xyz)));
    Shard v;v.sv=project(p);v.color=displayColor(fieldRadiance(lit,p));return v;
}
float4 fragmentPS(Shard v):SV_Target{return float4(v.color,1);}
struct Streak {float4 sv:SV_Position;float2 uv:TEXCOORD0;float2 path:TEXCOORD1;nointerpolation float opacity:COLOR0;};
Streak shotVS(Emitter e,uint id:SV_VertexID) {
    float3 a=e.vs.xyz,b=e.pa.xyz;float2 q=quadCorner(id);
    Soft strip=ribbon(a,b,max(centerSpan.w/cameraUp.w*.86,.029)*clamp(e.vs.w,.12,5),q,1,10,0);
    Streak r;r.sv=strip.sv;r.uv=q;r.path=lerp(a.xz,b.xz,q.y*.5+.5);
    r.opacity=.94*(1-smoothstep(.02,.10,e.pa.w));return r;
}
float4 shotPS(Streak s):SV_Target {
    // Clip the whole simulated segment, not just its endpoints: a segment
    // can cross an intel gap or pass through a visible cell with hidden ends.
    if(viewerBit!=0 && (any(s.path<0)||any(s.path>=bounds.x)))discard;
    if(!columnKnown((int2)floor(s.path)))discard;
    float alpha=saturate(1-s.uv.x*s.uv.x)*smoothstep(-1,-.5,s.uv.y)*(1-smoothstep(.68,1,s.uv.y));
    return float4(pigmentLinear(float3(1,.82,.45)),s.opacity*alpha);
}
Soft effectVS(Emitter e,uint id:SV_VertexID) {
    uint i=id/6,seed=e.seed+i*2654435761u;
    float3 r=threeRandom(seed),j=r*2-1,p=e.pa.xyz,w=wind3(),col=pigment(e.mat);
    float age=e.pa.w,k=clamp(e.vs.w,.12,5),angle=r.x*6.283,rotation=angle;
    // Wet tracks keep their ballistic clods/splash. Dry track aerosol uses
    // the same optical cloud as a dust event, within Track's shorter lifetime.
    bool dryTrack=e.kind==8 && e.mat!=6 && e.mat!=14 && e.mat!=15;
    uint kind=dryTrack?1:e.kind,mode=kind;
    float2 q=quadCorner(id),extent,stretch=0;float opacity,cloudPhase=0,vertical=1,heat=0;
    // Each emitter chooses the particle parameters; projection and vertex
    // output are shared. Don't merge multiple predicated struct returns in FXC.
    switch(kind){
    case 17: { // short brass flecks; bounce at the support, not at world Y=0
        float3 toss=e.vs.xyz*(.67+.49*r.z)+float3(j.x*.37,.48+r.y*.51,j.z*.37);
        float floorY=e.floorY+.015,fall=max(0,p.y-floorY);
        float land=(toss.y+sqrt(toss.y*toss.y+13*fall))/6.5;
        float t=min(age,land),hop=max(0,age-land),lift=(6.5*land-toss.y)*.23;
        hop=min(hop,2*lift/6.5);p+=toss*t;p.y-=3.25*t*t;
        if(age>land){p.xz+=toss.xz*hop*.34;p.y=floorY+lift*hop-3.25*hop*hop;}
        float n=max(.014*sqrt(k),centerSpan.w/cameraUp.w*.44);
        extent=i<3?float2(2.3*n,n):0;rotation=angle+min(age,land+hop)*(9+3*r.y);
        col=lerp(float3(.43,.32,.15),float3(.91,.76,.39),.5+.5*cos(rotation));
        opacity=.95*(1-smoothstep(.76,1.18,age));break;
    }
    case 18: { // fuel flash tears open, then detaches into a thick bent column
        bool fire=i<2;float delay=fire?r.y*FuelHotDelay:(i-2)*.145;
        float t=max(0,age-delay),life=fire?FuelHotLife:3.2+.92*r.y,phase=saturate(t/life);
        float release=1-exp2(-3.8*t),root=sqrt(k);
        p+=e.vs.xyz*(release*(.24+.27*r.y)*root);
        p+=w*(t*t/(1+t))*(.34+.44*phase);
        float spread=.135+.36*phase;
        p.xz+=(j.xz+float2(-j.z,j.x)*phase)*root*spread;
        p.y+=root*(release*.31+t*(fire?.62:.81+.19*r.z));
        float size=root*(fire?.24+.37*release:.17+.49*release+.71*phase)*(.76+.40*r.z);
        extent=size*float2(1,fire?1.47:.94);
        col=fire?float3(1,.57,.18):lerp(float3(.22,.215,.205),float3(.51,.50,.47),phase);
        opacity=(fire?.91:.86)*smoothstep(0,.09,t+.015)*(1-smoothstep(.30,1,phase))*step(delay,age);
        float2 drift=float2(dot(w,cameraRight.xyz),dot(w,cameraUp.xyz));
        stretch=fire?0:drift*rsqrt(1+dot(drift,drift))*.48*phase;
        rotation=angle+t*(.15+j.z*.19);mode=fire?6:5;cloudPhase=phase;break;
    }
    case 19: { // flattened, expanding compression skirt licking across soil
        float phase=saturate(age/.64),radius=(.25+1.67*(1-pow(1-phase,2.0)))*sqrt(k);
        p.xz+=q*radius+w.xz*age*.11;p.y+=.023*phase;
        extent=0;opacity=i==0?.56*(1-smoothstep(.16,1,phase)):0;
        col=lerp(col,float3(.79,.70,.55),.67);break;
    }
    case 20:case 21:{ // paired wing condensation vs outward rotor vortices
        bool rotor=kind==21;float phase=saturate(age/1.15),release=1-exp2(-4*age);
        float2 h=e.vs.xz*rsqrt(max(.0001,dot(e.vs.xz,e.vs.xz)));float2 side=float2(h.y,-h.x);
        float s=(i&1u)?1:-1,trail=(i>>1)*.19;
        p.xz+=side*s*((rotor?.13:.30)*sqrt(k)+release*(rotor?.69:.17));
        p+=e.vs.xyz*((trail+.34*release)*sqrt(k))+w*(age*.31);
        p.y+=(rotor?-.53:.18)*age+j.y*.04;
        float size=(rotor?.105:.069)+.16*phase;
        extent=size*float2(1.34,.70);
        float2 drift=float2(dot(e.vs.xyz,cameraRight.xyz),dot(e.vs.xyz,cameraUp.xyz));
        stretch=drift*(rotor?.42:1.72);
        col=rotor?float3(.68,.70,.67):float3(.84,.89,.91);
        opacity=(rotor?.49:.72)*(1-phase)*(.79+.21*r.z);
        mode=5;cloudPhase=phase;break;
    }
    case 22:case 23:case 24:{ // axial exhaust, scheduled volley, or one actual roof pulse
        bool exhaust=kind==22,roof=kind==24;float delay=i*(exhaust?ExhaustInterval:BurstInterval);
        if(roof)mode=23;
        float t=max(0,age-delay),life=exhaust?ExhaustLife:BurstLife,phase=saturate(t/life);
        float3 axis=e.vs.xyz*rsqrt(max(.001,dot(e.vs.xyz,e.vs.xyz)));
        float plumeLength=(exhaust?1.29:.67)*sqrt(k)*(1-.73*phase);
        float pixel=centerSpan.w/cameraUp.w;
        float width=max(pixel*.73,(exhaust?.108:.076)*sqrt(k));
        float2 screen=float2(dot(axis,cameraRight.xyz),dot(axis,cameraUp.xyz));
        float2 d=screen*rsqrt(max(.0001,dot(screen,screen)));
        p+=axis*((q.y*.5+.5)*plumeLength+(exhaust?i*.045:0))+w*t*t*.38;
        p+=(cameraUp.xyz*d.x-cameraRight.xyz*d.y)*(q.x*width*(1.27-.57*q.y));
        // Axial profiles retain a tiny radial core when viewed end-on.
        extent=(1-saturate(length(screen)*3))*width;
        opacity=(i<uint(roof?1:exhaust?ExhaustPulses:BurstPulses)&&age>=delay)?(1-phase):0;
        col=exhaust?float3(1,.68,.33):float3(1,.87,.52);break;
    }
    case 11: { // continuous smoke and flame from one burning surface
        bool smoke=i>=4;float life=smoke?3.4:.78,phase=frac(age/life+r.x),t=life*phase;
        p.xz+=j.xz*(.18+.27*k);p+=w*t*t*(smoke?.17:.18);p.y+=phase*(smoke?3.45:.94)*(.7+.55*k);
        p.x+=.10*sin(phase*8+r.y*9);float size=(smoke?.34+.88*phase:.21+.15*(1-phase))*sqrt(k);
        col=smoke?lerp(float3(.23,.26,.27),float3(.49,.50,.46),phase):lerp(float3(1,.76,.23),float3(.99,.29,.055),phase);
        opacity=smoothstep(0,.12,phase)*(1-smoothstep(.35,1,phase))*(smoke?.51:.89);
        extent=float2(size,size*(smoke?.90:1.7));mode=smoke?5:6;rotation=smoke?angle:0;cloudPhase=phase;break;
    }
    case 12: { // leaves torn from an occupied crown
        float phase=saturate(age/2.7);p+=w*(age*.66)+float3(j.x*.21+sin(age*4+angle)*.22,-.54*age+j.y*.22,j.z*.31+cos(age*3+angle)*.24);
        float size=.062*(.7+r.z*.62);extent=float2(size*1.65,size*(.25+.75*abs(sin(age*6+angle))));
        opacity=.83*(1-phase);rotation=angle+age*2.2;break;
    }
    case 3:case 7:case 8:{
        bool spark=e.kind==3;float life=(spark?.65:.88)*(.72+.4*r.y),phase=saturate(age/life);
        float3 speed=(float3(j.x,.5+r.y,j.z)*(spark?3.0:1.45)+e.vs.xyz*.32)*sqrt(k);
        float3 dir=speed+w*.16-float3(0,6.9*age,0);p+=(speed+w*.16)*age;p.y-=3.45*age*age;
        opacity=1-phase;
        if(spark){
            // Evaluate the segment endpoint and its width in world space so a
            // spark falling toward the camera retains its depth gradient.
            float2 axis=float2(dot(dir,cameraRight.xyz),dot(dir,cameraUp.xyz));
            axis*=rsqrt(max(1e-8,dot(axis,axis)));
            float3 side=cameraUp.xyz*axis.x-cameraRight.xyz*axis.y;
            p+=dir*((q.y-1)*.022)+side*(q.x*max(.014,centerSpan.w/cameraUp.w*.56));
            col=e.mat==13?lerp(float3(.55,.83,1),float3(.90,.92,.89),r.y):float3(1,.69,.26);extent=0;
        }else{
            float size=(.028+.047*r.y)*(1-.35*phase)*sqrt(k);extent=float2(size,size*1.3);
            if(e.kind==7)col=lerp(col,float3(.70,.75,.69),.26);rotation=angle+age*2;mode=7;
        }break;
    }
    case 1:case 5:{
        bool smoke=kind==5;
        float life=(smoke?3.8:dryTrack?.88:2.45)*(.72+.28*r.z);
        float phase=saturate(age/life),root=sqrt(k),release=1-exp2(-3.8*age);
        float3 impulse=e.vs.xyz*rsqrt(max(1.,dot(e.vs.xyz,e.vs.xyz)*.24));
        // Three large folds carry the centre of the impulse. Finer wisps
        // peel out of it, roll and shear downwind as their mass dissipates.
        bool core=i<3;
        p+=impulse*release*(.26+1.03*r.z)*root;
        float spread=(.045+.43*release+.32*phase)*root*(core?.68:1.09);
        p.xz+=(j.xz+float2(-j.z,j.x)*(.54*phase))*spread;
        p+=w*(age-release*.25)*(.19+.39*phase)*(smoke?1:.72);
        float rise=smoke?(.32+.17*r.y)*age:dryTrack?.075*age:.15*release;
        p.y+=rise+release*(.055+.28*r.y)*root;
        p.y=max(e.floorY+.034,p.y);
        float radius=((smoke?.105:.087)+(smoke?.34:.25)*release+(smoke?.62:.38)*phase)
                     *root*(.76+.40*r.y)*(core?1.12:.87);
        float3 flow=impulse*(1-phase)+w*(.18+.58*phase);
        float2 axis=float2(dot(flow,cameraRight.xyz),dot(flow,cameraUp.xyz));
        stretch=axis*rsqrt(.32+dot(axis,axis))*(.54+.24*phase);
        vertical=smoke?1:1-.37*abs(cameraUp.y);
        rotation=angle+age*(.04+.26*j.y);
        extent=radius*float2(1.06,smoke?.96:.90);
        opacity=(smoke?.48:.40)*(.75+.25*r.x)*(.34+.66*saturate(age*20))*(1-smoothstep(.12,1,phase));
        if(smoke){
            float soot=e.mat==16?.82:.24;
            col=lerp(float3(.75,.75,.72),float3(.27,.28,.28),soot*(1-.58*phase));
        }else{
            // Lift fines from the source pigment without suspending the
            // saturated colour of intact turf or painted surfaces in air.
            float value=dot(col,float3(.2126,.7152,.0722));
            col=lerp(col,value*float3(1.08,.99,.84),.66);
            col=lerp(col,float3(.72,.66,.55),.33);
        }
        cloudPhase=phase;break;
    }
    case 9: {
        float phase=saturate(age/.14),root=sqrt(k),hot=1-phase;
        float3 axis=e.vs.xyz*rsqrt(max(.001,dot(e.vs.xyz,e.vs.xyz)));
        // A bright throat and forward incandescent petals, not a circular bulb.
        p+=axis*(i*.21*root*hot);
        float size=(i==0?.29:i==1?.22:.14)*root*(.40+.60*hot);
        extent=i<3?float2(size,size):0;
        float2 flow=float2(dot(axis,cameraRight.xyz),dot(axis,cameraUp.xyz));stretch=flow*1.22;
        col=float3(1,.86,.45);opacity=hot*(1-.19*i);break;
    }
    default:{ // The hot impulse cools into a turbulent column; free flame does not.
        bool blast=kind==4;
        float life=(blast?.94:1.12)*(.72+.28*r.z),phase=saturate(age/life);
        float3 drift=float3(j.x,abs(j.y)*.65+.23,j.z)*(blast?2.0:1.0);
        p+=(drift*sqrt(k)+e.vs.xyz*.25)*(1-exp(-age*2));p+=w*(age*age/(1+age))*.50;
        p.y+=age*(blast?.23:.96);p.y=max(e.floorY+.025,p.y);
        float size=(blast?.22+1.19*phase:.17+.17*phase)*sqrt(k)*(.7+.49*r.y);
        extent=float2(size,size*(blast?.91:1.6));rotation=blast?angle+age*.24:0;
        opacity=(1-phase)*(blast?.82:.89)*saturate(age*28+.24);
        if(blast){
            cloudPhase=phase;
            heat=1-smoothstep(.045+.14*r.y,.39+.26*r.y,phase);
            col=lerp(float3(.29,.27,.245),float3(.51,.49,.46),phase);
        }else col=lerp(float3(1,.77,.27),float3(.96,.33,.075),phase);
        break;
    }
    }
    // Axial pulses and pressure rings displace the origin by the quad corner
    // itself; zero extent alone still rasterizes a full transparent polygon.
    if(opacity<=.001){p=e.pa.xyz;extent=0;}
    Soft o=cloudPlane(p,q,extent,float4(col,opacity),mode,angle,rotation,stretch,vertical);
    if(mode==1 || mode==5 || mode==4){
        float cs,sn;sincos(rotation,sn,cs);
        float2 screenSun=float2(dot(sun.xyz,cameraRight.xyz),dot(sun.xyz,cameraUp.xyz));
        float lod=log2(max(1.,128*(centerSpan.w/cameraUp.w)/max(.001,min(extent.x,extent.y))));
        o.cloud=float4((seed&1u)*8+saturate(.84*cloudPhase+.16*r.y)*7,min(4.,lod),
                       dot(screenSun,float2(cs,sn)),dot(screenSun,float2(-sn,cs)));
        // Relight the stock once per quad, using the same sky, key and air
        // path as the field. Only the angular lobe and extinction vary per texel.
        float3 key=.61*keyIrradiance(),light=diffuseSky(float3(0,1,0))+key;
        float3 lit=pigmentLinear(col)*light;
        if(mode==4)lit=lerp(lit,float3(.98,.26+.29*r.z,.034+.093*r.y),heat);
        o.tint.rgb=fieldRadiance(lit,p);
        o.rnd=(1-heat)*key.g/max(light.g,.001);
    }
    return o;
}
float4 opticalCloud(float2 q,float4 info){
    uint a=(uint)info.x,b=min(a+1,(a|7u));
    float2 uv=clamp(.5*q+.5,.002,.998);
    float4 first=photoDetail.SampleLevel(photoSampler,float3((float2(a&3u,a>>2)+uv)*.25,PairedStocks),info.y);
    float4 next=photoDetail.SampleLevel(photoSampler,float3((float2(b&3u,b>>2)+uv)*.25,PairedStocks),info.y);
    float4 cloud=lerp(first,next,frac(info.x));
    // Interpolate normal/exposure with their optical mass, not with the
    // arbitrary shading of empty space at the other frame or mip.
    cloud.rgb=saturate(cloud.rgb/max(cloud.a,1./255.));return cloud;
}
float4 softPS(Soft v):SV_Target {
    float2 q=v.uv;float r2=dot(q,q),alpha=v.tint.a;float3 col=v.tint.rgb;
    bool aerosol=v.mode==1 || v.mode==5 || v.mode==4;
    [branch] if(aerosol || v.mode==6 || (v.mode>=14 && v.mode<=16)){
        // Integrate the last few centimetres of a billow against whatever is
        // really there: tyre, roof, stem or bank. The ortho depth difference
        // is in world units regardless of the camera's altitude or preset.
        float z=opaqueDepth.Load(int3(int2(v.sv.xy),0));
        float gap=(z-v.sv.z)*fieldDepthSpan(centerSpan.w,cameraBack.y);
        alpha*=smoothstep(0,v.softness,gap);
    }
    [branch] if(aerosol){
        float4 cloud=opticalCloud(q,v.cloud);
        float2 slope=2*cloud.rg-1;
        float3 normal=float3(slope,sqrt(saturate(1-dot(slope,slope))));
        float incident=saturate(.62*dot(normal,float3(v.cloud.zw,dot(sun.xyz,cameraBack.xyz)))+.38);
        float sky=.73+.34*cloud.b-.19*cloud.a;
        float beam=(.41+1.02*incident)*(.48+.56*cloud.b)*(1-.34*cloud.a);
        // The atlas stores half the optical column. Thin that column before
        // integration, retaining the dense knots as the fringe disperses.
        float extinction=1-exp2(-2.88539*cloud.a*alpha);
        // The particle target performs the sRGB encode after blending.
        // Convert the same exposed display value as the opaque scene
        // back to its linear-light equivalent before applying extinction.
        return float4(pigmentLinear(displayColor(col*lerp(sky,beam,v.rnd))),extinction);
    }else if(v.mode==17){
        alpha*=1-smoothstep(.68,1,abs(q.x)+.13*abs(q.y));col*=.79+.21*(1-abs(q.y));
    }else if(v.mode==19){
        float ring=length(q)+.045*(noise2(q*12+v.rnd)-.5);
        alpha*=smoothstep(.65,.87,ring)*(1-smoothstep(.89,1,ring))*(.35+.65*noise2(q*7-v.rnd));
    }else if(v.mode==22||v.mode==23){
        float throat=saturate(1-abs(q.x)),tip=1-smoothstep(.38,1,q.y);
        alpha*=throat*tip*smoothstep(-1,-.86,q.y);
        col=lerp(v.tint.rgb,float3(1,.98,.87),throat*tip);
    }else if(v.mode==14){
        float streak=saturate(1-q.x*q.x)*smoothstep(-1,-.41,q.y)*(1-smoothstep(.57,1,q.y));
        alpha*=lerp(saturate(1-r2),streak*(.90+.20*q.y),v.rnd);
    }else if(v.mode==15){
        // A tumbling aggregate, with a chipped side and two unequal lobes.
        float2 a=q+float2(.25,-.09),b=q-float2(.23,.16);
        float grain=min(dot(a,a)*1.88,dot(b,b)*2.48);
        alpha*=saturate(1-r2)*(.42+.74*saturate(1-grain));
    }else if(v.mode==16){
        float edge=saturate(1-r2);
        alpha*=edge*edge;
    }else if(v.mode==3){
        alpha*=saturate(1-q.x*q.x)*smoothstep(-1,-.50,q.y)*(1-smoothstep(.68,1,q.y));
    }else if(v.mode==12){
        float edge=pow(saturate(1-q.x*q.x),.82)*(.79-.16*q.x)-abs(q.y-.07*sin(q.x*3));
        alpha*=smoothstep(-.06,.10,edge);col*=.82+.20*saturate(1-abs(q.y)*1.3)+.065*(1-smoothstep(.015,.09,abs(q.y)));
    }else if(v.mode==9){
        float gas=noise2(q*4.2+v.rnd);float core=saturate(1-r2*1.8);
        alpha*=smoothstep(.02,.86,core+gas*.22-.14);col=lerp(float3(.98,.58,.23),float3(1,.94,.78),core);
    }
    else if(v.mode==7){alpha*=1-smoothstep(.35,1,r2);}
    else{
        // Irregular, optically thick centre with translucent, rolling wisps.
        // Seed and world time remain continuous as the instances drift.
        float2 advect=float2(.27,-.19)*cameraBack.w;
        float2 curl=float2(noise2(q*2.2+v.rnd+advect),noise2(q*2.5-v.rnd+advect+19))-.5;
        float2 a=q+curl*.36;
        float turb=.69*noise2(a*3.4+v.rnd*7+advect)+.31*noise2(a*8.1-v.rnd*2-advect);
        float thickness=saturate(1-dot(a,a)+(turb-.55)*.92);
        float density=thickness*(.58+.76*turb);
        alpha*=1-exp2(-2.8*density*thickness);
        float sunSide=dot(a,float2(dot(sun.xyz,cameraRight.xyz),dot(sun.xyz,cameraUp.xyz)));
        col*=.76+.26*turb+.20*saturate(.49+sunSide);
        if(v.mode==6){
            float tongue=thickness*saturate(.84-.56*a.y)*(.71+.44*turb);
            col=lerp(float3(.95,.34,.075),float3(1,.88,.48),smoothstep(.18,.81,tongue));
            alpha*=saturate(1.14-.41*a.y);
        }
    }
    if(v.mode!=3 && v.mode!=6 && v.mode!=9 && v.mode!=22 && v.mode!=23)col*=solarParticleTint();
    // Remaining particle colours are authored display swatches; blend in linear light.
    return float4(pigmentLinear(saturate(col)),saturate(alpha));
}
cbuffer WeatherGrid: register(b1){int gridX;int gridZ;uint columns;float spacing;uint weatherLevel;float weatherTransition;};
int2 weatherChild(int2 parent,uint level){
    uint choice=scramble(asuint(parent.x)*1597334677u ^ asuint(parent.y)*3812015801u ^ level*2246822519u);
    return 2*parent+int2(choice&1u,(choice>>1)&1u);
}
Soft weatherVS(uint id:SV_VertexID,uint inst:SV_InstanceID) {
    int2 cell=int2(gridX+(int)(inst%columns),gridZ+(int)(inst/columns));
    float coverage=1;
    [branch] if(weatherTransition>0 && any(cell!=weatherChild(cell>>1,weatherLevel+1)))
        coverage=1-smoothstep(0,1,weatherTransition);
    [loop] for(uint level=weatherLevel;level>0;--level)cell=weatherChild(cell,level);
    uint h=scramble(asuint(cell.x)*1597334677u^asuint(cell.y)*3812015801u);float3 r=threeRandom(h);float2 q=quadCorner(id);
    bool rain=windWeather.w==1,snow=windWeather.w==2;float t=cameraBack.w;
    float2 xz=(cell+r.xz)*spacing+windWeather.xy*t*.62;
    float rate=rain?.13+.14*r.z:snow?.027+.040*r.z:.017+.019*r.z;
    float phase=frac(r.y-t*rate);float3 p=float3(xz.x,phase*(rain||snow?25:10),xz.y);
    float fade=coverage*smoothstep(0,.05,phase)*(1-smoothstep(.9,1,phase));
    fade*=all(p.xz>=0)&&all(p.xz<bounds.x)?1:0;
    float pix=centerSpan.w/cameraUp.w;
    if(rain){
        // Integrate the drop over a short exposure. Widen the filter, not
        // the water, as a streak becomes subpixel at command scale.
        float shutter=.019+.015*r.x,radius=.0011+.0017*r.z,halfWidth=max(radius,pix*.81);
        float3 velocity=float3(.62*windWeather.x,-25*rate,.62*windWeather.y);
        float fill=radius/halfWidth;
        float alpha=(.40+.23*r.z)*(.44+.56*windWeather.z)*sqrt(fill)*saturate(18*fill);
        return ribbon(p-velocity*shutter,p,halfWidth,q,float4(.80,.86,.91,fade*alpha),14,0);
    }
    // The host grid advects with the wind. Flutter about that trajectory
    // rather than changing the grid origin or the surviving drop's phase.
    float sn,cs;sincos(t*(1.31+.81*r.x)+r.z*19,sn,cs);
    p.xz+=float2(.32*sn,.27*cs);
    float radius=snow?.004+.010*r.z*r.z:.003+.005*r.z;
    float size=max(pix*.86,radius),fill=radius/size;
    float alpha=(snow?.46+.36*r.x:.09+.10*r.x)*sqrt(fill)*saturate(8*fill);
    float aspect=snow?.57+.38*abs(cs):.78;
    float3 col=snow?float3(.94,.97,1):float3(.83,.79,.69);
    return billboard(p,q,float2(size,size*aspect),float4(col,fade*alpha),snow?15:16,r.z,t*(.55+r.z)+r.y*6.28);
}
