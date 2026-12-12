#include "app.hpp"
#include <filesystem>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
namespace fs=std::filesystem;
constexpr int Width=1440, Height=900;
constexpr float Heading=-.30f, CloseSpan=2.72f;
struct Lens {float yaw,elevation,span;};
// Field is the normal deployment lens. The close cards use player-accessible
// focus, zoom and orbit ranges; there is no post-render crop or relighting.
constexpr Lens Front{Heading+.68f,.63f,CloseSpan},Rear{Heading+Pi+.70f,.66f,CloseSpan};
constexpr Lens Field{.68f,.87f,39.f};
// Fixed for every package and bank angle. The raised wing at full bank
// needs more vertical room than either the hull or the rotor envelope.
constexpr Lens WingFront{Front.yaw,Front.elevation,3.9f},WingRear{Rear.yaw,Rear.elevation,3.9f};
struct Subject {Kind kind;const char* name;float lift,focalHeight;};
constexpr Subject Subjects[]={{Kind::Tank,"tank",0,.47f},{Kind::Plane,"plane",12,.29f},{Kind::Heli,"heli",8,.39f}};
struct Window {
    HWND handle=CreateWindowExW(0,L"STATIC",L"Fieldglass model audition",WS_OVERLAPPEDWINDOW,
                                 0,0,Width,Height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Window(){if(handle)DestroyWindow(handle);}
};
Camera camera(V3 center,Lens lens){Camera c;c.center=center;c.span=lens.span;c.yaw=lens.yaw;c.elevation=lens.elevation;return c;}

// Pick one stage for ALL subjects and packages, from world geometry alone.
// Check the entire tread footprint plus foreground rays, not just the center
// tile: otherwise a partly buried hull or one tree can decide an A/B vote.
V2 reviewPad(const Game& g,Id slot){
    const World& w=g.world;V2 hq=g.map.starts.front(),middle{w.size*.5f,w.size*.5f};
    V2 toward=norm(middle-hq),ideal=hq+toward*8.f;
    V2 origin{std::floor(ideal.x)+.5f,std::floor(ideal.z)+.5f};
    constexpr float side[]={-.58f,0,.58f},along[]={-1.f,-.5f,0,.5f,1.f};
    V2 fore{std::sin(Heading),std::cos(Heading)},right{fore.z,-fore.x};
    const Camera lenses[]={camera({},Field),camera({},Front),camera({},Rear)};
    for(int ring=0;ring<=20;++ring)for(int z=-ring;z<=ring;++z)for(int x=-ring;x<=ring;++x){
        if(std::max(std::abs(x),std::abs(z))!=ring)continue;
        V2 p=origin+V2{float(x),float(z)};
        if(p.x<3||p.z<3||p.x>w.size-3||p.z>w.size-3||!g.visibleTo(0,p)||!w.passable(p,true))continue;
        bool clear=true;float floor=w.ground(p);
        if(w.get(int(p.x*BrickEdge),int(std::lround(floor*BrickEdge))-1,int(p.z*BrickEdge))==Mat::Water)continue;
        for(const auto& u:g.units)if(u.id!=slot&&len(u.pos-p)<3.6f)clear=false;
        for(float dx:side)for(float dz:along){
            V2 q=p+right*dx+fore*dz;
            if(std::abs(w.ground(q)-floor)>.01f||w.height(q)>floor+Pitch*.5f)clear=false;
        }
        if(!clear)continue;
        for(const auto& c:lenses){
            V3 back=c.back();V2 axis=xz(c.right());
            // Ground behind the flying card, rather than the void beyond the map.
            V2 backdrop=p-xz(back)*(12.f/back.y);
            if(backdrop.x<1||backdrop.z<1||backdrop.x>w.size-1||backdrop.z>w.size-1){clear=false;break;}
            for(float lift:{0.f,8.f,12.f})for(float off:{-1.15f,0.f,1.15f}){
                V2 q=p+axis*off;
                if(w.cast({{q.x,floor+lift+.18f,q.z},back},(WorldHeight-floor)/back.y).hit)clear=false;
            }
            if(!clear)break;
        }
        if(clear)return p;
    }
    throw std::runtime_error("Audition: no visible, level, unobstructed stage on the seeded map");
}
void stage(Unit& u,const Subject& s,V2 pad,float ground,bool articulated){
    u.kind=s.kind;u.hp=spec(s.kind).hp;u.members=1;u.pos=pad;u.y=ground+s.lift;u.yaw=Heading;
    const V2 heading{std::sin(Heading),std::cos(Heading)};
    u.goal=pad+heading*6.f;u.moving=true;
    u.travelPhase=articulated?.46f:.18f;u.driveBlend=u.motion=s.kind==Kind::Heli?(articulated?.82f:.08f):.86f;
    u.turnBlend=articulated?.78f:0;u.turret=Heading+(s.kind==Kind::Tank?(articulated?-.84f:.18f):0.f);
    u.previous={u.pos,u.y,u.yaw,u.turret,u.travelPhase,u.cover,u.driveBlend,u.turnBlend};
    // A held flight portrait has no simulated stride to supply cruise trim.
    if(s.kind==Kind::Heli)u.previous.flex.velocity=u.previous.discDrive=u.discDrive=heading*u.motion;
}
struct Bounds{float left=Width,top=Height,right=0,bottom=0;};
Bounds frameBounds(const Camera& c,const std::vector<Part>& parts){
    Bounds b;const auto h=c.right(),v=c.up();const float scale=Height/c.span;
    for(const auto& p:parts){
        float cy=std::cos(p.yaw),sy=std::sin(p.yaw),cp=std::cos(p.pitch),sp=std::sin(p.pitch),cr=std::cos(p.roll),sr=std::sin(p.roll);
        V3 x{cy*cr+sy*sp*sr,cp*sr,-sy*cr+cy*sp*sr},y{-cy*sr+sy*sp*cr,cp*cr,sy*sr+cy*sp*cr},z{sy*cp,-sp,cy*cp};
        auto extent=[&](V3 axis){return scale*(std::abs(dot(axis,x))*p.half.x+std::abs(dot(axis,y))*p.half.y+std::abs(dot(axis,z))*p.half.z);};
        auto q=c.project(p.center,Width,Height);float w=extent(h),t=extent(v);
        b.left=std::min(b.left,q.x-w);b.right=std::max(b.right,q.x+w);b.top=std::min(b.top,q.y-t);b.bottom=std::max(b.bottom,q.y+t);
    }
    if(parts.empty()||b.left<5||b.right>Width-5||b.top<5||b.bottom>Height-5)throw std::runtime_error("Audition: subject clipped by capture lens");
    return b;
}
} // namespace

