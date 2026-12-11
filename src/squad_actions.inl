namespace {
// Simulation events happen at the start of the interpolated pose interval. Do not
// sample presentationTime() inside a tick: a host frame may contain several ticks.
float actionTime(const Game& g) { return g.time-tick; }

void applyUnitLoss(Game& g,Unit& u,float damage,float contact=0.f,int struck=-1,WalkingRoute* route=nullptr) {
    u.hp=std::max(0.f,u.hp-damage);
    if(squad(u.kind)){
        int prior=u.members;
        u.members=int(std::ceil((u.kind==Kind::Rifle?5.f:3.f)*u.hp/spec(u.kind).hp));
        // Area and ordinary projectile damage retain their original tail-loss
        // rule. A roof hit knows the exposed individual; keep the survivor's
        // complete stride, path and presentation identity when closing that gap.
        if(struck>=0&&struck<u.members&&u.members<prior){
            fallenMembers(g,u,struck+1,struck,contact);
            fallenMembers(g,u,prior,u.members+1,contact);
            auto& walk=u.squadState.walk;const int donor=u.members;
            walk.members[struck]=walk.members[donor];walk.count=u.members;
            std::swap(route->detours[struck],route->detours[donor]);
            route->passed[struck]=route->passed[donor];
            route->failures[struck]=route->failures[donor];
            route->idleCount=-1;
        }else fallenMembers(g,u,prior,u.members,contact);
    }
}
void serviceMagazine(Unit& u,float now) {
    auto& s=u.squadState;
    if(s.volleys)return;
    if(u.reloadAt<u.firedAt){
        // Give the last volley its recoil beat before opening the pouch.
        if(now+.0001f>=u.firedAt+.2f)u.reloadAt=now;
    }else if(now+.0001f>=u.reloadAt+SquadState::ReloadTime)s.volleys=SquadState::Magazine;
}

constexpr int tossSteps=8;
constexpr float pulseRadius=2.1f, tossReach=5.3f, tossTime=tossSteps*tick;
V3 tossPoint(const GameGrenade& grenade,float age) {
    float t=sat(age/tossTime);
    V3 p=grenade.origin+(grenade.destination-grenade.origin)*t;
    p.y+=4.f*t*(1.f-t)*1.45f;
    return p;
}
Hit segmentHit(const World& w,V3 from,V3 to) {
    V3 d=to-from;
    return w.cast({from,d},len(d));
}
// First-frame presentation may bridge a nearby visible hand to the game
// origin, never a wall or the gap to a separated part of the formation.
bool localHandoff(const World& w,V3 a,V3 hand){V3 d=hand-a;return dot(d,d)<1.45f*1.45f&&!segmentHit(w,a,hand).hit;}
bool emptyLanding(const Game& g,const Unit& thrower,V2 at) {
    for(const auto& v:g.units)if(v.hp>0&&!spec(v.kind).airborne&&same(g,thrower.owner,v.owner)){
        float margin=pulseRadius+.32f*spec(v.kind).radius;
        if(d2(v.pos,at)<=margin*margin)return false;
    }
    for(const auto& b:g.buildings)if(b.health>0&&same(g,thrower.owner,b.owner)&&onFabric(b,at,pulseRadius))return false;
    return true;
}
bool freeArc(const World& w,const GameGrenade& grenade) {
    V3 last=grenade.origin;
    // Check the very same segments that flight consumes one sim tick at a time.
    for(int i=1;i<=tossSteps;++i){
        V3 p=tossPoint(grenade,i*tick);
        if(segmentHit(w,last,p).hit)return false;
        last=p;
    }
    return true;
}
void cancelWindup(Unit& u,float now) {
    if(u.squadState.windingAt){
        u.squadState.windingAt=0;
        u.squadState.nextThrow=now+.7f;
        u.throwAt=-100.f;
    }
}
// Only consider the contact that combat has already observed, never a hidden
// actor by cached ID. Retest the mark at release; once airborne it stays fixed.
bool squadThrow(Game& g,Unit& u,const Unit* seen,bool eligible,float now) {
    auto& s=u.squadState;
    if(s.windingAt&&(!seen||s.windingAt!=seen->id||!eligible))cancelWindup(u,now);
    if(!s.windingAt&&now+.0001f<u.throwAt+SquadState::ThrowPoseTime)return true;
    if(!eligible||!seen||!squad(seen->kind)||s.volleys==0||!s.grenadeStock||now+.0001f<s.nextThrow)return false;
    float r2=d2(u.pos,seen->pos);
    if(r2>tossReach*tossReach||r2<=pulseRadius*pulseRadius||!emptyLanding(g,u,seen->pos)){
        if(s.windingAt)cancelWindup(u,now);else s.nextThrow=now+.3f;
        return false;
    }
    if(s.windingAt&&now+.0001f<u.throwAt+SquadState::Windup)return true;
    GameGrenade grenade;
    grenade.owner=u.owner;
    grenade.origin=grenade.pos=grenade.previous={u.pos.x,u.y+.67f,u.pos.z};
    grenade.destination={seen->pos.x,seen->y+.16f,seen->pos.z};
    if(segmentHit(g.world,grenade.origin,center(*seen)).hit||!freeArc(g.world,grenade)){
        cancelWindup(u,now);
        s.nextThrow=now+.7f;
        return false;
    }
    if(!s.windingAt){u.throwAt=now;s.windingAt=seen->id;}
    else{
        const auto& m=s.walk.members[0].previous;
        if(g.presentVisible(0,u,u.previous)&&g.presentMemberVisible(0,u,0,m)){
            V3 hand{m.pos.x,m.y+.67f,m.pos.z};
            if(localHandoff(g.world,grenade.origin,hand))grenade.handOffset=hand-grenade.origin;
        }
        g.grenades.push_back(grenade);
        --s.grenadeStock;s.windingAt=0;s.nextThrow=now+6.4f;
    }
    return true;
}
void pulse(Game& g,const GameGrenade& grenade,V3 at,unsigned frame) {
    // Fictional area effect: squads lose abstract HP. Voxels are opaque, armor
    // and structures are unaffected, and this effect neither digs nor scouts.
    for(auto& v:g.units){
        if(v.hp<=0||!squad(v.kind)||same(g,grenade.owner,v.owner))continue;
        V3 d=center(v)-at;float rr=dot(d,d);
        if(rr>pulseRadius*pulseRadius||segmentHit(g.world,at,center(v)).hit)continue;
        applyUnitLoss(g,v,24.f-10.f*rr/(pulseRadius*pulseRadius));
    }
    g.world.effects.push_back({FxKind::Blast,Mat::Fabric,at,{0,.5f,0},.82f,frame});
    g.world.effects.push_back({FxKind::Dust,Mat::Soil,at,{0,.4f,0},.6f,frame^0x6b29u});
    if(g.visibleTo(0,xz(at)))g.sounds.push_back({Cue::Explosion,xz(at),.58f});
}
void advanceGrenades(Game& g,unsigned frame) {
    size_t keep=0;
    for(size_t i=0;i<g.grenades.size();++i){
        auto& grenade=g.grenades[i];
        grenade.previous=grenade.pos;grenade.age=std::min(tossTime,grenade.age+tick);
        V3 next=tossPoint(grenade,grenade.age);
        Hit hit=segmentHit(g.world,grenade.pos,next);
        if(hit.hit||grenade.age>=tossTime-.0001f){
            // Stay on the incident side. Moving the burst to the far side of
            // even one fine voxel would let it damage a squad behind a wall.
            V3 at=hit.hit?grenade.pos+norm(next-grenade.pos)*std::max(0.f,hit.distance-.02f):next;
            pulse(g,grenade,at,frame);
        }else{
            grenade.pos=next;
            if(keep!=i)g.grenades[keep]=grenade;
            ++keep;
        }
    }
    g.grenades.resize(keep);
}

bool firmCover(Mat m) {
    return m!=Mat::Air&&m!=Mat::Water&&m!=Mat::Leaf&&m!=Mat::Glass&&m!=Mat::Fabric;
}
bool coverStillThere(const World& w,V3 cell) {
    int x=int(cell.x*BrickEdge),y=int(cell.y*BrickEdge),z=int(cell.z*BrickEdge);
    return firmCover(w.get(x,y,z))&&firmCover(w.get(x,y-2,z));
}
V3 findShelter(const Game& g,const Unit& u,V2 heading,bool moving,float reach) {
    V2 side{heading.z,-heading.x};
    const V2 dirs[]={side,side*-1.f,heading,heading*-1.f};
    V3 eye{u.pos.x,u.y+.46f,u.pos.z},nearest{};
    for(int i=0;i<(moving?2:4);++i){
        Hit h=g.world.cast({eye,{dirs[i].x,0,dirs[i].z}},reach);
        if(!h.hit||!firmCover(h.material)||!coverStillThere(g.world,h.cellCenter))continue;
        nearest=h.cellCenter;reach=h.distance;
    }
    return nearest;
}
// Borrow only the current stride. Never replace the control's route, contact
// or last ordered point with an intermediate shelter waypoint.
template<class Reachable>
void useShelter(const Game& g,Unit& u,const Control& c,unsigned frame,bool pressure,V2& dest,bool& travel,Reachable reachable) {
    auto& s=u.squadState;float now=actionTime(g);
    auto valid=[&]{return s.coverCell.y>0&&d2(u.pos,xz(s.coverCell))<1.9f*1.9f&&
        std::abs(s.coverCell.y-u.y-.46f)<.3f&&coverStillThere(g.world,s.coverCell);};
    if(!valid())s.coverCell={};
    if((frame+u.id)%3==0&&(travel||pressure)&&(s.coverCell.y==0||d2(u.pos,xz(s.coverCell))>=1.f)){
        V2 heading=travel?norm((c.path.empty()?dest:c.path.back())-u.pos):front(u.yaw);
        s.coverCell=findShelter(g,u,heading,travel,pressure?1.72f:1.02f);
    }
    bool nearby=s.coverCell.y>0&&d2(u.pos,xz(s.coverCell))<1.04f*1.04f;
    bool sheltered=nearby&&(travel||pressure);
    u.cover=std::clamp(u.cover+(sheltered?.28f:-.40f),0.f,1.f);
    if(!travel||!pressure||!s.coverCell.y||d2(c.point,u.pos)<1.5f*1.5f){s.pauseUntil=0;return;}
    if(nearby){
        if(d2(c.point,s.pauseGoal)>.04f)s.pauseUntil=0;
        if(now>=s.nextPause){s.pauseGoal=c.point;s.pauseUntil=now+.5f;s.nextPause=now+4.f;}
        if(now<s.pauseUntil)travel=false;
    }else if(now>=s.nextPause&&c.path.empty()){
        V2 edge=xz(s.coverCell),shoulder=edge+norm(u.pos-edge)*.70f;
        if(dot(shoulder-u.pos,norm(dest-u.pos))>=-.15f&&inside(g,shoulder)&&reachable(shoulder))dest=shoulder;
    }
}

} // namespace
