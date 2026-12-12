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
    V3 a=norm(src),b=norm(dst),v=cross(a,b);float c=std::clamp(dot(a,b),-1.f,1.f);
    if(c<-.9999f)return RigidPose::hinge({},norm(cross(a,std::abs(a.z)<.8f?V3{0,0,1}:V3{1,0,0})),Pi);
    float h=1.f/(1.f+c);
    auto spin=[&](V3 u){V3 q=cross(v,u);return u+q+cross(v,q)*h;};
    return {spin({1,0,0}),spin({0,1,0}),spin({0,0,1})};
}
V3 chain(Bones& b,int a,int middle,int end,V3 start,V3 goal,V3 pole){
    const V3 first=b.at(middle)-b.at(a),second=b.at(end)-b.at(middle),line=goal-start;
    const float l=len(first),r=len(second),length=len(line);
    const float d=std::clamp(length,std::abs(l-r)+.0001f,l+r-.0001f);
    const V3 dir=length>.00001f?line*(1.f/length):V3{0,-1,0};
    float along=(d*d+l*l-r*r)/(2*d);
    V3 bend=norm(pole-dir*dot(pole,dir));
    V3 hinge=start+dir*along+bend*std::sqrt(std::max(0.f,l*l-along*along));
    goal=start+dir*d;
    b.pose[a]=aligned(axisTo(first,hinge-start),b.at(a),start);
    b.pose[middle]=aligned(axisTo(second,goal-hinge),b.at(middle),hinge);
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
            const Uniform& dye,bool carried,bool fallen){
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
            const V3 flap=m.center+V3{0,.5f*m.size.y-.014f,-.42f*m.size.z};
            if(p.index==2)pack.put(f,uint16_t(S::Bedroll),flap,{.159f,.042f,.051f},p.l.shadow,F::Cloth);
            if(p.index==3)pack.put(f,uint16_t(S::Jerkin),flap,{.137f,.041f,.063f},p.l.cloth,F::Cloth);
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
        RigidPose cloth{x,cross(z,x),z,label};
        b.pose[Upper+1].then(cloth).put(f,uint16_t(S::SleevePatch),{},{.0038f,.030f,.032f},p.mark,F::Marking);
    }
}
struct Contact {V3 ankle; RigidPose orientation; float level;};
// Increasing heel-to-toe slopes make the first non-descending edge
// the support transition for this pitch.
const RosterSole::Point& contactEdge(const std::vector<RosterSole::Point>& sole,const RigidPose& r){
    size_t i=0;
    while(i+1<sole.size()&&(sole[i+1].y-sole[i].y)*r.y.y+(sole[i+1].z-sole[i].z)*r.z.y<0)++i;
    return sole[i];
}
Contact footSupport(const Frame& f,const World* w,const RosterMount& m,Foot step){
    V3 p=m.pivot;p.z+=step.fore;p.x-=m.side*step.gather;
    const float toe=m.center.z+m.size.z*.5f-m.pivot.z,heel=m.center.z-m.size.z*.5f-m.pivot.z;
    const float left=m.center.x-m.size.x*.5f-m.pivot.x,right=left+m.size.x;
    RigidPose grade;float ground=0,a=0,d=0;
    if(w){
        auto sample=[&](float x,float z){return figureSupportHeight(*w,xz(f.world({p.x+x,0,p.z+z})))-f.p.y;};
        float lh=sample(left,heel),rh=sample(right,heel),lt=sample(left,toe),rt=sample(right,toe);
        // A passing toe cannot span a voxel cliff. Pull the step back to the
        // member's traversable station rather than stretching the knee.
        if(std::max({std::abs(lh),std::abs(rh),std::abs(lt),std::abs(rt)})>.23f){
            p.x*=.48f;p.z=m.pivot.z;lh=sample(left,heel);rh=sample(right,heel);lt=sample(left,toe);rt=sample(right,toe);
            if(std::max({std::abs(lh),std::abs(rh),std::abs(lt),std::abs(rt)})>.23f){
                p.x*=.33f;p.z=0;lh=rh=lt=rt=figureSupportHeight(*w,xz(f.p))-f.p.y;
            }
        }
        if(lh==lt&&lh==rh&&lh==rt)ground=lh;
        else{
            a=std::clamp((rh+rt-lh-lt)/(.00001f+2*m.size.x),-.6f,.6f);
            d=std::clamp((lt+rt-lh-rh)/(.00001f+2*m.size.z),-.6f,.6f);
            auto x=norm(V3{1,a,0}),y=norm(V3{-a,1,-d});
            grade={x,y,cross(x,y)};
            // Highest residual supports a convex ridge; planes remain flush.
            ground=std::max({lh-a*left-d*heel,rh-a*right-d*heel,lt-a*left-d*toe,rt-a*right-d*toe});
        }
    }
    const V3 centre=m.center-m.pivot;
    const float flat=-centre.y-m.sole->bottom;
    p.y=ground+step.lift+flat*(grade.y.y-a*grade.y.x-d*grade.y.z);
    if(!step.pitch)return {p,grade,ground};
    // Roll around the indexed leather, not the empty corners of its box.
    const auto r=tilt(step.pitch);
    const auto& edge=contactEdge(m.sole->hull,r);
    const V3 rolled=r.dir({0,centre.y+edge.y,centre.z+edge.z});
    p=p+grade.dir({0,-rolled.y-flat,centre.z+edge.run-rolled.z});
    return {p,grade.then(r),ground};
}
// Check the projected *posed* leather, not only the support at its corners.
// A wall and the adjacent street can return exactly the same stepHeight.
bool bootInSolid(const Frame& f,const World& w,const RosterMount& m,const Contact& boot){
    const auto& r=boot.orientation;
    const V3 centre=f.world(boot.ankle+r.dir(m.center-m.pivot)),half=m.size*.5f;
    const float hy=std::abs(r.x.y)*half.x+std::abs(r.y.y)*half.y+std::abs(r.z.y)*half.z;
    auto horiz=[&](V3 dir){return V2{f.c*dir.x+f.s*dir.z,f.c*dir.z-f.s*dir.x};};
    const V2 x=horiz(r.x)*half.x,y=horiz(r.y)*half.y,z=horiz(r.z)*half.z;
    const float hx=std::abs(x.x)+std::abs(y.x)+std::abs(z.x),hz=std::abs(x.z)+std::abs(y.z)+std::abs(z.z);
    const int x1=int((centre.x+hx)*BrickEdge),z1=int((centre.z+hz)*BrickEdge);
    const int y0=int((centre.y-hy+.0001f)*BrickEdge),y1=int((centre.y+hy)*BrickEdge);
    for(int iz=int((centre.z-hz)*BrickEdge);iz<=z1;++iz)for(int ix=int((centre.x-hx)*BrickEdge);ix<=x1;++ix){
        const V2 cell{(ix+.5f)*Pitch,(iz+.5f)*Pitch};
        const int top=int(w.height(cell)*BrickEdge);
        if(top<=y0||top<=int(w.ground(cell)*BrickEdge))continue;
        // SAT on the three projected boot edges; an AABB-only check folds
        // a free boot under the hip just for *passing* a diagonal jamb.
        const V2 delta=cell-xz(centre);
        auto apart=[&](V2 side){V2 n{-side.z,side.x};
            return std::abs(dot(n,delta))>std::abs(dot(n,x))+std::abs(dot(n,y))+std::abs(dot(n,z))+.5f*Pitch*(std::abs(n.x)+std::abs(n.z));};
        if(apart(x)||apart(y)||apart(z))continue;
        // Reachable boards/curbs are support, not walls. A roof far above
        // the cuff isn't an obstruction either. Only live cells in this
        // boot's vertical span count, with the walking material convention.
        const int floor=int(w.stepHeight(cell)*BrickEdge);
        for(int iy=std::max(y0,floor);iy<=std::min(y1,top-1);++iy){
            Mat material=w.get(ix,iy,iz);
            if(material!=Mat::Air&&material!=Mat::Fabric&&material!=Mat::Leaf&&material!=Mat::Water)return true;
        }
    }
    return false;
}
Contact foot(const Frame& f,const World* w,const Bones& b,int k,Foot step){
    const auto& m=*b.m[Ankle+k];
    Contact desired=footSupport(f,w,m,step);
    if(!w||!bootInSolid(f,*w,m,desired))return desired;
    // Both neutral boots fit inside a walkable member station. Keep the
    // longest clear part of this same stride (including a heel-first
    // backward contact); don't snap the boot all the way to the hip.
    const float reach=step.fore,gather=step.gather;step.fore=step.gather=0;
    Contact best=footSupport(f,w,m,step);
    float clear=0,blocked=1;
    for(int i=0;i<6;++i){
        const float t=(clear+blocked)*.5f;step.fore=reach*t;step.gather=gather*t;
        auto candidate=footSupport(f,w,m,step);
        if(bootInSolid(f,*w,m,candidate))blocked=t;else{clear=t;best=candidate;}
    }
    return best;
}
Contact plantedFoot(const Frame& f,const World* w,const Bones& b,int k,Foot step,float travel,float moving,const SolePlant* soles){
    if(!soles||soles[k].travel<0||!step.hold)return foot(f,w,b,k,step);
    const auto& plant=soles[k];const V2 delta=plant.root-xz(f.p);
    float angle=plant.yaw-f.yaw;if(std::abs(angle)>Pi)angle=std::remainder(angle,2*Pi);
    if(!angle&&!delta.x&&!delta.z&&travel==plant.travel)return foot(f,w,b,k,step);
    const auto& m=*b.m[Ankle+k];
    const float s=angle?std::sin(angle):0,c=angle?std::cos(angle):1;
    const V2 p{m.pivot.x,m.pivot.z+step.plant};
    // Separate the strike root from the boot's offset about that root.
    // The same interpolation transports the clipping frame during swing;
    // in stance its origin and heading remain exactly the ones at strike.
    const V2 root{f.c*delta.x-f.s*delta.z,f.s*delta.x+f.c*delta.z};
    const V2 offset{(c-1)*p.x+s*p.z,-s*p.x+(c-1)*p.z+(travel-plant.travel)};
    const V2 normal{p.x-m.side*step.gather,m.pivot.z+step.fore};
    float hold=step.hold;
    // A tight U-turn can put the old print on the far side of the leg's
    // reach. Peel away progressively instead of stretching the trouser
    // or sinking the whole pelvis to keep an impossible contact.
    const V2 reach=normal+(root+offset)*hold-xz(b.at(Hip+k));
    // Clear the longest regular stride, including the ankle's offset
    // behind the middle of its print, before releasing a turning foot.
    const float release=std::max(ease((dot(reach,reach)-.252f*.252f)/(.305f*.305f-.252f*.252f)),
                                 ease((std::abs(angle)-2.10f)/.94f));
    step.lift+=.048f*release*hold*moving;hold*=1-release;
    const V2 target=normal+offset*hold;
    const float twist=angle*hold;
    const float sn=twist==angle?s:twist?std::sin(twist):0,cs=twist==angle?c:twist?std::cos(twist):1;
    // Test the actual boot corners against the live ground and walls in
    // that frame, not by pulling a blocked toe toward the moving pelvis.
    if(hold==1){step.fore=step.plant;step.gather=0;}
    else{step.gather=(m.pivot.x-cs*target.x+sn*target.z)*m.side;step.fore=sn*target.x+cs*target.z-m.pivot.z;}
    Frame oriented=f;
    V2 station=hold==1?plant.root:xz(f.p)+delta*hold;
    oriented.p={station.x,w?figureSupportHeight(*w,station):f.p.y,station.z};
    oriented.c=f.c*cs-f.s*sn;oriented.s=f.s*cs+f.c*sn;oriented.yaw+=twist;
    auto at=foot(oriented,w,b,k,step);
    if(twist){
        const RigidPose rot{{cs,0,-sn},{0,1,0},{sn,0,cs}};
        at.ankle=rot.dir(at.ankle);at.orientation=rot.then(at.orientation);
    }
    at.level+=oriented.p.y-f.p.y;
    at.ankle=at.ankle+V3{root.x*hold,oriented.p.y-f.p.y,root.z*hold};return at;
}
// Shoulder set, forward lean and the across/down angles of carried weight.
// These are differences between wearers, not new motions or unit states.
struct Carriage {float shoulder,lean,across,down;};
constexpr Carriage walkers[]={
    { .10f,-.05f,.54f,.18f}, {-.13f,-.02f,.28f,.38f}, { .17f,.065f,.85f,.21f},
    {-.08f,.035f,.66f,.52f}, { .06f,-.035f,.47f,.28f}
};
float lookAlongWalk(float travel,float seed,int i){
    // Head leads, lingers, then returns. Sample *distance*, not wall time
    // or alternate footfalls: a held moving pose must hold its gaze too.
    float q=travel*(.103f+i*.009f)+.86f*seed;q-=std::floor(q);
    const float turnOut=window(q,.04f,.19f,.32f,.50f),returnLook=window(q,.62f,.75f,.81f,.96f);
    return (i%2?-1.f:1.f)*(turnOut-.58f*returnLook);
}

