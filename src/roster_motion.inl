// All mounts start in one fitted body-rest space. A joint maps the *same*
// authored surface (including an off-centre submesh) into the new pose.
// Transform order matches the instancer: yaw(Y), pitch(X), roll(Z).
struct RigidPose {
    V3 x{1,0,0},y{0,1,0},z{0,0,1},t{};
    V3 dir(V3 v)const{return x*v.x+y*v.y+z*v.z;}
    V3 point(V3 v)const{return t+dir(v);}
    RigidPose then(const RigidPose& child)const{
        return {dir(child.x),dir(child.y),dir(child.z),point(child.t)};
    }
    static RigidPose hinge(V3 pivot,V3 axis,float angle){
        if(angle==0)return {};
        const float c=std::cos(angle),s=std::sin(angle),v=1-c;
        const float a=axis.x,b=axis.y,d=axis.z;
        RigidPose r{{c+a*a*v,a*b*v+d*s,a*d*v-b*s},
                    {a*b*v-d*s,c+b*b*v,b*d*v+a*s},
                    {a*d*v+b*s,b*d*v-a*s,c+d*d*v}};
        r.t=pivot-r.dir(pivot);return r;
    }
    void put(const Frame& f,uint16_t mesh,V3 q,V3 size,Ink ink,F finish)const{
        // Built-in fittings on a posed mesh use the same chart as Frame::put.
        // Imported parts bring their own material with the mesh range.
        const uint16_t tile=mesh<uint16_t(S::Count)?surfaceTile(S(mesh),finish,f.family,f.role):0;
        if(z.y==0 && x.y==0 && y.y==1){
            f.out.push_back({f.world(point(q)),size*.5f,f.yaw+(z.x==0&&z.z==1?0.f:std::atan2(z.x,z.z)),0,0,ink,mesh,finish,tile});
            return;
        }
        const float flat=std::sqrt(z.x*z.x+z.z*z.z);
        f.out.push_back({f.world(point(q)),size*.5f,
            f.yaw+(flat>.00001f?std::atan2(z.x,z.z):std::atan2(-x.z,x.x)),
            std::atan2(-z.y,flat),flat>.00001f?std::atan2(x.y,y.y):0.f,ink,mesh,finish,tile});
    }
};

using RailPair=std::array<RigidPose,2>;
struct RailTravel {
    struct Run {float pitch=0,drop=0;};
    Run side[2];
};

