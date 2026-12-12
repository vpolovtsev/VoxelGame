#include "native_driver.hpp"
#include "siteworks.hpp"
#include "unit_shapes.hpp"
#include <fstream>
#include <ostream>

namespace fgcheck {
namespace {
using S=art::Shape;
constexpr int W=896,H=560;
void flat(World& w){w.reset(12);w.fillTerrain(std::vector<Tile>(144,{2,Mat::Grass}));w.freezeSurvey();}
void masonry(){
    World staged,instant;const V2 c{6.04f,6.01f};constexpr float yaw=.413f;
    for(auto k:{Build::MotorPool,Build::Barracks,Build::Airfield,Build::Bunker,Build::Trench,Build::Wire,Build::Mine,Build::TankTrap}){
        flat(staged);flat(instant);auto s=staged.stamp(k,c,yaw,1,false);auto target=instant.stamp(k,c,yaw,1);
        require(!staged.canPlace(Build::Mine,c,0),"Partial site did not reserve the complete footprint");
        for(float p:{.25f,.54f,.85f,1.f})staged.buildTo(s,p);
        require(s.solids==target.solids&&staged.integrity(s)==1,"Installed fabric counts differ from the intact prefab");
        if(k==Build::Barracks||k==Build::MotorPool||k==Build::Bunker){
            Ray ray{{c.x+.47f,8,c.z-.28f},{0,-1,0}};
            auto actual=staged.castView(ray,8,false,{},Biome::Village,0),ref=instant.castView(ray,8,false,{},Biome::Village,0);
            require(actual.hit&&ref.hit&&actual.material==ref.material&&std::abs(actual.distance-ref.distance)<.005f,"Handover lost the original roof's analytic surface");
        }
        for(int z=target.z0-1;z<=target.z1;++z)for(int x=target.x0-1;x<=target.x1;++x){
            V2 q{(x+.5f)*Pitch,(z+.5f)*Pitch};require(staged.ground(q)==instant.ground(q),"Construction changed the finished grade");
            for(int y=target.y0-1;y<=target.y1;++y)require(staged.get(x,y,z)==instant.get(x,y,z),"A finished opening, deck or wall differs across a rotated assembly seam");
        }
    }
    // A two-cell removed strip straddles a brick boundary in the first pour.
    // Replacing one with unowned material must not revive that wall frame.
    flat(staged);auto s=staged.stamp(Build::MotorPool,{6,6},0,0,false);
    int x=36,y=16,z=47;auto pos=[&](int iz){return V3{(x+.5f)*Pitch,(y+.5f)*Pitch,(iz+.5f)*Pitch};};
    for(int iz:{z,z+1}){require(staged.belongs(s,pos(iz)),"Boundary cut missed the actual first pour");staged.set(x,y,iz,Mat::Air);}
    staged.set(x,y,z+1,Mat::Concrete);const auto loss=staged.shellCutoff(x,y,z+1);
    require(loss!=0,"Cut did not invalidate the original concrete surface");
    staged.buildTo(s,1);require(staged.get(x,y,z)==Mat::Air&&!staged.belongs(s,pos(z+1))&&staged.shellCutoff(x,y,z+1)==loss&&staged.integrity(s)<1,
        "Later work restored erased masonry or adopted its loose replacement");
    // Survey is predeployment, not a second copy of the live roof.
    auto hidden=staged.castSurvey({{6,8,6},{0,-1,0}},8);require(hidden.hit&&hidden.material==Mat::Grass,"Completed shell escaped into the surveyed terrain");
    flat(staged);s=staged.stamp(Build::Trench,{6,6},0,0,false);
    require(staged.ground({4.50f,6})<2&&staged.ground({7.25f,6})==2,"A first trench cut did not leave undug earth ahead");
    staged.buildTo(s,.52f);require(staged.ground({5.80f,6})<2&&staged.ground({7.25f,6})==2,"Trench excavation did not advance along its length");
    staged.ruin(s);require(!staged.buildTo(s,1)&&staged.ground({7.25f,6})==2,"A demolished trench continued excavating");
}
struct Window{
    HWND h=CreateWindowExW(0,L"STATIC",L"Construction study",WS_OVERLAPPEDWINDOW,0,0,W,H,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Window(){if(h)DestroyWindow(h);}
};
struct Capture{std::vector<uint32_t> pixels;std::vector<Part> parts;};
const Part& get(const Capture& c,S shape){for(const auto& p:c.parts)if(p.mesh==uint16_t(shape))return p;throw std::runtime_error("Visible construction mechanism missing");}
struct Study{
    Window window;Renderer render;Game g;View v;fs::path dir;std::ostream& log;Config cfg;
    Study(const fs::path& root,std::ostream& os):dir(root/"siteworks"),log(os){
        require(window.h!=nullptr,"No native siteworks capture window");std::string error;
        if(!render.init(window.h,W,H,error))throw std::runtime_error("Siteworks D3D11: "+error);
        cfg.seed=17091;cfg.side=1;cfg.biome=Biome::Village;cfg.climate=Climate::Clear;g.start(cfg);
        fs::create_directories(dir);v.screen=Screen::Battle;v.width=W;v.height=H;v.sampling=0;v.cleanView=true;v.shadows=true;
        v.camera.yaw=1.08f;v.camera.elevation=.83f;v.camera.span=6.65f;
        log<<"  Village 17091, native "<<W<<'x'<<H<<", "<<render.adapter()<<", actual build orders; "<<dir<<'\n';
    }
    V2 plot(int owner){
        auto& w=g.world;constexpr float yaw=.23f;
        for(float radius:{7.f,9.f,11.f,6.f,13.f})for(int j=0;j<32;++j){
            float a=j*Pi/16;V2 q=g.map.starts[owner]+V2{std::cos(a)*radius,std::sin(a)*radius};
            if(!g.canBuild(owner,Build::MotorPool,q,yaw)||(owner!=0&&g.visibleTo(0,q)))continue;
            auto clear=[&](V2 p){V3 eye{p.x,w.ground(p)+.4f,p.z};return !w.cast({eye,v.camera.back()},18).hit;};
            V2 crane=q+V2{std::cos(yaw)*2.75f+std::sin(yaw)*.4f,-std::sin(yaw)*2.75f+std::cos(yaw)*.4f};
            V2 stage=q+V2{std::cos(yaw)*1.4f+std::sin(yaw)*2.1f,-std::sin(yaw)*1.4f+std::cos(yaw)*2.1f};
            if(owner||(clear(q)&&clear(crane)&&clear(stage)&&w.height(crane)<w.ground(crane)+Pitch))return q;
        }
        throw std::runtime_error("No surveyed construction study plot");
    }
    Id order(int owner,V2 q){Order o;o.action=Action::Build;o.build=Build::MotorPool;o.point=q;o.yaw=.23f;auto reply=g.issue(owner,o);require(reply.ok,"Construction failed: "+reply.message);return g.buildings.back().id;}
    void frame(V2 q){v.camera.center={q.x+.28f,g.world.ground(q)+1.16f,q.z};}
    Capture shoot(const char* name){
        Capture c;appendSiteWorksParts(g,v,g.presentationTime(),c.parts);auto path=dir/(std::string(name)+".bmp");
        render.draw(g,v,0);require(render.capture(path.wstring()),"No native siteworks backbuffer capture");render.present(false);g.world.acknowledge();
        std::ifstream in(path,std::ios::binary);BITMAPFILEHEADER file{};BITMAPINFOHEADER info{};
        in.read(reinterpret_cast<char*>(&file),sizeof(file));in.read(reinterpret_cast<char*>(&info),sizeof(info));
        require(in&&file.bfType==0x4d42&&info.biWidth==W&&info.biHeight==-H&&info.biBitCount==32,"Unexpected construction capture layout");
        c.pixels.resize(size_t(W)*H);in.seekg(file.bfOffBits);in.read(reinterpret_cast<char*>(c.pixels.data()),std::streamsize(c.pixels.size()*sizeof(uint32_t)));
        require(bool(in),"Incomplete siteworks pixels");log<<"    t="<<g.time<<" s "<<path.filename()<<'\n';return c;
    }
    int changed(const Capture& a,const Capture& b,V3 where,float radius){
        auto px=v.camera.project(where,W,H);int cx=int(std::lround(px.x)),cy=int(std::lround(px.y)),r=int(std::ceil(radius*H/v.camera.span)),n=0;
        for(int y=std::max(0,cy-r);y<=std::min(H-1,cy+r);++y)for(int x=std::max(0,cx-r);x<=std::min(W-1,cx+r);++x){
            auto m=a.pixels[y*W+x],k=b.pixels[y*W+x];for(int off:{0,8,16})if(std::abs(int((m>>off)&255)-int((k>>off)&255))>18){++n;break;}
        }
        return n;
    }
    void lightSite(){g.orbit.recon[g.players[0].team]=true;g.step(.61f);g.players[1].credits=0;}
};
}
bool siteworks(const fs::path& output,std::ostream& os){
    masonry();Study r(output,os);auto& g=r.g;
    const Camera wide=r.v.camera;
    for(const auto& b:g.buildings)if(b.owner==0 && (b.kind==Build::HQ || b.kind==Build::Barracks)){
        r.frame(b.pos);r.v.camera.yaw=b.yaw+.61f;r.v.camera.elevation=.50f;r.v.camera.span=5.35f;
        r.shoot(b.kind==Build::HQ?"command-house":"barracks");
    }
    r.v.camera=wide;
    V2 enemy=r.plot(1);r.frame(enemy);auto quiet=r.shoot("00-hidden-before");Id hostile=r.order(1,enemy);
    // Same camera, same clock: not even new foundation or machinery pixels in fog.
    auto concealed=r.shoot("01-hidden-enemy-site");require(quiet.parts.empty()&&concealed.parts.empty()&&r.changed(quiet,concealed,r.v.camera.center,2.6f)==0,"Hidden enemy construction is visible");
    g.world.ruin(g.building(hostile)->stamp);r.lightSite();require(!g.building(hostile),"Destroyed site survived its construction tick");
    V2 own=r.plot(0);r.frame(own);auto baseline=r.shoot("02-surveyed-plot");require(baseline.parts.empty(),"Ready starting facilities deployed construction gear");
    Id id=r.order(0,own);auto begin=r.shoot("03-first-pour");float floor=g.world.ground(own);
    require(g.building(id)->stamp.y1*Pitch<floor+.32f&&r.changed(baseline,begin,get(begin,S::Cab).center,.45f)>50,"First pour already had its roof or no visible plant");
    Order train;train.action=Action::Train;train.building=id;train.kind=Kind::Tank;require(!g.issue(0,train).ok,"Incomplete factory accepted a production job");
    g.step(1.9f);auto early=r.shoot("03a-first-scaffold-bay");
    g.step(2.25f);auto a=r.shoot("04-masonry-and-working-lift");g.step(.55f);auto b=r.shoot("05-second-hoist-pose");
    auto section=[&](float x){
        auto* active=g.building(id);float yaw=active->yaw;V2 axis{std::sin(yaw),std::cos(yaw)},right{axis.z,-axis.x};
        V2 anchor=own+axis*(spec(active->kind).half.z+.14f),q=anchor+right*x+axis*.16f;
        return V3{q.x,g.world.ground(anchor)+.84f,q.z};
    };
    auto deck=[](const Capture& c,V3 q){return std::any_of(c.parts.begin(),c.parts.end(),[&](const Part& p){
        return p.half.x>.45f&&p.half.z>.14f&&len(p.center-q)<.09f;});};
    V3 first=section(-1.4f),last=section(1.4f);
    require(deck(early,first)&&!deck(early,last)&&deck(a,last)&&r.changed(early,a,last,.34f)>25,"Scaffold bays did not gain a visible working deck in sections");
    V3 tip=get(a,S::Wheel).center,moved=get(b,S::Wheel).center;
    int motion=r.changed(a,b,moved,.32f);require(len(moved-tip)>.08f&&motion>15,"Crane sheave did not move in the production frames");
    os<<"      moving sheave: "<<len(moved-tip)<<" world units, "<<motion<<" changed native pixels\n";
    require(g.building(id)->stamp.y1*Pitch>floor+.35f&&g.world.height(own)<floor+.3f,"Mid-build factory lacks a growing wall or already installed the roof");
    const float left=(1-g.building(id)->progress)*spec(Build::MotorPool).seconds;g.step(left+2*SimulationStep);
    auto finish=r.shoot("06-handover");require(g.building(id)&&g.building(id)->progress==1&&finish.parts.empty()&&g.world.height(own)>floor+1.6f,"Handover left the factory incomplete or retained plant");
    require(r.changed(b,finish,{own.x,floor+1.75f,own.z},.7f)>180,"Roof not distinguishable from open shell in actual pixels");
    require(g.issue(0,train).ok,"Completed factory still rejects its production queue");
    // Replay the same plot and camera; demolish half-built fabric before its
    // roof lift. It must stop immediately, not flash a new section next tick.
    g.start(r.cfg);r.lightSite();id=r.order(0,own);g.step(4.3f);auto before=r.shoot("07-before-demolition");
    g.world.ruin(g.building(id)->stamp);auto gone=r.shoot("08-stripped-site");
    require(gone.parts.empty()&&r.changed(before,gone,get(before,S::Cab).center,.40f)>55,"Demolition left active machinery at the site");
    g.step(6.4f);require(!g.building(id)&&g.world.height(own)<floor+1.3f,"Demolished work rebuilt itself on subsequent ticks");
    return true;
}
} // namespace fgcheck