void live(const Frame& f,const Paint& p,const RosterRig& rig,const SoldierCues& u,int i,float now,float seed,bool support,
          float travel,float moving,float cover,const World* world,float transfer,const SolePlant* soles){
    Bones b(rig);const bool loaded=support&&i==0;
    const float stride=gait::stride(i,loaded),stance=gait::stance(loaded);
    const double elapsed=double(travel)/stride,cycle=elapsed+seed;
    const float beat=float(2*cycle-std::floor(2*cycle));
    const float bearing=cycle-std::floor(cycle)<.5?1.f:-1.f;
    // Pressure crosses during double support. The belt takes longer to
    // get over the new boot, the lower load longer still. Signed curves
    // join across alternate heels, including when sampled inside a tick.
    const float pressure=bearing*(2*ease(beat/(2*stance-.90f))-1);
    const float sway=moving*(.21f*pressure+.79f*bearing*window(beat,0,.45f,.55f,1));
    const float trail=moving*bearing*(2*ease((beat-.05f)/.74f)-1);
    const float accept=moving*window(beat,0,.18f,.23f,.54f);
    const float rise=moving*window(beat,.24f,.58f,.65f,1.f);
    const float delayed=moving*window(beat,.11f,.37f,.46f,.84f);
    Gesture g=gesture(u,now);
    float rest=(1-ease(moving/.40f))*(1-.78f*std::max({g.kick,g.reload,g.toss}));
    float rhythm=now*(1.22f+.061f*i)+seed*8.f,breath=spring(rest,rhythm*1.46f),weight=spring(rest,rhythm*.64f+.4f);
    float low=std::max(cover,(loaded?.42f:(i==3?.25f:0.f))*(1-moving));
    Contact feet[2];
    for(int k=0;k<2;++k){
        auto step=footfall(elapsed,seed+(k==0?.5:0),moving,stride,stance);
        step.lift*=loaded?.78f:1.f;feet[k]=plantedFoot(f,world,b,k,step,travel,moving,soles);
    }
    // Resolve the lead from the two *placed* ankles. A shortened step
    // beside a wall shouldn't twist the belt like a full unobstructed one.
    const float lead=moving*(feet[1].ankle.z-feet[0].ankle.z)/(stride*stance);
    const float split=feet[1].level-feet[0].level;
    const float level=feet[0].level+.5f*split*(1+moving*pressure);
    const float climb=std::clamp(lead*split*2.8f,-.10f,.12f);
    const V3 hips=b.at(Pelvis);float yaw=-.23f*lead-.055f*weight;
    const float stand=(1-moving)*bearing*(2*ease(beat/.24f)-1);
    const float lateral=(loaded?.024f:.020f)*sway+.016f*stand+.010f*weight;
    // An interrupted step need not straddle the formation station.
    // Settle between the actual prints rather than dragging either one
    // underneath a stationary pelvis, especially on the first exchange.
    const float settle=(1-moving)*std::clamp(.5f*(feet[0].ankle.z+feet[1].ankle.z)-
                                              b.at(Ankle).z,-.045f,.045f);
    // The free hip drops as the opposite knee accepts weight, then
    // recovers as that leg passes. On a step favour the loaded floor,
    // not the elevation of the ground midway between two separate shoes.
    const float bankHip=.060f*bearing*accept-.050f*rise*sway+.040f*stand+.026f*weight+
                        std::clamp(split*1.8f,-.115f,.115f);
    auto pelvis=aligned(turn(yaw).then(bank(bankHip)),hips,
        hips+V3{lateral,level-.017f-.108f*low+.004f*breath+.006f*rise-.014f*accept-.014f*std::abs(transfer),
                settle-.037f*low+.006f*moving-.022f*transfer});
    // Ease into extension before the hard geometric limit. A hard min
    // alone snaps the knees straight twice a step at inspection speed.
    constexpr float soften=.014f;
    float room=soften;
    for(int k=0;k<2;++k){
        const V3 hip=pelvis.point(b.at(Hip+k)),v=hip-feet[k].ankle;
        const float reach=len(b.at(Ankle+k)-b.at(Knee+k))+len(b.at(Knee+k)-b.at(Hip+k))-.002f;
        room=std::min(room,feet[k].ankle.y+std::sqrt(std::max(.0001f,reach*reach-v.x*v.x-v.z*v.z))-hip.y);
    }
    pelvis.t.y+=room<-soften?room:-(soften-room)*(soften-room)/(4*soften);
    b.pose[Pelvis]=pelvis;
    for(int k=0;k<2;++k){
        // A planted boot keeps its heading through a turn. Let the knee
        // open part way toward that toe instead of snapping to root yaw.
        const V3 across=feet[k].orientation.x;
        const V3 pole=pelvis.z*.42f+V3{-across.z,0,across.x}*.40f+V3{k?.115f:-.115f,0,.18f};
        chain(b,Hip+k,Knee+k,Ankle+k,pelvis.point(b.at(Hip+k)),feet[k].ankle,pole);
        b.pose[Ankle+k]=aligned(feet[k].orientation,b.at(Ankle+k),feet[k].ankle);
    }
    // A short recoil beat must not yank the free glove across the chest.
    // Re-gripping belongs to slowing, taking shelter or a longer hand clip.
    const float relaxed=(1-std::max(g.reload,g.toss))*(1-low);
    const float freeHand=relaxed*(!loaded&&i==4?1.f:!loaded&&i==1?ease(moving/.68f):0.f);
    const Carriage habit=loaded?Carriage{.16f,.04f,.19f,.07f}:walkers[i];
    const float acting=moving*relaxed,habitWeight=relaxed*(.74f+.26f*moving);
    const float lookOut=acting?acting*lookAlongWalk(travel,seed,i):0.f;
    const float follow=acting?acting*lookAlongWalk(travel-.42f*stride,seed,i):0.f;
    // Individual shoulder sets don't disappear when a person stops. As
    // weight comes over a planted leg the vest tilts back toward balance.
    const float chestYaw=(loaded?.17f:.26f)*lead+habitWeight*habit.shoulder+.16f*follow+
        .095f*weight+.45f*g.draw-.34f*g.release+.14f*g.reload;
    const float lean=.093f+.27f*low+(loaded?.23f:.17f)*moving+habitWeight*habit.lean+.10f*transfer+
        .023f*breath+.034f*accept+.72f*climb-.13f*g.kick+.15f*g.release;
    const float shoulderSet=.057f*sway-.032f*bearing*accept-.039f*stand-.021f*weight+.59f*habitWeight*habit.shoulder;
    auto chest=aligned(turn(chestYaw).then(tilt(lean)).then(bank(shoulderSet)),b.at(Chest),
        pelvis.point(b.at(Chest))+V3{0,0,-.010f*g.kick});
    b.pose[Chest]=chest;
    // The top straps stay put. The lower load rolls a little after the
    // wearer changes support; receiver and bedroll hang off this same bag.
    const V3 harness=b.at(Chest)+V3{habit.shoulder*.13f,.173f,-.048f};
    const auto bagR=bank(.108f*trail-.085f*bearing*delayed+.035f*weight)
        .then(tilt(.125f*delayed-.048f*rise-.10f*transfer)).then(turn(.072f*lead));
    const auto pack=chest.then(aligned(bagR,harness,harness+V3{0,.003f*accept-.004f*delayed,0}));
    float look=rhythm*.152f;look-=std::floor(look);
    const float glance=rest*(i%2?-1.f:1.f)*(window(look,.02f,.19f,.40f,.55f)-.63f*window(look,.58f,.72f,.86f,.99f));
    // Eyes lead a look by nearly a half step. Keep the horizon steadier
    // than the shoulders and dip toward the footing on a descending grade.
    auto headR=turn(.14f*chestYaw+.56f*lookOut+.52f*glance-.025f*trail)
        .then(tilt(.032f+.105f*low+.036f*transfer-.058f*g.kick-.014f*rise-.46f*climb+.048f*std::abs(lookOut)))
        .then(bank(-.021f*trail+.018f*glance-.032f*lookOut));
    b.pose[Head]=aligned(headR,b.at(Head),chest.point(b.at(Head)));
    // Carry the weight at the lower vest instead of levelling every prop
    // at shoulder height. Across-body yaw brings the stock past the outer
    // sleeve; the dominant glove and all fitted accessories share the grip.
    const float drape=relaxed*(.62f+.38f*moving);
    const float diagonal=habit.across,down=habit.down;
    // Hands and equipment share a cradle, but its inertia differs from
    // the pack. The low single grip swings from the carrying shoulder;
    // two forearms cushion the landing; the heavier load travels least.
    const float swing=(.68f*lead-.32f*trail)*relaxed;
    const float cushion=(accept-.66f*rise)*relaxed;
    const float pitchSwing=loaded?.065f:.12f+.07f*freeHand;
    const float lift=down*drape+.49f*freeHand+.035f*breath
        +pitchSwing*swing+.10f*cushion+.62f*g.reload+.84f*g.toss-.24f*g.kick;
    auto cradle=turn(-diagonal*drape+.084f*trail-.10f*swing)
        .then(tilt(lift-.10f*transfer)).then(bank(.12f*drape-.065f*sway+.075f*swing));
    auto carry=chest.then(aligned(cradle,b.at(Carry),b.at(Carry)+
        V3{.024f*drape+.005f*swing,-.026f*drape-.022f*freeHand-.009f*cushion-.012f*g.reload,
           .012f*drape-(loaded?.009f:.021f)*swing-.038f*g.kick-.030f*g.reload}));
    b.pose[Carry]=carry;
    for(int k=0;k<2;++k){int side=k?1:-1;V3 base=b.at(Upper+k);
        // A strap takes up against one shoulder while the opposite sleeve
        // swings forward. Keep the socket inside the fitted shoulder cap.
        V3 shoulder=chest.point(base+V3{0,side*(.006f*habitWeight*habit.shoulder-.007f*bearing*delayed),
            -side*.010f*lead});
        V3 grip=carry.point(b.at(Carry)+(k?V3{.002f,0,.001f}:V3{-.004f,.015f,.044f}));
        if(!k){
            // Let the elbow pass behind the ribs, not the glove. A hanging
            // hand clears the belt by swinging below the shoulder in model
            // space; tilting this whole arc with the pack pinches it aft.
            const float pass=.86f*lead+.34f*sway;
            const V3 loose=shoulder+V3{-.037f-.011f*std::abs(pass),
                -.194f+.016f*moving+.056f*std::max(0.f,pass),.022f+.108f*pass};
            grip=mixPose(grip,loose,freeHand);
            grip.z+=.18f*freeHand*(1-freeHand); // clear the front pockets on the way down
            grip=mixPose(grip,chest.point(b.at(Chest)+V3{-.030f,.031f,.071f}),g.gather);
        }
        if(k){grip=mixPose(grip,chest.point(base+V3{.036f,.008f,.032f}),g.toss);
            grip=mixPose(grip,chest.point(base+V3{.033f,.067f,-.086f}),g.draw);
            grip=mixPose(grip,chest.point(base+V3{-.010f,.041f,.163f}),g.release);}
        V3 palm=carry.dir(k?V3{-.011f,-.013f,.015f}:V3{.011f,.011f,.020f});
        if(!k)palm=mixPose(palm,{-.006f,-.024f+.008f*swing,.013f+.014f*swing},freeHand);
        // With the elbow out beside the vest its bend direction stays clear
        // of the shoulder-wrist line, even when the hand hangs straight down.
        V3 pole=chest.dir({side*(k?.80f:.66f),-.57f,k?-.46f:-.61f});
        if(!k)pole=mixPose(pole,{-.48f,-.18f,-.76f},freeHand);
        V3 wrist=chain(b,Upper+k,Fore+k,Hand+k,shoulder,grip-palm,pole);
        // The source hand extends outwards from the wrist in the A pose. Turn
        // the entire authored glove (including its cuff) into the palm target.
        V3 finger{side*.030f,-.017f,.016f};b.pose[Hand+k]=aligned(axisTo(finger,palm),b.at(Hand+k),wrist);
        if(k&&now>=u.throwAt&&now<u.throwAt+.50f)
            f.put(S::Pod,wrist+palm,{.028f,.039f,.030f},p.l.panel,F::Paint);
    }
    outfit(f,p,rig,b,pack,colors(p.l,cueSeed(u.actor,i+1),u.mud),!loaded,false);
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
