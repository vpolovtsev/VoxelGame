namespace {
// Art-space transforms; all motion and timings below choreograph visible models.
// The FX never modify the projectile solver, damage, map, visibility or game RNG.
template<class Root> V3 mount(const Root& u,V3 local){
    const V2 f=front(u.yaw),r{f.z,-f.x};V2 p=u.pos+r*local.x+f*local.z;
    return {p.x,u.y+local.y,p.z};
}
struct StageFX {
    Game& g;uint32_t key;FxSource source{};
    void put(FxKind k,Mat m,V3 p,V3 dir,float scale){
        key=key*1664525u+1013904223u;
        g.world.effects.push_back({k,m,p,dir,scale,key,source});
    }
    V3 bed(V3 p) const {p.y=g.world.ground(xz(p))+.045f;return p;}
};
uint32_t cueSeed(Id id,unsigned frame){return (id*2654435761u)^(frame*2246822519u);}
enum class MountCue { Main, Guided, Cupola, Drop };
V3 squadSocket(const Unit& u,int i){
    const auto& p=u.squadState.walk.members[i].previous;
    auto aim=front(p.yaw);
    float fore=u.kind==Kind::AntiTank?.35f:.31f;
    return {p.pos.x+aim.x*fore+aim.z*.081f,p.y+.52f-.13f*p.cover,p.pos.z+aim.z*fore-aim.x*.081f};
}
V3 shotSocket(const Unit& u,MountCue cue,Faction faction,const World& ground){
    const auto& pose=u.previous;
    switch(u.kind){
    case Kind::Rifle:case Kind::AntiTank:return squadSocket(u,0);
    case Kind::Tank:return cue==MountCue::Cupola?tankSecondaryMuzzle(pose,faction,ground):tankDischargeSocket(u,faction,&ground);
    case Kind::Artillery:return tankDischargeSocket(u,faction,&ground);
    case Kind::Heli:return airDischargeSocket(u,faction,cue==MountCue::Guided);
    case Kind::Plane:return airDischargeSocket(u,faction,true);
    default:return mount(pose,{0,.12f,0});
    }
}
void discharge(Game& g,const Unit& u,V3 p,V3 to,MountCue cue,uint32_t seed){
    const auto& pose=u.previous;
    StageFX fx{g,seed,{u.id,pose.pos,g.presentVisible(0,u,pose)}};V3 ray=norm(to-p);
    V2 aim=front(cue==MountCue::Cupola?pose.secondaryYaw:pose.turret);V3 push{aim.x,std::clamp(ray.y,-.18f,.32f),aim.z},side{aim.z,0,-aim.x};
    auto fromMember=[&](int i){const auto& a=u.squadState.walk.members[i].previous;
        fx.source={u.id,a.pos,g.presentVisible(0,u,pose)&&g.presentMemberVisible(0,u,i,a),u.squadState.walk.identity(i)};
        auto f=front(a.yaw);push.x=f.x;push.z=f.z;side={f.z,0,-f.x};};
    switch(u.kind){
    case Kind::Rifle:{
        // A volley reads across the formation, not as a single tank-sized flare.
        int count=std::min(2,u.members);
        for(int i=0;i<count;++i){V3 tip=i?squadSocket(u,i):p;
            fromMember(i);
            fx.put(FxKind::Burst,Mat::Steel,tip,push,.37f);
            fx.put(FxKind::Casing,Mat::Steel,tip-push*.19f,side*.83f+V3{0,.89f,0},.42f);
        }
        fromMember(0);
        fx.put(FxKind::Smoke,Mat::Air,p,push*.52f,.18f);break;
    }
    case Kind::AntiTank:
        fromMember(0);
        fx.put(FxKind::Flash,Mat::Air,p,push,.65f);
        fx.put(FxKind::Exhaust,Mat::Air,p-push*.38f,push*-1.f,.93f);
        fx.put(FxKind::Smoke,Mat::Air,p-push*.36f,push*-2.3f+V3{0,.12f,0},.95f);
        fx.put(FxKind::Dust,Mat::Soil,fx.bed(p-push*.68f),push*-1.7f,.53f);break;
    case Kind::Tank:
        if(cue==MountCue::Cupola){
            fx.put(FxKind::RoofPulse,Mat::Steel,p,tankSecondaryAxis(pose.secondaryYaw,pose.secondaryPitch),.68f);
            fx.put(FxKind::Casing,Mat::Steel,p,side*1.06f+V3{0,.73f,0},.57f);break;
        }
        if(cue==MountCue::Guided)fx.put(FxKind::Exhaust,Mat::Air,p,ray,.69f);
        fx.put(FxKind::Flash,Mat::Steel,p,push,1.18f);
        fx.put(FxKind::Smoke,Mat::Char,p,push*3.2f+V3{0,.26f,0},.83f);
        fx.put(FxKind::Dust,Mat::Soil,fx.bed(p+push*.28f),push+V3{0,.16f,0},.66f);break;
    case Kind::Artillery:
        push.y=.40f;
        fx.put(FxKind::Flash,Mat::Steel,p,push,2.1f);
        fx.put(FxKind::Smoke,Mat::Air,p,push*3.4f+V3{0,.64f,0},1.55f);
        for(float s:{-1.f,1.f})fx.put(FxKind::Dust,Mat::Soil,fx.bed(p+side*(s*.41f)),side*(s*2.6f),.84f);
        fx.put(FxKind::Pressure,Mat::Soil,fx.bed(p),{},1.8f);break;
    case Kind::Heli:case Kind::Plane:{
        if(cue==MountCue::Main){fx.put(FxKind::Burst,Mat::Steel,p,ray,.82f);fx.put(FxKind::Casing,Mat::Steel,p,side*.44f+V3{0,-.64f,0},.82f);}
        if(cue==MountCue::Guided)fx.put(FxKind::Exhaust,Mat::Air,p,ray*-1.f,u.kind==Kind::Plane?1.27f:.72f);
        if(cue!=MountCue::Drop)fx.put(FxKind::Smoke,Mat::Air,p,ray*(cue==MountCue::Guided?-2.5f:.73f),u.kind==Kind::Plane?.86f:.39f);
        if(u.kind==Kind::Plane)fx.put(FxKind::Slipstream,Mat::Air,p,ray*-1.f,1.05f);break;
    }
    case Kind::Loiter:fx.put(FxKind::Slipstream,Mat::Air,p,ray*-1.f,.76f);break;
    case Kind::FPV:fx.put(FxKind::RotorWash,Mat::Air,p,ray*-1.f,.62f);break;
    default:break;
    }
}
void keepCasualty(Game& g,const Casualty& c){
    if(g.casualties.size()==CasualtyLimit){
        auto& list=g.casualties;
        auto hiddenLoss=[&](const Casualty& v){return v.watchAnchor&&(!g.visibleTo(0,v.lossAnchor)||
            (v.loss.member>=0&&(!g.visibleTo(0,v.loss.previousAnchor)||!g.visibleTo(0,v.loss.previous.pos)||!g.visibleTo(0,v.loss.current.pos))));};
        auto hidden=std::find_if(list.begin(),list.end(),[&](const Casualty& old){
            return hiddenLoss(old)||(!g.visibleTo(0,xz(old.pos))&&!g.visibleTo(0,xz(old.previous)));
        });
        if(hidden!=list.end())list.erase(hidden);
        else if(!hiddenLoss(c)&&g.visibleTo(0,xz(c.pos)))list.pop_front();
        else return; // an unseen fight cannot make a witnessed body blink out
    }
    g.casualties.push_back(c);
}
void fallenMembers(Game& g,const Unit& u,int before,int surviving,float contact){
    for(int i=surviving;i<before;++i){
        const auto& stride=u.squadState.walk.members[i];const auto m=afx::memberAt(stride.previous,stride.current,contact);
        V3 p{m.pos.x,m.y+.20f,m.pos.z};
        const int identity=u.squadState.walk.identity(i);
        Casualty c;c.kind=u.kind;c.faction=g.players[u.owner].faction;c.seed=cueSeed(u.id,identity+1);
        c.watchAnchor=!same(g,0,u.owner);c.lossAnchor=u.pos;
        c.arrival=contact;
        c.loss={stride.previous,stride.current,u.previous.pos,u.id,identity,u.owner,u.weapon,u.radio,u.mud,u.firedAt,u.reloadAt,i==0?u.throwAt:-100.f};
        float turn=float(c.seed>>24)/255.f;
        c.yaw=m.yaw+(turn-.5f)*3.6f;c.previous=c.pos=p;c.velocity={.36f*std::sin(c.yaw),.18f,.36f*std::cos(c.yaw)};
        c.previousBank=c.bank=.58f;keepCasualty(g,c);
    }
}
struct Rupture {float mass,fore,rise,side,deck;Mat spark;};
Rupture rupture(Kind kind){
    // Palette and silhouette of the beat, in miniature space. Wing-root fire
    // streams aft; the battery house vents sideways; cabinets spit cold arcs.
    switch(kind){
    case Kind::Tank:      return {1.62f, .16f,2.10f, .12f,.51f,Mat::Steel};
    case Kind::Artillery: return {1.42f,-.45f,1.40f,1.10f,.68f,Mat::Steel};
    case Kind::Jammer:    return { .90f,-.32f, .96f, .53f,.54f,Mat::Glass};
    case Kind::Recon:     return { .45f,-.42f, .69f,-.25f,.12f,Mat::Glass};
    case Kind::Loiter:    return { .63f, .82f, .47f, .18f,.10f,Mat::Steel};
    case Kind::FPV:       return { .36f,-.12f, .83f, .25f,.08f,Mat::Glass};
    case Kind::Plane:     return {1.90f,-2.4f, .58f, .70f,.17f,Mat::Steel};
    case Kind::Heli:      return {1.45f,-.72f,1.34f,-.56f,.38f,Mat::Steel};
    default:              return {};
    }
}
void loseHull(Game& g,Kind k,Faction faction,V3 p,float yaw,uint32_t seed,bool moving,const V3* inbound=nullptr,float contact=1.f){
    Casualty c;c.kind=k;c.faction=faction;c.pos=p;c.previous=inbound?*inbound:p;c.inbound=inbound!=nullptr;c.arrival=contact;c.yaw=yaw;c.seed=seed;
    float sign=(seed&1)?1.f:-1.f;
    float skid=k==Kind::Plane?2.3f:k==Kind::Heli?1.1f:spec(k).airborne?.57f:.27f;
    auto nose=front(yaw),f=nose*(moving?skid:.12f);c.velocity={f.x,spec(k).airborne?-.25f:.8f,f.z};
    c.previousBank=c.bank=spec(k).airborne?sign*.45f:sign*.10f;keepCasualty(g,c);
    auto r=rupture(k);StageFX fx{g,seed};V3 hot=p+V3{0,r.deck,0};
    bool small=k==Kind::FPV||k==Kind::Loiter||k==Kind::Recon;float mass=r.mass;
    V3 vent{nose.x*r.fore+nose.z*r.side,r.rise,nose.z*r.fore-nose.x*r.side};
    if(!inbound)fx.put(FxKind::Blast,Mat::Air,hot,vent,mass); // terminal drone contact owns its own blast
    fx.put(FxKind::Fuel,Mat::Char,hot,vent,small?mass*.64f:mass);
    fx.put(FxKind::Sparks,r.spark,hot,vent,mass*.84f);
    if(k==Kind::Heli||k==Kind::FPV)fx.put(FxKind::RotorWash,Mat::Air,p,vent,small?.58f:1.17f);
    if(!spec(k).airborne)fx.put(FxKind::Pressure,Mat::Soil,fx.bed(p),{},mass);
}
void retireCasualty(Game& g,const Unit& u){
    if(squad(u.kind)){fallenMembers(g,u,u.members,0,0.f);return;}
    // An expended drone *is* the flight; only its terminal contact leaves a hull.
    if(afx::drone(u.kind)&&u.firedAt==g.time-tick)return;
    loseHull(g,u.kind,g.players[u.owner].faction,{u.pos.x,u.y,u.pos.z},u.yaw,cueSeed(u.id,0),u.moving);
}
void settleCasualties(Game& g,float dt){
    for(auto& c:g.casualties){
        c.previous=c.pos;c.previousBank=c.bank;c.inbound=false;c.loss.member=-1;c.arrival=1;
        const auto& w=g.world;
        if(c.landed){
            int x=int(c.pos.x/Pitch),z=int(c.pos.z/Pitch),y=int(std::round(c.pos.y/Pitch));
            if((!y||w.get(x,y-1,z)!=Mat::Air)&&w.get(x,y,z)==Mat::Air)continue;
            float bed=afx::supportBelow(w,c.pos);
            if(bed>=c.pos.y){c.pos.y=bed;continue;}
            c.landed=false; // a breached deck is not a support
        }
        c.velocity.y-=7.2f*dt;
        V3 goal=c.pos+c.velocity*dt;goal.x=std::clamp(goal.x,.25f,w.size-.25f);goal.z=std::clamp(goal.z,.25f,w.size-.25f);
        V3 d=goal-c.pos;float distance=len(d);
        auto hit=w.cast({c.pos,d},distance);
        if(hit.hit&&hit.normal.y>0){
            c.arrival=distance>0?sat(hit.distance/distance):0;
            goal=hit.point;
            // Retain this column inside the roof even on a grazing edge hit.
            goal.x=std::clamp(goal.x,hit.cellCenter.x-.499f*Pitch,hit.cellCenter.x+.499f*Pitch);
            goal.z=std::clamp(goal.z,hit.cellCenter.z-.499f*Pitch,hit.cellCenter.z+.499f*Pitch);
            goal.y=hit.cellCenter.y+.5f*Pitch;
        }else if(hit.hit){
            // Stop lateral travel at the face; do not teleport onto a roof
            // overhead when brushing a wall from below.
            auto face=hit.point+hit.normal*.001f;goal.x=face.x;goal.z=face.z;c.velocity.x=c.velocity.z=0;
        }
        float bed=afx::supportBelow(w,{goal.x,std::max(c.previous.y,goal.y),goal.z});c.pos=goal;
        if(goal.y<=bed+.0001f){
            c.pos.y=bed;
            if(!c.touchedDown && !afx::infantry(c.kind) && spec(c.kind).airborne && c.velocity.y<-2){
                StageFX fx{g,c.seed^0x3d49u};auto p=c.pos+V3{0,.045f,0};const auto first=w.effects.size();
                float k=c.kind==Kind::Plane?1.4f:c.kind==Kind::Heli?1.f:.43f;
                fx.put(FxKind::Dust,Mat::Soil,p,{c.velocity.x,.53f,c.velocity.z},k);
                fx.put(FxKind::Pressure,Mat::Soil,p,{},k);
                if(k>=1)fx.put(FxKind::Fuel,Mat::Char,p,{c.velocity.x*.6f,.73f,c.velocity.z*.6f},k*.72f);
                for(size_t i=first;i<w.effects.size();++i)g.world.effects[i].born=g.time-dt+c.arrival*dt;
            }
            c.landed=c.touchedDown=true;c.velocity={};c.bank=0;
        }else{
            c.bank+=dt*(afx::infantry(c.kind)?-1.7f:(c.seed&1?.93f:-.93f));
            c.velocity.x*=.974f;c.velocity.z*=.974f;
        }
    }
}
void groundFinalCasualties(Game& g){
    for(auto& c:g.casualties){
        c.pos.y=afx::supportBelow(g.world,c.pos);c.previous=c.pos;c.velocity={};c.landed=c.touchedDown=true;c.bank=c.previousBank=0;c.inbound=false;c.loss.member=-1;c.arrival=1;
    }
}
} // namespace
