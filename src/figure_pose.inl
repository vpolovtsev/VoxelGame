// Fitted exterior garments remain in the author's neutral coordinates. Each
// transform carries one unique piece; boots are solved from the ground up.
namespace figure {
using J=RosterJoint;
enum Bone { Pelvis,Chest,Head,Carry,Upper,Fore=Upper+2,Hand=Fore+2,Hip=Hand+2,Knee=Hip+2,Ankle=Knee+2,Count=Ankle+2 };
int index(const RosterMount& m){
    const int side=m.side>0;
    switch(m.joint){
    case J::Pelvis:return Pelvis;case J::Spine:return Chest;case J::Head:return Head;case J::Gear:return Carry;
    case J::UpperArm:return Upper+side;case J::Forearm:return Fore+side;case J::Hand:return Hand+side;
    case J::Thigh:return Hip+side;case J::Shin:return Knee+side;case J::Foot:return Ankle+side;
    default:return Chest;
    }
}
struct Bones {
    const RosterMount* m[Count]{};
    RigidPose pose[Count]{};
    explicit Bones(const RosterRig& rig){for(const auto& p:rig.mounts)m[index(p)]=&p;}
    V3 at(int j)const{return m[j]->pivot;}
};
RigidPose aligned(RigidPose r,V3 rest,V3 current){r.t=current-r.dir(rest);return r;}
RigidPose tilt(float pitch){return RigidPose::hinge({}, {1,0,0},pitch);}
RigidPose turn(float yaw){return RigidPose::hinge({}, {0,1,0},yaw);}
RigidPose bank(float roll){return RigidPose::hinge({}, {0,0,1},roll);}
// Shortest-arc rotation leaves the fabric's twist about its bone undisturbed.
RigidPose axisTo(V3 src,V3 dst){
    // Normalise the dot and cross together: one length product for
    // both vectors, including the two arcs of every bent limb.
    const float scale=1.f/std::sqrt(dot(src,src)*dot(dst,dst));
    const V3 v=cross(src,dst)*scale;
    const float c=std::clamp(dot(src,dst)*scale,-1.f,1.f);
    if(c<-.9999f){
        const V3 a=norm(src);
        return RigidPose::hinge({},norm(cross(a,std::abs(a.z)<.8f?V3{0,0,1}:V3{1,0,0})),Pi);
    }
    float h=1.f/(1.f+c);
    auto spin=[&](V3 u){V3 q=cross(v,u);return u+q+cross(v,q)*h;};
    return {spin({1,0,0}),spin({0,1,0}),spin({0,0,1})};
}
V3 chain(Bones& b,int a,int middle,int end,V3 start,V3 goal,V3 pole,const RigidPose* frame=nullptr){
    const V3 first=b.at(middle)-b.at(a),second=b.at(end)-b.at(middle),line=goal-start;
    const float l=len(first),r=len(second),length=len(line);
    const float d=std::clamp(length,std::abs(l-r)+.0001f,l+r-.0001f);
    const V3 dir=length>.00001f?line*(1.f/length):V3{0,-1,0};
    float along=(d*d+l*l-r*r)/(2*d);
    V3 bend=norm(pole-dir*dot(pole,dir));
    V3 hinge=start+dir*along+bend*std::sqrt(std::max(0.f,l*l-along*along));
    goal=start+dir*d;
    // A sleeve's neutral twist belongs to the shirt. Starting the shortest
    // arc in world axes would roll the armhole away on a torso turn.
    auto rotate=[&](V3 from,V3 to){
        return frame?axisTo(frame->dir(from),to).then(*frame):axisTo(from,to);
    };
    b.pose[a]=aligned(rotate(first,hinge-start),b.at(a),start);
    b.pose[middle]=aligned(rotate(second,goal-hinge),b.at(middle),hinge);
    return goal;
}
constexpr Ink neutral=0x8c8c8c;
enum Dye : Ink { Jacket, Trousers, Boots, Portrait, Pack, Whole, Plain, DyeCount };
using Uniform=std::array<Ink,DyeCount>;
Uniform colors(const Livery& l,uint32_t wearer,float mud){
    // Dye lots, sun-faded jackets, and different levels of wear on the
    // lower half. The imported chart supplies the pattern and seams.
    constexpr Ink cloth[]={0x71756c,0x9d9584,0x908e85,0xaba58f,0x82857c,0x686d64,0x878e87,neutral};
    // The helmet, straps and face share one chart and one rigid head.
    constexpr Ink portrait[]={0x91877d,0x95918d,0x807b73,0x928881,0x908579,0x8f8581,0x817c76,neutral};
    // Keep a stable cover, stubble and lens coating through a handover.
    // Low two bits cycle through four covers before a fifth member repeats.
    const Ink style=0x80u|(wearer&3u)|((wearer>>17)&0x3cu)|((wearer<<4)&0x40u);
    const Ink face=portrait[(wearer>>8)&7]|(style<<24);
    const Ink coat=cloth[(wearer>>12)&7],trouser=cloth[(wearer>>15)&7];
    const Ink dust=blend(trouser,0xcb975e,sat(mud)),webbing=blend(cloth[(wearer>>4)&7],l.shadow,.31f);
    // The distant resting skin batches all the garments into one draw.
    const Ink whole=blend(blend(coat,webbing,.26f),blend(trouser,dust,.55f),.41f);
    return {coat,trouser,dust,face,webbing,whole,neutral};
}
void fitHead(Part& head){
    // Different cap fits; retain the neck pivot, vertical clearance and
    // chart proportions. The shadow caster uses these same dimensions.
    constexpr V2 fit[]={{.97f,1.01f},{1.05f,1.03f},{.99f,.98f},{1.02f,1.01f}};
    const auto size=fit[(head.color>>24)&3];
    head.half.x*=size.x;head.half.z*=size.z;
}
void outfit(const Frame& f,const Paint& p,const RosterRig& rig,const Bones& b,const RigidPose& pack,
            const Uniform& dye,bool carried,bool fallen,float lash=0){
    for(const auto& m:rig.mounts){
        if(m.joint==J::Gear&&!carried)continue;
        F finish=m.joint==J::Foot?F::Rubber:m.joint==J::Gear?F::Metal:F::Cloth;
        // Both shirt and scanned bag bind to Spine in FGR2. Only the bag
        // lies wholly behind that socket; the garment encloses the spine.
        if(m.joint==J::Spine&&m.center.z+.5f*m.size.z<m.pivot.z){
            // Fill out the scan down to the belt and out behind the vest.
            // Keep its top and inner face seated on the two shoulder tapes.
            const V3 fill{.008f,.018f,.022f};
            const V3 centre=m.center-V3{0,.5f*fill.y,.5f*fill.z};
            pack.put(f,m.mesh,centre,m.size+fill,dye[Pack],finish);
            if(p.index>=2){
                // Let the ends of the rolled cloth settle after the bag.
                // The two strap channels follow the roll, not the torso.
                const V3 flap=m.center+V3{0,.5f*m.size.y-.014f,-.42f*m.size.z};
                const auto binding=pack.then(RigidPose::hinge(flap,{0,0,1},lash));
                const V3 size=p.index==2?V3{.159f,.042f,.051f}:V3{.137f,.045f,.063f};
                binding.put(f,uint16_t(S::Bedroll),flap,size,p.l.cloth,F::Cloth);
            }
        }else{
            const Ink tint=dye[m.joint==J::Foot||m.joint==J::Shin?Boots:m.joint==J::Gear?Plain:
                               m.joint==J::Head?Portrait:m.joint==J::Thigh||m.joint==J::Pelvis?Trousers:Jacket];
            b.pose[index(m)].put(f,m.mesh,m.center,m.size,tint,finish);
            if(!fallen&&m.joint==J::Head)fitHead(f.out.back());
        }
    }
    if(!fallen){
        // Fitted to the outer sleeve's slope, not a coloured lump hovering off
        // the arm. The measured rest surface and its facing travel together.
        const V3 label=mixPose(b.at(Upper+1),b.at(Fore+1),.33f)+V3{.0085f,.0098f,.0027f};
        const V3 x{.511f,.443f,.7367f},z=norm(cross(x,b.at(Fore+1)-b.at(Upper+1)));
        RigidPose cloth{z,x,cross(z,x),label}; // stamp face is local +Y
        b.pose[Upper+1].then(cloth).put(f,uint16_t(S::SleevePatch),{},{.032f,.0038f,.030f},p.mark,F::Marking);
    }
}
struct Contact {V3 ankle; RigidPose orientation; float level,turnLag=0;};
// Increasing heel-to-toe slopes make the first non-descending edge
// the support transition for this pitch.
const RosterSole::Point& contactEdge(const std::vector<RosterSole::Point>& sole,const RigidPose& r){
    size_t i=0;
    while(i+1<sole.size()&&(sole[i+1].y-sole[i].y)*r.y.y+(sole[i+1].z-sole[i].z)*r.z.y<0)++i;
    return sole[i];
}
float ankleX(const RosterMount& m,const Foot& step){return m.pivot.x+m.side*.041f*step.splay;}
Contact foot(const Frame& f,const World* w,const Bones& b,int k,const Foot& step){
    const auto& m=*b.m[Ankle+k];
    const V3 centre=m.center-m.pivot;
    gait::Roll roll;
    if(step.pitch){
        // Roll around the indexed leather, not the empty corners of its box.
        const auto r=tilt(step.pitch);
        const auto& edge=contactEdge(m.sole->hull,r);
        const V3 rolled=r.dir({0,centre.y+edge.y,centre.z+edge.z});
        roll={r.y.y,r.y.z,centre.y+m.sole->bottom-rolled.y,centre.z+edge.run-rolled.z};
    }
    const V3 shift{ankleX(m,step)-m.pivot.x-m.side*step.gather,step.lift,step.fore};
    const gait::Shoe shoe{m.pivot,m.center,m.size*.5f,m.sole->bottom};
    const auto fit=gait::constrainedStrike(w,f.p,{f.s,f.c},shoe,shift,m.side*step.splay,roll);
    return {fit.ankle,{fit.x,fit.y,fit.z},fit.level};
}
Contact plantedFoot(const Frame& f,const World* w,const Bones& b,int k,const Foot& step,float travel,const SolePlant* soles){
    if(!soles||soles[k].travel<0||!step.hold)return foot(f,w,b,k,step);
    const auto& plant=soles[k];const V2 delta=plant.root-xz(f.p);
    float angle=plant.yaw-f.yaw;if(std::abs(angle)>Pi)angle=std::remainder(angle,2*Pi);
    if(!angle&&!delta.x&&!delta.z&&travel==plant.travel)return foot(f,w,b,k,step);
    const auto& m=*b.m[Ankle+k];
    const float s=angle?std::sin(angle):0,c=angle?std::cos(angle):1;
    const V2 p{ankleX(m,step),m.pivot.z+step.plant};
    // Separate the strike root from the boot's offset about that root.
    // The same interpolation transports the clipping frame during swing;
    // in stance its origin and heading remain exactly the ones at strike.
    const V2 root{f.c*delta.x-f.s*delta.z,f.s*delta.x+f.c*delta.z};
    const V2 offset{(c-1)*p.x+s*p.z,-s*p.x+(c-1)*p.z+(travel-plant.travel)};
    const V2 normal{p.x-m.side*step.gather,m.pivot.z+step.fore};
    // Travel can cut across a planted boot before the heading catches up.
    // Follow that arc even when a shortened plant has to release early:
    // the reach correction is for the knee, not a cue to snap the head back.
    const float steering=step.hold*std::clamp(-s-3.6f*root.x,-1.f,1.f);
    auto place=[&](float hold){
        const V2 target=normal+offset*hold;
        const float twist=angle*hold;
        const float sn=twist==angle?s:twist?std::sin(twist):0,cs=twist==angle?c:twist?std::cos(twist):1;
        Foot posed=step;
        if(hold==1){posed.fore=step.plant;posed.gather=0;}
        else{posed.gather=(p.x-cs*target.x+sn*target.z)*m.side;posed.fore=sn*target.x+cs*target.z-m.pivot.z;}
        Frame oriented=f;
        const V2 station=hold==1?plant.root:xz(f.p)+delta*hold;
        oriented.p={station.x,w?figureSupportHeight(*w,station):f.p.y,station.z};
        oriented.c=f.c*cs-f.s*sn;oriented.s=f.s*cs+f.c*sn;oriented.yaw+=twist;
        auto at=foot(oriented,w,b,k,posed);
        if(twist){
            const RigidPose rot{{cs,0,-sn},{0,1,0},{sn,0,cs}};
            at.ankle=rot.dir(at.ankle);at.orientation=rot.then(at.orientation);
        }
        at.turnLag=steering;
        at.level+=oriented.p.y-f.p.y;
        at.ankle=at.ankle+V3{root.x*hold,oriented.p.y-f.p.y,root.z*hold};
        return at;
    };
    const auto planted=place(step.hold);
    // A wall or riser may have stopped the actual toe well short of the
    // nominal print. Release by the fitted ankle, then solve on the NEW
    // ground rather than dragging a boot through the lip or lifting it.
    const V2 reach=xz(planted.ankle-b.at(Hip+k));
    const float release=std::max({ease((dot(reach,reach)-.232f*.232f)/(.261f*.261f-.232f*.232f)),
                                  ease((std::abs(angle)-2.10f)/.94f),ease((std::abs(planted.level)-.17f)/.06f)});
    if(!release)return planted;
    const auto adjusted=place(step.hold*(1-release));
    const V2 remaining=xz(adjusted.ankle-b.at(Hip+k));
    if(release<1&&(dot(remaining,remaining)>.261f*.261f||std::abs(adjusted.level)>.23f))return place(0);
    return adjusted;
}
// A wearer keeps an individual bearing through formation changes. The
// open angle belongs to the relaxed foot; watch and chin describe the
// neutral eye line, not the direction in which the feet must travel.
struct Carriage {
    float shoulder,lean,across,down;
    float open,watch,chin;
};
constexpr Carriage walkers[]={
    { .10f,-.050f,.54f,.18f, .21f, .04f,-.035f},
    {-.13f,-.020f,.28f,.38f, .45f,-.58f, .035f},
    { .17f, .065f,.85f,.21f, .12f, .55f,-.092f},
    {-.08f, .035f,.66f,.52f, .53f,-.26f, .140f},
    { .06f,-.035f,.47f,.28f, .32f, .32f, .058f}
};
constexpr Carriage burdened{.16f,.04f,.19f,.07f, .38f,.16f,.065f};

// An excursion, a small correction before looking back, then a shorter
// look the other way. The shoulders only follow the sustained looks.
struct Attention {float eyes,torso,chin;};
Attention attention(float phase,float side){
    const float t=phase-std::floor(phase);
    const float away=window(t,.025f,.070f,.260f,.330f);
    const float back=window(t,.630f,.669f,.738f,.805f);
    const float settle=window(t,.088f,.121f,.184f,.235f);
    return {side*(away-.17f*settle-.69f*back),
            side*(window(t,.060f,.160f,.296f,.405f)-.42f*window(t,.67f,.735f,.785f,.86f)),
            window(t,.385f,.441f,.49f,.59f)-.36f*away+.23f*back};
}
struct RestMotion {float breath,weight,adjust;};
RestMotion atRest(float now,uint32_t wearer,float amount){
    if(!amount)return {};
    auto phase=[](float x){return x-std::floor(x);};
    // Stagger the breathing and the much longer stand on one hip.
    // The shrug comes just as weight crosses, not on every inhalation.
    const float lung=phase(now*(.255f+.005f*(wearer&15))+(wearer>>24)*(1.f/256));
    const float shift=phase(now*(.080f+.003f*((wearer>>8)&15))+((wearer>>12)&255)*(1.f/256));
    const float side=(wearer&64)?-amount:amount;
    return {amount*(2*window(lung,0,.38f,.435f,.97f)-1),
            side*(window(shift,.02f,.16f,.37f,.53f)-.86f*window(shift,.56f,.69f,.85f,1)),
            amount*window(shift,.405f,.461f,.494f,.595f)};
}

// A loose arm swings from the shoulder, not from the hand. The elbow
// leads on the way back; the forearm folds higher at a jog. Return the
// palm point and bend plane for the same sleeve solve as the held arm.
void looseArm(const Bones& b,V3 shoulder,float pump,float follow,float jog,float corner,float weight,
              float adjust,float strap,float freeHand,V3& grip,V3& palm,V3& pole){
    const float upper=-.15f-.21f*jog+(.56f+.21f*jog)*pump+.10f*weight-.15f*adjust;
    const float lower=.29f+.76f*jog+(.60f+.12f*jog)*follow+.06f*weight+.46f*adjust;
    // The elbow clears the side seam. The wrist cuts back in front of
    // the ribs, then drops outside the thigh on the return. Keep both
    // segments at their authored lengths throughout this transverse arc.
    const float reach=std::max(0.f,follow);
    const float elbowX=-.28f-.10f*jog+.11f*reach-.10f*corner;
    const float wristX=-.08f+(.33f+.24f*jog)*reach-.08f*corner;
    const float arm=std::sqrt(1-elbowX*elbowX),fore=std::sqrt(1-wristX*wristX);
    const V3 sleeve{elbowX,-arm*std::cos(upper),arm*std::sin(upper)};
    const V3 cuff{wristX,-fore*std::cos(lower),fore*std::sin(lower)};
    const V3 wrist=shoulder+sleeve*len(b.at(Fore)-b.at(Upper))+cuff*len(b.at(Hand)-b.at(Fore));
    V3 fingers=cuff*.027f+V3{-.003f+.005f*reach,-.003f+.004f*(pump-follow),0};
    V3 target=wrist+fingers,bend=sleeve-cuff;
    if(strap){
        // A thumb tucked against the front shoulder tape. Clear the
        // pockets in an arc as the hand drops into its walking swing.
        const auto& chest=b.pose[Chest];
        const float arc=strap*(1-strap);
        target=mixPose(target,chest.point(b.at(Chest)+V3{-.052f,.144f+.016f*adjust,.062f}),strap)
               +chest.dir({-.083f*arc,0,.21f*arc});
        fingers=mixPose(fingers,chest.dir({.011f,.020f,.010f}),strap)+chest.z*(.055f*arc);
        bend=mixPose(bend,chest.dir({-.55f,-.92f,-.36f}),strap);
    }
    grip=mixPose(grip,target,freeHand);
    grip.z+=.18f*freeHand*(1-freeHand);
    palm=mixPose(palm,fingers,freeHand);
    pole=mixPose(pole,bend,freeHand);
}

// When free, the glove inherits twist from the forearm, not the object
// in the OTHER hand. During a handover both frames agree on the finger
// direction; interpolate just the remaining twist around that axis.
RigidPose gloveFrame(const RigidPose& carry,const RigidPose& sleeve,V3 rest,V3 local,V3 palm,float free){
    if(!free)return carry.then(axisTo(rest,local));
    const auto loose=axisTo(sleeve.dir(rest),palm).then(sleeve);
    if(free==1)return loose;
    const auto held=axisTo(carry.dir(local),palm).then(carry).then(axisTo(rest,local));
    const V3 across{-rest.y,rest.x,0},a=held.dir(across),b=loose.dir(across),axis=norm(palm);
    const float twist=std::atan2(dot(axis,cross(a,b)),dot(a,b));
    return RigidPose::hinge({},axis,free*twist).then(held);
}

// Round off the approach to the tighter of two height limits. This
// also smooths the change of limiting leg during double support.
float lowerLimit(float a,float b,float band){
    const float overlap=std::max(0.f,band-std::abs(a-b));
    return std::min(a,b)-overlap*overlap/(4*band);
}

void live(const Frame& f,const Paint& p,const RosterRig& rig,const SoldierCues& u,int i,float now,float seed,bool support,
          float travel,float moving,float cover,const World* world,float transfer,const SolePlant* soles){
    Bones b(rig);const bool loaded=support&&i==0;
    const uint32_t wearer=cueSeed(u.actor,i+1);
    const auto& habit=loaded?burdened:walkers[i];
    // Rate of recovery and shoulder lag vary independently of stride
    // length. Neither changes a heel time or the cadence of the marks.
    const float rebound=((wearer>>16)&15)*(1.f/15);
    const float lag=((wearer>>4)&15)*(1.f/15);
    const bool oneHand=!loaded&&(i==4||i==1);
    // Positive favours the carrying shoulder. A different recovery on
    // the two sides leaves the authored stride and strike order intact.
    const float preference=((wearer>>20)&15)*(2.f/15)-1;
    const float bias=loaded?.72f:oneHand?.70f+.24f*preference:.75f*preference;
    const float stride=gait::stride(i,loaded),stance=gait::stance(loaded);
    const double elapsed=double(travel)/stride,cycle=elapsed+seed;
    const float beat=float(2*cycle-std::floor(2*cycle));
    const float bearing=cycle-std::floor(cycle)<.5?1.f:-1.f;
    const float launch=ease(transfer),brake=ease(-transfer);
    const auto force=stepForce(moving,brake);
    const float jog=force.jog*(loaded?.68f:1.f);
    // One continuous orbit for both sides, with the support change and
    // landing impulse still registered to the actual heel events. The
    // belt crosses first; the hanging load is still going the other way.
    const float heel=moving?std::cos(Pi*beat):0,pass=moving?std::sin(Pi*beat):0;
    const float drive=moving*bearing*heel,crossing=moving*bearing*pass;
    const float sway=.98f*crossing+.16f*drive;
    const float trail=.84f*crossing-.53f*drive;
    const float pressure=bearing*(2*ease(beat/(2*stance-.90f))-1);
    // Catch the load longer on the laden side. The belt, shoulders and
    // suspended fabric reach the bottom of the step in that order.
    const float effort=bias*bearing;
    const float catchAt=(loaded?.22f:.18f)+.035f*effort;
    const float accept=moving*(1+.22f*effort)*window(beat,0,catchAt,catchAt+.046f,.57f+.05f*effort);
    const float rise=moving*window(beat,.26f,.61f+.04f*effort,.68f,1);
    const float delayed=moving*window(beat,.08f+.06f*lag,.34f+.09f*lag+.04f*effort,.49f,.86f+.09f*lag);
    const Gesture g=gesture(u,now);
    const float still=1-force.roll;
    const float quiet=still*(1-.78f*std::max(g.reload,g.toss));
    const auto rest=atRest(now,wearer,quiet);
    const float breath=rest.breath;
    const float low=std::max(cover,(loaded?.42f:(i==3?.25f:0.f))*(1-moving));
    // The interpolated root may be halfway up a riser, or standing
    // above a freshly removed tread. Fit in the actual live tier.
    Frame floorFrame=f;
    if(world)floorFrame.p.y=figureSupportHeight(*world,xz(f.p));
    const float tier=floorFrame.p.y-f.p.y;
    Contact feet[2];
    for(int k=0;k<2;++k){
        const float sideLoad=k?bias:-bias;
        const float recovery=.32f*(rebound-.5f)-.39f*sideLoad+.48f*launch-.17f*brake;
        auto step=footfall(elapsed,seed+(k==0?.5:0),force,stride,stance,habit.open,recovery);
        // Less room to fold the shin under a lowered seat. The two
        // heels sweep different arcs without changing either print.
        step.lift*=(loaded?.74f:1.f)*(1-.50f*low)*(1-.14f*sideLoad+.10f*launch-.16f*brake);
        step.gather*=1-.20f*sideLoad;
        feet[k]=plantedFoot(floorFrame,world,b,k,step,travel,soles);
        feet[k].ankle.y+=tier;feet[k].level+=tier;
    }
    // Resolve the lead from the two *placed* ankles. A shortened step
    // beside a wall shouldn't twist the belt like a full unobstructed one.
    const float spread=std::clamp(2*(feet[1].ankle.z-feet[0].ankle.z)/stride,-1.f,1.f);
    const float lead=moving*spread;
    const float corner=std::clamp(.65f*moving*(feet[0].turnLag+feet[1].turnLag),-1.f,1.f);
    const float bend=std::abs(corner);
    const float split=feet[1].level-feet[0].level;
    const float level=feet[0].level+.5f*split*(1+moving*pressure);
    const float climb=std::clamp(lead*split*2.8f,-.10f,.12f);
    const V3 hips=b.at(Pelvis);
    // At rest, one leg bears the load while its partner bends. A weight
    // shift can change sides without dragging either foot or its shadow.
    const float stand=(1-moving)*bearing*(2*ease(beat/.24f)-1);
    const float weight=stand*(1-.77f*std::abs(rest.weight))+.77f*rest.weight;
    // The belt begins to unwind while the front foot is still forward.
    // On a bend it trails the shoulders rather than leading the turn.
    const float yaw=-.175f*lead-.045f*drive+.048f*crossing-.09f*corner-.094f*weight-
                    still*std::clamp(.52f*spread,-.18f,.18f)+.16f*quiet*habit.watch;
    const float lateral=(loaded?.025f:.021f)*sway+.030f*weight+.015f*corner-
        .006f*bias*moving+
        (1-moving)*std::clamp(.5f*(feet[0].ankle.x+feet[1].ankle.x),-.034f,.034f);
    // An interrupted step need not straddle the formation station.
    // Settle between the actual prints rather than dragging either one
    // underneath a stationary pelvis, especially on the first exchange.
    const float settle=(1-moving)*std::clamp(.5f*(feet[0].ankle.z+feet[1].ankle.z)-
                                              b.at(Ankle).z,-.057f,.057f);
    // Move the belt over the reaching heel *before* it lands, then
    // sink into that knee. Squared projections of the stride orbit
    // carry the load continuously through the change of bearing. Using
    // boot separation alone made the long leg pull the hips down and
    // bounce them back up just before the real weight transfer.
    const float reachAhead=.94f*heel-.34f*pass;
    const float compress=.96f*heel+(.24f+.08f*lag)*pass;
    const float wide=lead*spread;
    const float load=launch*(1.32f-.64f*moving);
    const float push=launch*(.68f+.64f*moving);
    // Keep the crown travelling level through the pass. A running
    // stride gets its clearance by folding the leg, not vaulting the hip.
    const float height=level-.017f-.108f*low+.002f*breath+still*(.007f+.008f*weight*weight)
        -.009f*moving-.011f*jog-.006f*wide-.023f*moving*compress*compress-(.004f+.0025f*rebound)*accept
        +.004f*rise-.023f*load-.028f*brake-.010f*bend;
    const float advance=settle-.037f*low+.005f*moving+.003f*wide+.014f*moving*reachAhead*reachAhead-.006f*accept
        -.017f*load+.026f*brake+.011f*weight*spread;
    // The free hip drops as the opposite knee accepts weight, then
    // recovers as that leg passes. On a step favour the loaded floor,
    // not the elevation of the ground midway between two separate shoes.
    const float bankHip=.082f*bearing*accept-.040f*rise*sway+.129f*weight+
                        std::clamp(split*1.8f,-.115f,.115f);
    auto pelvis=aligned(turn(yaw).then(bank(bankHip)),hips,hips+V3{lateral,height,advance});
    // The final lean can spend more reach on the horizontal plane than
    // the neutral hip used to choose the plant. Bring the belt back over
    // that foot before computing vertical room, never detach the cuff.
    float reach2[2],room[2];
    for(int k=0;k<2;++k){
        const float reach=len(b.at(Ankle+k)-b.at(Knee+k))+len(b.at(Knee+k)-b.at(Hip+k))-.004f-.003f*moving;
        reach2[k]=reach*reach;
        const V2 run=xz(pelvis.point(b.at(Hip+k))-feet[k].ankle);
        const float span=dot(run,run),allow=reach2[k]-.12f*.12f;
        if(span>allow){
            const float shift=1-std::sqrt(allow/span);
            pelvis.t.x-=shift*run.x;pelvis.t.z-=shift*run.z;
        }
    }
    for(int k=0;k<2;++k){
        const V3 hip=pelvis.point(b.at(Hip+k)),v=hip-feet[k].ankle;
        room[k]=feet[k].ankle.y+std::sqrt(std::max(.0001f,reach2[k]-v.x*v.x-v.z*v.z))-hip.y;
    }
    pelvis.t.y+=lowerLimit(0,lowerLimit(room[0],room[1],.015f-.009f*still),.024f-.014f*still);
    b.pose[Pelvis]=pelvis;
    for(int k=0;k<2;++k){
        // A planted boot keeps its heading through a turn. Let the knee
        // open part way toward that toe instead of snapping to root yaw.
        const V3 across=feet[k].orientation.x;
        const float side=k?1.f:-1.f;
        const float open=side*(.14f-.075f*force.roll+.12f*low+.13f*std::max(0.f,-side*weight));
        const V3 pole=pelvis.z*.34f+V3{-across.z,0,across.x}*.42f+V3{open,0,.24f};
        chain(b,Hip+k,Knee+k,Ankle+k,pelvis.point(b.at(Hip+k)),feet[k].ankle,pole);
        b.pose[Ankle+k]=aligned(feet[k].orientation,b.at(Ankle+k),feet[k].ankle);
    }
    const float relaxed=(1-std::max(g.reload,g.toss))*(1-low);
    const float freeHand=oneHand?relaxed:0;
    const float acting=moving*relaxed,habitWeight=relaxed*(.74f+.26f*moving);
    // Rest uses the displayed simulation time. Once under way the look
    // is distance-driven, including the shoulder follow-through. Blend
    // the two performances, not their clocks (which may be far apart).
    const float sideLook=habit.watch<0?1.f:-1.f;
    const float focus=((wearer>>8)&255)*(1.f/256);
    const Attention idle=quiet?attention(now*(.103f+.036f*lag)+focus,sideLook):Attention{};
    const Attention walk=acting?attention(travel*(.091f+.034f*rebound)+focus,sideLook):Attention{};
    const float watch=quiet*(habit.watch*(1-.85f*std::abs(idle.eyes))+.80f*idle.eyes);
    const float scan=acting*(1-.86f*bend);
    const float lookOut=scan*walk.eyes;
    const float follow=scan*walk.torso;
    // Elbow first, then wrist; shorten the arc to balance a stop or
    // cut across a turn. A blocked step also checks the swing.
    const float range=1-.22f*brake-.18f*bend;
    const float pump=range*(.36f*lead+.60f*drive+(.06f+.18f*lag)*crossing)+.13f*launch;
    const float followArm=range*(.18f*lead+.59f*drive+(.43f+.22f*lag)*crossing)+.14f*brake;
    const float stroke=range*(.42f*lead+.47f*drive+(.23f+.19f*lag)*crossing);
    // On a change of pace the belt brakes first. The chest checks
    // early, and the suspended weight catches up on the slower side
    // of the same input interval. Both vanish at either tick boundary.
    const float check=brake*(.66f+.81f*moving);
    const float overrun=brake*(1.39f-.78f*moving);
    const float chestYaw=(loaded?.125f:.185f+.063f*rebound)*stroke+habitWeight*habit.shoulder+
        .18f*follow+quiet*(.39f*habit.watch+.28f*idle.torso)+.27f*corner+.11f*rest.weight+
        .45f*g.draw-.34f*g.release+.14f*g.reload;
    const float lean=.087f+.27f*low+(loaded?.183f:.126f)*moving+(.064f+.077f*rebound)*jog+habitWeight*habit.lean
        +.137f*push-.080f*check+.021f*breath+.035f*delayed-.017f*rise+.72f*climb
        +.054f*rest.adjust-.13f*g.kick+.15f*g.release;
    const float shoulderSet=.049f*sway-.073f*bearing*accept-.092f*weight-.16f*corner
        +.59f*habitWeight*habit.shoulder-.058f*rest.adjust-.038f*bias*moving;
    auto chest=aligned(turn(chestYaw).then(tilt(lean)).then(bank(shoulderSet)),b.at(Chest),
        pelvis.point(b.at(Chest))+V3{0,0,-.010f*g.kick});
    b.pose[Chest]=chest;
    // Hinge on the shoulder tapes. The lower load trails a launch,
    // swings forward on braking and outwards through a corner. A full
    // bag damps side-to-side roll; the top bundle settles a beat later.
    const V3 harness=b.at(Chest)+V3{habit.shoulder*.13f,.173f,-.048f};
    const float pendulum=(loaded?.81f:1.f)*(.149f*trail-.065f*bearing*delayed);
    const auto bagR=bank(pendulum+.043f*weight-.125f*corner)
        .then(tilt(.112f*delayed-.054f*rise+.14f*push-.105f*overrun))
        .then(turn(-.073f*followArm-.084f*corner));
    const auto pack=chest.then(aligned(bagR,harness,harness));
    // Look into a turn before the shoulders come around. Suppress the
    // walking glance during a cut; don't let it pull the eyes back out.
    const float gaze=.085f*chestYaw+.53f*lookOut+watch-.022f*trail+.62f*corner;
    const float eyeLine=quiet*(habit.chin+.205f*idle.chin)+acting*(.112f*walk.chin+.40f*habit.chin);
    auto headR=turn(gaze)
        .then(tilt(.035f+.105f*low+.038f*launch+.073f*overrun-.058f*g.kick+.018f*rise
                   -.026f*delayed-.46f*climb+eyeLine-.015f*breath))
        .then(bank(-.026f*trail+.067f*watch-.045f*lookOut-.069f*corner+.029f*weight));
    b.pose[Head]=aligned(headR,b.at(Head),chest.point(b.at(Head)));
    // Carry the weight at the lower vest instead of levelling every prop
    // at shoulder height. Across-body yaw brings the stock past the outer
    // sleeve; the dominant glove and all fitted accessories share the grip.
    const float drape=relaxed*(.62f+.38f*moving);
    const float diagonal=habit.across,down=habit.down;
    // Hands and equipment share a cradle, but its inertia differs from
    // the pack. The low single grip swings from the carrying shoulder;
    // two forearms cushion the landing; the heavier load travels least.
    const float swing=followArm*relaxed;
    const float cushion=(delayed-.64f*rise+.62f*overrun)*relaxed;
    const float pitchSwing=loaded?.065f:.12f+.07f*freeHand;
    const float lift=down*drape+.49f*freeHand+.035f*breath
        +pitchSwing*swing+.10f*cushion+.62f*g.reload+.84f*g.toss-.24f*g.kick;
    auto cradle=turn(-diagonal*drape+.084f*trail-.10f*swing)
        .then(tilt(lift-.10f*(launch-brake))).then(bank(.12f*drape-.065f*sway+.075f*swing));
    auto carry=chest.then(aligned(cradle,b.at(Carry),b.at(Carry)+
        V3{.024f*drape+.005f*swing,-.026f*drape-.022f*freeHand-.009f*cushion-.012f*g.reload,
           .012f*drape-(loaded?.009f:.021f)*swing-.038f*g.kick-.030f*g.reload}));
    b.pose[Carry]=carry;
    for(int k=0;k<2;++k){int side=k?1:-1;V3 base=b.at(Upper+k);
        // A strap takes up against one shoulder while the opposite sleeve
        // swings forward. Keep the socket inside the fitted shoulder cap.
        const float shrug=(k?-.002f:.006f)*rest.adjust;
        V3 shoulder=chest.point(base+V3{0,side*(.008f*habitWeight*habit.shoulder-.008f*bearing*delayed)
            +.003f*breath-.003f*accept+shrug,-side*(.011f*pump+.007f*corner)});
        V3 grip=carry.point(b.at(Carry)+(k?V3{.002f,0,.001f}:V3{-.004f,.015f,.044f}));
        const V3 localPalm=k?V3{-.011f,-.013f,.015f}:V3{.011f,.011f,.020f};
        V3 palm=carry.dir(localPalm);
        V3 pole=chest.dir({side*((k?.80f:.66f)+.13f*cushion+.16f*rest.adjust),-.57f+.11f*delayed,
                           (k?-.46f:-.61f)-side*.17f*pump});
        if(!k){
            if(freeHand)looseArm(b,shoulder,pump,followArm,jog,corner,weight,rest.adjust,i==1?ease(1-moving):0,
                                 freeHand,grip,palm,pole);
            grip=mixPose(grip,chest.point(b.at(Chest)+V3{-.030f,.031f,.071f}),g.gather);
        }
        if(k){grip=mixPose(grip,chest.point(base+V3{.036f,.008f,.032f}),g.toss);
            grip=mixPose(grip,chest.point(base+V3{.033f,.067f,-.086f}),g.draw);
            grip=mixPose(grip,chest.point(base+V3{-.010f,.041f,.163f}),g.release);}
        V3 wrist=chain(b,Upper+k,Fore+k,Hand+k,shoulder,grip-palm,pole,&chest);
        const auto glove=gloveFrame(carry,b.pose[Fore+k],{side*.030f,-.017f,.016f},localPalm,palm,k?0:freeHand);
        b.pose[Hand+k]=aligned(glove,b.at(Hand+k),wrist);
        if(k&&now>=u.throwAt&&now<u.throwAt+.50f)
            f.put(S::Pod,wrist+palm,{.028f,.039f,.030f},p.l.panel,F::Paint);
    }
    const float lash=.070f*drive-.049f*bearing*rise+.068f*corner;
    outfit(f,p,rig,b,pack,colors(p.l,wearer,u.mud),!loaded,false,lash);
    auto attachment=[&](S sh,V3 delta,V3 size,Ink ink,F finish){carry.put(f,uint16_t(sh),b.at(Carry)+delta,size,ink,finish);};
    if(loaded){
        attachment(S::Tube,{.006f,.028f,.022f},{.069f,.069f,.283f},p.l.shadow,F::Paint);
        attachment(S::Bell,{.006f,.028f,.150f},{.082f,.082f,.044f},gunmetal,F::Metal);
        if(u.weapon)attachment(S::Pod,{.006f,.033f,-.013f},{.091f,.090f,.183f},p.l.panel,F::Paint);
    }else if(u.weapon){
        attachment(S::Pod,{0,.053f,.025f},{.037f,.030f,.070f},p.l.shadow,F::Metal);
        attachment(S::Stow,{.009f,-.019f,.038f},{.040f,.054f,.050f},p.l.panel,F::Cloth);
    }
    if(u.radio&&(i==0||i==2)){
        // Clip the narrow receiver to the pack's outer gusset rather than
        // covering its scanned flap. The whip clears both helmet and bedroll.
        V3 back=b.at(Chest)+V3{.068f,.114f,-.106f};
        pack.put(f,uint16_t(S::Stow),back,{.047f,.120f,.046f},p.l.shadow,F::Paint);
        V3 socket=back+V3{.012f,.056f,-.004f};
        V3 middle=socket+V3{.008f,.132f,-.004f};
        V3 tip=middle+V3{.007f+.006f*sway,.121f,-.012f};
        f.link(S::Mast,pack.point(socket),pack.point(middle),.015f,.015f,gunmetal,F::Metal);
        f.link(S::Mast,pack.point(middle),pack.point(tip),.013f,.013f,gunmetal,F::Metal);
    }
}
void fallen(const Frame& f,const Paint& p,const RosterRig& rig,const Casualty& c){
    Bones b(rig);const float side=(c.seed&1)?1.f:-1.f;
    auto rest=aligned(tilt(1.55f).then(turn(side*.15f)),b.at(Pelvis),{0,.074f,0});
    b.pose[Pelvis]=rest;b.pose[Chest]=rest.then(RigidPose::hinge(b.at(Chest),{0,1,0},side*.08f));
    b.pose[Head]=b.pose[Chest].then(RigidPose::hinge(b.at(Head),{0,1,0},-side*.81f));
    for(int k=0;k<2;++k){float s=k?1.f:-1.f;bool bent=s==side;
        // Solve in recumbent coordinates, then turn the cloth back into world
        // space. Palms and toes lie beside the body, not underneath its weight.
        auto settle=[&](int base,int middle,int end,const RigidPose& parent,V3 goal,V3 pole){
            V3 d=goal-parent.t;
            V3 hit=chain(b,base,middle,end,b.at(base),{dot(d,parent.x),dot(d,parent.y),dot(d,parent.z)},pole);
            b.pose[base]=parent.then(b.pose[base]);b.pose[middle]=parent.then(b.pose[middle]);return parent.point(hit);
        };
        V3 ankle=settle(Hip+k,Knee+k,Ankle+k,rest,{s*(bent?.139f:.073f),.055f,bent?-.205f:-.293f},{s*.89f,0,.16f});
        b.pose[Ankle+k]=aligned(tilt(.65f).then(turn(s*.48f)),b.at(Ankle+k),ankle);
        V3 wrist=settle(Upper+k,Fore+k,Hand+k,b.pose[Chest],{s*(bent?.121f:.105f),.034f,bent?.261f:.032f},{s,0,-.13f});
        b.pose[Hand+k]=aligned(rest.then(bank(s*(bent?1.73f:-.59f))),b.at(Hand+k),wrist);
    }
    // Settle the lowest transformed support on the supplied floor, not the
    // original standing origin. The pack is behind the prone back, facing up.
    float floor=1.f;
    for(const auto& m:rig.mounts)if(m.joint!=J::Gear){const auto& r=b.pose[index(m)];float y=r.point(m.center).y;
        floor=std::min(floor,y-.5f*(std::abs(r.x.y)*m.size.x+std::abs(r.y.y)*m.size.y+std::abs(r.z.y)*m.size.z));}
    for(auto& pose:b.pose)pose.t.y-=floor;
    // This pose is baked once for each side and outfit. On imported pieces
    // store garment channels instead of one particular person's pigments.
    constexpr Uniform channels={Jacket,Trousers,Boots,Portrait,Pack,Whole,Plain};
    outfit(f,p,rig,b,b.pose[Chest],channels,false,true);
}
} // namespace figure

void soldier(const Frame& f,const Paint& p,const SoldierCues& u,int i,float now,float seed,bool support,
             float travel,float moving,float cover,const World* world,float transfer,const SolePlant* soles){
    if(const auto* rig=rosterRig(u.kind,p.f))figure::live(f,p,*rig,u,i,now,seed,support,travel,moving,cover,world,transfer,soles);
    else originalSoldier(f,p,u,i,now,seed,support,travel,moving,cover);
}
void fallenSoldier(const Frame& f,const Paint& p,const Casualty& c){
    if(const auto* rig=rosterRig(c.kind,p.f))figure::fallen(f,p,*rig,c);
}