// Support comes from the terrain the assembly actually spans, not the centre
// of its selection ring. Sample ground (not roofs/foliage). Six points fit a
// load-bearing plane, with the highest residual holding the rigid track clear
// on convex crests. The body and every attached socket share its rotation.
template<class Sample>RigidPose contactPlane(V2 low,V2 high,Sample floorOffset,float compression=0,RailTravel* rails=nullptr){
    const float left=low.x,right=high.x,rear=low.z,front=high.z;
    if(left==right||rear==front)return {};
    const float mid=(rear+front)*.5f;
    float support[2][3];
    for(int i=0;i<2;++i)for(int j=0;j<3;++j){
        const float x=i?right:left,z=j==0?rear:j==1?mid:front;
        support[i][j]=floorOffset(x,z);
    }
    const float a=((support[1][0]-support[0][0])+(support[1][1]-support[0][1])+(support[1][2]-support[0][2]))/(3*(right-left));
    const float b=((support[0][2]-support[0][0])+(support[1][2]-support[1][0]))/(2*(front-rear));
    if(a==0 && b==0){
        const auto extremes=std::minmax({support[0][0],support[0][1],support[0][2],support[1][0],support[1][1],support[1][2]});
        if(extremes.first==extremes.second||(!rails&&compression==0)){
            RigidPose level;level.t.y=extremes.second;return level;
        }
    }
    const float pitch=-std::atan(b),roll=std::atan(a*std::cos(pitch));
    auto grade=RigidPose::hinge({}, {1,0,0},pitch).then(RigidPose::hinge({}, {0,0,1},roll));
    float h=-1.e5f;
    for(int i=0;i<2;++i)for(int j=0;j<3;++j){
        const float x=i?right:left,z=j==0?rear:j==1?mid:front;
        h=std::max(h,support[i][j]-a*x-b*z);
    }
    if(rails){
        // Keep one rigid loop and all its axles together. On a twisted road
        // the two runs can rock in opposite directions below the common deck.
        // Work in the plane's normal, and stop at the highest of the three
        // contacts on each side, or at the end of the suspension's travel.
        const float half=(front-rear)*.5f;
        for(int i=0;i<2;++i){
            const float base=h+a*(i?right:left);
            const float back=(support[i][0]-base-b*rear)*grade.y.y;
            const float centre=(support[i][1]-base-b*mid)*grade.y.y;
            const float nose=(support[i][2]-base-b*front)*grade.y.y;
            const float pitchDelta=std::clamp((back-nose)/(front-rear),-.055f,.055f);
            const float drop=std::max({-.042f,back-pitchDelta*half,centre,nose+pitchDelta*half});
            if(std::abs(pitchDelta)+std::abs(drop)<.00001f)continue;
            rails->side[i]={pitchDelta,drop};
        }
    }
    if(compression>0){
        // A tire can rise into its arch. Carry the cab on the average of
        // the springs until one reaches its stop, not on the highest pebble.
        const float mean=(support[0][0]+support[0][1]+support[0][2]+support[1][0]+support[1][1]+support[1][2])/6;
        h=std::max(h-compression,mean-a*(left+right)*.5f-b*mid);
    }
    grade.t.y=h;return grade;
}
RigidPose roadPlane(const World& w,V3 root,float c,float s,V2 low,V2 high,float compression=0,RailTravel* rails=nullptr){
    return contactPlane(low,high,[&](float x,float z){
        return figureSupportHeight(w,{root.x+c*x+s*z,root.z-s*x+c*z})-root.y;
    },compression,rails);
}
// A rut can lower all three probes on one side while the ground between
// them is still intact. Limit the entire rigid correction at the first
// loaded wheel that would touch, never the wheel independently of its belt.
template<class Mount,class Joint>
void seatRails(const World& world,const Frame& f,const RigidPose& grade,V2 low,V2 high,
               const std::vector<Mount>& mounts,Joint wheel,const RailTravel& travel,RailPair& rails){
    const auto& runs=travel.side;
    if(!runs[0].pitch&&!runs[0].drop&&!runs[1].pitch&&!runs[1].drop)return;
    const float mid=.5f*(low.z+high.z);
    float bottom=1.e5f;
    for(const auto& m:mounts)if(m.joint==wheel)bottom=std::min(bottom,m.center.y-.5f*m.size.y);
    float allowed[2]={1,1};
    for(const auto& m:mounts){
        if(m.joint!=wheel||m.center.y-.5f*m.size.y>bottom+.05f*m.size.y)continue;
        const int i=m.side>0;
        const float x=m.pivot.x,z=m.pivot.z;
        if(x==(i?high.x:low.x)&&(z==low.z||z==mid||z==high.z))continue;
        const float descent=runs[i].pitch*(z-mid)-runs[i].drop;
        // One grain of slack in the stop itself. An axle just crossing
        // this threshold must not snap the rest of the run back to level.
        constexpr float slack=1.f/1024;
        if(descent*allowed[i]<=slack)continue;
        const float floor=figureSupportHeight(world,xz(f.world({x,0,z})));
        const float clearance=(f.p.y+grade.t.y-floor)*grade.y.y-x*grade.y.x-z*grade.y.z;
        allowed[i]=std::min(allowed[i],(std::max(0.f,clearance)+slack)/descent);
    }
    for(int i=0;i<2;++i){
        rails[i]=RigidPose::hinge({0,0,mid},{1,0,0},runs[i].pitch*allowed[i]);
        rails[i].t.y+=runs[i].drop*allowed[i];
    }
}
constexpr float tireCompression(float speed){return .042f*speed;}

