// Original Fieldglass miniature rig, in model space. The simulation supplies
// distance and clip timestamps; sampling is stateless, including on pause.
float ease(float x) {x=sat(x);return x*x*(3.f-2.f*x);}
float window(float t,float in,float crest,float fall,float end) {
    if(t<=in || t>=end)return 0;
    return ease((t-in)/(crest-in))*(1.f-ease((t-fall)/(end-fall)));
}
float kick(float age,float duration) {
    if(age<0 || age>=duration)return 0;
    float x=age/duration;
    return ease(x/.14f)*(1.f-ease((x-.14f)/.86f));
}
V3 mixPose(V3 a,V3 b,float t){return a+(b-a)*t;}
// A change of load belongs to this displayed tick, not the next target or
// the render clock. Zero at both boundaries, signed by take-off vs braking.
float loadAccent(float before,float after,float sampled){
    const float delta=after-before;
    if(std::abs(delta)<.001f)return 0;
    const float t=sat((sampled-before)/delta);
    return 4*delta*t*(1-t);
}
// The visible joint lies in the plane of the two end points and a bend pole.
// Equal segment lengths hold the trouser/sleeve volume through foot contact.
V3 bendJoint(V3 a,V3 b,V3 pole,float limb) {
    V3 d=b-a;float l=len(d);V3 dir=d*(1.f/std::max(l,.0001f));
    V3 bend=norm(pole-dir*dot(pole,dir));
    return (a+b)*.5f+bend*std::sqrt(std::max(0.f,limb*limb-.25f*l*l));
}
// A short first step still needs a clean toe pass. Separate clearance,
// pace and braking rather than scaling the entire stride by speed.
struct StepForce {float roll,jog,collect;};
StepForce stepForce(float speed,float brake){
    return {ease(speed/.59f),ease((speed-.43f)/.55f),
            1-ease((speed-.06f)/(.43f+.38f*brake))};
}
struct Foot {float fore,lift,pitch,gather,plant,hold,splay;};
Foot footfall(double elapsed,double seed,StepForce force,float stride,float stance,float splay=0,float recovery=0) {
    // Use the same side of a distant heel crossing as gait::eachHeel.
    const float cycle=float(elapsed+seed-std::floor(elapsed+seed));
    const float reach=stride*stance*.5f;
    // Walk onto the heel; at a quicker pace land flatter and roll much
    // further over the toe. The actual pivot is on the outsole in either case.
    const float heel=force.roll*(.245f-.115f*force.jog),toe=force.roll*(.47f+.35f*force.jog);
    Foot step{reach-stride*cycle,0,0,0,reach,1,0};
    float arc=1-stance,start=-reach,t=-1,peel=toe;
    float unloaded=2*cycle-1; // zero at the opposite heel, one at our own
    // Before a boot's first heel strike its last support wasn't a stride
    // behind: it was standing under this hip. Keep that contact fixed as
    // the body travels past it. Only an unloaded boot may change stations.
    const float first=float(1-(seed-std::floor(seed)));
    if(elapsed<first){
        const bool bearing=first>.5f;
        const float nextHeel=bearing?first-.5f:first,rear=.40f*stance;
        // Open from a compact pair, not from the trailing end of a full
        // stride. If the first landing is late, set BOTH shoes a little
        // farther forward. The first support can then wait for that heel
        // and leave the floor without exceeding the normal rearward reach.
        const float offset=std::max(0.f,nextHeel+.02f-rear-.055f);
        // The free foot can stand open or nearly parallel. This is a
        // property of the initial print, NOT of the speed blend: keep it
        // through the whole wait, then unwind it on the way to first heel.
        if(!bearing)step.splay=splay;
        step.plant=stride*(offset+(bearing?.055f:-.035f+.054f*step.splay));
        const float wait=bearing?std::min(first-(1-stance),step.plant/stride+rear):first*.12f;
        if(elapsed<wait){
            const float rock=bearing?.88f:.76f;
            step.fore=step.plant-stride*float(elapsed);
            step.pitch=toe*(bearing?1.f:.34f)*ease((float(elapsed)/wait-rock)/(1-rock));
            if(!bearing)return step;
        }else{
            arc=first-wait;start=step.plant-stride*wait;t=(float(elapsed)-wait)/arc;
            if(!bearing){peel*=.34f;unloaded=t;}
        }
    }else if(cycle<stance){
        const float u=cycle/stance;
        step.pitch=-heel*(1-ease(u/.235f))+toe*ease((u-.58f)/.42f);
    }else t=(cycle-stance)/arc;
    if(t>=0){
        // World-space travel from print to print, less the root advance.
        // Keep endpoint velocity zero, but let the knee pass first: the
        // lower leg unfolds late rather than kicking straight out in front.
        // A quicker pickup on one side must not move either footprint.
        // Warp only the airborne arc, never the distance the root travelled.
        const float air=t*(1-t),phase=t+recovery*air*air;
        const float bell=phase*(1-phase);
        const float pass=ease(phase)+bell*bell*(1.28f-3.56f*phase);
        step.fore=start+(reach-start+stride*arc)*pass-stride*arc*t;
        step.hold=1-pass;
        step.splay*=step.hold;
        // Fold the heel out behind the knee, then bring the boot in
        // under the hip. Keep it tucked through the pass, not just at
        // take-off. The sole is still descending as the heel arrives:
        // easing the height to zero as early as the horizontal speed
        // made the last part of the swing skim along the ground.
        const float curl=window(phase,0,.20f,.29f,.66f);
        step.pitch=peel+force.roll*(.20f+.04f*force.jog)*curl-(heel+peel)*ease((phase-.28f)/.55f);
        const float drop=(1-phase)*ease((phase-.36f)/.40f);
        step.lift=force.roll*((.049f+.024f*force.jog)*window(phase,0,.30f,.40f,.87f)
                              +(.086f+.054f*force.jog)*drop);
        step.gather=force.roll*((.015f+.012f*force.jog)*window(phase,.05f,.44f,.56f,.96f)
                                -(.010f+.015f*force.jog)*curl);
    }
    // Arrest on the last struck sole. Its partner can still be on tiptoe
    // in double support: lift, collect under the hip and settle flat. Keep
    // both ends continuous on a reversal of the speed blend during launch.
    if(force.collect>0&&unloaded>0){
        const float close=force.collect*window(unloaded,0,.21f,.72f,1);
        step.fore+=(stride*.115f*(unloaded-.5f)-step.fore)*close;
        step.hold*=1-close;
        step.gather*=1-close;
        step.splay+=(splay-step.splay)*close;
        step.pitch*=1-close;
        step.lift+=force.roll*.095f*close*(1-close);
    }
    return step;
}
// A fractional member-loss frame retains only presentation inputs. Sampling
// it must not create another simulated Unit or infer cues from surviving members.
struct SoldierCues {
    Kind kind;
    Id actor;
    int weapon,radio;
    float mud,firedAt,reloadAt,throwAt;
    explicit SoldierCues(Kind k,Id id,int equipment,int receiver,float dirt,float fire,float reload,float toss)
        :kind(k),actor(id),weapon(equipment),radio(receiver),mud(dirt),firedAt(fire),reloadAt(reload),throwAt(toss){}
    SoldierCues(const Unit& u,int slot):SoldierCues(u.kind,u.id,u.weapon,u.radio,u.mud,u.firedAt,u.reloadAt,slot==0?u.throwAt:-100.f){}
};
struct Gesture {
    float kick,reload,toss,draw,release,gather;
};
Gesture gesture(const SoldierCues& u,float now) {
    float reload=now-u.reloadAt,toss=now-u.throwAt;
    return {kick(now-u.firedAt,.16f),window(reload,0,.33f,1.17f,1.60f),
            window(toss,0,.22f,.67f,.90f),window(toss,.02f,.36f,.39f,.51f),
            window(toss,.38f,.50f,.53f,.87f),window(reload,.24f,.64f,.76f,1.29f)};
}
V3 pitched(V3 v,float c,float s){return {v.x,v.y*c-v.z*s,v.y*s+v.z*c};}
// The separate original-atlas audition has no roster assets. Keep its original
// geometry and sample the same member travel/cover inputs as the fitted actors.
void soldier(const Frame&,const Paint&,const SoldierCues&,int,float,float,bool,float,float,float,const World* world=nullptr,float transfer=0,const SolePlant* soles=nullptr);
void originalSoldier(const Frame& f,const Paint& p,const SoldierCues& u,int i,float now,float seed,bool support,
                     float travel,float moving,float cover) {
    // Individual strides change cadence without changing the speed of the
    // planted sole. The loaded figure spends more of the cycle in support.
    constexpr float strides[]={.46f,.429f,.478f,.446f,.491f};
    float stride=strides[i]*(support && !i?.86f:1.f),stance=support && !i?.64f:.56f;
    float cycle=travel/stride+seed,angle=cycle*2*Pi;
    float sway=spring(moving,angle),bounce=spring(moving,angle-Pi*.18f);
    float low=std::max(cover,(support && !i?.49f:i==3?.35f:0.f)*(1-moving));
    Gesture g=gesture(u,now);
    float rest=(1.f-moving)*(1.f-.78f*std::max({g.kick,g.reload,g.toss}));
    float rhythm=now*(1.22f+.061f*i)+seed*8.f;
    float breath=spring(rest,rhythm*1.46f),weight=spring(rest,rhythm*.66f+.4f);
    float glance=spring(rest,rhythm*.52f-.82f);
    float chestTurn=-.24f*sway+.13f*weight+.44f*g.draw-.29f*g.release+.15f*g.reload;
    float hip=.348f-.140f*low+.014f*bounce*bounce+.006f*breath;
    float lateral=.021f*sway+.019f*weight;
    auto pelvis=f.at({lateral,hip,-.034f*low},.115f*sway-.068f*weight);
    pelvis.put(S::Pack,{0,.009f,0},{.145f,.090f,.111f},p.l.cloth,F::Cloth);
    const auto force=stepForce(moving,0);
    for(int side:{-1,1}){
        auto foot=footfall(travel/stride,seed+(side<0?.5f:0),force,stride,stance);
        float fore=foot.fore+side*.047f*low,x=side*(.047f+.019f*low);
        float sole=.029f+foot.lift+.042f*std::abs(std::sin(foot.pitch));
        V3 ankle{x,sole+.031f,fore-.023f},socket=pelvis.world({side*.044f,.002f,0})-f.p;
        socket={f.c*socket.x-f.s*socket.z,socket.y,f.s*socket.x+f.c*socket.z};
        V3 knee=bendJoint(socket,ankle,{side*.17f,0,1},.158f);
        f.put(S::Boot,{x,sole,fore+.005f},{.069f,.059f,.131f},p.boot,F::Rubber,0,foot.pitch);
        f.link(S::Trouser,ankle,knee,.067f,.071f,p.trouser,F::Cloth);
        f.link(S::Trouser,knee,socket,.085f,.089f,p.trouser,F::Cloth);
        f.put(S::Knee,knee+V3{0,0,.022f},{.060f,.065f,.043f},p.l.shadow,F::Cloth,0,.12f+low*.26f);
    }
    auto body=f.at({lateral*.86f,hip+.007f*breath,-.064f*low-.025f*g.kick},chestTurn);
    float lean=.10f+.33f*low+.10f*moving+.035f*breath+.030f*bounce-.14f*g.kick+.16f*g.release;
    float c=std::cos(lean),s=std::sin(lean);
    auto pt=[&](V3 q){return pitched(q,c,s);};
    auto wear=[&](S sh,V3 q,V3 size,Ink color,F finish,float pitch=0.f){body.put(sh,pt(q),size,color,finish,0,lean+pitch);};
    wear(S::Body,{0,.109f,0},{.184f,.235f,.122f},p.l.cloth,F::Cloth);
    wear(S::Jerkin,{0,.121f,.037f},{.170f,.168f,.096f},p.l.shadow,F::Cloth);
    constexpr V3 packs[]={{.147f,.169f,.093f},{.111f,.202f,.091f},{.168f,.138f,.117f},{.119f,.151f,.131f}};
    wear(S::Pack,{.004f,.139f,-.078f},packs[p.index],p.l.panel,F::Cloth,-.09f);
    if(p.index==2)wear(S::Bedroll,{-.004f,.204f,-.117f},{.193f,.070f,.077f},p.l.cloth,F::Cloth);
    else if(p.index==3)wear(S::Jerkin,{0,.187f,-.017f},{.197f,.118f,.154f},p.l.panel,F::Cloth,-.14f);
    for(int side:{-1,1})wear(S::Pack,{side*.044f,.070f,.076f},{.065f,.064f,.044f},p.l.paint,F::Cloth,.12f);
    V3 neck=pt({.007f,.218f,.004f});
    auto head=body.at(neck,-chestTurn*.66f+.46f*glance);
    head.put(S::Head,{0,.033f,.012f},{.092f,.117f,.100f},i%2?0x98785f:0xb4967b,F::Skin,0,.10f*low);
    constexpr S hats[]={S::Helmet,S::HelmetB,S::HelmetC,S::HelmetD};
    head.put(hats[p.index],{0,.073f,.008f},{.126f,.083f,.138f},p.l.paint,F::Cloth,0,.07f*low);
    head.put(S::Visor,{0,.049f,.055f},{.096f,.029f,.039f},glass,F::Glass);
    // All carried components and both grip positions share one shoulder frame.
    // During a throw only the lead actor releases the right grip.
    float pitch=.10f*moving-.055f*bounce+.040f*breath+.65f*g.reload+.82f*g.toss-.27f*g.kick;
    float pc=std::cos(pitch),ps=std::sin(pitch);
    V3 grip=pt({.081f,.165f-.015f*g.reload,.103f-.052f*g.kick-.037f*g.reload});
    auto atGrip=[&](V3 q){return grip+pitched(q,pc,ps);};
    for(int side:{-1,1}){
        V3 shoulder=pt({side*.082f,.189f,.002f});
        V3 wrist=atGrip(side<0?V3{-.023f,-.014f,.090f}:V3{.002f,-.023f,-.024f});
        if(side<0)wrist=mixPose(wrist,pt({-.025f,.062f,.101f}),g.gather);
        else {
            wrist=mixPose(wrist,pt({.150f,.218f,.034f}),g.toss);
            wrist=mixPose(wrist,pt({.139f,.305f,-.091f}),g.draw);
            wrist=mixPose(wrist,pt({.103f,.257f,.187f}),g.release);
        }
        V3 elbow=bendJoint(shoulder,wrist,{side*.72f,-.78f,-.42f},side<0?.132f:.102f);
        body.link(S::Sleeve,elbow,shoulder,.071f,.075f,p.l.cloth,F::Cloth);
        body.link(S::Sleeve,wrist,elbow,.055f,.055f,p.l.cloth,F::Cloth);
        body.put(S::Glove,wrist,{.048f,.045f,.060f},0x4e4d41,F::Cloth,0,pitch);
        if(side>0){
            body.put(S::SleevePatch,(shoulder+elbow)*.5f+V3{.022f,.011f,0},{.048f,.052f,.064f},p.mark,F::Marking,0,.08f,-.17f);
            if(now>=u.throwAt && now<u.throwAt+.50f)
                body.put(S::Pod,wrist+V3{.001f,.022f,.015f},{.045f,.052f,.043f},p.l.panel,F::Paint);
        }
    }
    auto prop=[&](S sh,V3 q,V3 size,Ink ink,F finish,float tilt=0.f){body.put(sh,atGrip(q),size,ink,finish,0,pitch+tilt);};
    if(support && i==0) {
        prop(S::Tube,{.012f,.034f,.025f},{.100f,.100f,.384f},p.l.shadow,F::Paint);
        prop(S::Bell,{.012f,.034f,.194f},{.103f,.103f,.064f},gunmetal,F::Metal);
        if(u.weapon){prop(S::Pod,{.014f,.049f,-.042f},{.124f,.125f,.261f},p.l.panel,F::Paint);prop(S::Bell,{.012f,.034f,.236f},{.128f,.128f,.100f},p.l.shadow,F::Paint);}
    }else{
        prop(S::Stow,{0,0,.018f},{.044f,.052f,.142f},gunmetal,F::Metal);
        prop(S::Plate,{0,-.007f,-.089f},{.042f,.050f,.091f},p.l.shadow,F::Rubber,-.09f);
        prop(S::Tube,{0,.010f,.136f},{.024f,.023f,.130f},gunmetal,F::Metal);
        prop(S::Stow,{0,-.042f,.035f},{.033f,.060f,.041f},recess,F::Metal,-.21f);
        if(u.weapon){prop(S::Pod,{0,.042f,.044f},{.045f,.038f,.083f},steel,F::Metal);prop(S::Tube,{0,.010f,.184f},{.044f,.043f,.157f},p.l.shadow,F::Metal);prop(S::Stow,{.017f,-.039f,.064f},{.065f,.068f,.073f},p.l.panel,F::Cloth);}
    }
    if(u.radio && (i==0 || i==2)) {
        wear(S::Pack,{-.008f,.138f,-.111f},{.157f,.202f,.087f},p.l.shadow,F::Cloth);
        wear(S::Plate,{-.023f,.230f,-.113f},{.112f,.034f,.082f},p.l.panel,F::Paint);
        body.link(S::Mast,pt({-.061f,.223f,-.114f}),pt({-.081f,.459f,-.145f}),.016f,.017f,gunmetal,F::Metal);
    }
}