bool artAudition(const std::filesystem::path& output,std::ostream& out){
    try{
        const auto dir=output/"audition";fs::create_directories(dir);
        Window win;if(!win.handle)throw std::runtime_error("Cannot create audition window");
        Renderer renderer;std::string error;if(!renderer.init(win.handle,Width,Height,error))throw std::runtime_error(error);
        Game game;Config cfg;cfg.biome=Biome::Village;cfg.faction=Faction::NATO;cfg.side=1;cfg.seed=17091;cfg.startHour=14;cfg.climate=Climate::Clear;
        game.start(cfg);game.step(.45f);
        auto it=std::find_if(game.units.begin(),game.units.end(),[](const Unit& u){return u.owner==0&&u.kind==Kind::Tank&&u.hp>0;});
        if(it==game.units.end())throw std::runtime_error("Audition: starter presentation slot missing");
        Unit& actor=*it;const auto& player=game.players[actor.owner];const auto pad=reviewPad(game,actor.id);const float floor=game.world.ground(pad),time=game.presentationTime();
        View view;view.width=Width;view.height=Height;view.screen=Screen::Battle;view.cleanView=true;view.shadows=true;view.sampling=0;
        std::vector<Part> parts;
        out<<"  Staged friendly NATO units in seeded Village skirmish; D3D11 "<<renderer.adapter()<<", "<<Width<<'x'<<Height
           <<" native, shadows on, clear 14:00 start, held presentation "<<time<<"s, pad X/Z "<<pad.x<<'/'<<pad.z<<", ground "<<floor<<".\n";
        out<<"  NATO tank assembly: "<<(studioTankRig()?"fitted studio rig":"text-only family kit")<<". Discharge/recoil are two isolated samples of one clip at the articulated lens.\n";
        for(const auto& s:Subjects){
            // Reuse a live friendly saved unit slot; preserve the field, other units,
            // visibility and the fixed clock. No AI tick consumes the staged pose.
            auto shot=[&](const char* name,Lens lens){
                Pose pose=game.pose(actor);view.camera=camera({pose.pos.x,pose.y+s.focalHeight,pose.pos.z},lens);
                if(!game.visibleTo(0,pose.pos)||!game.presentVisible(0,actor,pose))throw std::runtime_error("Audition subject is outside friendly sight");
                parts.clear();vehicleParts(game.world,actor,pose,player.faction,teamColor(actor.owner,player.team,game.players[0].team),time,parts);
                Bounds b=frameBounds(view.camera,parts);
                const fs::path path=dir/(std::string(s.name)+"-"+name+".bmp");
                renderer.draw(game,view,0);if(!renderer.capture(path.wstring()))throw std::runtime_error("Cannot read audition backbuffer: "+path.string());
                renderer.present(false);game.world.acknowledge();
                out<<"    "<<path.filename()<<" yaw/el/span "<<lens.yaw<<'/'<<lens.elevation<<'/'<<lens.span
                   <<" conservative rig extent "<<int(std::round(b.right-b.left))<<'x'<<int(std::round(b.bottom-b.top))<<" native px\n";
            };
            stage(actor,s,pad,floor,false);Lens normal=Field;normal.span=std::min(39.f,game.world.size*.5f);
            const auto front=s.kind==Kind::Plane?WingFront:Front;
            shot("field",normal);shot("front",front);shot("rear",s.kind==Kind::Plane?WingRear:Rear);
            stage(actor,s,pad,floor,true);shot("articulated",front);
            if(s.kind==Kind::Tank){
                auto saved=actor.firedAt;actor.firedAt=time;shot("discharge",Front);
                actor.firedAt=time-.045f;shot("recoil",Front);actor.firedAt=saved;
            }
        }
        return true;
    }catch(const std::exception& e){out<<"  Art audition: "<<e.what()<<'\n';return false;}
}
} // namespace fgcheck
