#include "tank_secondary.hpp"
#include "activity_light.hpp"
#include "clay_encounter.hpp"
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
const V2 lane{36.5f,35.5f};
struct Field {
    Game g;std::array<Id,8> slots{};
    Field(){
        Config c;c.side=2;c.climate=Climate::Clear;
        deployClayEncounter(g,c,{"Tank range",{{46,168},{138,168},{138,16},{46,16}}},184,[&](World& w){
            wall(Mat::Concrete);w.freezeSurvey();wall(Mat::Air); // the saved chart predates the breach
        });
        // Remove AI planning objectives, not the controllers, fog grid, weapons or clocks.
        g.buildings.clear();g.orbit.comms.fill(true);
        for(const auto& u:g.units)slots[2*u.owner+(u.kind==Kind::Tank)]=u.id;
        for(int j=0;j<8;++j){need(slots[j]!=0,"Missing starting controller");park(j);}
    }
    Unit& actor(int i){for(auto& u:g.units)if(u.id==slots[i])return u;throw std::runtime_error("Lost encounter actor");}
    void order(int i,Action a,V2 to={},Id mark=0){auto& u=actor(i);Order o;o.units={u.id};o.action=a;o.point=to;o.target=mark;
        auto r=g.issue(u.owner,o);if(!r.ok)throw std::runtime_error(r.message);}
    Unit& place(int i,Kind k,V2 p){auto& u=actor(i);u.kind=k;u.pos=p;u.y=2+(spec(k).airborne?7.f:0.f);
        u.yaw=u.turret=u.secondaryYaw=u.secondaryPitch=0;u.members=k==Kind::Rifle?5:k==Kind::AntiTank?3:1;u.hp=spec(k).hp;
        u.linked=true;order(i,Action::Stop);return u;}
    void park(int i){place(i,Kind::Recon,{8.f+1.75f*i,8.f});}
    void step(float dt=SimulationStep){g.world.effects.clear();g.sounds.clear();g.step(dt);}
    void ticks(int n){while(n--)step();}
    const WorldFx* from(FxKind k,Id id)const{for(const auto& fx:g.world.effects)if(fx.kind==k&&fx.source.actor==id)return &fx;return nullptr;}
    bool audible(Cue k,V2 p)const{for(const auto& s:g.sounds)if(s.cue==k&&len(p-s.pos)<1.4f)return true;return false;}
    void wall(Mat material){const int x=int((lane.x+3)*BrickEdge);
        for(int y=16;y<54;++y)for(int z=int((lane.z-3)*BrickEdge);z<int((lane.z+3)*BrickEdge);++z)g.world.set(x,y,z,material);}
};

