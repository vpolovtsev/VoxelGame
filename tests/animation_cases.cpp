#include "../src/front.hpp"
#include "clay_encounter.hpp"
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
void expect(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}

// Restore a small encounter into a real deployment: normal controllers, order
// validation, sight, movement, collision and fixed ticks remain in charge.
struct Encounter {
    Game g;
    Id foot=0,hull=0,foe=0,wing=0;
    Encounter(){
        Config c;c.climate=Climate::Clear;deployClayEncounter(g,c,{"Animation field",{{17,14.5f},{148,148}}});
        g.players[1].credits=0;
        for(auto& b:g.buildings){
            b.pos=g.map.starts[b.owner]+V2{b.kind==Build::HQ?0.f:5.8f,0};
            b.stamp=g.world.stamp(b.kind,b.pos,0,b.owner);b.yaw=0;
        }
        for(auto& u:g.units){
            if(u.owner==0){if(u.kind==Kind::Rifle)foot=u.id;if(u.kind==Kind::Tank)hull=u.id;}
            else {if(u.kind==Kind::Rifle)foe=u.id;if(u.kind==Kind::Tank)wing=u.id;}
        }
        expect(foot&&hull&&foe&&wing,"Missing a starter control slot");
        place(foot,Kind::Rifle,{20.5f,25});place(hull,Kind::Tank,{17,19});
        place(foe,Kind::Rifle,g.map.starts[1]+V2{-4,5});
        place(wing,Kind::Rifle,g.map.starts[1]+V2{1,5});
        step();
    }
    Unit& actor(Id id){for(auto& u:g.units)if(u.id==id)return u;throw std::runtime_error("Encounter actor lost");}
    void order(Id id,Action action,V2 p={},Id target=0){
        Order o;o.action=action;o.units={id};o.point=p;o.target=target;
        auto reply=g.issue(actor(id).owner,o);
        if(!reply.ok)throw std::runtime_error("Encounter order: "+reply.message);
    }
    void place(Id id,Kind k,V2 p){
        auto& u=actor(id);u.kind=k;u.pos=p;u.goal=p;u.y=g.world.ground(p);u.yaw=u.turret=Pi*.5f;
        u.hp=spec(k).hp;u.members=k==Kind::Rifle?5:k==Kind::AntiTank?3:1;
        u.linked=true;u.previous={p,u.y,u.yaw,u.turret};order(id,Action::Stop);
    }
    void step(){
        g.world.effects.clear();g.sounds.clear();g.step(.1f);g.world.acknowledge();
        expect(g.status==Status::Running,"Encounter unexpectedly ended");
    }
    void wall(int x0,int x1,int z0,int z1,int top,Mat m){
        for(int z=z0;z<z1;++z)for(int x=x0;x<x1;++x)for(int y=16;y<top;++y)g.world.set(x,y,z,m);
    }
    bool burst()const{
        for(auto& fx:g.world.effects)if(fx.kind==FxKind::Blast&&fx.material==Mat::Fabric)return true;
        return false;
    }
};

void frameCadence(){
    auto afterEight=[](int frames,float dt){
        Encounter e;
        e.order(e.foot,Action::Move,{20.5f,56});
        for(int i=0;i<frames;++i)e.g.step(dt);
        // Interpolation alone can hide a late update: the previous interval
        // is then sampled at its end rather than the next at its beginning.
        return e.actor(e.foot).squadState.walk.members[0].current;
    };
    auto a=afterEight(64,.125f),b=afterEight(80,.1f);
    expect(a.travelPhase>1 && len(a.pos-b.pos)<.001f && std::abs(a.travelPhase-b.travelPhase)<.001f,
           "Frame partitioning changed a walking member's completed stride");
}

