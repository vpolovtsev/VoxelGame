namespace {
// Miniature-space balance only: a close defensive arc, not another cannon.
constexpr float secondaryRange=7.5f,secondaryRange2=secondaryRange*secondaryRange;
constexpr unsigned secondaryRecover=14;
struct RoofAim {float yaw=0,pitch=0;};
RoofAim roofAim(V3 direction){return {bearing(xz(direction)),std::atan2(direction.y,len(xz(direction)))};}
bool roofAligned(const Pose& at,RoofAim aim){
    return std::abs(std::remainder(aim.yaw-at.secondaryYaw,2*Pi))<=.055f&&std::abs(aim.pitch-at.secondaryPitch)<=.045f;
}
void slewRoof(Unit& u,RoofAim aim){
    u.secondaryYaw=turn(u.previous.secondaryYaw,aim.yaw,tick*3.9f);
    u.secondaryPitch=turn(u.previous.secondaryPitch,aim.pitch,tick*3.9f);
}
void dropRoofBurst(Control& c,unsigned frame){
    auto& s=c.secondary;if(s.beat)s.nextPulse=std::max(s.nextPulse,frame+secondaryRecover);
    s.target=0;s.beat=0;
}
struct RoofContact {const Unit* unit=nullptr;int member=0;RoofAim aim{};V3 muzzle{},point{};};

// Natural ground is continuous; a surviving authored silhouette may extend
// beyond the volume backing a wall. Both queries use the live physical scene.
Hit roofTerrain(const Game& g,V3 a,V3 b){
    const V3 d=b-a;const float distance=len(d);const Ray ray{a,d};
    Hit raw=g.world.castRelief(ray,distance);
    if(!g.world.shellShapes.empty()){
        auto surface=g.world.castView(ray,raw.hit?raw.distance:distance,false,g.air,g.config.biome,g.time);
        if(surface.hit)return surface;
    }
    return raw;
}
void nearbyRoofActors(const Game& g,const Unit& shooter,float radius,std::vector<const Unit*>& nearby){
    nearby.clear();
    for(const auto& v:g.units)if(v.id!=shooter.id&&v.hp>0){
        // spread is measured at the other end of its stride; allow for a
        // whole individual step, including an independently displaced walker.
        const float r=radius+(squad(v.kind)?v.squadState.walk.spread+1.f:spec(v.kind).radius+.15f);
        if(d2(v.previous.pos,shooter.previous.pos)<=r*r)nearby.push_back(&v);
    }
}

// Test the release interval's occupied space, not the order markers. In
// particular a moving squad's last figure can still screen a cleared anchor.
bool roofScreen(const Game& g,const std::vector<const Unit*>& nearby,Id target,V3 pivot,V3 tip,V3 end){
    const V3 barrel=tip-pivot,shot=end-tip;
    const V2 lo{std::min({pivot.x,tip.x,end.x}),std::min({pivot.z,tip.z,end.z})};
    const V2 hi{std::max({pivot.x,tip.x,end.x}),std::max({pivot.z,tip.z,end.z})};
    auto cuts=[&](V3 center,float r,float h){
        return center.x>=lo.x-r&&center.x<=hi.x+r&&center.z>=lo.z-r&&center.z<=hi.z+r&&
            (ellipsoidHit(tip-center,shot,r,h)<=1||ellipsoidHit(pivot-center,barrel,r,h)<=1);
    };
    for(const Unit* v:nearby)if(v->id!=target){
        const auto& at=v->previous;
        if(!squad(v->kind)){
            if(cuts({at.pos.x,at.y+body(v->kind),at.pos.z},spec(v->kind).radius+.12f,body(v->kind)+.18f))return true;
        }else for(int j=0;j<v->members;++j){const auto& m=v->squadState.walk.members[j].previous;
            if(cuts({m.pos.x,m.y+.38f,m.pos.z},.20f,.43f))return true;
        }
    }
    if(!cargoExposed(g.orbit))return false;
    const auto freightBody=freight::current(g);
    return freightBody.intersect(pivot,barrel)<=1||freightBody.intersect(tip,shot)<=1;
}
V3 leadContact(V3 to,V2 from,const Unit& target,const WeaponSpec& w){
    if(!w.guided&&target.moving){
        float average=w.muzzleVelocityMps*std::max(.25f,(1.f+w.velocityRetention)*.5f);
        float flight=len(xz(to)-from)*OperationalMetersPerUnit/average/ProjectileTimeScale;
        auto lead=front(target.yaw)*(target.motion*spec(target.kind).speed*flight);to.x+=lead.x;to.z+=lead.z;
    }
    return to;
}
// The existing AA weapon is a primary order and keeps its own projectile and
// primary reload. It borrows the roof hardware, never the cannon recoil track.
bool trackRoofAir(const Game& g,Unit& u,Control& c,const Unit& target,const WeaponSpec& w,unsigned frame,std::vector<const Unit*>& nearby){
    dropRoofBurst(c,frame);
    const auto& at=u.previous;const auto family=g.players[u.owner].faction;
    const V3 pivot=tankSecondaryPivot(at,family,g.world),muzzle=tankSecondaryMuzzle(pivot,at.secondaryYaw,at.secondaryPitch,family);
    const V3 to=leadContact(center(target),at.pos,target,w);
    bool inRange=len(target.pos-at.pos)<=weaponRangeWorld(w)+spec(target.kind).radius;
    const auto aim=roofAim(inRange?launchBallistic(muzzle,to,w).velocity:to-muzzle);
    slewRoof(u,aim);
    if(!inRange||c.reload>0||!roofAligned(at,aim)||actionTime(g)+.0001f<u.secondaryFiredAt+2*tick||
        roofTerrain(g,pivot,muzzle).hit||roofTerrain(g,muzzle,to).hit)return false;
    nearbyRoofActors(g,u,std::max(2.f,len(xz(to)-at.pos)),nearby);
    return !roofScreen(g,nearby,target.id,pivot,muzzle,to);
}
}