// A moving section crosses the tank's right sector while its paid primary
// order remains due north. A second commander on our team moves infantry on
// the other flank; a closer enemy vehicle is a tempting but invalid roof mark.
void dual(Field& f,Faction family,std::ostream& out){
    auto& g=f.g;g.players[0].faction=family;
    // Let the previous encounter's primary and burst recover while the lane is empty.
    for(int j=0;j<8;++j)f.park(j);
    f.ticks(82);
    Unit& tank=f.place(1,Kind::Tank,lane);const float initialMain=tank.firedAt;
    Unit& foot=f.place(4,int(family)%2?Kind::AntiTank:Kind::Rifle,lane+V2{6.1f,-1.3f});
    Unit& friendFoot=f.place(2,Kind::Rifle,lane+V2{-5,-1});
    f.ticks(6); // publish real team sight before issuing the explicit order
    Unit& main=f.place(5,Kind::Jammer,lane+V2{0,12});main.hp=2000.f;
    Unit& other=f.place(7,Kind::Jammer,lane+V2{1,-5});
    const auto mainPos=main.pos,start=foot.pos;const float friendHP=friendFoot.hp,otherHP=other.hp;
    // Start the encounter with fresh samples for the timing measurements.
    f.order(1,Action::Attack,{},main.id);f.order(4,Action::Move,start+V2{0,2.5f});
    f.order(2,Action::Move,friendFoot.pos+V2{0,-3});
    const float begin=g.time,beforeHP=foot.hp;float previous=tank.secondaryFiredAt,prevMain=tank.firedAt;
    std::vector<float> pulses,mains;int chips=0,cloth=0,voices=0;bool movedWhileFiring=false;
    for(int i=0;i<81;++i){
        const float t=g.time,oldYaw=tank.secondaryYaw,oldHP=foot.hp;
        f.step(.5f*SimulationStep);
        need(g.time==t&&foot.hp==oldHP&&tank.secondaryYaw==oldYaw&&tank.secondaryFiredAt==previous,"Half pace advanced a full attack early");
        f.step(.5f*SimulationStep);
        if(tank.firedAt!=prevMain){mains.push_back(tank.firedAt);prevMain=tank.firedAt;}
        if(tank.secondaryFiredAt!=previous){
            previous=tank.secondaryFiredAt;pulses.push_back(previous);
            auto* burst=f.from(FxKind::RoofPulse,tank.id);auto* tracer=f.from(FxKind::Tracer,tank.id);
            const auto tip=tankSecondaryMuzzle(tank.previous,family,g.world);
            need(burst&&tracer&&f.from(FxKind::Casing,tank.id)&&len(tip-burst->pos)<.001f&&len(tip-(tracer->pos+tracer->velocity))<.001f,"Burst/tracer did not leave the illustrated release pose");
            need(len(xz(tracer->pos)-foot.previous.pos)<1.6f&&std::abs(tank.previous.secondaryYaw-tank.previous.turret)>.7f,"Roof traced the primary, a friendly unit, or an unrelated vehicle");
            if(const auto* fx=f.from(FxKind::Chips,foot.id)){++chips;need(fx->material==Mat::Clay&&std::abs(fx->pos.y-2)<.14f,"Ground stitch ignored the actual struck surface");}
            if(f.from(FxKind::Dust,foot.id))++cloth;
            movedWhileFiring|=foot.moving;
        }
        for(const auto& s:g.sounds)if(s.cue==Cue::Rifle&&len(s.pos-lane)<1.4f){++voices;need(s.gain<.5f,"Roof audio drowned the rifle pool");}
        need(len(tank.pos-lane)<.02f&&len(tank.goal-mainPos)<.03f&&std::abs(tank.turret)<.03f,"Secondary fire stole the primary order/traverse");
    }
    need(mains.size()==2&&mains.front()>=begin-.01f&&mains.front()>initialMain&&main.hp<2000,"Ordered cannon did not continue firing on its own target");
    const float reload=weaponSpec(Kind::Tank,family,false,main.kind)->reloadSeconds;
    need(std::abs((mains[1]-mains[0])-reload)<=SimulationStep+.01f,"Roof mount shortened or consumed the cannon reload");
    bool quick=false,rest=false;for(size_t i=1;i<pulses.size();++i){float gap=pulses[i]-pulses[i-1];quick|=gap>.12f&&gap<.32f;rest|=gap>.9f;}
    need(quick&&rest&&chips&&cloth&&voices>0&&size_t(voices)<pulses.size()&&movedWhileFiring&&len(foot.pos-start)>1.f,"Missing moving engagement, burst recovery, strike, or modest burst voice");
    need(foot.hp<beforeHP&&friendFoot.hp==friendHP&&other.hp==otherHP,"Independent mount failed to isolate opposing infantry damage");
    out<<"  "<<label(family)<<": cannon interval "<<mains[1]-mains[0]<<" s, "<<pulses.size()<<" secondary pulses / "<<voices<<" rifle cues; infantry HP loss "<<beforeHP-foot.hp<<".\n";
    const float last=tank.secondaryFiredAt;
    f.place(4,foot.kind,lane+V2{9.5f,0});const float distantHP=foot.hp;
    f.ticks(18);
    need(g.visibleTo(tank.owner,foot.pos)&&tank.secondaryFiredAt==last&&foot.hp==distantHP,"Roof pursued a visible section beyond its close sector");
}