using RJ=RosterJoint;
constexpr bool carrier(Kind k){return k==Kind::Tank||k==Kind::Jammer||k==Kind::Artillery;}
// Fitted to the original painted bearing, bore line and supporting axles
// in each shipped neutral exterior. Keep release registration identical
// before/after the graphics atlas is resident. These are miniature units.
struct RoofFit { V3 ring,swivel; V2 low,high; float reach,level; };
constexpr RoofFit roofs[]={
    {{.00044f,.36264f,.08847f},{-.135f,.736f,-.085f},{-.42f,-.68f},{.42f,.68f},.46f,0},
    {{.01909f,.364485f,.094826f},{-.1529f,.7084f,.047f},{-.415233f,-.540047f},{.422803f,.676513f},.2275f,0},
    {{0,.365608f,-.020524f},{-.1592f,.6584f,.071f},{-.346523f,-.403232f},{.346524f,.655124f},.4663f,0},
    {{0,.383794f,-.030282f},{-.1287f,.674f,-.084f},{-.410833f,-.551535f},{.417449f,.642055f},.3947f,.168f}
};
V3 roofSeat(const RoofFit& fit,float traverse){
    return fit.ring+yawed(fit.swivel-fit.ring,traverse);
}
constexpr float auditionRingZ[]={.10f,.082f,.045f,.061f},auditionRoofH[]={.245f,.251f,.234f,.253f};
V3 auditionSwivel(int family,float traverse){
    return V3{0,.490f,auditionRingZ[family]}+yawed({.14f,.128f+.993f*auditionRoofH[family],-.124f},traverse);
}
// The studio source has an empty hatch here. A single seated Fieldglass
// carriage fills it; the other three kits use their own separated artwork.
void studioRoof(const Frame& f,const Paint& p,V3 swivel,float yaw,float pitch,float recoil,bool wreck=false){
    Frame a(f.out,f.world(swivel),yaw,p.index,Kind::Tank);
    const auto finish=wreck?F::Charred:F::Metal;Ink iron=wreck?0x898682:gunmetal;
    a.put(S::Mast,{0,-.075f,0},{.066f,.066f,.076f},iron,finish,0,-Pi*.5f);
    a.put(S::Stow,{0,-.036f,0},{.075f,.043f,.084f},wreck?iron:p.l.shadow,finish);
    const size_t upper=f.out.size();
    auto slide=a.at({0,0,-recoil});
    slide.put(S::Stow,{0,0,.021f},{.064f,.055f,.161f},iron,finish);
    const float end=roofs[p.index].reach;
    slide.put(S::Tube,{0,.001f,(.080f+end)*.5f},{.031f,.030f,end-.080f},iron,finish);
    incline(a,upper,{},-pitch,0);
}
struct RigSample {
    float time=0,speed=0,turn=0,turret=0,kick=0,mud=0;
    Ride springs{};
    bool wreck=false;
    float secondary=0,secondaryPitch=0,secondarySlide=0;
    VehicleFlex flex{};
    V2 tread{},steerTravel{},discDrive{};
};
RigSample driveSample(const Frame& f,const Vehicle& u,float time,float clock){
    const float age=time-u.firedAt,recoil=kick(age,.30f);
    RigSample s{clock,u.motion,u.turnBlend,u.turret-u.yaw,recoil,sat(u.mud),
        carrier(u.kind)?ride(f,u,time,u.kind==Kind::Jammer?1.1f:.86f,age<0?1.f:ease((age-.30f)/.18f)):Ride{}};
    s.secondary=u.secondaryYaw-u.yaw;s.secondaryPitch=u.secondaryPitch;
    s.secondarySlide=u.kind==Kind::Tank?.032f*kick(time-u.secondaryFiredAt,.125f):0;
    s.flex=u.flex;s.tread=u.tread;s.steerTravel=u.steerTravel;s.discDrive=u.discDrive;return s;
}
template<class Mount>bool beltFrame(float distance,const Mount& m){
    if(m.frames<=1)return true;
    float loops=distance/m.cycle;
    return m.frame==std::min<int>(m.frames-1,int((loops-std::floor(loops))*m.frames));
}
// A studio wheel can be mirrored and its paint can be off-centre. Keep
// the axle in road space. On level roads send its spin straight through
// instead of decomposing a rotation matrix for every wheel on both sides.
void rollingWheel(const Frame& f,const RigidPose& road,uint16_t mesh,V3 centre,V3 size,V3 pivot,float yaw,float spin,Ink ink,F finish){
    const auto mount=RigidPose::hinge(centre,{0,1,0},yaw);
    const auto turn=RigidPose::hinge(pivot,mount.x,spin);
    if(road.z.y==0&&road.x.y==0&&road.y.y==1){
        const float steer=road.z.x==0&&road.z.z==1?0.f:std::atan2(road.z.x,road.z.z);
        f.out.push_back({f.world(road.point(turn.point(centre))),size*.5f,f.yaw+steer+yaw,spin,0,ink,mesh,finish});
    }else road.then(turn).then(mount).put(f,mesh,centre,size,ink,finish);
}
struct AirMotion {V2 head,velocity,acceleration;};
AirMotion localFlight(V2 drive,const VehicleFlex& flex,float c,float s){
    return {localDrive(drive,c,s),localDrive(flex.velocity,c,s),localDrive(flex.acceleration,c,s)};
}
float heldLift(Kind kind,const VehicleFlex& flex){
    return flex.heave*(kind==Kind::Heli?.058f:kind==Kind::FPV?.030f:.041f);
}