void tankCase(Encounter& e,std::ostream& out){
    const V2 pad=e.actor(e.hull).pos;
    e.order(e.hull,Action::FireGround,pad+V2{7,0});
    for(int i=0;i<30&&e.actor(e.hull).firedAt<0;++i)e.step();
    auto& u=e.actor(e.hull);const Fx *flash=nullptr,*smoke=nullptr,*dust=nullptr;
    for(auto& fx:e.g.world.effects){
        if(fx.kind==FxKind::Flash)flash=&fx;
        if(fx.kind==FxKind::Smoke)smoke=&fx;
    }
    if(flash)for(auto& fx:e.g.world.effects){
        if(fx.kind==FxKind::Dust&&len(xz(fx.pos)-xz(flash->pos))<.6f)dust=&fx;
    }
    expect(u.firedAt>=0&&std::abs(e.g.presentationTime()-u.firedAt)<.002f,"Tank recoil missed the actual firing frame");
    expect(flash&&smoke&&dust&&flash->pos.x>pad.x+.9f&&len(smoke->pos-flash->pos)<.02f&&smoke->velocity.x>.5f&&
        dust->pos.y<smoke->pos.y-.25f,"Rightward shot didn't produce a socket flash, forward smoke and ground dust");
    float shot=u.firedAt,phase=u.travelPhase;
    e.order(e.hull,Action::Move,pad+V2{0,3});e.step();
    expect(e.actor(e.hull).travelPhase>phase&&std::abs(e.actor(e.hull).travelPhase-phase-len(e.actor(e.hull).pos-pad))<.002f,
        "Tread animation didn't follow the hull's displacement");
    // Sample inside one real fixed tick. Easing the mesh against wall time or
    // using the next tick's steering here produces a visible lurch on departure.
    const Unit& rolling=e.actor(e.hull);
    Pose start=e.g.pose(rolling);float drive=rolling.driveBlend,turn=rolling.turnBlend;
    expect(drive>0&&drive<1&&turn<0,"First translating turn skipped its inertial lead-in");
    e.g.step(.05f);
    Pose middle=e.g.pose(rolling);
    expect(std::abs(middle.driveBlend-.5f*(start.driveBlend+drive))<.002f&&
           std::abs(middle.turnBlend-.5f*(start.turnBlend+turn))<.002f&&
           std::abs(middle.travelPhase-.5f*(start.travelPhase+rolling.travelPhase))<.002f,
           "Rendered body response and contact phase crossed the tick at different times");
    e.g.step(.05f);
    phase=e.actor(e.hull).travelPhase;drive=e.actor(e.hull).driveBlend;
    e.order(e.hull,Action::Stop);e.step();
    expect(e.actor(e.hull).travelPhase==phase&&e.actor(e.hull).firedAt==shot,"Stopped hull slid or replayed its recoil");
    expect(e.actor(e.hull).driveBlend>0&&e.actor(e.hull).driveBlend<drive,
           "Stopped hull failed to settle independently of its stationary treads");
    out<<"  Tank ground-fire at "<<shot<<"s: socket flash, forward smoke, low dust; tread phase held on Stop.\n";
}

void catchupEffects(std::ostream& out){
    Encounter e;
    const V2 pad=e.actor(e.hull).pos;
    auto& w=e.g.world;
    w.effects.clear();
    // A staged impact shares the incoming queue but did not occur in any game tick.
    const V2 stage=pad+V2{-4,0};
    constexpr uint32_t stagedSeed=8791;
    w.impact({stage.x,w.ground(stage),stage.z},{0,-1,0},.65f,Blow::Blast,stagedSeed);
    e.order(e.hull,Action::FireGround,pad+V2{7,0});
    const float start=e.g.time;
    e.g.step(.105f*4); // one 105 ms frame at 4x: four ticks and 20 ms of interpolation
    const float display=e.g.presentationTime(), shot=e.actor(e.hull).firedAt;
    expect(std::abs(start-shot)<.001f,"Catch-up encounter did not discharge on its first tick");
    const WorldFx *flash=nullptr,*smoke=nullptr,*staged=nullptr;
    for(const auto& fx:w.effects){
        if(fx.kind==FxKind::Blast&&fx.seed==stagedSeed)staged=&fx;
        if(fx.kind==FxKind::Flash&&fx.material==Mat::Steel)flash=&fx;
    }
    if(flash)for(const auto& fx:w.effects){
        if(fx.kind==FxKind::Smoke&&len(fx.pos-flash->pos)<.02f)smoke=&fx;
    }
    expect(flash&&smoke&&staged,"Missing muzzle flash, muzzle smoke or staged impact in catch-up queue");
    const auto fresh=flash->liveAge(shot+.02f,.14f), cloud=smoke->liveAge(display,3.8f);
    expect(fresh&&std::abs(*fresh-.02f)<.001f,"Flash lost its live interval at discharge");
    expect(!flash->liveAge(display,.14f),"Catch-up frame replayed an expired muzzle flash");
    expect(cloud&&std::abs(*cloud-.32f)<.001f,"Smoke restarted or advanced beyond the presented pose");
    expect(staged->liveAge(display,.94f)==0.f,"A simulation tick backdated an external impact");
    out<<"  4x catch-up: expired muzzle flash omitted, smoke age "<<*cloud<<"s, staged impact fresh.\n";
}