// Interrupt a real ground burst with an aircraft order on the opposite flank.
// The same physical swivel has to swing across and elevate before its retained
// AA flight may leave. It cannot kick the heavy barrel or finish the foot burst.
void airHandoff(Field& f,Faction family){
    auto& g=f.g;for(int j=0;j<8;++j)f.park(j);
    g.players[1].faction=family;
    auto& tank=f.place(3,Kind::Tank,lane);auto& foot=f.place(4,Kind::Rifle,lane+V2{-6.1f,0});
    const float prior=tank.secondaryFiredAt,cannon=tank.firedAt;
    for(int i=0;i<25&&tank.secondaryFiredAt==prior;++i)f.step();
    need(tank.secondaryFiredAt>prior&&f.from(FxKind::Tracer,tank.id),"No infantry burst to hand off");
    auto& air=f.place(6,Kind::Recon,lane+V2{7.3f,1});air.hp=500;
    const float heldHP=foot.hp;const auto issued=g.time;
    f.order(3,Action::Attack,{},air.id);
    std::vector<float> releases;
    for(int i=0;i<36&&releases.size()<2;++i){
        float previous=tank.secondaryFiredAt;f.step();
        need(foot.hp==heldHP&&tank.firedAt==cannon&&!f.from(FxKind::Flash,tank.id)&&!f.audible(Cue::Cannon,lane),"AA order shared its mount with infantry or kicked the cannon");
        if(previous==tank.secondaryFiredAt)continue;
        const auto* burst=f.from(FxKind::RoofPulse,tank.id);const auto& at=tank.previous;
        const V3 tip=tankSecondaryMuzzle(at,family,g.world),axis=tankSecondaryAxis(at.secondaryYaw,at.secondaryPitch);
        const auto shot=std::find_if(g.shots.begin(),g.shots.end(),[&](const Shot& s){return s.owner==tank.owner&&s.source==Kind::Tank&&s.roof;});
        need(burst&&std::abs(burst->born-tank.secondaryFiredAt)<.001f&&len(burst->pos-tip)<.001f&&axis.y>.25f&&dot(axis,burst->velocity)>.999f&&
             shot!=g.shots.end()&&len(shot->prev-tip)<.001f&&dot(axis,norm(shot->pos-tip))>.90f&&shotStrength(*shot)<1.f&&
             f.audible(Cue::Rifle,lane),"AA flash, light flight and sound did not leave the elevated painted muzzle");
        releases.push_back(tank.secondaryFiredAt);
    }
    const float reload=weaponSpec(Kind::Tank,family,false,Kind::Recon)->reloadSeconds;
    need(releases.size()==2&&releases[0]>issued+.2f&&std::abs(releases[1]-releases[0]-reload)<=SimulationStep+.01f&&air.hp<500,"Aircraft order skipped traverse, lost its original fire cycle, or never damaged the drone");
    f.park(6);f.order(3,Action::Stop);
    const float last=tank.secondaryFiredAt;
    for(int i=0;i<30&&tank.secondaryFiredAt==last;++i)f.step();
    need(tank.secondaryFiredAt>last&&tank.firedAt==cannon&&foot.hp<heldHP&&f.from(FxKind::Tracer,tank.id),"Roof did not hand back to infantry after releasing the aircraft");
}