struct AirAngles {float pitch,bank;};
AirAngles airAngles(Kind kind,float speed,float turn,const VehicleFlex& flex,const AirMotion& flight){
    // Use the same continuous loads as the road springs. Roll builds as the
    // wing takes the turn; the rate term checks it as steering comes off.
    const auto& load=flex.load;const auto& rate=flex.rate;
    const float bend=turn*speed,bank=load.x+.18f*rate.x;
    const float climb=(load.y+.14f*rate.y)*speed,thrust=load.z+.12f*rate.z;
    const float crossLoad=flight.acceleration.x;
    switch(kind){
    case Kind::Plane:return {-.064f*std::abs(bank)-.20f*climb-.062f*thrust,-.355f*bend-.335f*bank-.11f*crossLoad};
    case Kind::Heli:case Kind::FPV:{
        // Hold cruise trim along the actual course, not the nose. Under
        // braking the impulse checks that same course even after the faster
        // head has centred. Yaw alone isn't a sustained sideways force.
        const bool quad=kind==Kind::FPV;
        const float feed=(quad?.22f:.10f)*speed;
        const float trim=(quad?.275f:.14f)-(quad?.075f:.043f)*climb;
        const V2 lean=flight.velocity*(trim-feed)+flight.head*feed+flight.acceleration*(quad?.41f:.225f);
        return {lean.z,-lean.x-(quad?.085f:.052f)*(bend-bank)};
    }
    case Kind::Recon:return {-.043f*std::abs(bank)-.18f*climb-.058f*thrust-.13f*flex.heaveRate,-.28f*bend-.26f*bank-.095f*crossLoad};
    case Kind::Loiter:return {-.073f*std::abs(bank)-.21f*climb-.095f*thrust-.16f*flex.heaveRate,-.41f*bend-.34f*bank-.14f*crossLoad};
    default:return {};
    }
}
RigidPose airAttitude(Kind kind,V3 centre,float speed,float turn,const VehicleFlex& flex,const AirMotion& flight){
    const auto a=airAngles(kind,speed,turn,flex,flight);
    auto body=RigidPose::hinge(centre,{1,0,0},a.pitch).then(RigidPose::hinge(centre,{0,0,1},a.bank));
    body.t.y+=heldLift(kind,flex);
    return body;
}
V2 discLead(const AirMotion& flight,float steering){
    // The fast head and the slower cabin disagree first when the accepted
    // stride changes. Lead that change, then stay inside the fitted cone.
    V2 lead=flight.head+(flight.head-flight.velocity)*1.45f+flight.acceleration*1.55f;
    lead.x+=.25f*steering;
    const float mag2=dot(lead,lead);
    return mag2>1?lead*(1/std::sqrt(mag2)):lead;
}
// Display sweeps, not physical RPM. Avoid a whole blade spacing per
// simulation step even on the five-blade head and three-blade tail.
float headPhase(float clock,Faction f){return clock*(f==Faction::Russia?11.05f:13.3f);}
float tailPhase(float clock,Faction f){return clock*(f==Faction::Russia?18.6f:17.45f);}
float propPhase(float clock,Kind k){return clock*(k==Kind::Recon?23.7f:26.1f);}
float quadPhase(float clock,int side,int end,V2 velocity,float turn){
    // The authored axes counter-rotate adjacent pairs. Split the yaw
    // adjustment diagonally and the tipping load across opposite edges.
    // These are phase offsets: steady inputs do not wind extra revolutions.
    return clock*(18.f+.36f*side+.19f*end)+side*.43f+end*.19f
        -.27f*(side*velocity.x+end*velocity.z)-.22f*side*end*turn;
}
void fittedVehicle(const Frame& f,const Paint& p,const RosterRig& rig,const RigSample& s,const World* world=nullptr){
    constexpr Ink neutral=0x8c8c8c,scorch=0x898682;
    const Ink train=blend(neutral,0xd99444,s.mud);
    RigidPose grade,body;RailPair rails;
    const bool independentTires=world&&carrier(f.role)&&!rig.tracked;
    const V3 span=rig.hi-rig.lo,centre=(rig.lo+rig.hi)*.5f;
    if(world&&carrier(f.role)){
        RailTravel travel;
        grade=roadPlane(*world,f.p,f.c,f.s,rig.supportMin,rig.supportMax,
                        independentTires?tireCompression(s.speed):0.f,rig.tracked?&travel:nullptr);
        if(rig.tracked){
            seatRails(*world,f,grade,rig.supportMin,rig.supportMax,rig.mounts,RJ::Wheel,travel,rails);
            for(auto& rail:rails)rail=grade.then(rail);
        }
    }
    AirMotion flight{};
    if(carrier(f.role)){
        const bool tank=f.role==Kind::Tank;
        const V3 springCentre=tank?roofSeat(roofs[p.index],s.turret):V3{centre.x,rig.lo.y+span.y*.27f,0};
        body=RigidPose::hinge(springCentre,{1,0,0},s.springs.pitch).then(RigidPose::hinge(springCentre,{0,0,1},s.springs.roll));
        if(!tank)body.t.y+=s.springs.heave-.012f*s.kick;
    }else{
        flight=localFlight(s.discDrive,s.flex,f.c,f.s);
        body=airAttitude(f.role,centre,s.speed,s.turn,s.flex,flight);
    }
    body=grade.then(body);
    RigidPose disc;
    if(f.role==Kind::Heli&&!s.wreck){
        // The moving mast neck and all blade materials use one bearing, not
        // their individual mesh centres. Tip toward accepted translation, even
        // while the nose is still slewing across it. Tail fan and gear stay on body.
        const V2 lead=discLead(flight,s.turn*s.speed-s.flex.load.x);
        // The second donor's radial head runs under a fixed cap. Take up a
        // little shaft insertion and use its narrower free cone above the cowl.
        constexpr float swing[]={.065f,.025f,.053f,.065f};
        disc=RigidPose::hinge({}, {1,0,0},swing[p.index]*lead.z).then(RigidPose::hinge({}, {0,0,1},-swing[p.index]*lead.x));
    }
    const auto turret=body.then(RigidPose::hinge(rig.turretPivot,{0,1,0},s.turret));
    RigidPose bearing,secondary;
    if(f.role==Kind::Tank){
        const auto& fit=roofs[p.index];
        const V3 seat=turret.point(fit.swivel);
        bearing=RigidPose::hinge({}, {0,1,0},s.secondary);
        const auto barrel=bearing.then(RigidPose::hinge({}, {1,0,0},-s.secondaryPitch));
        secondary=barrel.then(RigidPose::hinge({}, {1,0,0},fit.level));
        secondary.t=seat-secondary.dir(fit.swivel)-barrel.z*s.secondarySlide;
        bearing.t=seat-bearing.dir(fit.swivel);
    }
    for(const auto& m:rig.mounts){
        RigidPose socket=m.turretChild?turret:body;
        Ink ink=s.wreck?scorch:neutral;F finish=s.wreck?F::Charred:F::Paint;
        float angle=0;
        switch(m.joint){
        case RJ::Wheel:case RJ::Steer:{
            if(!carrier(f.role))break; // landing wheels are fixed to an airborne fuselage
            socket=rig.tracked?rails[m.side>0]:grade;
            if(!s.wreck){
                if(independentTires){
                    // Each tire has its own road elevation. A short spring can
                    // extend into a dip but cannot send a wheel into a hump.
                    V3 hub=f.world(grade.point(m.pivot));
                    socket.t.y+=std::max(-.09f,figureSupportHeight(*world,xz(hub))+m.pivot.y-hub.y);
                }
                if(m.joint==RJ::Steer)socket=socket.then(RigidPose::hinge(m.pivot,{0,1,0},
                    steering(s.turn,m.pivot.x,rig.supportMax.z-rig.supportMin.z)));
                const auto travel=m.joint==RJ::Steer?s.steerTravel:s.tread;
                const float spin=(m.side<0?travel.x:travel.z)/m.radius;
                if(m.axis.y==0&&m.axis.z==0){
                    rollingWheel(f,socket,m.mesh,m.center,m.size,m.pivot,0,spin,train,F::Rubber);
                    continue;
                }
                angle=m.axis.x<0?-spin:spin;ink=train;finish=F::Rubber;
            }
            break;
        }
        case RJ::Track:
            if(!beltFrame(m.side<0?s.tread.x:s.tread.z,m))continue;
            socket=rails[m.side>0];if(!s.wreck){ink=train;finish=F::Rubber;}break;
        case RJ::Turret:socket=turret;break;
        case RJ::Bearing:socket=bearing;break;
        case RJ::Secondary:socket=secondary;break;
        case RJ::Gun:{
            socket=turret;
            if(s.wreck)angle=.12f;
            else if(s.kick>0){
                // Retract along the authored tube, including elevated artillery.
                V3 slide=norm(rig.barrelTip-m.pivot)*(-.175f*s.kick);
                socket.t=socket.t+socket.dir(slide);
            }
            break;
        }
        case RJ::Aerial:angle=s.wreck?.37f:s.springs.whip;break;
        case RJ::Rotor:
            if(f.role==Kind::Heli){
                disc.t=m.pivot-disc.dir(m.pivot);
                if(p.f==Faction::China)disc.t.y+=.0075f;
                socket=body.then(disc);
            }
            angle=f.role==Kind::FPV?quadPhase(s.time,m.side,m.pivot.z>centre.z?1:-1,flight.velocity,s.turn):headPhase(s.time,p.f);
            if(!s.wreck)finish=F::Blade;break;
        case RJ::TailRotor:angle=tailPhase(s.time,p.f);if(!s.wreck)finish=F::Blade;break;
        case RJ::Prop:angle=propPhase(s.time,f.role);if(!s.wreck)finish=F::Blade;break;
        case RJ::Dish:angle=s.wreck?.69f:s.time*.53f;break;
        case RJ::Control:{
            // Differential deflection rolls in then counters on roll-out.
            // Common trim carries the bank and climb; the forward pair
            // pitches the aircraft from the opposite end of the fuselage.
            const auto& load=s.flex.load;
            const float differential=.235f*s.turn*s.speed-.20f*load.x-.04f*s.flex.rate.x+.105f*flight.acceleration.x;
            float trim=.096f*load.y+.073f*std::abs(load.x)+.065f*load.z+.12f*s.flex.heaveRate;
            if(m.pivot.z>centre.z)trim=-trim;
            angle=s.wreck?.25f*m.side:m.side*differential+trim;
            break;
        }
        default:break;
        }
        if(angle!=0)socket=socket.then(RigidPose::hinge(m.pivot,m.axis,angle));
        socket.put(f,m.mesh,m.center,m.size,ink,finish);
    }
    if(!s.wreck){
        // A solid small patch survives distant filtering; the airy ring and
        // cross on the larger markings keep the original paint showing through.
        const S stamp=rig.markSize<.15f?S::SleevePatch:S::Roundel;
        const RigidPose badge{rig.markAcross,rig.markNormal,cross(rig.markAcross,rig.markNormal),rig.markPoint+rig.markNormal*.001f};
        body.then(badge).put(f,uint16_t(stamp),{},{rig.markSize,.001f,rig.markSize},p.mark,F::Marking);
    }
}
