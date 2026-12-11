#include "app.hpp"
#include "freight_pose.hpp"
#include "unit_shapes.hpp"
#include <filesystem>
#include <fstream>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
using L=LaunchPhase;
using S=art::Shape;
namespace fs=std::filesystem;
constexpr int W=960,H=576;
void expect(bool ok,const std::string& what) {if(!ok)throw std::runtime_error("Orbital art: "+what);}
struct Window {
    HWND handle=CreateWindowExW(0,L"STATIC",L"Orbital art study",WS_OVERLAPPEDWINDOW,0,0,W,H,
                                nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Window(){if(handle)DestroyWindow(handle);}
};
struct Still {
    std::vector<Part> parts;
    std::vector<uint32_t> pixels;
    const Part* find(S shape)const {
        for(const auto& p:parts)if(p.mesh==uint16_t(shape))return &p;
        return nullptr;
    }
    V3 center(S shape) const {
        const auto* hit=find(shape);expect(hit!=nullptr,"missing posed subject");return hit->center;
    }
    bool chassisAt(V2 q) const {
        for(const auto& p:parts)if(p.mesh==uint16_t(S::Carrier)&&len(xz(p.center)-q)<.15f)return true;
        return false;
    }
};
Still pose(const Game& g,const View& v,float time) {
    Still s;appendOrbitalParts(g,v,time,s.parts);return s;
}
struct Studio {
    Window window;
    Renderer renderer;
    Game game;
    View view;
    fs::path dir;
    std::ostream& trace;
    V2 works,pad,stage,berth;
    Studio(const fs::path& output,std::ostream& out):dir(output/"orbital-art"),trace(out) {
        expect(window.handle!=nullptr,"cannot create native capture window");
        std::string error;if(!renderer.init(window.handle,W,H,error))throw std::runtime_error(error);
        fs::create_directories(dir);
        Config cfg;cfg.biome=Biome::Village;cfg.side=1;cfg.seed=17091;cfg.climate=Climate::Clear;
        game.start(cfg);works=game.map.satelliteWorks;pad=game.map.launchPad;
        auto f=norm(pad-works);V2 right{f.z,-f.x};stage=pad-f*4.8f;berth=stage+right*1.97f;
        view.width=W;view.height=H;view.screen=Screen::Battle;view.cleanView=true;
        view.sampling=1;view.shadows=true;
        V2 mid=(works+pad)*.5f+right*.60f;
        view.camera.center={mid.x,game.world.ground(mid)+2.12f,mid.z};
        view.camera.yaw=std::atan2(f.x,f.z)-1.67f;view.camera.elevation=.62f;
        view.camera.span=(len(pad-works)+7.4f)*H/W;
        trace<<"  Staged pose study (not a played launch), production D3D11: "<<renderer.adapter()
             <<". Village seed 17091, bare Battle render, fixed clock/camera, "<<W<<'x'<<H<<", "<<dir<<'\n';
    }
    void set(L phase,float p,SatKind type=SatKind::Recon) {
        auto& o=game.orbit;o.phase=phase;o.payload=type;o.owner=phase==L::Idle?-1:0;
        o.health=phase==L::Idle?0.f:100.f;o.duration=phase==L::Ascent?5.f:1.f;o.elapsed=p*o.duration;
        o.cargo=o.previousCargo=phase<L::Transferring?works:phase==L::Transferring?works+(stage-works)*p:
            phase==L::Loading?stage:phase==L::Rollout?stage+(pad-stage)*p:pad;
    }
    Still shoot(const char* name) {
        Still s=pose(game,view,game.presentationTime());
        const auto path=dir/(std::string(name)+".bmp");
        renderer.draw(game,view,0);expect(renderer.capture(path.wstring()),"native backbuffer capture failed");
        renderer.present(false);game.world.acknowledge();
        std::ifstream in(path,std::ios::binary);BITMAPFILEHEADER file{};BITMAPINFOHEADER image{};
        in.read(reinterpret_cast<char*>(&file),sizeof(file));in.read(reinterpret_cast<char*>(&image),sizeof(image));
        expect(in&&file.bfType==0x4d42&&image.biWidth==W&&image.biHeight==-H&&image.biBitCount==32,"unexpected native BMP layout");
        s.pixels.resize(size_t(W)*H);in.seekg(file.bfOffBits);
        in.read(reinterpret_cast<char*>(s.pixels.data()),std::streamsize(s.pixels.size()*sizeof(uint32_t)));
        expect(bool(in),"incomplete native BMP");trace<<"    "<<path.filename()<<'\n';return s;
    }
    // Same camera and simulation clock on both frames. Compare only the
    // projected subject neighbourhood, not a hash of the entire screen.
    int changed(const Still& a,const Still& b,V3 subject,float radius) const {
        auto p=view.camera.project(subject,W,H);int x=int(std::lround(p.x)),y=int(std::lround(p.y));
        int r=int(std::ceil(radius*H/view.camera.span)),n=0;
        for(int j=std::max(0,y-r);j<=std::min(H-1,y+r);++j)for(int i=std::max(0,x-r);i<=std::min(W-1,x+r);++i){
            uint32_t l=a.pixels[j*W+i],m=b.pixels[j*W+i];
            for(int k:{0,8,16})if(std::abs(int((l>>k)&255)-int((m>>k)&255))>14){++n;break;}
        }
        return n;
    }
    void evidence(const char* cue,const Still& a,const Still& b,V3 subject,float radius,int minimum) const {
        int hits=changed(a,b,subject,radius);
        trace<<"      "<<cue<<" at XYZ ("<<subject.x<<','<<subject.y<<','<<subject.z<<"): "<<hits<<" changed native pixels\n";
        expect(hits>=minimum,std::string(cue)+" not distinct in the production frame");
    }
};

void visibility(Studio& rig) {
    auto& g=rig.game;auto& v=rig.view;
    rig.set(L::Transferring,.5f);
    // Place the two samples across a genuine vision boundary. Neither a
    // still-visible previous pose nor a newly visible current sample suffices.
    V2 seen=g.map.starts.front(),unseen=g.map.starts.back();
    expect(g.visibleTo(0,seen)&&!g.visibleTo(0,unseen),"vision boundary unavailable");
    g.orbit.owner=1;g.orbit.cargo=unseen;g.orbit.previousCargo=seen;
    expect(!pose(g,v,g.time-SimulationStep).find(S::Intake),"enemy freight leaked from preceding tick");
    g.orbit.cargo=seen;g.orbit.previousCargo=unseen;
    expect(!pose(g,v,g.time-SimulationStep).find(S::Intake),"unseen interpolated freight leaked");
    g.orbit.owner=0;
    expect(pose(g,v,g.time-SimulationStep).find(S::Intake),"own freight missing outside sight");
    g.orbit.owner=1;
    const int enemyTeam=g.players[1].team;g.players[1].team=g.players[0].team;
    expect(pose(g,v,g.time-SimulationStep).find(S::Intake),"allied freight missing outside sight");
    g.players[1].team=enemyTeam;
    g.orbit.owner=0;
    View survey=v;survey.screen=Screen::Setup;
    expect(!pose(g,survey,g.time).find(S::Intake),"setup survey exposed active cargo");
}

Unit& groundUnit(Game& g,int owner,Kind kind){
    auto it=std::find_if(g.units.begin(),g.units.end(),[&](const Unit& u){return u.owner==owner&&u.kind==kind&&u.hp>0;});
    expect(it!=g.units.end(),"missing staging unit");return *it;
}
void place(Game& g,Unit& u,V2 q){u.pos=u.previous.pos=u.goal=q;u.y=u.previous.y=g.world.ground(q);}

// Run after the stills, on the actual surveyed freight lane. Exercise the
// same Battle pixel query that dispatches Win32 selection, not a hit-volume
// intersection in isolation.
void freightPicking(Studio& r) {
    auto& g=r.game;auto& o=g.orbit;View v=r.view;
    const V2 f=norm(r.pad-r.works),toward{-f.z,f.x};
    r.set(L::Transferring,.5f);o.owner=1;
    v.camera.yaw=std::atan2(toward.x,toward.z);v.camera.elevation=.48f;v.camera.span=9;
    const V3 deck{o.cargo.x,g.world.ground(o.cargo)+.27f,o.cargo.z};
    v.camera.center=deck;
    auto screen=[&](V3 p){return v.camera.project(p,v.width,v.height);};
    const Pixel click=screen(deck);
    auto hit=[&](){return pickObject(g,v,click,PickScope::Hostile).unit;};
    expect(hit()==PayloadId,"observed passing freight not selected at its deck");

    // A full-height, live voxel wall between the camera and deck. Only
    // previously empty cells are removed when the same ray is opened again.
    const V2 wall=o.cargo+toward*1.92f;
    int x0=int(wall.x*BrickEdge),z0=int(wall.z*BrickEdge);
    int hx=std::abs(f.x)>std::abs(f.z)?8:2,hz=hx==8?2:8;
    int low=int(std::ceil(g.world.ground(wall)*BrickEdge)),high=int(std::ceil((deck.y+1.75f)*BrickEdge));
    std::vector<std::array<int,3>> inserted;
    for(int z=z0-hz;z<=z0+hz;++z)for(int x=x0-hx;x<=x0+hx;++x)for(int y=low;y<high;++y)
        if(g.world.get(x,y,z)==Mat::Air){g.world.set(x,y,z,Mat::Brick);inserted.push_back({x,y,z});}
    expect(pickField(g,v.camera.ray(click.x,click.y,v.width,v.height)).material==Mat::Brick,
           "test wall did not cover the clicked deck");
    expect(hit()!=PayloadId,"freight selected through a nearer solid wall");
    for(auto c:inserted)g.world.set(c[0],c[1],c[2],Mat::Air);
    expect(hit()==PayloadId,"removing the wall did not reopen the freight click");

    Unit& rival=groundUnit(g,1,Kind::Tank);
    place(g,rival,o.cargo+toward*1.75f);
    expect(hit()==rival.id,"freight stole a click from the nearer overlapping opponent");
    auto& friendly=groundUnit(g,0,Kind::Tank);V2 original=friendly.pos;
    place(g,rival,r.pad);place(g,friendly,o.cargo+toward*1.75f);
    expect(hit()==0&&pickObject(g,v,click,PickScope::Player).unit==friendly.id,"attack pick went through a visible friendly vehicle");
    expect(pickObject(g,v,click,PickScope::Inspect).unit==friendly.id,"hover skipped the nearer visible vehicle");
    place(g,friendly,original);
}

// This surveyed bay faces the other way from the photographic study. Its
// sling crosses a sight texel boundary while its chassis remains visible.
void hoistPicking(Game& g,View v) {
    Config cfg;cfg.biome=Biome::Village;cfg.side=1;cfg.seed=17093;cfg.climate=Climate::Clear;
    g.start(cfg);
    auto& o=g.orbit;const auto works=g.map.satelliteWorks,pad=g.map.launchPad;
    auto& crew=groundUnit(g,0,Kind::Rifle);auto& guard=groundUnit(g,1,Kind::Tank);
    expect(g.world.passable(works,false)&&g.world.passable(pad,true),"sling observers have no traversable stations");
    place(g,crew,works);place(g,guard,pad);
    o.comms[g.players[0].team]=true; // A command link, not recon sight.
    const int enemyTeam=g.players[1].team;
    for(auto& s:g.sectors)if(len(s.pos-pad)<.01f)s.team=enemyTeam;
    g.step(6.5f*SimulationStep);
    expect(groundUnit(g,0,Kind::Rifle).linked&&spaceportTeam(g)==enemyTeam,"sling crew unlinked or enemy flag unoccupied");
    g.players[1].credits=satelliteCost(SatKind::Recon);
    expect(orderOrbit(g,1,OrbitOrder::BuildRecon).ok,"cannot commission the loading study freight");
    stepOrbit(g,o.duration);
    expect(orderOrbit(g,1,OrbitOrder::Dispatch).ok,"cannot dispatch the loading study freight");
    stepOrbit(g,o.duration);
    g.step(SimulationStep); // Both chassis samples are now parked; only the suspended load moves.
    expect(o.phase==L::Loading&&g.visibleTo(0,o.cargo),"carrier did not reach the visible surveyed bay");
    auto suspended=[&](float p){return freight::volume(g,o.cargo,p).center;};
    float seen=.34f,unseen=.62f;
    expect(g.visibleTo(0,xz(suspended(seen)))&&!g.visibleTo(0,xz(suspended(unseen))),
           "linked crew's sight did not split the hoist traverse");
    for(int i=0;i<12;++i){float m=(seen+unseen)*.5f;if(g.visibleTo(0,xz(suspended(m))))seen=m;else unseen=m;}
    const float lag=g.time-g.presentationTime();
    expect(lag>0&&lag<SimulationStep,"load pick requires a between-tick sample");
    o.elapsed=seen*o.duration-lag*.5f;
    v.camera.span=9;v.camera.elevation=1.48f;v.camera.center=suspended(seen);
    const Pixel sling=v.camera.project(v.camera.center,v.width,v.height);
    expect(pickObject(g,v,sling,PickScope::Hostile).unit==PayloadId,"visible suspended freight was not clickable");
    o.elapsed=unseen*o.duration+lag*.5f;
    auto display=freight::sample(g,g.presentationTime());
    expect(g.visibleTo(0,display.cargo)&&g.visibleTo(0,xz(suspended(display.progress)))&&
           !g.visibleTo(0,xz(freight::current(g).center)),"load samples did not straddle real sight");
    expect(pickObject(g,v,sling,PickScope::Hostile).unit!=PayloadId,"visible chassis disclosed a hoist crossing into fog");
}
} // namespace