void interrupted(Field& f,std::ostream& out){
    for(int j=0;j<8;++j)f.park(j);f.ticks(82);
    auto& u=f.place(1,Kind::Tank,lane);auto& mark=f.place(4,Kind::Rifle,lane+V2{6.5f,0});
    auto& ally=f.place(3,Kind::Jammer,lane+V2{2.2f,0});
    const float before=u.secondaryFiredAt,full=mark.hp;
    f.ticks(18);
    need(u.secondaryFiredAt==before&&mark.hp==full&&u.firedAt<f.g.time-1.8f,"Friendly vehicle failed to screen the section, or both channels shot an automatic infantry mark");
    f.wall(Mat::Concrete);f.order(3,Action::Move,ally.pos+V2{0,-5});f.ticks(23);
    need(len(ally.pos-(lane+V2{2.2f,0}))>3&&mark.hp==full&&u.secondaryFiredAt==before,"Roof fired through the edited one-voxel wall");
    f.wall(Mat::Air);
    for(int i=0;i<22&&u.secondaryFiredAt==before;++i)f.step();
    need(u.secondaryFiredAt>before&&mark.hp<full,"A real opening did not expose infantry");
    const auto tip=tankSecondaryMuzzle(u.previous,f.g.players[u.owner].faction,f.g.world);
    auto* hit=f.from(FxKind::Tracer,u.id);need(hit&&f.g.world.castSurvey({tip,hit->pos-tip},len(hit->pos-tip)).hit,"Opening also destroyed the immutable surveyed wall");
    const float at=u.secondaryFiredAt,paused=f.g.presentationTime(),hp=mark.hp,yaw=f.g.pose(u).secondaryYaw;
    for(int i=0;i<10;++i)f.step(0);
    need(paused==f.g.presentationTime()&&yaw==f.g.pose(u).secondaryYaw&&u.secondaryFiredAt==at&&mark.hp==hp&&f.g.sounds.empty()&&f.g.world.effects.empty(),"A paused burst moved, hit, or queued an event");
    f.wall(Mat::Rock);f.ticks(15);
    need(u.secondaryFiredAt==at&&mark.hp==hp,"Cached contact fired a later pulse through new terrain during the burst");
    f.wall(Mat::Air);f.ticks(15);need(u.secondaryFiredAt>at,"Cleared terrain failed to release the interlock");
    // Explicit targeting is different from automatic selection: use the cannon
    // when ordered to, but never add roof hits to that very same infantry mark.
    const float last=u.secondaryFiredAt;f.order(1,Action::Attack,{},mark.id);f.step();
    need(u.firedAt>=f.g.time-SimulationStep-.01f&&u.secondaryFiredAt==last&&!f.from(FxKind::RoofPulse,u.id),"Explicit infantry order no longer used only the ordered primary");
    out<<"  Moving allied screen, surveyed wall breach, pause during burst, live terrain reclosure, explicit primary precedence.\n";
}

