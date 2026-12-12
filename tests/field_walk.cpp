#include "native_driver.hpp"
#include <fstream>
#include <iomanip>
#include <ostream>

namespace fgcheck {
namespace {
Pixel rounded(Pixel p){return {std::round(p.x),std::round(p.y)};}
void wheel(Driver& d,int steps){
    const auto& v=d.app.view();POINT p{v.width/2,v.height/2};
    require(ClientToScreen(d.app.window(),&p)!=0,"Cannot address zoom gesture");
    SendMessageW(d.app.window(),WM_MOUSEWHEEL,MAKEWPARAM(0,steps*WHEEL_DELTA),MAKELPARAM(p.x,p.y));d.draw();
}
void orbit(Driver& d,float dx){
    const View& v=d.app.view();Pixel mid{v.width*.5f,v.height*.5f},end{mid.x+dx,mid.y};
    d.mouse(WM_MBUTTONDOWN,mid,MK_MBUTTON|MK_CONTROL);d.mouse(WM_MOUSEMOVE,end,MK_MBUTTON|MK_CONTROL);d.mouse(WM_MBUTTONUP,end);d.draw();
}
struct Sightline {
    unsigned visible=0,blocked=0;
    int count()const{int n=0;for(unsigned bits=visible;bits;bits&=bits-1)++n;return n;}
};
Sightline sightline(Driver& d,const Unit& u){
    // Survey the real lens: a building in front of a person should occupy those
    // pixels. The camera moves, not the squad, to get a useful movement shot.
    const Game& g=d.app.match();const View& v=d.app.view();Sightline view;
    for(int i=0;i<u.members;++i){
        const auto foot=g.memberPose(u,i);V3 sole{foot.pos.x,foot.y+.065f,foot.pos.z};
        auto px=v.camera.project(sole,v.width,v.height);if(!d.exposed(px))continue;
        Ray ray=v.camera.ray(px.x,px.y,v.width,v.height);auto h=pickField(g,ray);
        const bool blocked=h.hit&&h.distance+.02f<dot(sole-ray.origin,ray.dir);
        (blocked?view.blocked:view.visible)|=1u<<i;
    }
    return view;
}
// Select an exposed person, not a synthetic ray against the command point.
float choosePerson(Driver& d,Id id){
    const auto& g=d.app.match();const auto& v=d.app.view();const Unit& u=*g.unit(id);
    for(int view=0;view<8;++view){
        Pixel best{};float separation=-1;const auto root=g.pose(u);const auto anchor=d.screen(root.pos,root.y+.32f);
        for(int i=0;i<u.members;++i){const auto foot=g.memberPose(u,i);Pixel p=rounded(d.screen(foot.pos,foot.y+.33f-.075f*foot.cover));
            if(!d.exposed(p) || pickObject(g,v,p,PickScope::Player).unit!=id)continue;
            const float dx=p.x-anchor.x,dy=p.y-anchor.y,dist=dx*dx+dy*dy;
            if(dist>separation){best=p;separation=dist;}
        }
        if(separation>=0){d.click(best);require(v.selected.size()==1&&v.selected.front()==id,"Visible member did not select its squad");return std::sqrt(separation);}
        orbit(d,105);
    }
    throw std::runtime_error("No exposed squad member after orbiting the deployment");
}
// Author no test scenery. Find an accessible street/verge from the live image;
// prefer a curb with masonry or a tree nearby over the empty deployment pad.
Pixel destination(Driver& d,const Unit& u){
    const auto& g=d.app.match();const auto& v=d.app.view();float high=-1e9f;Pixel best{};
    for(float distance:{4.f,5.f,6.f,7.f})for(int a=0;a<32;++a){
        V2 f{std::sin(a*Pi/16),std::cos(a*Pi/16)},side{f.z,-f.x},target=u.pos+f*distance;
        if(!g.visibleTo(0,target)||!g.world.passable(target,false))continue;
        Pixel p=rounded(d.screen(target,g.world.ground(target)));if(!d.exposed(p))continue;
        const auto h=pickField(g,v.camera.ray(p.x,p.y,v.width,v.height));
        if(!h.hit||len(xz(h.point)-target)>.22f||std::abs(h.point.y-g.world.ground(target))>.23f)continue;
        float score=0;bool connected=true;
        for(float s=.5f;s<=distance;s+=.5f){const V2 q=u.pos+f*s;if(!g.world.passable(q,false)){connected=false;break;}
            for(float off:{-.95f,.95f}){const V2 edge=q+side*off;score+=g.world.height(edge)>g.world.ground(edge)+.48f?1.f:0.f;}}
        if(connected && score+.07f*distance>high){high=score+.07f*distance;best=p;}
    }
    require(high>-1e8f,"No unobstructed outdoor destination in the player view");return best;
}
// Repeat the actual obstruction after the film, with the formation stopped.
// A canceled hold must leave that view alone; a fresh hold must clear it.
void trackingRoof(Driver& d,Id id,float obstructedYaw,std::ostream& out) {
    const auto& g=d.app.match();const auto& v=d.app.view();const HWND window=d.app.window();
    auto space=[&](UINT message,LPARAM flags=0){SendMessageW(window,message,VK_SPACE,flags);};
    d.button(UiCmd::Resume);d.press(VK_F3);d.press(VK_SPACE);
    orbit(d,std::round(std::remainder(obstructedYaw-v.camera.yaw,2*Pi)/.0075f));
    const int members=g.unit(id)->members;
    auto sight=[&]{return sightline(d,*g.unit(id));};
    const auto roof=sight();
    require((roof.blocked|roof.visible)==(1u<<members)-1 && roof.count()*2<members,
            "Could not return to the obstructed street view with the whole formation in frame");
    const auto low=v.camera;
    auto interrupted=[&](const char* why){
        space(WM_KEYDOWN,1L<<30); // queued repeat, not a second physical press
        d.draw(.125f);space(WM_KEYUP);
        require(v.camera.elevation==low.elevation && v.camera.yaw==low.yaw && sight().count()*2<members,why);
    };
    space(WM_KEYDOWN);space(WM_SYSKEYUP);
    interrupted("A system-key release left the camera tracking");
    space(WM_KEYDOWN);SendMessageW(window,WM_KILLFOCUS,0,0);SendMessageW(window,WM_SETFOCUS,0,0);
    interrupted("Focus loss let a repeated Space restart tracking");
    space(WM_KEYDOWN);d.press('P');d.press('P');
    interrupted("Resume restored an interrupted camera gesture");
    SendMessageW(window,WM_KEYDOWN,VK_CONTROL,0);d.press('1');SendMessageW(window,WM_KEYUP,VK_CONTROL,0);
    space(WM_KEYDOWN);d.press('9');require(v.selected.empty(),"Empty group did not clear the selection");
    d.press('1');require(v.selected.size()==1&&v.selected.front()==id,"Lost the stored street formation");
    interrupted("Tracking crossed from an old selection into a recalled group");
    d.capture(L"06-roof-before-hold.bmp");
    space(WM_KEYDOWN);
    for(int i=0;i<10;++i)d.app.advance(.125f);
    space(WM_KEYUP);d.capture(L"07-held-tracking.bmp");
    const auto open=sight();
    require(v.camera.yaw==low.yaw && open.count()*2>members && (open.visible&roof.blocked),
            "Holding Space failed to reveal the formation above the roof at the player's bearing");
    out<<"  Inspection hold: "<<roof.count()<<" -> "<<open.count()<<" exposed members without changing bearing; "
           "release, focus loss, pause and group changes all canceled follow.\n";
}
}

bool fieldWalk(const fs::path& output,std::ostream& out){
    Driver d(output/"fieldwalk");const Game& g=d.app.match();const View& v=d.app.view();
    d.choose(UiCmd::Biome,int(Biome::City));d.choose(UiCmd::Faction,int(Faction::China));
    d.choose(UiCmd::Climate,int(Climate::Clear));d.button(UiCmd::Start);
    require(v.screen==Screen::Battle && BattlePaces[v.pace].rate==.5f,"Not a fresh half-speed skirmish");
    const auto it=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return u.owner==0&&u.kind==Kind::Rifle;});
    require(it!=g.units.end(),"No player rifle squad");const Id id=it->id;const int members=it->members;
    d.mapCenter(it->pos*(1.f/g.world.size));choosePerson(d,id);d.press(VK_SPACE);
    const Pixel end=destination(d,*g.unit(id));d.click(end,true);
    require(g.unit(id)->moving,"Right-click on physical ground did not start the move");
    const auto goal=g.unit(id)->goal;d.capture(L"01-street-order.bmp");
    wheel(d,13);d.press(VK_SPACE);d.capture(L"02-inspection.bmp");
    const int initialFeet=sightline(d,*g.unit(id)).count();
    int visibleFeet=initialFeet;
    for(int a=0;a<8&&visibleFeet<members;++a){orbit(d,105);visibleFeet=sightline(d,*g.unit(id)).count();}
    require(visibleFeet==members,"Could not frame the whole moving squad clear of the roof");
    d.capture(L"02b-inspection-open.bmp");d.press(VK_F3);
    std::array<V2,5> start{};for(int i=0;i<members;++i)start[i]=g.memberPose(*g.unit(id),i).pos;
    wchar_t env[32768];const DWORD chars=GetEnvironmentVariableW(L"FIELDGLASS_WALK_FRAMES",env,DWORD(std::size(env)));
    require(chars<std::size(env),"Movie path too long");const fs::path frames=chars?fs::path(env):fs::path{};
    if(chars)fs::create_directories(frames);
    std::ofstream trace(d.dir/"people.csv");trace.exceptions(std::ios::badbit|std::ios::failbit);
    trace<<"frame,simulation_s,member,x,y,z,travel,cover\n"<<std::fixed<<std::setprecision(4);
    constexpr int count=216;constexpr float dt=1.f/24.f;const float before=g.time;
    int reframed=-1;unsigned blocked=0;float previousYaw=v.camera.yaw,outTurn=0,backTurn=0,obstructedYaw=0;
    SendMessageW(d.app.window(),WM_KEYDOWN,VK_SPACE,0); // one hold, not a synthetic tap before every frame
    for(int n=0;n<count;++n){
        if(n==104)SendMessageW(d.app.window(),WM_KEYDOWN,'E',0);
        if(n==118){
            SendMessageW(d.app.window(),WM_KEYUP,'E',0);
            SendMessageW(d.app.window(),WM_KEYUP,VK_SPACE,0);
        }
        // Keep the foreground roof in the film, then demonstrate a real
        // player orbit back into a useful sightline rather than filming it.
        const float delta=std::remainder(v.camera.yaw-previousYaw,2*Pi);previousYaw=v.camera.yaw;
        if(n>104&&n<=132)outTurn+=delta;
        if(n>132&&reframed<0)backTurn+=delta;
        if(n==132){
            obstructedYaw=v.camera.yaw;
            blocked=sightline(d,*g.unit(id)).blocked;
            require(blocked&&std::abs(outTurn)>.15f,"Outward orbit did not put physical scenery between the camera and a person");
            SendMessageW(d.app.window(),WM_KEYDOWN,'Q',0);
        }
        if(n>=146&&reframed<0){
            const auto sight=sightline(d,*g.unit(id));
            if(sight.count()>=members-1&&(sight.visible&blocked)&&backTurn*std::copysign(1.f,outTurn)<-.15f){
                SendMessageW(d.app.window(),WM_KEYUP,'Q',0);reframed=n;
            }
        }
        d.pump();fs::path shot;
        if(chars){wchar_t name[32];swprintf_s(name,L"%04d.bmp",n);shot=frames/name;}
        d.app.frame(dt,false,shot);if(chars)require(d.app.captured(),"Could not read a film frame");
        if(n==48 || n==118)d.capture(n==48?L"03-first-strides.bmp":L"04-turning-camera.bmp");
        const Unit* u=g.unit(id);require(u&&u->members==members&&v.screen==Screen::Battle,"Lost the player formation during inspection");
        if(n<118){
            V3 group{};
            for(int i=0;i<members;++i){
                const auto m=g.memberPose(*u,i);
                group=group+V3{m.pos.x,m.y+.33f-.075f*m.cover,m.pos.z};
            }
            const auto px=v.camera.project(group*(1.f/members),v.width,v.height);
            require(std::hypot(px.x-v.width*.5f,px.y-v.height*.5f)<1.f,
                    "Held camera lagged the displayed formation or followed its invisible anchor");
        }
        for(int i=0;i<members;++i){const auto m=g.memberPose(*u,i);
            trace<<n<<','<<g.presentationTime()<<','<<i<<','<<m.pos.x<<','<<m.y<<','<<m.pos.z<<','<<m.travelPhase<<','<<m.cover<<'\n';}
    }
    SendMessageW(d.app.window(),WM_KEYUP,'Q',0);
    require(reframed>=0,"The return camera orbit never recovered the moving section");
    require(std::abs(g.time-before-count*dt*.5f)<SimulationStep+.001f,"Half-speed walk did not track the wall clock");
    float least=1e9f;const Unit& stopped=*g.unit(id);for(int i=0;i<members;++i)least=std::min(least,len(g.memberPose(stopped,i).pos-start[i]));
    require(least>.65f,"A squad member did not advance with the player's order");
    d.press(VK_F3);wheel(d,-13);d.press('H');d.mapCenter(stopped.pos*(1.f/g.world.size));
    choosePerson(d,id);d.press(VK_SPACE);wheel(d,13);d.press(VK_SPACE);
    const float px=choosePerson(d,id);require(px>9.f,"Individual selection was not exercised beyond the click margin");
    d.press('X');d.press('P');const auto pose=g.memberPose(*g.unit(id),0);d.draw(.15f);
    require(len(g.memberPose(*g.unit(id),0).pos-pose.pos)<1e-6f,"Paused individual kept moving");d.capture(L"05-paused-half-speed.bmp");
    out<<"  Real inspection orbit: "<<initialFeet<<" exposed soles at the HQ roofline, "<<visibleFeet<<" in the open; after foreground occlusion, a player return orbit recovered the section at film frame "<<reframed<<".\n";
    out<<"  Fresh 1v1 "<<g.map.title<<" seed "<<g.config.seed<<" / "<<label(g.config.faction)<<", "<<d.app.adapter()<<". Player click on a visible person, RMB to ("<<goal.x<<','<<goal.z<<"), zoom, orbit, select again, stop, pause. "
       <<members<<" members moved at least "<<least<<" scene units; picked a visible person "<<px<<" client pixels from anchor at inspection zoom. "<<count<<" presentations at 24/s and 0.5x ("<<g.time-before<<" simulated seconds).\n";
    trackingRoof(d,id,obstructedYaw,out);
    return true;
}
}
