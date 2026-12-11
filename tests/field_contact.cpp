#include "native_driver.hpp"
#include "tank_secondary.hpp"
#include <cwchar>
#include <fstream>
#include <iomanip>
#include <ostream>

namespace fgcheck {
namespace {
constexpr int Frames=168, Fps=24;
constexpr float FrameDt=1.f/Fps;
constexpr float degrees(float r){return r*(180.f/Pi);}
V2 facing(float yaw){return {std::sin(yaw),std::cos(yaw)};}
V2 side(V2 f){return {f.z,-f.x};}
float bearing(V2 d){return std::atan2(d.x,d.z);}
V3 above(const Game& g,V2 p,float h){return {p.x,g.world.ground(p)+h,p.z};}
Pixel project(const Camera& c,const View& v,V3 p){return c.project(p,v.width,v.height);}
float pixels(Pixel a,Pixel b){return std::hypot(a.x-b.x,a.y-b.y);}
std::ostream& operator<<(std::ostream& s,V2 p){return s<<'('<<p.x<<','<<p.z<<')';}
std::ostream& operator<<(std::ostream& s,V3 p){return s<<'('<<p.x<<','<<p.y<<','<<p.z<<')';}
std::ostream& operator<<(std::ostream& s,Pixel p){return s<<'('<<p.x<<','<<p.y<<')';}

fs::path onF(fs::path p){
    require(p.is_absolute()&&_wcsicmp(p.root_name().c_str(),L"F:")==0,"Contact captures need an absolute F: directory");return p;
}
fs::path number(int n){wchar_t buf[24];swprintf_s(buf,L"%04d.bmp",n);return buf;}
fs::path movieDirectory(){
    wchar_t name[32768];DWORD n=GetEnvironmentVariableW(L"FIELDGLASS_CONTACT_FRAMES",name,DWORD(std::size(name)));
    require(n<std::size(name),"FIELDGLASS_CONTACT_FRAMES is too long");if(!n)return {};
    auto dir=onF(name);fs::create_directories(dir);
    require(!fs::exists(dir/number(Frames)),"Choose a frame directory without a stale numbered tail");return dir;
}
void buildId(std::ostream& log){
    wchar_t name[32768];DWORD n=GetModuleFileNameW(nullptr,name,DWORD(std::size(name)));
    require(n&&n<std::size(name),"Cannot identify the running native check");
    fs::path path(name);std::ifstream in(path,std::ios::binary);require(in.is_open(),"Cannot fingerprint native check");
    uint64_t hash=14695981039346656037ULL;std::array<char,16384> buf;
    while(in){in.read(buf.data(),buf.size());for(std::streamsize i=0;i<in.gcount();++i)hash=(hash^uint8_t(buf[size_t(i)]))*1099511628211ULL;}
    require(in.eof()&&!in.bad(),"Incomplete build fingerprint");log<<path<<" fnv1a64="<<std::hex<<hash<<std::dec<<'\n';
}
const Unit& live(const Game& g,Id id){auto* u=g.unit(id);require(u&&u->hp>0,"Contact actor lost: #"+std::to_string(id));return *u;}
void tap(Driver& d,unsigned k){SendMessageW(d.app.window(),WM_KEYDOWN,k,0);SendMessageW(d.app.window(),WM_KEYUP,k,0);}
void pressField(Driver& d,Pixel p,bool right){
    d.mouse(WM_MOUSEMOVE,p);d.mouse(right?WM_RBUTTONDOWN:WM_LBUTTONDOWN,p,right?MK_RBUTTON:MK_LBUTTON);
    d.mouse(right?WM_RBUTTONUP:WM_LBUTTONUP,p);
}
void drag(Driver& d,float dx,float dy,bool orbit){
    auto& v=d.app.view();Pixel a{v.width*.5f,v.height*.5f},b{a.x+std::round(dx),a.y+std::round(dy)};
    WPARAM keys=MK_MBUTTON|(orbit?MK_CONTROL:0);d.mouse(WM_MBUTTONDOWN,a,keys);d.mouse(WM_MOUSEMOVE,b,keys);d.mouse(WM_MBUTTONUP,b);
}
// The proposed Camera is just a scout's viewfinder. Only wheel, orbit and pan
// gestures change the player's actual lens. No free camera or fog override.
void frame(Driver& d,const Camera& wanted){
    const auto& v=d.app.view();drag(d,std::remainder(wanted.yaw-v.camera.yaw,2*Pi)/.0075f,(v.camera.elevation-wanted.elevation)/.005f,true);
    POINT c{v.width/2,v.height/2};require(ClientToScreen(d.app.window(),&c)!=0,"Cannot locate wheel gesture");
    int dz=int(std::lround(WHEEL_DELTA*std::log(wanted.span/v.camera.span)/std::log(.84f)));
    SendMessageW(d.app.window(),WM_MOUSEWHEEL,MAKEWPARAM(0,dz),MAKELPARAM(c.x,c.y));
    Pixel p=project(v.camera,v,wanted.center);drag(d,v.width*.5f-p.x,v.height*.5f-p.y,false);d.draw();
}
bool inSight(const Game& g,const Camera& c,const View& v,V3 q){
    Pixel p=project(c,v,q);if(p.x<12||p.y<12||p.x>v.width-12||p.y>v.height-12||!g.visibleTo(0,xz(q)))return false;
    auto r=c.ray(p.x,p.y,v.width,v.height);auto h=pickField(g,r);return !h.hit||h.distance+.025f>=dot(q-r.origin,r.dir);
}
bool groundPixel(const Driver& d,V2 q,Pixel& p){
    const auto& g=d.app.match();const auto& v=d.app.view();p=project(v.camera,v,above(g,q,0));p={std::round(p.x),std::round(p.y)};
    if(!d.exposed(p)||!g.visibleTo(0,q))return false;auto h=pickField(g,v.camera.ray(p.x,p.y,v.width,v.height));
    return h.hit&&len(xz(h.point)-q)<.16f&&std::abs(h.point.y-g.world.ground(q))<.20f;
}
bool pass(const Game& g,V2 a,V2 b,bool heavy){
    V2 d=b-a;int n=std::max(1,int(std::ceil(len(d)/Pitch)));
    for(int i=0;i<=n;++i){V2 p=a+d*(float(i)/n);
        if(p.x<1||p.z<1||p.x>=g.world.size-1||p.z>=g.world.size-1||!g.world.passable(p,heavy))return false;
    }return true;
}
bool pavement(const Game& g,V2 p){
    auto m=g.world.get(int(p.x/Pitch),std::max(0,int(std::ceil(g.world.ground(p)/Pitch))-1),int(p.z/Pitch));
    return m==Mat::Asphalt||m==Mat::Concrete||m==Mat::Aggregate;
}
bool clearRay(const Game& g,V3 a,V3 b){V3 delta=b-a;return !g.world.cast({a,norm(delta)},len(delta)-.03f).hit;}
void selectTank(Driver& d,const Unit& u,std::ostream& log){
    auto& v=d.app.view();d.mapCenter(u.pos*(1.f/d.app.match().world.size));
    for(int n=0;n<8;++n){Pixel p=d.screen(u.pos,u.y+.52f);p={std::round(p.x),std::round(p.y)};
        if(d.exposed(p)&&pickObject(d.app.match(),v,p,PickScope::Player).unit==u.id){
            d.click(p);require(v.selected.size()==1&&v.selected[0]==u.id,"LMB did not select the exposed starter tank");
            log<<"Fresh LMB tank #"<<u.id<<" at "<<u.pos<<" client="<<p<<"; overview yaw/elevation="<<degrees(v.camera.yaw)<<'/'<<degrees(v.camera.elevation)<<" deg\n";
            d.press(VK_SPACE);return;
        }drag(d,105,0,true);d.draw();
    }throw std::runtime_error("Starter tank is not selectable around the command house");
}
void leaveYard(Driver& d,Id id,std::ostream& log){
    auto& g=d.app.match();auto& v=d.app.view();const V2 start=live(g,id).pos,toward=norm(g.map.starts[1]-start);
    auto overview=v.camera;overview.span=17;overview.elevation=1.05f;frame(d,overview);
    float best=-100;V2 goal{};Pixel click{};
    for(int a=0;a<32;++a)for(float dist:{5.6f,4.4f,3.5f}){
        auto f=facing(bearing(toward)+a*Pi/16);if(dot(f,toward)<.20f)continue;auto q=start+f*dist;Pixel p;
        if(!pass(g,start,q,true)||!groundPixel(d,q,p))continue;
        float score=dot(f,toward)+.16f*dist+(pavement(g,q)?1.f:0.f);
        if(score>best){best=score;goal=q;click=p;}
    }
    require(best>-100,"No visible drive out of the fresh deployment");d.click(click,true);
    require(live(g,id).moving&&len(live(g,id).goal-goal)<.22f,"RMB was not a move toward the opposing deployment");
    d.capture(L"02-fresh-drive.bmp");const float budget=len(goal-start)/spec(Kind::Tank).speed+.85f;
    const int steps=int(std::ceil(budget/(.12f*BattlePaces[v.pace].rate)))+1;
    for(int i=0;i<steps&&live(g,id).moving&&v.screen==Screen::Battle;++i)d.draw(.12f);
    const auto at=live(g,id).pos;log<<"Fresh RMB "<<click<<" -> "<<goal<<", observed "<<start<<" -> "<<at<<", X stop at t="<<g.time<<" (no staging yet)\n";
    require(v.screen==Screen::Battle&&dot(at-start,toward)>.42f&&len(at-start)>2.5f,"Tank did not drive out toward the opposing side");
    d.press('X');d.capture(L"02b-fresh-arrival.bmp");
}

struct Site{V2 squad,patrol,drive;Camera lens;float score;};
Site chooseIncident(const Driver& d,const Unit& tank,const Unit& unit){
    auto& g=d.app.match();auto& v=d.app.view();const V2 start=tank.pos,ahead=norm(start-g.map.starts[0]);std::vector<Site> sites;
    for(int i=0;i<32;++i)for(float range:{5.8f,4.9f})for(float hand:{1.f,-1.f}){
        V2 f=facing(bearing(ahead)+i*2*Pi/32),s=side(f)*hand;
        V2 at=start+f*range,walk=at-s*1.45f,drive=start+f*1.85f+s*1.95f;
        if(!g.visibleTo(0,at)||!g.visibleTo(0,walk)||!pass(g,start,drive,true)||!pass(g,at,walk,false))continue;
        bool clear=true;
        for(int j=0;j<unit.members&&clear;++j){auto slot=formationSlot(unit.kind,unit.members,j);auto off=side(s)*(-slot.x)+s*(-slot.z);
            clear=g.visibleTo(0,at+off)&&g.visibleTo(0,walk+off)&&pass(g,at,at+off,false)&&pass(g,at+off,walk+off,false);}
        // The local rifle section must neither screen the roof nor resolve the
        // incident for the player. Don't move/disable it to clear the lane.
        for(auto& u:g.units)if(u.owner==0&&u.id!=tank.id&&std::min(len(u.pos-at),len(u.pos-walk))<5.4f)clear=false;
        if(!clear||!clearRay(g,above(g,start,.8f),above(g,at,.42f))||!clearRay(g,above(g,drive,.8f),above(g,walk,.42f)))continue;
        float score=dot(ahead,f)+.8f*pavement(g,at)+.6f*pavement(g,drive)+.25f*pavement(g,walk);
        sites.push_back({at,walk,drive,{},score});
    }
    std::stable_sort(sites.begin(),sites.end(),[](const Site& a,const Site& b){return a.score>b.score;});
    for(auto& site:sites){auto f=norm(site.squad-start);V2 mid=(start+site.squad+site.patrol+site.drive)*.25f;
        for(float elev:{.64f,.82f,1.00f})for(float yaw:{-1.35f,1.79f,-1.80f,1.34f}){
            Camera c;c.center=above(g,mid,.60f);c.yaw=bearing(f)+yaw;c.elevation=elev;c.span=std::max(6.6f,10.2f*v.height/v.width);
            if(inSight(g,c,v,above(g,start,.63f))&&inSight(g,c,v,above(g,site.drive,.09f))&&inSight(g,c,v,above(g,site.squad,.24f))&&inSight(g,c,v,above(g,site.patrol,.24f))){site.lens=c;return site;}
        }
    }throw std::runtime_error("No visible cross-street for the bounded incident on the generated ground");
}
// Isolated staging boundary. Send the opposing patrol's order while it is still
// actually linked at its own deployment. Relocate only its start transform;
// the normal restore path fits its soles and the next tick computes both teams'
// intel/link. No change to health, clocks, AI, sight, terrain or ballistics.
void stagePatrol(Driver& d,Id id,const Site& scene,std::ostream& log){
    Game& g=const_cast<Game&>(d.app.match());auto it=std::find_if(g.units.begin(),g.units.end(),[&](const Unit& u){return u.id==id;});
    require(it!=g.units.end()&&it->owner!=0&&it->linked,"Opposing starter patrol not available at its original deployment");
    auto& u=*it;log<<"STAGED CONTACT (not an AI encounter): original #"<<id<<" owner/team="<<u.owner<<'/'<<g.players[u.owner].team<<", "<<u.members<<" members, "<<u.pos<<" -> "<<scene.squad<<", patrol order -> "<<scene.patrol<<" at t="<<g.time<<'\n';
    Order o;o.action=Action::Move;o.units={id};o.point=scene.patrol;auto reply=g.issue(u.owner,o);require(reply.ok,reply.message);
    u.previous.pos=u.pos=scene.squad;u.previous.y=u.y=g.world.ground(u.pos);u.previous.yaw=u.previous.turret=u.yaw=u.turret=bearing(scene.patrol-u.pos);
}
Pixel mainMark(const Driver& d,const Unit& u,V2 contact){
    const auto& g=d.app.match();auto p=g.pose(u);
    for(int j=0;j<32;++j)for(float dist:{4.8f,3.6f,2.8f}){
        int step=(j+1)/2*(j%2?-1:1);V2 q=p.pos+facing(p.turret+step*Pi/16)*dist;Pixel px;
        if(len(q-contact)<3.8f||!groundPixel(d,q,px)||!clearRay(g,above(g,p.pos,.85f),above(g,q,.15f)))continue;
        bool free=true;for(const auto& actor:g.units)if(actor.id!=u.id&&len(actor.pos-q)<2.f)free=false;
        if(free)return px;
    }throw std::runtime_error("No exposed separate ground mark for the player's cannon control");
}

// Same local Y/X/Z rotations as a presented Part; distances below are scene
// distances, including for a rotating tube, not radians added to translations.
V3 rotate(const Part& p,V3 q){
    float c=std::cos(p.roll),s=std::sin(p.roll),x=c*q.x-s*q.y,y=s*q.x+c*q.y;
    c=std::cos(p.pitch);s=std::sin(p.pitch);float z=s*y+c*q.z;y=c*y-s*q.z;
    c=std::cos(p.yaw);s=std::sin(p.yaw);return {c*x+s*z,y,c*z-s*x};
}
float travel(const Part& a,const Part& b){
    const V3 delta=a.center-b.center;float distance=len(delta);
    for(V3 p:{V3{a.half.x,0,0},V3{0,a.half.y,0},V3{0,0,a.half.z}})distance=std::max(distance,len(delta+rotate(a,p)-rotate(b,p)));
    return distance;
}
float lipGap(const Part& tube,V3 release){
    const V3 d=release-tube.center;
    return len(V3{std::max(0.f,std::abs(dot(d,rotate(tube,{1,0,0})))-tube.half.x),
                  std::max(0.f,std::abs(dot(d,rotate(tube,{0,1,0})))-tube.half.y),
                  dot(d,rotate(tube,{0,0,1}))-tube.half.z});
}
struct Displacement {float gun=0,hull=0,roofSlide=0,roofPixels=0,restLipGap=0;};
// Sample the exact model inputs rendered this frame. A counterfactual copy with
// just one trigger removed is CPU geometry ONLY; it never enters App or a BMP.
struct ArtWitness {
    uint16_t gun,body,roof;std::vector<Part> active,rest;
    explicit ArtWitness(Faction f){auto* rig=rosterRig(Kind::Tank,f);require(rig,"Missing deployed tank rig");
        auto mesh=[&](RosterJoint role){auto it=std::find_if(rig->mounts.begin(),rig->mounts.end(),[&](const RosterMount& m){return m.joint==role;});
            require(it!=rig->mounts.end(),"Missing fitted tank hull, primary or roof gun");return it->mesh;};
        gun=mesh(RosterJoint::Gun);body=mesh(RosterJoint::Body);roof=mesh(RosterJoint::Secondary);}
    Displacement sample(const Driver& d,const Unit& u,bool secondary){
        const auto& g=d.app.match();auto& v=d.app.view();Pose pose=g.pose(u);float t=g.presentationTime();auto f=g.players[u.owner].faction;
        const uint32_t mark=teamColor(u.owner,g.players[u.owner].team,g.players[0].team);Unit quiet=u;
        (secondary?quiet.secondaryFiredAt:quiet.firedAt)=-100.f;active.clear();rest.clear();
        vehicleParts(g.world,u,pose,f,mark,t,active);vehicleParts(g.world,quiet,pose,f,mark,t,rest);
        auto part=[](const std::vector<Part>& parts,uint16_t mesh)->const Part&{
            auto i=std::find_if(parts.begin(),parts.end(),[&](const Part& p){return p.mesh==mesh;});
            require(i!=parts.end(),"Fitted weapon or hull absent from presented tank");return *i;};
        const auto& fired=part(active,roof);const auto& neutral=part(rest,roof);
        return {travel(part(active,gun),part(rest,gun)),travel(part(active,body),part(rest,body)),
                dot(xz(neutral.center-fired.center),facing(pose.secondaryYaw)),
                pixels(project(v.camera,v,fired.center),project(v.camera,v,neutral.center)),
                lipGap(neutral,tankSecondaryMuzzle(pose,f,g.world))};
    }
};

// Read only the common socket-to-target rectangle of two untouched presented
// frames. Look for a NEW warm streak along the middle of its path, and light
// *outside* its narrow ribbon near the socket. A telemetry-only shot, a lone
// dot or the cannon flash elsewhere cannot supply both observations.
struct Strip {
    int x,y,w,h;std::vector<uint32_t> rgb;
    Strip(const fs::path& file,int x,int y,int w,int h):x(x),y(y),w(w),h(h),rgb(size_t(w)*h){
        std::ifstream in(file,std::ios::binary);BITMAPFILEHEADER f{};BITMAPINFOHEADER b{};
        in.read(reinterpret_cast<char*>(&f),sizeof f);in.read(reinterpret_cast<char*>(&b),sizeof b);
        require(in&&f.bfType==0x4d42&&b.biBitCount==32&&b.biWidth>=x+w&&-b.biHeight>=y+h,"Unexpected native contact BMP");
        for(int i=0;i<h;++i){in.seekg(std::streamoff(f.bfOffBits)+4LL*((y+i)*b.biWidth+x));in.read(reinterpret_cast<char*>(rgb.data()+i*w),4LL*w);}
        require(bool(in),"Incomplete native contact image");
    }
    uint32_t at(int i,int j)const{return rgb[size_t(j-y)*w+i-x];}
};
struct Light {int flash=0,trace=0;};
Light changedLight(const View& v,const fs::path& before,const fs::path& after,Pixel a,Pixel b,float worldLength,float strength){
    float span=pixels(a,b),scale=v.height/v.camera.span;if(span<32||worldLength<1)return {};
    int pad=int(std::ceil(.15f*scale))+2;
    int x=std::max(0,int(std::floor(std::min(a.x,b.x)))-pad),y=std::max(0,int(std::floor(std::min(a.y,b.y)))-pad);
    int w=std::min(v.width,int(std::ceil(std::max(a.x,b.x)))+pad+1)-x,h=std::min(v.height,int(std::ceil(std::max(a.y,b.y)))+pad+1)-y;
    if(w<=0||h<=0)return {};Strip old(before,x,y,w,h),now(after,x,y,w,h);float dx=(b.x-a.x)/span,dy=(b.y-a.y)/span;
    auto lit=[&](float s,float off){int i=int(std::lround(a.x+dx*s-dy*off)),j=int(std::lround(a.y+dy*s+dx*off));
        if(i<x||i>=x+w||j<y||j>=y+h)return false;uint32_t l=now.at(i,j),k=old.at(i,j);
        auto red=[](uint32_t p){return int((p>>16)&255);};auto green=[](uint32_t p){return int((p>>8)&255);};
        return red(l)>int(l&255)+8&&red(l)+green(l)>red(k)+green(k)+24;
    };
    Light result;for(int n=0;n<20;++n){float s=span*(.23f+.53f*n/19);result.trace+=lit(s,0)||lit(s,-1)||lit(s,1);}
    int ribbon=int(std::ceil(std::max(.86f,.029f*scale)*strength))+1;
    for(int s=2;s<int(.35f*span/worldLength);++s)for(int off=ribbon;off<=int(.09f*scale);++off)result.flash+=int(lit(float(s),float(off)))+int(lit(float(s),float(-off)));
    return result;
}
struct Pulse {int frame=-1;float at=-100,strength=0,heavyAt=-100;V3 muzzle{},end{},main{};};
const WorldFx* event(const Game& g,Id actor,FxKind kind){
    for(auto& e:g.world.effects)if(e.source.actor==actor&&e.kind==kind)return &e;return nullptr;
}
}

bool fieldContact(const fs::path& output,std::ostream& out){
    const auto frames=movieDirectory();Driver d(onF(fs::absolute(output))/"contact");const Game& g=d.app.match();const View& v=d.app.view();
    std::ofstream log(d.dir/"contact.txt");log.exceptions(std::ios::badbit|std::ios::failbit);log<<std::unitbuf<<std::fixed<<std::setprecision(3);buildId(log);
    require(v.screen==Screen::Setup,"Not a fresh native briefing");d.choose(UiCmd::Mode,int(Mode::Teams));d.choose(UiCmd::Side,1);d.choose(UiCmd::Biome,int(Biome::City));
    d.choose(UiCmd::Faction,int(Faction::China));d.choose(UiCmd::Climate,int(Climate::Clear));d.button(UiCmd::Start);
    require(v.screen==Screen::Battle&&g.time==0&&g.players.size()==2&&BattlePaces[v.pace].rate==.5f,"Expected fresh half-speed 1v1 deployment");
    const auto starter=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return u.owner==0&&u.linked&&u.kind==Kind::Tank;});
    const auto opposition=std::find_if(g.units.begin(),g.units.end(),[&](const Unit& u){return g.players[u.owner].team!=g.players[0].team&&u.kind==Kind::Rifle;});
    require(starter!=g.units.end()&&opposition!=g.units.end(),"Missing starter tank/opposing formation");Id tank=starter->id,patrol=opposition->id;
    log<<g.map.title<<" seed="<<g.config.seed<<" 1v1 "<<label(g.config.faction)<<" vs "<<label(g.players[opposition->owner].faction)<<", "<<label(g.config.climate)<<" hour="<<g.config.startHour
       <<", "<<d.app.adapter()<<", client="<<v.width<<'x'<<v.height<<", shadows="<<v.shadows<<", sampling="<<samplingLabel(v.sampling)<<", 0.5x, audio output off\n";
    selectTank(d,*starter,log);d.capture(L"01-fresh-deployment.bmp");leaveYard(d,tank,log);
    log<<"Unstaged gap from the advanced tank to the opposing starter="<<len(live(g,patrol).pos-live(g,tank).pos)<<" scene units; no change to either deployment through 02b.\n";
    Site site=chooseIncident(d,live(g,tank),live(g,patrol));frame(d,site.lens);stagePatrol(d,patrol,site,log);
    // Framing is locked from here until the last numbered presentation.
    Pixel drive;d.press(VK_F3);require(v.cleanView&&groundPixel(d,site.drive,drive)&&!pickObject(g,v,drive,PickScope::Hostile).unit,"Cannot address approach on physical ground");
    V2 origin=live(g,tank).pos;d.click(drive,true);require(live(g,tank).moving&&len(live(g,tank).goal-site.drive)<.22f,"RMB did not send the selected tank into contact");
    d.capture(L"03-incident-order.bmp");log<<"Player RMB "<<drive<<" -> "<<site.drive<<". Clean lens center="<<v.camera.center<<", yaw/elevation="<<degrees(v.camera.yaw)<<'/'<<degrees(v.camera.elevation)
        <<" deg span="<<v.camera.span<<"; parked camera for "<<Frames<<" presentations at "<<Fps<<"/s. At frame 84: F + LMB at a separate ground mark.\n";
    std::ofstream csv(d.dir/"presentations.csv");csv.exceptions(std::ios::badbit|std::ios::failbit);
    csv<<"frame,wall_s,present_s,sim_tick_s,tank_x,tank_z,hull_deg,primary_deg,roof_deg,primary_at,roof_at,visible_members,moving_members,pulse,casing,streak,heavy_flash,last_release_px_x,last_release_px_y,last_hit_px_x,last_hit_px_y,roof_slide,roof_slide_px,gun_delta,hull_delta,rest_lip_gap,new_flash_pixels,new_streak_samples_of_20\n"<<std::fixed<<std::setprecision(4);
    ArtWitness art(g.config.faction);Pulse pulse;int bursts=0,combined=-1,mainFrame=-1,beforeN=-1,maxWalkers=0,concurrent=0;
    float bestAdvance=0,maxSplit=0,mainAt=-100,begin=g.presentationTime();bool ordered=false;const float startGap=len(site.squad-origin);
    V2 lastContact=site.squad;
    const fs::path before=d.dir/L"04-before-secondary.bmp",release=d.dir/L"05-secondary.bmp",heavy=d.dir/L"06-main-control.bmp";
    for(int n=0;n<Frames;++n){
        d.pump();if(n==84){auto px=mainMark(d,live(g,tank),lastContact);tap(d,'F');require(v.aiming==Action::FireGround,"F did not arm ground fire");
            pressField(d,px,false);require(v.aiming==Action::None,"Ground mark was not acknowledged: "+v.toast);ordered=true;log<<"#"<<n<<" F, LMB "<<px<<" -> "<<v.point<<", t="<<g.presentationTime()<<'\n';}
        // Inspect this tick's release witnesses *before* App consumes them. One
        // ordinary backbuffer draw/present of that very state, never a rerender
        // with an effect/hull hidden. No skipped movie steps, even on capture.
        d.app.advance(FrameDt);const auto& u=live(g,tank);const auto* enemy=g.unit(patrol);Pose p=g.pose(u);float t=g.presentationTime();
        require(v.screen==Screen::Battle&&BattlePaces[v.pace].rate==.5f,"The native engagement left running 0.5x play");
        int visible=0,walking=0;if(enemy&&g.presentVisible(0,*enemy,g.pose(*enemy)))for(int j=0;j<enemy->members;++j){auto m=g.memberPose(*enemy,j);
            if(g.presentMemberVisible(0,*enemy,j,m)&&inSight(g,v.camera,v,{m.pos.x,m.y+.32f,m.pos.z})){++visible;walking+=m.speed>.10f;}}
        maxWalkers=std::max(maxWalkers,walking);bestAdvance=std::max(bestAdvance,startGap-len(site.squad-p.pos));
        if(visible)lastContact=g.pose(*enemy).pos;
        const auto* flash=event(g,tank,FxKind::Flash);const auto* burst=event(g,tank,FxKind::RoofPulse);const auto* shell=event(g,tank,FxKind::Casing);const auto* tracer=event(g,tank,FxKind::Tracer);
        const bool newBurst=burst!=nullptr,newCase=shell!=nullptr,newTrace=tracer!=nullptr,newHeavy=flash!=nullptr;
        if(flash){require(ordered&&std::abs(u.firedAt-flash->born)<.002f&&len(tankDischargeSocket(u,g.config.faction,&g.world)-flash->pos)<.025f,"Unexpected or detached main gun discharge");mainAt=u.firedAt;}
        if(burst){++bursts;require(shell&&burst->source.witnessed&&std::abs(u.secondaryFiredAt-burst->born)<.002f,"Roof trigger lacks a witnessed burst or casing");
            require(len(tankSecondaryMuzzle(u.previous,g.config.faction,g.world)-burst->pos)<.018f,"Roof flash did not start at the mounted release");}
        if(burst&&tracer){require(len(tracer->pos+tracer->velocity-burst->pos)<.018f,"Roof flash and tracer did not share the mounted release");
            pulse={n,burst->born,tracer->strength,u.firedAt,burst->pos,tracer->pos,tankDischargeSocket(u,g.config.faction,&g.world)};
            log<<"#"<<n<<" roof "<<pulse.muzzle<<" -> "<<pulse.end<<", primary muzzle="<<pulse.main<<", stamps="<<u.secondaryFiredAt<<'/'<<u.firedAt<<", exposed soldiers="<<visible<<'\n';}
        float age=t-pulse.at,heavyAge=t-mainAt;bool hot=pulse.frame>=0&&age>=0&&age<.10f;
        if(hot&&heavyAge>=0&&heavyAge<.14f)++concurrent;
        Pixel a=project(v.camera,v,pulse.muzzle),b=project(v.camera,v,pulse.end);Displacement move;Light light;
        bool roofOnly=combined<0&&hot&&age>=.020f&&age<.047f&&visible&&beforeN==pulse.frame-1&&
            u.firedAt==pulse.heavyAt&&heavyAge>.5f&&pixels(a,project(v.camera,v,pulse.main))>10&&inSight(g,v.camera,v,pulse.muzzle)&&inSight(g,v.camera,v,pulse.end+V3{0,.06f,0});
        bool mainPose=mainFrame<0&&mainAt>=0&&heavyAge>=.025f&&heavyAge<.09f;
        if(roofOnly||mainPose)move=art.sample(d,u,roofOnly);
        if(roofOnly)require(move.gun<.001f&&move.hull<.001f,"A secondary-only trigger recoiled the fitted main gun or hull");
        if(roofOnly)require(move.restLipGap<.045f,"Release socket is off the forward end of the fitted secondary tube");
        bool baseline=combined<0&&t+FrameDt*.5f+1e-6f>=g.time;
        fs::path still=roofOnly?release:mainPose?heavy:baseline?before:fs::path{};
        fs::path image=frames.empty()?still:frames/number(n);d.app.frame(0,false,image);
        if(!image.empty())require(d.app.captured(),"Could not read the contact backbuffer at frame "+std::to_string(n));
        if(!still.empty()&&still!=image)fs::copy_file(image,still,fs::copy_options::overwrite_existing);
        if(still==before)beforeN=n;
        if(roofOnly){light=changedLight(v,before,release,a,b,len(pulse.end-pulse.muzzle),pulse.strength);
            float split=std::abs(degrees(std::remainder(p.secondaryYaw-p.turret,2*Pi)));maxSplit=std::max(maxSplit,split);
            if(light.flash>=3&&light.trace>=9&&move.roofPixels>.45f&&move.roofSlide>.006f&&split>15.f){combined=n;
                log<<"#"<<n<<" secondary-only pixels vs #"<<beforeN<<": flash outside streak="<<light.flash<<", lit path samples="<<light.trace<<"/20; roof retracted "<<move.roofSlide<<" ("<<move.roofPixels<<" px), primary/hull delta="<<move.gun<<'/'<<move.hull<<", roof/primary separation="<<split<<" deg\n";}}
        if(mainPose&&move.gun>.015f){mainFrame=n;log<<"#"<<n<<" positive control: main gun displacement="<<move.gun<<" after F + LMB\n";}
        csv<<n<<','<<(n+1)*FrameDt<<','<<t<<','<<g.time<<','<<p.pos.x<<','<<p.pos.z<<','<<degrees(p.yaw)<<','<<degrees(p.turret)<<','<<degrees(p.secondaryYaw)<<','<<u.firedAt<<','<<u.secondaryFiredAt<<','<<visible<<','<<walking<<','<<newBurst<<','<<newCase<<','<<newTrace<<','<<newHeavy<<',';
        if(pulse.frame>=0)csv<<a.x<<','<<a.y<<','<<b.x<<','<<b.y;else csv<<",,,";
        csv<<','<<move.roofSlide<<','<<move.roofPixels<<','<<move.gun<<','<<move.hull<<','<<move.restLipGap<<','<<light.flash<<','<<light.trace<<'\n';
    }
    float elapsed=g.presentationTime()-begin;d.capture(L"07-contact-end.bmp");
    log<<"Observed progress toward incident="<<bestAdvance<<", distinct roof pulses="<<bursts<<", secondary witness="<<combined<<", max sampled yaw split="<<maxSplit<<", main witness="<<mainFrame
       <<", overlapping hot frames="<<concurrent<<", most visibly walking hostile members="<<maxWalkers<<", elapsed game seconds="<<elapsed<<'\n';
    require(std::abs(elapsed-Frames*FrameDt*.5f)<.003f,"Film clock is not 24 fps at normal half speed");
    require(bestAdvance>.9f,"Player tank failed to close on the opposing formation");require(bursts>=2,"Did not observe repeated autonomous roof fire within the fixed incident");
    require(combined>=0,"No secondary-only backbuffer frame with an articulated roof, unchanged heavy gun, visible flash AND tracer; see contact.txt and presentations.csv");
    require(mainFrame>=0,"Manual ground-fire control did not produce distinct heavy recoil");
    out<<"  Fresh deployed 1v1 "<<g.map.title<<", seed "<<g.config.seed<<"; genuine tank drive, then one explicitly staged original opposing rifle patrol. "<<bursts<<" roof releases; frame "<<combined<<" has separate socket flash, lit tracer and roof motion without heavy recoil; F + LMB main recoil at "<<mainFrame<<". "
       <<"Lens "<<degrees(v.camera.yaw)<<" yaw / "<<degrees(v.camera.elevation)<<" elevation (deg); "<<maxWalkers<<" hostile members visibly moving together. "<<Frames<<" presentations at 24 fps (7 s, "<<elapsed<<" game s), "<<d.dir<<".\n";
    return true;
}
} // namespace fgcheck