void silhouetteAndLoss(Field& f,std::ostream& out){
    auto& g=f.g;for(int j=0;j<8;++j)if(g.unit(f.slots[j]))f.park(j);
    f.ticks(20);g.orbit.recon[0]=true; // shared observation cannot grant a firing lane
    // Align the lane just shy of a cell edge. The supported point of a
    // diagonal brick pier sticks into this row, but none of its voxels do.
    auto& tank=f.place(3,Kind::Tank,lane+V2{0,7});const auto family=g.players[tank.owner].faction;
    Pose at{tank.pos,tank.y};V3 pivot=tankSecondaryPivot(at,family,g.world);
    float z=(std::floor(pivot.z/Pitch)+1)*Pitch-.006f;
    tank.pos.z+=z-pivot.z;at.pos=tank.pos;pivot=tankSecondaryPivot(at,family,g.world);
    V2 far{xz(pivot)+V2{5.8f,0}};
    auto& squad=f.place(6,Kind::Rifle,far);squad.members=1;squad.hp=15;
    const V3 along=norm(V3{1,0,1}),across{along.x,0,-along.z};const float side=.44f;
    const V3 pier{(std::floor((pivot.x+2.85f)/Pitch)+.5f)*Pitch,2.65f,z-.027f+side*std::sqrt(2.f)};
    auto paint=[&](Mat mat){for(int iz=int((pier.z-.72f)/Pitch);iz<=int((pier.z+.72f)/Pitch);++iz)
        for(int ix=int((pier.x-.72f)/Pitch);ix<=int((pier.x+.72f)/Pitch);++ix)for(int iy=16;iy<36;++iy){
            V3 d=V3{(ix+.5f)*Pitch,(iy+.5f)*Pitch,(iz+.5f)*Pitch}-pier;
            if(std::abs(dot(d,along))<side&&std::abs(dot(d,across))<side&&std::abs(d.y)<.62f)g.world.set(ix,iy,iz,mat);
        }};
    paint(Mat::Brick);g.world.addShellShape({{pier.x,pier.y,pier.z,0},{along.x*side,0,along.z*side,float(Mat::Brick)},
        {0,.62f,0,0},{across.x*side,0,across.z*side,0}});
    const V3 point{far.x,2.44f,far.z},delta=point-pivot;const Ray ray{pivot,delta};
    need(!g.world.cast(ray,len(delta)).hit&&g.world.castView(ray,len(delta),false,g.air,g.config.biome,g.time).material==Mat::Brick,
        "Pier did not isolate an intact architectural surface outside its occupied voxels");
    const float before=tank.secondaryFiredAt;f.ticks(18);
    need(tank.secondaryFiredAt==before&&squad.hp==15,"A clear voxel ray let the roof fire through an oblique live surface");
    paint(Mat::Air);for(int i=0;i<28&&tank.secondaryFiredAt==before;++i)f.step();
    need(tank.secondaryFiredAt>before&&squad.hp<15,"Erasing the pier support failed to reopen the lane");

    // Restore a full held section. Four members (including the tail) stand
    // behind a slab, while station 1 is exposed near its end. The next HP
    // threshold must remove station 1, not quietly substitute the last slot.
    f.place(6,Kind::Rifle,far);f.step();
    auto& w=squad.squadState.walk;
    for(int i=0;i<5;++i){
        auto& m=w.members[i];m.current.pos=far+V2{0,i==1?2.05f:-.85f+.40f*i};m.current.travelPhase=1.1f+i;
        m.previous=m.current;m.nextPause=100000+i;
    }
    w.spread=2.1f;
    auto& tail=w.members[4];const V2 survivor=tail.current.pos,exposed=w.members[1].current.pos;const float phase=tail.current.travelPhase;
    const int x=int((far.x-.72f)/Pitch);
    for(int zz=int((far.z-1.6f)/Pitch);zz<=int((far.z+1.15f)/Pitch);++zz)for(int y=16;y<42;++y)g.world.set(x,y,zz,Mat::Brick);
    squad.hp=spec(Kind::Rifle).hp*.8f+1.f;
    for(int i=0;i<40&&squad.members==5;++i)f.step();
    need(squad.members==4&&!g.casualties.empty(),"Exposed member did not fall at the section loss threshold");
    const auto& loss=g.casualties.back();const auto& promoted=w.members[1];
    need(loss.loss.actor==squad.id&&loss.loss.member==1&&len(xz(loss.pos)-exposed)<.001f&&
         len(loss.loss.previous.pos-exposed)<.001f&&len(loss.loss.current.pos-exposed)<.001f&&
         promoted.identity==4&&len(promoted.previous.pos-survivor)<.001f&&len(promoted.current.pos-survivor)<.001f&&
         promoted.current.travelPhase==phase&&promoted.nextPause==100004,"Casualty or promoted survivor acquired another member's stride/route state");
    const auto* flash=f.from(FxKind::RoofPulse,tank.id);const auto* casing=f.from(FxKind::Casing,tank.id);
    need(flash&&casing&&!f.from(FxKind::Burst,tank.id),"A roof pulse scheduled an infantry-style volley");
    const WorldFx pulse=*flash,brass=*casing;const Id id=tank.id,squadId=squad.id;const float hp=squad.hp;tank.hp=0;
    f.step();const float age=g.presentationTime()-pulse.born;
    struct Sample {struct Four{float x,y,z,w;} originAge,velocityStrength;unsigned kind,seed;};
    View view;view.screen=Screen::Battle;view.camera.center=pulse.pos;
    auto light=[&](float t){Sample emitter{{pulse.pos.x,pulse.pos.y,pulse.pos.z,t},{0,0,0,pulse.strength},unsigned(pulse.kind),pulse.seed};
        return collectActivityLights(g,view,std::array<Sample,1>{emitter}).color[0].strength;};
    need(!g.unit(id)&&!f.from(FxKind::RoofPulse,id)&&age>=.09f&&!pulse.liveAge(g.presentationTime(),afx::duration(pulse.kind))&&
         brass.liveAge(g.presentationTime(),afx::duration(brass.kind))&&light(0)>0&&light(age)==0&&g.unit(squadId)&&g.unit(squadId)->hp==hp,
         "The dead tank flashed/lit a later beat or removed a legitimately ejected casing");
    out<<"  Supported oblique pier (empty voxel lane) denied fire until breached; station 1 fell while sheltered station 4 kept its stride. Dead roof had no second flash/light; brass persisted.\n";
}