void magazineAndShelter(Encounter& e,std::ostream& out){
    const V2 start=e.actor(e.foot).pos,mark=start+V2{0,-.95f},goal=start+V2{7,0};
    // Low wall beside, not across, the travel lane. The firing mark is on
    // the other side of the squad so these volleys don't excavate its cover.
    int wallZ=int((start.z+.82f)*BrickEdge);
    e.wall(20*8,25*8,wallZ,wallZ+2,24,Mat::Brick);
    e.order(e.foot,Action::FireGround,mark);
    int fired=0;float last=e.actor(e.foot).firedAt;
    for(int i=0;i<160&&e.actor(e.foot).squadState.volleys>0;++i){
        e.step();auto& u=e.actor(e.foot);
        if(u.firedAt!=last){++fired;last=u.firedAt;e.order(e.foot,Action::FireGround,mark);}
    }
    expect(fired>1&&e.actor(e.foot).squadState.volleys==0,"Volleys never depleted the squad magazine");
    // Leave the repeated trigger queued while empty; an order acknowledgment
    // mustn't play recoil or count as a shot.
    for(int i=0;i<7;++i){e.step();expect(e.actor(e.foot).firedAt==last,"Repeated ground-fire bypassed the magazine change");}
    float reload=e.actor(e.foot).reloadAt;
    expect(reload>last&&reload<=e.g.presentationTime()+.001f,"Magazine change has no distinct pose interval");
    e.order(e.foot,Action::Move,goal);
    bool memberSheltered=false,memberRejoined=false;int shelteredMember=-1;
    bool settled=false,left=false;float crest=0;
    for(int i=0;i<65;++i){
        auto before=e.actor(e.foot).pos;float previous=e.actor(e.foot).travelPhase;
        e.step();auto& u=e.actor(e.foot);float dist=len(u.pos-before);
        expect(std::abs((u.travelPhase-previous)-dist)<.002f,"Walking phase advanced independently of actual movement");
        expect(u.firedAt==last,"Squad replayed the interrupted trigger during movement");
        for(int m=0;m<u.members;++m){
            const auto& feet=u.squadState.walk.members[m];
            const float distance=len(feet.current.pos-feet.previous.pos);
            expect(std::abs(feet.current.travelPhase-feet.previous.travelPhase-distance)<.003f,
                   "Displayed member cadence disagrees with its own accepted displacement");
            if(feet.current.cover>.43f&&distance<.04f&&feet.current.pos.x<25.2f){
                memberSheltered=true;shelteredMember=m;
            }
            if(m==shelteredMember&&feet.current.pos.x>25.5f&&distance>.035f)memberRejoined=true;
        }
        crest=std::max(crest,u.cover);
        if(u.cover>.45f&&dist<.001f&&len(u.pos-goal)>2){
            expect(len(u.goal-goal)<.01f,"Taking cover replaced the player's destination");settled=true;
        }
        if(settled&&u.pos.x>25.8f&&dist>.05f)left=true;
        if(left&&len(goal-u.pos)<.45f&&!u.moving&&u.cover<.01f)break;
    }
    expect(settled&&left&&len(e.actor(e.foot).pos-goal)<.45f&&e.actor(e.foot).cover<.01f,
        "Squad never sheltered at the wall, left cover, or completed its original move");
    expect(memberSheltered&&memberRejoined,"No individual lowered at the wall then resumed the ordered route");
    e.order(e.foot,Action::FireGround,e.actor(e.foot).pos+V2{0,1});
    for(int i=0;i<30&&e.actor(e.foot).firedAt==last;++i)e.step();
    expect(e.actor(e.foot).firedAt>=reload+1.599f,"Squad failed to resume firing after a full magazine change");
    out<<"  "<<fired<<" volleys; reload at "<<reload<<"s; adjacent cover peak "<<crest
       <<"; move completed at ("<<e.actor(e.foot).pos.x<<','<<e.actor(e.foot).pos.z<<").\n";
}