bool orbitArt(const std::filesystem::path& output,std::ostream& out) {
    Studio r(output,out);visibility(r);
    r.set(L::Idle,0);auto empty=r.shoot("00-idle-survey");
    {
        r.set(L::Loading,.50f,SatKind::Comms);
        auto& o=r.game.orbit;o.owner=1;o.cargo=o.previousCargo=r.game.map.starts.back();
        auto masked=r.shoot("00b-masked-enemy-line");
        V3 berth{r.berth.x,r.game.world.ground(r.berth)+1.8f,r.berth.z};
        expect(r.changed(masked,empty,berth,3.f)<5,"hidden enemy hoist or shadow changed the neutral scene");
    }
    // Finish a staged Recon ascent through the actual grant + intelligence
    // tick. From here the fixed camera sees the live lit site in Battle;
    // this is not the separate player journey that earns the grant.
    r.set(L::Ascent,1.f);r.game.step(1.5f*SimulationStep);
    expect(r.game.orbit.recon[r.game.players.front().team]&&r.game.visibleTo(0,r.works)&&r.game.visibleTo(0,r.pad),
           "completed staged Recon grant did not publish ordinary sight");
    out<<"  Hidden-enemy evidence complete. Remaining Battle stills use team Recon sight from a staged completion tick.\n";
    r.set(L::Idle,0);empty=r.shoot("00c-live-site");
    r.set(L::Fabricating,.53f);auto growing=r.shoot("01-clean-bench");
    r.set(L::AwaitingTransfer,0);auto ready=r.shoot("02-survey-camera-pickup");
    V3 pickup=ready.center(S::Intake);
    expect(len(xz(growing.center(S::Intake))-xz(pickup))>.8f,"payload did not leave the hall bench");
    r.evidence("finished pickup",empty,ready,pickup,.75f,40);
    r.set(L::AwaitingTransfer,0,SatKind::Comms);auto bowl=r.shoot("03-relay-dish-pickup");
    r.evidence("bowl versus optical wings",ready,bowl,bowl.center(S::Dish),.96f,50);

    r.set(L::Transferring,.52f);auto road=r.shoot("04-loaded-dolly");
    V3 travelling=road.center(S::Intake);
    expect(len(xz(travelling)-xz(pickup))>3.f&&road.chassisAt(r.game.orbit.cargo)&&road.chassisAt(r.berth),
           "payload and independent parked erector not at their road positions");
    r.evidence("payload in transit",ready,road,travelling,.78f,80);
    r.set(L::Loading,.02f);auto arrived=r.shoot("05-at-loading-berth");
    r.set(L::Loading,.38f);auto hoist=r.shoot("06-overhead-transfer");
    V3 hook=hoist.center(S::Intake);
    expect(hook.y-arrived.center(S::Intake).y>1.35f,"payload never cleared the truck");
    r.evidence("payload under crane",arrived,hoist,hook,.74f,50);
    r.set(L::Loading,.71f);auto fitting=r.shoot("07-open-fairing");
    expect(len(xz(fitting.center(S::Intake))-xz(hook))>1.f,"payload never traversed to the rocket");
    r.evidence("load enters jacket",hoist,fitting,fitting.center(S::Intake),.66f,30);
    r.set(L::Rollout,.66f);auto loaded=r.shoot("08-erector-rollout");
    expect(loaded.chassisAt(r.game.orbit.cargo)&&len(xz(loaded.center(S::Nozzle))-xz(hoist.center(S::Nozzle)))>2.f,
           "erector and courier did not roll independently of the dolly");
    r.evidence("loaded transporter",fitting,loaded,loaded.center(S::Nozzle),.75f,50);
    r.set(L::Countdown,.31f);r.shoot("09-tilt");
    r.set(L::Countdown,.94f);auto vertical=r.shoot("10-final-count");
    r.set(L::Ascent,.28f);auto flight=r.shoot("11-liftoff");
    V3 airborne=flight.center(S::Nozzle);
    expect(airborne.y-vertical.center(S::Nozzle).y>2.25f&&len(xz(airborne)-r.pad)<.3f,"courier did not leave the pad vertically");
    r.evidence("rocket off pad",vertical,flight,airborne,.75f,40);
    {
        V2 normal=r.game.air.wind;r.game.air.wind=normal*(-1.8f);
        auto gust=r.shoot("11b-liftoff-reversed-wind");
        r.game.air.wind=normal;
        V3 apron{r.pad.x,r.game.world.ground(r.pad)+.54f,r.pad.z};
        r.evidence("wind response over the paved apron (same pose)",flight,gust,apron,1.9f,30);
    }
    r.set(L::Ascent,.98f);auto clear=r.shoot("12-pad-clear");
    auto foot=vertical.center(S::Nozzle);
    r.evidence("empty pad",vertical,clear,foot,.96f,70);
    expect(r.changed(clear,empty,foot,.64f)<12,"visible equipment left on the vacated pad");

    // Isolate the small moving game token from the launch sequence. Its first
    // and current positions deliberately straddle the sampled presentation time.
    r.set(L::Idle,0);V2 q=(r.works+r.stage)*.5f;V3 target{q.x,r.game.world.ground(q)+2.f,q.z};
    GameGrenade item;item.owner=0;item.age=.4f;item.previous=target-V3{.55f,0,.24f};item.pos=target+V3{.55f,0,.24f};
    r.game.grenades.push_back(item); // the half-tick remainder above is shared by every lit frame
    auto thrown=r.shoot("13-thrown-token");
    bool centered=false;for(const auto& p:thrown.parts)if(p.mesh==uint16_t(S::Pod)&&len(p.center-target)<.01f)centered=true;
    expect(centered,"throw skipped interpolation");r.evidence("airborne token",empty,thrown,target,.17f,4);
    freightPicking(r);
    hoistPicking(r.game,r.view);
    out<<"  Battle picking: exposed freight, nearer wall, reopened lane, nearer opponent, and cross-fog hoist.\n";
    return true;
}
} // namespace fgcheck