void fogAndDeath(Field& f,std::ostream& out){
    auto& g=f.g;for(int j=0;j<8;++j)if(g.unit(f.slots[j]))f.park(j);
    // Two commanders can share team sight. Give the test a third team so an
    // entire observed-vs-unobserved fight can take place away from viewer 0.
    g.players[3].team=2;g.orbit.comms.fill(false);g.orbit.recon[0]=true;
    f.ticks(8); // Publish the new team masks and finish the previous ordered projectile before restoring actors.
    need(g.shots.empty()&&!g.visibleTo(2,lane)&&g.visibleTo(0,lane),"Encounter did not start with viewer-only sight");
    auto& u=f.place(5,Kind::Tank,lane);auto& target=f.place(6,Kind::Rifle,lane+V2{6,0});
    const float hp=target.hp,stamp=u.secondaryFiredAt;f.ticks(17);
    need(g.visibleTo(0,target.pos)&&!g.visibleTo(u.owner,target.pos)&&u.secondaryFiredAt==stamp&&target.hp==hp,"Enemy mount targeted using the local viewer's intelligence");
    g.orbit.recon[0]=false;g.orbit.comms[g.players[u.owner].team]=true;
    bool hidden=false;for(int i=0;i<29;++i){const float last=u.secondaryFiredAt;f.step();if(u.secondaryFiredAt!=last&&!g.visibleTo(0,lane)){
        hidden=true;need(!f.from(FxKind::RoofPulse,u.id)&&!f.from(FxKind::Tracer,u.id)&&!f.audible(Cue::Rifle,lane),"Unwitnessed shot disclosed its source in fog");}}
    need(hidden&&target.hp<hp,"Opponent did not engage using its own sight outside viewer fog");
    const float health=target.hp;Id id=u.id,mark=target.id;u.hp=0;
    for(int i=0;i<18;++i){f.step();need(!g.unit(id)&&!f.from(FxKind::Tracer,id)&&g.unit(mark)&&g.unit(mark)->hp==health,"Dead mount completed a queued burst");}
    out<<"  Viewer-only intel withheld fire. Opponent intel enabled unseen contact without exposing a tracer or rifle cue; loss cancelled remaining pulses.\n";
}
}
bool tankSecondary(std::ostream& out){
    try{Field field;for(int i=0;i<int(vf::Faction::Count);++i){dual(field,vf::Faction(i),out);airHandoff(field,vf::Faction(i));}
        out<<"  All four mounts handed infantry -> airborne -> infantry; elevated releases retained AA travel and cadence without cannon recoil.\n";
        interrupted(field,out);silhouetteAndLoss(field,out);fogAndDeath(field,out);return true;}
    catch(const std::exception& e){out<<"  Tank secondary: "<<e.what()<<'\n';return false;}
}
} // namespace fgcheck
