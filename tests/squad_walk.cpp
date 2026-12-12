#include "app.hpp"
#include "clay_encounter.hpp"
#include <filesystem>
#include <fstream>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
namespace fs=std::filesystem;
void need(bool ok,const std::string& reason){if(!ok)throw std::runtime_error(reason);}
struct Evidence {
    fs::path dir;HWND window=nullptr;Renderer renderer;View view;std::ofstream soles;
    explicit Evidence(const fs::path& base){
        if(base.empty())return;
        dir=base/"squad-walk";fs::create_directories(dir);
        soles.open(dir/"soles.csv");soles<<"scenario,tick,index,x,y,z,yaw,stride,speed,cover\n";
        window=CreateWindowExW(0,L"STATIC",L"Fieldglass foot traffic",WS_OVERLAPPEDWINDOW,0,0,900,620,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        need(window!=nullptr,"Could not open locomotion camera");std::string error;need(renderer.init(window,900,620,error),error);
        view.width=900;view.height=620;view.screen=Screen::Battle;view.sampling=0;view.cleanView=true;view.shadows=true;
        view.camera.span=6.1f;view.camera.yaw=-.86f;view.camera.elevation=.75f;
    }
    ~Evidence(){if(window)DestroyWindow(window);}
    void record(const char* name,int tick,const Unit& u){if(!window)return;for(int i=0;i<u.members;++i){
        const auto& m=u.squadState.walk.members[i].current;soles<<name<<','<<tick<<','<<i<<','<<m.pos.x<<','<<m.y<<','<<m.pos.z<<','<<m.yaw<<','<<m.travelPhase<<','<<m.speed<<','<<m.cover<<'\n';}}
    void still(const char* name,Game& g,V2 center){if(!window)return;
        view.camera.center={center.x,g.world.ground(center)+.38f,center.z};renderer.draw(g,view,0);
        need(renderer.capture((dir/(std::string(name)+".bmp")).wstring()),"Could not capture locomotion frame");renderer.present(false);g.world.acknowledge();
    }
};
struct Lane {
    Game g;Id id=0;
    Lane(){Config cfg;cfg.climate=Climate::Clear;deployClayEncounter(g,cfg,{"Foot lane",{{13,13},{150,150}}});
        g.players[1].credits=0;g.orbit.comms[0]=true;
        for(auto& b:g.buildings){b.pos=g.map.starts[b.owner]+V2{b.kind==Build::HQ?0.f:5.6f,0};b.stamp=g.world.stamp(b.kind,b.pos,0,b.owner);}
        for(auto& u:g.units){if(u.kind==Kind::Rifle&&!u.owner){id=u.id;continue;}
            u.kind=Kind::Recon;u.pos=g.map.starts[u.owner]+V2{0,5};u.y=g.world.ground(u.pos)+7;u.hp=spec(u.kind).hp;u.members=1;}
        need(id!=0,"No deployed section for movement check");
    }
    Unit& actor(){for(auto& u:g.units)if(u.id==id)return u;throw std::runtime_error("Moving section lost");}
    void order(Action a,V2 goal={}){Order o;o.action=a;o.point=goal;o.units={id};auto reply=g.issue(0,o);need(reply.ok,"Move/stop rejected: "+reply.message);}
    void place(V2 q){auto& u=actor();u.pos=q;u.y=g.world.ground(q);u.yaw=u.turret=Pi*.5f;u.linked=true;order(Action::Stop);tick();}
    void tick(){g.world.effects.clear();g.sounds.clear();g.step(SimulationStep);need(g.status==Status::Running,"Premature match end in foot lane");}
    void wall(int x0,int x1,int z0,int z1,Mat m,int high=27){for(int z=z0;z<z1;++z)for(int x=x0;x<x1;++x)for(int y=16;y<high;++y)g.world.set(x,y,z,m);}
};
void inspect(const Unit& u,float& least){for(int i=0;i<u.members;++i){
    const auto& m=u.squadState.walk.members[i];float d=len(m.current.pos-m.previous.pos);
    need(d<.38f&&std::abs((m.current.travelPhase-m.previous.travelPhase)-d)<.001f,"A member snapped or kept stepping without translating");
    for(int j=0;j<i;++j){const auto& other=u.squadState.walk.members[j];
        V2 start=other.previous.pos-m.previous.pos,move=(other.current.pos-m.current.pos)-start;float dd=dot(move,move);
        float separation=len(start+move*(dd?sat(-dot(start,move)/dd):0));least=std::min(least,separation);
        need(separation>.28f,"Two bodies occupied the gate at the same instant");}
}}
void regrouped(const Unit& u,V2 goal){if(len(u.pos-goal)>=.46f||u.moving)throw std::runtime_error("Move to "+std::to_string(goal.x)+","+std::to_string(goal.z)+" left anchor at "+std::to_string(u.pos.x)+","+std::to_string(u.pos.z)+" with spread "+std::to_string(u.squadState.walk.spread));
    V2 f{std::sin(u.yaw),std::cos(u.yaw)},r{f.z,-f.x};
    for(int i=0;i<u.members;++i){auto s=formationSlot(u.kind,u.members,i);const auto& m=u.squadState.walk.members[i].current;V2 target=u.pos+r*s.x+f*s.z;
        if(len(m.pos-target)>=.11f||m.speed!=0)throw std::runtime_error("Member "+std::to_string(i)+" at "+std::to_string(m.pos.x)+","+std::to_string(m.pos.z)+", expected stationary at "+std::to_string(target.x)+","+std::to_string(target.z));}}
void gate(Lane& lane,Evidence& evidence,std::ostream& out){
    auto& g=lane.g;const int wallX=24*8+2,lo=21*8+1,hi=21*8+7;
    lane.wall(wallX,wallX+1,0,lo,Mat::Brick);lane.wall(wallX,wallX+1,hi,g.world.size*8,Mat::Brick);
    lane.place({18.5f,18.5f});V2 goal{30.5f,18.5f};lane.order(Action::Move,goal);
    std::array<int,5> crossed{};float least=5;int last=0;bool half=false;
    for(int t=1;t<=125;++t){lane.tick();auto& u=lane.actor();evidence.record("gate",t,u);inspect(u,least);
        for(int i=0;i<u.members;++i){auto& m=u.squadState.walk.members[i];
            if(m.previous.pos.x<(wallX+.5f)*Pitch&&m.current.pos.x>=(wallX+.5f)*Pitch){
                float f=((wallX+.5f)*Pitch-m.previous.pos.x)/(m.current.pos.x-m.previous.pos.x);
                float z=m.previous.pos.z+f*(m.current.pos.z-m.previous.pos.z);
                need(z>lo*Pitch+.13f&&z<hi*Pitch-.13f,"A sole crossed the unbroken one-voxel wall instead of the opening");
                if(!crossed[i]){crossed[i]=t;++last;}}
        }
        if(last&&last<u.members&&!half){
            auto prev=g.memberPose(u,0);g.step(.045f);auto mid=g.memberPose(u,0);const auto& now=u.squadState.walk.members[0].current;
            need(len(mid.pos-(prev.pos+(now.pos-prev.pos)*.45f))<.001f,"Independent sole skipped its half tick");
            evidence.still("01-gate-in-file",g,{24,21.5f});half=true;
        }
    }
    need(last==5&&half,"The full section never filed through the reachable narrow gate");regrouped(lane.actor(),goal);
    evidence.still("02-regrouped",g,lane.actor().pos);
    out<<"  All five traversed the 0.75-unit opening; crossing ticks ";for(int t:crossed)out<<t<<' ';out<<"minimum interpolated separation "<<least<<".\n";
    lane.wall(wallX,wallX+1,0,g.world.size*8,Mat::Air);
}
void blocked(Lane& lane,Evidence& evidence,std::ostream& out){
    auto& g=lane.g;const int wallX=24*8+2;
    lane.place({21,27.5f});V2 goal{34,27.5f};lane.order(Action::Move,goal);lane.tick();
    lane.wall(wallX,wallX+1,0,g.world.size*8,Mat::Brick,21); // below the old shoulder-height clearance probe
    for(int t=0;t<36;++t){lane.tick();auto& u=lane.actor();for(int i=0;i<u.members;++i)need(u.squadState.walk.members[i].current.pos.x<wallX*Pitch-.10f,"Member clipped a newly added low wall");}
    lane.order(Action::Stop);lane.tick();auto held=lane.actor().squadState.walk;
    lane.actor().turret+=.8f;
    for(int t=0;t<7;++t){g.step(0);lane.tick();for(int i=0;i<lane.actor().members;++i){auto m=lane.actor().squadState.walk.members[i].current;
        need(m.speed==0&&len(m.pos-held.members[i].current.pos)==0&&m.yaw==held.members[i].current.yaw&&m.travelPhase==held.members[i].current.travelPhase,"Issued Stop or zero delta slid or rotated a planted foot");}}
    const int slitLo=29*8-2,slitHi=29*8+2;
    lane.order(Action::Move,goal);lane.wall(wallX,wallX+1,slitLo,slitHi,Mat::Air,21);
    // No coarse navigation centre fits. The projected local-search endpoint
    // 3.5 units ahead lies inside this thick barrier, not in the offset tunnel.
    lane.wall(wallX,28*8,24*8,slitLo,Mat::Brick,21);lane.wall(wallX,28*8,slitHi,34*8,Mat::Brick,21);
    float least=5;bool captured=false;
    for(int t=0;t<115;++t){lane.tick();const auto& u=lane.actor();inspect(u,least);evidence.record("slit",t,u);
        for(int i=0;i<u.members;++i){auto m=u.squadState.walk.members[i].current;
            if(m.pos.x>(wallX+1)*Pitch&&m.pos.x<28.f){need(m.pos.z>slitLo*Pitch+.15f&&m.pos.z<slitHi*Pitch-.15f,"Body intersected the narrow passage sides");
                if(!captured){evidence.still("03-single-file-passage",g,{25,29});captured=true;}}}}
    need(captured,"No figure entered the reopened passage");
    regrouped(lane.actor(),goal);evidence.still("03-reopened-crossing",g,lane.actor().pos);
    lane.wall(wallX,wallX+1,0,g.world.size*8,Mat::Air,21);
    lane.wall(wallX,28*8,24*8,34*8,Mat::Air,21);
    out<<"  Added low wall held every sole for 36 ticks; stopped poses held for 7 ticks, then all walked the offset 0.5-wide tunnel through 3.75 units of masonry.\n";
}
void footprint(Lane& lane,std::ostream& out){
    auto& g=lane.g;lane.place({19.5f,37.5f});auto& u=lane.actor();auto p=u.squadState.walk.members[3].current.pos;
    V2 outward=norm(p-u.pos),site=p+outward*.67f;float yaw=std::atan2(outward.x,outward.z);
    need(!g.canBuild(0,Build::TankTrap,site,yaw),"Construction plot would clip a member beyond the selection anchor");
    lane.order(Action::Move,u.pos-outward*2.7f);for(int i=0;i<22;++i)lane.tick();
    need(g.canBuild(0,Build::TankTrap,site,yaw),"Vacated construction plot remained reserved");
    const auto stamp=g.world.stamp(Build::TankTrap,site,yaw,0);V2 start=site-outward*3,finish=site+outward*3;lane.place(start);lane.order(Action::Move,finish);
    bool threaded=false;
    for(int t=0;t<82;++t){lane.tick();const auto& section=lane.actor();threaded|=len(section.pos-site)<.32f;
        for(int i=0;i<section.members;++i){const auto& m=section.squadState.walk.members[i].current;
            for(float lift:{.02f,.20f,.38f,.55f})need(!g.world.belongs(stamp,{m.pos.x,m.y+lift,m.pos.z}),"A visible figure occupied the trap instead of passing around its beams");}}
    need(threaded,"Abstract foot movement lost its pass-through rule for tank traps");regrouped(lane.actor(),finish);
    out<<"  Plot denied until the outer member cleared it. The anchor crossed the finished trap without placing any figure in its beams.\n";
}
void interrupted(Lane& lane,std::ostream& out){
    auto& g=lane.g;
    lane.place({18,24.5f});auto m=lane.actor().squadState.walk.members[0].current;int x=int(m.pos.x*8),z=int(m.pos.z*8);
    lane.wall(x,x+1,z,z+1,Mat::Rubble,23);float old=g.world.walkOverlap(m.pos);need(old>0,"Fixture did not cover a planted boot");
    for(int t=0;t<15;++t){lane.tick();V2 p=lane.actor().squadState.walk.members[0].current.pos;float now=g.world.walkOverlap(p);
        need(now<=old+.001f&&len(p-m.pos)<.38f,"Member teleported or walked deeper into fallen rubble");old=now;m.pos=p;}
    need(old==0,"Member remained buried after a supported rubble column fell onto a planted boot");
    lane.wall(x,x+1,z,z+1,Mat::Air,23);
    V2 click{20.9375f,24.4375f};int cx=int(click.x*8),cz=int(click.z*8);lane.wall(cx,cx+1,cz,cz+1,Mat::Brick,22);
    lane.order(Action::Move,click);for(int t=0;t<65;++t)lane.tick();
    const auto& u=lane.actor();need(!u.moving&&len(u.pos-click)<1.f&&g.world.walkOverlap(u.pos)==0,"Off-centre solid destination kept the Move active");
    lane.wall(cx,cx+1,cz,cz+1,Mat::Air,22);
    out<<"  A planted member stepped clear of new rubble without snapping; a solid off-centre click finished beside the obstruction.\n";
}
void parkedGate(Lane& lane,std::ostream& out){
    auto& g=lane.g;const int x=24*8+2,lo=22*8+1,hi=22*8+7;V2 block{(x+.5f)*Pitch,22.5f},end=block+V2{6,0};
    lane.place(block-V2{5,0});lane.wall(x,x+1,0,lo,Mat::Brick);lane.wall(x,x+1,hi,g.world.size*8,Mat::Brick);
    auto it=std::find_if(g.units.begin(),g.units.end(),[&](const Unit& u){return u.owner==0&&u.id!=lane.id;});
    need(it!=g.units.end(),"No parked-vehicle fixture");auto id=it->id;it->pos=block;it->kind=Kind::Tank;it->y=g.world.ground(block);it->linked=true;
    Order stop;stop.action=Action::Stop;stop.units={id};need(g.issue(0,stop).ok,"Could not park the vehicle");
    g.sectors={{block+V2{1.25f,0},.65f,-1,-1,0}};lane.order(Action::Move,end);
    for(int t=0;t<74;++t){lane.tick();const auto& u=lane.actor();need(g.sectors.front().present!=0&&u.pos.x<block.x+1,"An unaccompanied squad anchor crossed a parked vehicle or claimed its sector");
        for(int i=0;i<u.members;++i)need(u.squadState.walk.members[i].current.pos.x<block.x,"A foot passed through the plugged doorway");}
    it=std::find_if(g.units.begin(),g.units.end(),[&](const Unit& u){return u.id==id;});it->kind=Kind::Recon;it->pos=g.map.starts[0]+V2{0,5};it->y=g.world.ground(it->pos)+7;
    for(int t=0;t<110;++t)lane.tick();
    regrouped(lane.actor(),end);g.sectors.clear();lane.wall(x,x+1,0,g.world.size*8,Mat::Air);
    out<<"  A parked vehicle held all five outside the sector for 74 ticks. Removing it released the same order.\n";
}
void spaceportGate(std::ostream& out){
    Lane lane;auto& g=lane.g;
    const int x=75*8+2;
    const V2 gate{(x+.5f)*Pitch,75.5f},port=gate+V2{5,0};
    lane.place(gate+V2{.5f,0});
    lane.wall(x,x+1,73*8,75*8+1,Mat::Brick);lane.wall(x,x+1,75*8+7,78*8,Mat::Brick);
    // Restore a stopped file just as the vehicle vacates the gate. The
    // marker, but none of the five walkers, is inside the spaceport.
    auto& crew=lane.actor();crew.owner=1;
    auto& walk=crew.squadState.walk;
    for(int i=0;i<crew.members;++i){
        auto& m=walk.members[i];m.current.pos=gate+V2{-.5f,.4f*(i-2)};m.previous=m.current;
        walk.spread=std::max(walk.spread,len(m.current.pos-crew.pos));
    }
    auto keeper=std::find_if(g.units.begin(),g.units.end(),[&](const Unit& u){return u.owner==1&&u.id!=crew.id;});
    need(keeper!=g.units.end(),"Missing relief carrier for the spaceport");
    keeper->kind=Kind::Jammer;keeper->pos=port;keeper->y=g.world.ground(port);keeper->hp=spec(keeper->kind).hp;
    const int team=g.players[1].team;
    g.map.launchPad=port;g.map.satelliteWorks=port-V2{0,18};g.sectors={{port,4.8f}};
    g.orbit.comms[team]=true;g.players[1].credits=satelliteCost(SatKind::Recon);
    lane.tick();
    // A moving physical holder outranks the parked but empty marker.
    Order patrol;patrol.action=Action::Move;patrol.units={keeper->id};
    for(int t=0;t<90&&g.orbit.phase==LaunchPhase::Idle;++t){
        patrol.point=port+V2{0,keeper->pos.z>port.z?-2.5f:2.5f};
        need(g.issue(1,patrol).ok,"Relief patrol lost command");lane.tick();
    }
    need(g.orbit.phase==LaunchPhase::Fabricating&&g.orbit.owner==1&&!keeper->moving,
         "AI did not retain the physical holder when commissioning its shipment");
    keeper->kind=Kind::Recon;keeper->y+=7;
    Order hold;hold.action=Action::Stop;hold.units={crew.id};
    need(g.issue(1,hold).ok,"Could not restore the halted file at handover");
    lane.tick();
    need(len(crew.pos-port)<g.sectors.front().radius&&g.sectors.front().present<0&&g.orbit.elapsed==0,
         "A marker without a walker kept assembly running");
    int entered=0;
    for(int t=1;t<=95&&g.orbit.elapsed<1.f;++t){
        lane.tick();
        for(int i=0;i<crew.members&&!entered;++i)
            if(len(walk.members[i].current.pos-port)<=g.sectors.front().radius)entered=t;
        if(!entered)need(g.orbit.elapsed==0,"Assembly resumed before a physical guard arrived");
    }
    need(entered&&spaceportTeam(g)==team&&g.orbit.phase==LaunchPhase::Fabricating&&g.orbit.elapsed>=1.f,
         "AI froze a trailing file at the gate instead of resuming its shipment");
    out<<"  AI retained the moving holder, then brought a relief walker inside on tick "<<entered<<" and resumed assembly.\n";
}
void splitRoute(Lane& lane,std::ostream& out){
    auto& g=lane.g;lane.place({28.5f,19.5f});const int x=24*8+2,lo=18*8-2,hi=18*8+2;
    // A restored section: 0 is sealed in a small surviving cavity, 1 is
    // behind a long fence with a reachable off-axis slit; 2..4 lead the order.
    auto& u=lane.actor();V2 pocket{22.8125f,15.8125f},start{22.8125f,19.5f},end{32.5f,19.5f};
    int px=int(pocket.x*8),pz=int(pocket.z*8);
    lane.wall(px-2,px-1,pz-2,pz+3,Mat::Brick);lane.wall(px+2,px+3,pz-2,pz+3,Mat::Brick);
    lane.wall(px-1,px+2,pz-2,pz-1,Mat::Brick);lane.wall(px-1,px+2,pz+2,pz+3,Mat::Brick);
    lane.wall(x,x+1,0,lo,Mat::Brick);lane.wall(x,x+1,hi,g.world.size*8,Mat::Brick);
    auto& walk=u.squadState.walk;walk.members[0].current.pos=pocket;walk.members[1].current.pos=start;walk.spread=len(pocket-u.pos);
    lane.order(Action::Move,end);int reunited=0;
    for(int t=1;t<=145;++t){lane.tick();const auto& members=lane.actor().squadState.walk.members;
        need(len(members[0].current.pos-pocket)<.09f,"Sealed member teleported through its cavity");
        if(!reunited&&len(members[1].current.pos-end)<1.3f)reunited=t;}
    need(reunited!=0,"A failed member starved the reachable follower's detour");
    lane.wall(px-2,px+3,pz-2,pz+3,Mat::Air);lane.wall(x,x+1,0,g.world.size*8,Mat::Air);
    for(int t=0;t<95;++t)lane.tick();regrouped(lane.actor(),end);
    out<<"  Split section: follower 1 reached the order by tick "<<reunited<<" while 0 remained sealed. Removing masonry released 0 without a fresh order.\n";
}
void distantYardGate(std::ostream& out){
    // Four members already stand outside a fenced yard. The fifth has reached
    // the fence facing its formation station; the only gate is at the far end.
    Lane lane;auto& w=lane.g.world;
    constexpr int west=56*8,east=60*8,south=62*8,north=91*8,gateLo=86*8,gateHi=89*8;
    lane.wall(west,west+1,south,north+1,Mat::Brick);lane.wall(east,east+1,south,north+1,Mat::Brick);
    lane.wall(west+1,east,south,south+1,Mat::Brick);lane.wall(west+1,east,north,north+1,Mat::Brick);
    const V2 start{64.5f,64.5f},end=start+V2{2,0};lane.place(start);
    constexpr int straggler=3;auto& u=lane.actor();auto& walk=u.squadState.walk;auto& rear=walk.members[straggler];
    const V2 trapped{east*Pitch-.161f,rear.current.pos.z};
    rear.current.pos=trapped;rear.previous=rear.current;walk.spread=len(trapped-u.pos);
    lane.order(Action::Move,end);
    for(int t=0;t<48;++t){
        lane.tick();need(len(rear.current.pos-trapped)<.01f,"Member escaped the closed yard before its gate opened");
    }
    need(!u.moving&&len(u.pos-end)<.46f,"The leading group never reached the rendezvous outside the yard");
    for(int i=0;i<u.members;++i)need(walk.members[i].current.speed==0,"A changing formation could release the cached yard route");
    const V2 slot=formationSlot(u.kind,u.members,straggler),f{std::sin(u.yaw),std::cos(u.yaw)};
    const V2 station=u.pos+V2{f.z,-f.x}*slot.x+f*slot.z;
    const auto sourceRev=w.walkRevision(trapped),goalRev=w.walkRevision(station);
    lane.wall(east,east+1,gateLo,gateHi,Mat::Air); // no new order, mover, or change near either endpoint
    need(w.walkRevision(trapped)==sourceRev&&w.walkRevision(station)==goalRev,
         "Yard gate was not remote from both ends of the failed member route");
    int crossed=0;const float plane=(east+.5f)*Pitch;
    for(int t=1;t<=255;++t){
        const V2 before=rear.current.pos;lane.tick();const V2 after=rear.current.pos;
        need(len(after-before)<.38f,"Stranded member teleported to its section when the remote gate opened");
        if(before.x<plane&&after.x>=plane){
            const float z=before.z+(after.z-before.z)*(plane-before.x)/(after.x-before.x);
            need(z>gateLo*Pitch+.15f&&z<gateHi*Pitch-.15f,"Member walked through the unbroken yard fence");
            crossed=t;
        }
        if(crossed&&len(after-station)<.11f&&rear.current.speed==0)break;
    }
    if(!crossed)throw std::runtime_error("No retry through the remote gate; last sole at "+
        std::to_string(rear.current.pos.x)+","+std::to_string(rear.current.pos.z));
    regrouped(u,end);out<<"  Remote yard gate opened with both endpoint revisions unchanged; stranded sole crossed on tick "
                         <<crossed<<" and rejoined without a new order.\n";
}
void walledTracer(Lane& lane,std::ostream& out){
    auto& g=lane.g;V2 root{30.5f,31.5f};lane.place(root);auto& u=lane.actor();
    // A split section fires before its leading walker has returned around
    // this brick. The visible tracer cannot bridge the wall to the order marker.
    auto& m=u.squadState.walk.members[0].current;m.pos=root+V2{-1.05f,0};m.y=2;
    int x=int((root.x-.55f)*8),z=int(root.z*8);lane.wall(x,x+1,z-6,z+6,Mat::Brick);
    const auto* weapon=groundWeaponSpec(u.kind,g.players[u.owner].faction,u.weapon!=0);
    lane.order(Action::FireGround,root+V2{.8f*weaponRangeWorld(*weapon),0});lane.tick();bool traced=false;
    for(const auto& s:g.shots)if(!s.owner&&s.source==Kind::Rifle){need(len(xz(s.prev)-root)<.03f,"First tracer crossed the separating brick from the remote socket");traced=true;}
    for(const auto& e:g.world.effects)if(e.kind==FxKind::Tracer){need(len(xz(e.pos+e.velocity)-root)<.03f,"First impact streak began across the separating brick");traced=true;}
    need(traced,"Walled handoff did not exercise a live tracer");lane.wall(x,x+1,z-6,z+6,Mat::Air);
    out<<"  A witnessed volley retained its game trajectory without drawing its first segment through the separating wall.\n";
}
void contact(Lane& lane,Evidence& evidence,std::ostream& out){
    auto& g=lane.g;const float z=43.5f;
    auto bed=[](float x){return 2.f+std::clamp(std::min(x-20.f,30.f-x)*.32f,0.f,1.6f);};
    for(int iz=40*8;iz<47*8;++iz)for(int ix=19*8;ix<31*8;++ix)
        g.world.terrainColumn(ix,iz,bed((ix+.5f)*Pitch),Mat::Clay);
    lane.wall(32*8,33*8,40*8,47*8,Mat::Brick,18);
    lane.place({18,z});V2 end{35,z};lane.order(Action::Move,end);
    bool ascent=false,descent=false,step=false;float maxError=0;
    for(int t=0;t<95;++t){lane.tick();const auto& u=lane.actor();evidence.record("slope",t,u);
        for(int i=0;i<u.members;++i){auto m=u.squadState.walk.members[i].current;float x=m.pos.x;
            if(x>20.25f&&x<24.7f)ascent=true;else if(x>25.3f&&x<29.75f)descent=true;
            if((x>20.25f&&x<24.7f)||(x>25.3f&&x<29.75f))maxError=std::max(maxError,std::abs(m.y-bed(x)));
            if(x>32.12f&&x<32.88f){need(std::abs(m.y-2.25f)<.005f,"Feet sank through two courses of live brick");step=true;}}
        if(t==25)evidence.still("04-hillside-feet",g,u.pos);
    }
    need(ascent&&descent&&step&&maxError<.005f,"Foot contact missed continuous grade, descent or raised brick");regrouped(lane.actor(),end);
    auto distanceIn=[&](bool wet){float zz=wet?49.5f:46.5f;lane.place({18,zz});
        if(wet){g.setClimate(Climate::Rain);for(auto& s:g.world.surface)s.wet=1;}
        auto before=lane.actor().squadState.walk;lane.order(Action::Move,{35,zz});for(int t=0;t<10;++t)lane.tick();
        float total=0;for(int i=0;i<lane.actor().members;++i)total+=lane.actor().squadState.walk.members[i].current.pos.x-before.members[i].current.pos.x;
        return total/lane.actor().members;};
    float dry=distanceIn(false),mud=distanceIn(true);
    for(int z=50*8;z<54*8;++z)for(int x=17*8;x<43*8;++x)g.world.terrainColumn(x,z,2,Mat::Asphalt);
    lane.place({18,52});lane.order(Action::Move,{42,52});for(int t=0;t<72;++t)lane.tick();
    const auto& wetRoad=lane.actor();need(wetRoad.pos.x>37&&wetRoad.squadState.walk.spread<1.7f,"Figures fell behind their anchor on saturated firm pavement");
    need(dry>2&&mud>1&&mud<dry*.82f,"Restored wet clay did not slow individual grounded motion");
    g.setClimate(Climate::Clear);for(auto& s:g.world.surface)s.wet=0;
    out<<"  Uphill/downhill sole error "<<maxError<<" units; stepped onto 0.25-unit brick. One-second mean displacement dry/wet "<<dry<<'/'<<mud<<".\n";
}
void shelter(Lane& lane,Evidence& evidence,std::ostream& out){
    auto& g=lane.g;const int z=34*8+4;V2 start{18.5f,33.5f},goal{35.5f,33.5f};lane.place(start);
    lane.wall(18*8,34*8,z,z+2,Mat::Brick);lane.order(Action::Move,goal);
    bool paused=false;float lean=0;int cut=0;bool independent=false;
    for(int t=1;t<125;++t){lane.tick();auto& u=lane.actor();evidence.record("shelter",t,u);
        float low=1,high=0;for(int i=0;i<u.members;++i){const auto& m=u.squadState.walk.members[i];low=std::min(low,m.current.speed);high=std::max(high,m.current.speed);
            lean=std::max(lean,m.current.cover);if(m.current.cover>.20f&&!m.current.speed&&len(u.pos-u.previous.pos)>.1f)paused=true;}
        if(high-low>.45f)independent=true;
        if(!cut&&paused&&lean>.45f){cut=t;evidence.still("04-shelter-pause",g,u.pos);
            lane.order(Action::Stop);float retained=0;for(int k=0;k<6;++k){lane.tick();for(int i=0;i<u.members;++i)retained=std::max(retained,k==5?u.squadState.walk.members[i].current.cover:0.f);}
            need(retained>.4f,"Stop discarded intact adjacent shelter");lane.wall(18*8,34*8,z,z+2,Mat::Air);lane.order(Action::Move,goal);}
        if(cut&&t==cut+5){for(int i=0;i<u.members;++i)need(!u.squadState.walk.members[i].current.cover,"Member stayed crouched at a deleted wall");evidence.still("05-shelter-removed",g,u.pos);}
    }
    need(paused&&cut&&independent,"No individual shelter pause while another figure was walking");regrouped(lane.actor(),goal);
    // Saved airborne game token lands beside the idle section. Every body
    // must originate at the actual lost member, not a freshly rotated slot.
    lane.order(Action::Move,goal+V2{2,2});lane.tick();lane.order(Action::Stop);lane.tick();const auto saved=lane.actor().squadState.walk;
    V3 origin{lane.actor().pos.x,lane.actor().y+.32f,lane.actor().pos.z};
    GameGrenade q;q.owner=1;q.age=.7f;q.origin=q.destination=q.previous=q.pos=origin;g.grenades.push_back(q);size_t first=g.casualties.size();lane.tick();
    int left=lane.actor().members;need(left<5&&left>0&&g.casualties.size()-first==size_t(5-left),"Restored token produced no partial loss");
    for(int i=left;i<5;++i)need(len(xz(g.casualties[first+i-left].pos)-saved.members[i].current.pos)<.002f,"Casualty originated at a synthetic station");
    out<<"  Shelter removed on tick "<<cut<<" during independent motion; posture cleared within 5 ticks, and "<<5-left<<" casualty record(s) matched individual soles.\n";
}
void sightBoundary(Lane& lane,std::ostream& out){
    auto& g=lane.g;g.orbit.comms[1]=true;for(int i=0;i<7;++i)lane.tick();
    V2 root{},toward{};bool found=false;
    for(int z=2;z<g.world.size/3-2&&!found;++z)for(int x=2;x<g.world.size/3-2&&!found;++x)
        for(V2 d:{V2{0,1},V2{1,0},V2{0,-1},V2{-1,0}}){
            V2 p=V2{x*3+1.5f,z*3+1.5f}+d*1.32f;
            if(g.visibleTo(0,p)&&!g.visibleTo(0,p+d*.35f)&&g.world.passable(p,true)&&g.world.passable(p+d*.6f,true)){
                root=p;toward=d;found=true;break;}}
    need(found,"No observed tile adjacent to fog for split-section encounter");
    auto it=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return u.owner==1;});need(it!=g.units.end(),"Missing hostile controller");
    auto& foe=*it;foe.kind=Kind::Rifle;foe.members=5;foe.hp=spec(foe.kind).hp;foe.pos=root;foe.y=g.world.ground(root);
    foe.yaw=foe.turret=std::atan2(toward.x,toward.z);foe.linked=true;
    Order fire;fire.action=Action::FireGround;fire.units={foe.id};fire.point=root+toward*1.1f;
    need(g.issue(foe.owner,fire).ok,"Split-section cue order rejected");lane.tick();
    bool hidden=false,visible=false;
    for(const auto& e:g.world.effects)if(e.kind==FxKind::Burst&&e.source.actor==foe.id){
        int i=e.source.member;need(i>=0&&i<foe.members,"Member cue lost its source identity");
        auto m=g.memberPose(foe,i);bool shown=g.presentVisible(0,foe,g.pose(foe))&&g.presentMemberVisible(0,foe,i,m);
        need(shown==e.source.witnessed,"An unwitnessed figure's muzzle disclosed its position");
        hidden|=!shown;visible|=shown;}
    if(!visible||!hidden)throw std::runtime_error("No split volley at fog edge "+std::to_string(root.x)+","+std::to_string(root.z)+
        " (visible/hidden "+std::to_string(visible)+"/"+std::to_string(hidden)+", discharge "+std::to_string(foe.firedAt)+")");
    out<<"  One volley straddled a live sight boundary: visible member witnessed, hidden member and its muzzle excluded.\n";
}
}
bool squadWalk(const std::filesystem::path& path,std::ostream& out){
    try{
        {Evidence evidence(path);Lane lane;gate(lane,evidence,out);blocked(lane,evidence,out);footprint(lane,out);interrupted(lane,out);parkedGate(lane,out);splitRoute(lane,out);contact(lane,evidence,out);shelter(lane,evidence,out);walledTracer(lane,out);sightBoundary(lane,out);}
        spaceportGate(out);distantYardGate(out);return true;
    }
    catch(const std::exception& e){out<<"  Squad walk: "<<e.what()<<'\n';return false;}
}
}