void throwCase(Encounter& e,std::ostream& out){
    const V2 hand{18,29},mark=hand+V2{4.8f,0};
    e.place(e.foot,Kind::Rifle,hand);e.place(e.foe,Kind::Rifle,mark);e.place(e.wing,Kind::Rifle,mark+V2{0,1.05f});
    // The defenders have already spent their tokens in this saved encounter.
    e.actor(e.foe).squadState.grenadeStock=e.actor(e.wing).squadState.grenadeStock=0;
    e.place(e.hull,Kind::Jammer,mark+V2{-.3f,-.75f});
    int stock=e.actor(e.foot).squadState.grenadeStock;
    for(int i=0;i<12;++i){e.step();expect(e.g.grenades.empty()&&e.actor(e.foot).throwAt<0,"Squad wound up amid allies");}
    e.place(e.hull,Kind::Jammer,{14,29});
    for(int i=0;i<30&&e.actor(e.foot).squadState.windingAt==0;++i)e.step();
    expect(e.actor(e.foot).squadState.windingAt!=0&&e.g.grenades.empty(),"No visible pre-release wind-up");
    // A new one-voxel wall hides the entire contact before release. Cached
    // sight map data must not let the pending action complete through it.
    int mid=int((hand.x+2)*BrickEdge);
    auto shutter=[&](int x,Mat mat){e.wall(x,x+1,27*8,32*8,48,mat);};
    shutter(mid,Mat::Concrete);
    for(int i=0;i<10;++i){e.step();expect(e.g.grenades.empty()&&!e.burst(),"Hidden contact released a pending throw");}
    expect(e.actor(e.foot).throwAt<0&&e.actor(e.foot).squadState.grenadeStock==stock,"Interrupted throw lost its token or kept animating");
    shutter(mid,Mat::Air);
    for(int i=0;i<40&&e.g.grenades.empty();++i)e.step();
    expect(e.g.grenades.size()==1&&e.g.grenades.front().owner==0,"Cleared sight line did not release one grenade");
    float wind=e.actor(e.foot).throwAt,release=e.g.presentationTime();
    expect(std::abs(release-wind-SquadState::Windup)<.012f&&e.actor(e.foot).squadState.grenadeStock==stock-1,
        "Token was not consumed at the end of the wind-up");
    V3 origin=e.g.grenades.front().origin,prev=origin;float apex=origin.y,damages[2]={};bool impact=false;
    for(int i=0;i<12&&!impact;++i){
        expect(!e.g.grenades.empty(),"Grenade disappeared without reaching a surface or its mark");
        const auto& q=e.g.grenades.front();
        expect(len(q.previous-prev)<.002f&&q.pos.x>q.previous.x,"Grenade trajectory skipped or ran backwards");
        prev=q.pos;apex=std::max(apex,prev.y);
        float hp[]={e.actor(e.foe).hp,e.actor(e.wing).hp};e.step();
        impact=e.burst();damages[0]=hp[0]-e.actor(e.foe).hp;damages[1]=hp[1]-e.actor(e.wing).hp;
    }
    expect(impact&&e.g.grenades.empty()&&apex>origin.y+.75f&&damages[0]>0&&damages[1]>0,
        "Released arc did not burst and damage both exposed squads on impact");
    // Reissue a guard after impact. It must not refill stock or bypass cooldown.
    e.order(e.foot,Action::Stop);
    for(int i=0;i<20;++i){e.step();expect(e.actor(e.foot).throwAt==wind&&e.g.grenades.empty(),"Repeated order erased throw cooldown");}
    for(int i=0;i<100&&e.g.grenades.empty();++i)e.step();
    expect(e.g.grenades.size()==1&&e.actor(e.foot).squadState.grenadeStock==0,"Second and final token did not enter flight");
    // Close a shutter *after release*, close enough to both targets for splash.
    // Flight must burst on the near face, without damaging through one voxel.
    int face=int((mark.x-.72f)*BrickEdge);shutter(face,Mat::Concrete);
    float hp[]={e.actor(e.foe).hp,e.actor(e.wing).hp};bool blocked=false;
    for(int i=0;i<10&&!e.g.grenades.empty();++i){
        e.step();for(auto& fx:e.g.world.effects)if(fx.kind==FxKind::Blast&&fx.material==Mat::Fabric)
            blocked=fx.pos.x<face*Pitch&&fx.pos.x>face*Pitch-.1f;
    }
    expect(blocked&&e.actor(e.foe).hp==hp[0]&&e.actor(e.wing).hp==hp[1],"In-flight token or its area effect crossed the shutter");
    shutter(face,Mat::Air);
    for(int i=0;i<76;++i){e.step();expect(e.g.grenades.empty()&&!e.burst(),"Spent grenade stock replenished on cooldown");}
    out<<"  Wind-up "<<wind<<"s -> release "<<release<<"s, arc rise "<<apex-origin.y<<", simultaneous HP loss "
       <<damages[0]<<"/"<<damages[1]<<". New wall intercepted the second throw; no third token.\n";
    // Restore the defender's own encounter in open ground. The earlier
    // priority contact was a jammer (not a throwable target); both contacts
    // here are visible enemy squads, with no ally in the landing area.
    const V2 defender{38,36},contact=defender-V2{4.8f,0};
    e.place(e.foe,Kind::Rifle,defender);e.place(e.wing,Kind::Rifle,defender+V2{0,8});
    e.place(e.foot,Kind::Rifle,contact);e.place(e.hull,Kind::Rifle,contact+V2{0,1});
    e.actor(e.hull).squadState.grenadeStock=0;
    e.actor(e.foe).squadState.grenadeStock=1;
    for(int i=0;i<35&&!e.actor(e.foe).squadState.windingAt;++i)e.step();
    Id winding=e.actor(e.foe).squadState.windingAt;
    expect((winding==e.foot||winding==e.hull)&&e.g.grenades.empty()&&e.actor(e.foe).squadState.grenadeStock==1,
        "Defender did not start winding up against an exposed squad with an unspent token");
    e.actor(e.foe).hp=0;
    for(int i=0;i<16;++i){e.step();expect(!e.g.unit(e.foe)&&e.g.grenades.empty()&&!e.burst(),"A dead thrower completed a pending action");}
    out<<"  Pending throw canceled on actor loss without a delayed burst.\n";
}
} // namespace

bool animation(std::ostream& out){
    try{
        // Exercise the same asset-bound release socket as a rendered battle.
        // Headless-only runs otherwise never publish a fitted rig.
        {std::vector<MeshVertex> v;std::vector<uint32_t> i;std::vector<MeshRange> r;unitMeshAtlas(v,i,r);}
        frameCadence();
        catchupEffects(out);Encounter e;tankCase(e,out);magazineAndShelter(e,out);throwCase(e,out);return true;
    }
    catch(const std::exception& ex){out<<"  Animation encounter: "<<ex.what()<<'\n';return false;}
}
} // namespace fgcheck