void Game::Impl::tankSecondary(Game& g,Unit& tank,Control& c,Id primary){
    auto& cycle=c.secondary;
    auto drop=[&]{dropRoofBurst(c,frame);};
    auto park=[&]{slewRoof(tank,{tank.turret,0});};
    if(primary&&primary==cycle.target)drop();
    // Hold the last observed bearing between pulses; do not trace, scan or
    // update a hidden actor during recovery. Every release gets a fresh lane.
    if(frame<cycle.nextPulse){if(!cycle.target)park();return;}
    if(!cycle.target&&frame<cycle.nextScan){park();return;}

    const auto family=g.players[tank.owner].faction;const Pose& at=tank.previous;
    RoofContact contact;V3 pivot{};bool located=false;float nearest=secondaryRange2;
    nearbyRoofActors(g,tank,secondaryRange,walkNeighbours);
    auto consider=[&](const Unit& v){
        if(v.id==primary||v.hp<=0||!squad(v.kind)||same(g,tank.owner,v.owner))return;
        const float dist=d2(at.pos,v.previous.pos);
        if(dist>nearest||!g.presentVisible(tank.owner,v,v.previous))return;
        if(!located){pivot=tankSecondaryPivot(at,family,g.world);located=true;}
        for(int i=0;i<v.members;++i){
            const auto& m=v.squadState.walk.members[i].previous;
            if(d2(at.pos,m.pos)>secondaryRange2||!g.presentMemberVisible(tank.owner,v,i,m))continue;
            const V3 point{m.pos.x,m.y+.44f-.12f*m.cover,m.pos.z};
            const auto offset=xz(point)-xz(pivot);const RoofAim aim=roofAim(point-pivot);
            // While swivelling, evaluate the proposed bearing; when firing, use
            // the *actual* previous pose so tracer and painted tip meet at release.
            const bool aligned=roofAligned(at,aim);
            const V3 muzzle=tankSecondaryMuzzle(pivot,aligned?at.secondaryYaw:aim.yaw,aligned?at.secondaryPitch:aim.pitch,family);
            if(dot(offset,xz(point)-xz(muzzle))<=0)continue;
            if(roofTerrain(g,pivot,muzzle).hit||roofTerrain(g,muzzle,point).hit||
               roofScreen(g,walkNeighbours,v.id,pivot,muzzle,point))continue;
            nearest=dist;contact={&v,i,aim,muzzle,point};break;
        }
    };
    if(cycle.target)if(auto* locked=unit(g,cycle.target))consider(*locked);
    if(!contact.unit){
        drop();
        if(frame>=cycle.nextScan){
            cycle.nextScan=frame+3+tank.id%3;
            for(const Unit* v:walkNeighbours)consider(*v);
        }
    }
    if(!contact.unit){park();return;}
    Unit& mark=*unit(g,contact.unit->id);
    if(cycle.target!=mark.id){cycle.target=mark.id;cycle.nextPulse=std::max(cycle.nextPulse,frame+2);}
    slewRoof(tank,contact.aim);
    if(frame<cycle.nextPulse||!roofAligned(at,contact.aim))return;

    const auto& m=mark.squadState.walk.members[contact.member].previous;
    V3 end=contact.point;Hit bed{};
    if(cycle.beat==1){
        // One low stitch kicks up the actual ground/deck rather than damaging
        // a second actor, digging a trench or fabricating chips in free air.
        V3 low{m.pos.x,m.y-.22f,m.pos.z};bed=roofTerrain(g,contact.muzzle,low);
        end=bed.hit?bed.point:low;
        if(roofScreen(g,walkNeighbours,mark.id,pivot,contact.muzzle,end)){drop();return;}
    }
    tank.secondaryFiredAt=actionTime(g);
    const V3 ray=norm(end-contact.muzzle);const auto axis=front(at.secondaryYaw);
    const bool sourceSeen=g.presentVisible(0,tank,at)&&g.visibleTo(0,at.pos)&&g.visibleTo(0,xz(contact.muzzle));
    const bool hitSeen=g.presentVisible(0,mark,mark.previous)&&g.presentMemberVisible(0,mark,contact.member,m)&&g.visibleTo(0,xz(end));
    StageFX fx{g,cueSeed(tank.id,frame),{tank.id,at.pos,sourceSeen}};
    if(sourceSeen){
        fx.put(FxKind::RoofPulse,Mat::Steel,contact.muzzle,ray,.48f);
        fx.put(FxKind::Casing,Mat::Steel,pivot,{axis.z*.70f,.72f,-axis.x*.70f},.35f);
        if(!cycle.beat)sound(g,Cue::Rifle,xz(contact.muzzle),.36f); // rifle pool already contains a short burst
        if(hitSeen)fx.put(FxKind::Tracer,Mat::Air,end,contact.muzzle-end,.62f);
    }
    if(hitSeen){
        fx.source={mark.id,m.pos,true,mark.squadState.walk.identity(contact.member)};
        if(cycle.beat!=1)fx.put(FxKind::Dust,Mat::Fabric,end,ray*.34f,.22f);
        else if(bed.hit)fx.put(bed.material==Mat::Water?FxKind::Splash:FxKind::Chips,bed.material,end+bed.normal*.018f,bed.normal*.48f,.26f);
    }
    if(cycle.beat!=1){
        float loss=3.6f*(1.f-.32f*m.cover);
        for(const auto& b:g.buildings)if(b.health>0&&b.progress>=1&&same(g,mark.owner,b.owner)&&holds(b.kind)&&onFabric(b,m.pos,.45f)){
            loss*=b.kind==Build::Bunker?.55f:.67f;break;
        }
        applyUnitLoss(g,mark,loss,0.f,contact.member,controls[&mark-g.units.data()].walking.get());
    }
    cycle.beat=(cycle.beat+1)%3;
    cycle.nextPulse=frame+(cycle.beat?2:secondaryRecover);
}
