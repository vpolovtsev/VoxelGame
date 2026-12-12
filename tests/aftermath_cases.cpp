#include "app.hpp"
#include "aftermath_render.hpp"
#include "clay_encounter.hpp"
#include <fstream>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
using namespace std::filesystem;
constexpr int W=576,H=360;
void need(bool ok,const std::string& why){if(!ok)throw std::runtime_error("Aftermath: "+why);}
struct Window {
    HWND handle=CreateWindowExW(0,L"STATIC",L"Aftermath study",WS_OVERLAPPEDWINDOW,0,0,W,H,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Window(){if(handle)DestroyWindow(handle);}
};
using Image=std::vector<uint32_t>;
struct Field {
    Window window;Renderer renderer;Game g;View view;path dir;std::ostream& out;
    std::vector<Id> slots;
    explicit Field(const path& output,std::ostream& log):dir(output/"aftermath"),out(log){
        create_directories(dir);need(window.handle!=nullptr,"capture window");std::string error;
        if(!renderer.init(window.handle,W,H,error))throw std::runtime_error(error);
        view.screen=Screen::Battle;view.width=W;view.height=H;view.sampling=0;view.cleanView=true;
        view.camera.yaw=-.56f;view.camera.elevation=.68f;view.camera.span=5.6f;
        Config cfg;cfg.climate=Climate::Clear;
        const V2 posts[]={{9,9},{151,151}};
        auto site=[&](int owner,Build k){return posts[owner]+V2{k==Build::HQ?0.f:owner?-6.f:6.f,0};};
        Stamp chart[2][2];
        deployClayEncounter(g,cfg,{"Aftermath range",{posts[0],posts[1]}},160,[&](World& w){
            // The saved chart includes both finished posts, even in fog.
            for(int i=0;i<2;++i)for(Build k:{Build::HQ,Build::Barracks})chart[i][k==Build::Barracks]=w.stamp(k,site(i,k),0,i);
            w.freezeSurvey();
        });
        Building* depot=nullptr;for(auto& b:g.buildings){
            b.pos=site(b.owner,b.kind);b.rally=b.pos+V2{0,4};
            b.stamp=chart[b.owner][b.kind==Build::Barracks];if(!b.owner&&b.kind==Build::Barracks)depot=&b;
        }
        need(depot!=nullptr,"restored barracks missing");
        g.players[0].credits=g.players[1].credits=0;g.orbit.comms[0]=g.orbit.comms[1]=true;
        g.orbit.recon[0]=g.orbit.recon[1]=true;
        // Restore the roster over actual deployed controller slots. Ready rifle
        // jobs create the extra slots through the ordinary industry/exit path.
        for(const auto& u:g.units)slots.push_back(u.id);
        for(size_t i=0;i<slots.size();++i)park(slots[i],int(i));
        while(slots.size()<19){
            auto id=readyCrew(*depot);
            park(id,int(slots.size()));slots.push_back(id);
        }
        g.step(.033f);out<<"  Restored clay range; real orders, 100 ms ticks + 33 ms display offset, "<<renderer.adapter()<<"\n";
    }
    Unit& actor(Id id){for(auto& u:g.units)if(u.id==id)return u;throw std::runtime_error("Missing restored actor");}
    Reply issue(int owner,Id id,Action a,V2 p={},Id target=0){Order o;o.units={id};o.action=a;o.point=p;o.target=target;return g.issue(owner,o);}
    Id readyCrew(Building& depot){
        Id last=g.units.back().id;depot.queue.push_back({Kind::Rifle,1,1});step();
        need(g.units.back().id>last,"ready crew had no clear exit");return g.units.back().id;
    }
    Unit& place(Id id,Kind k,int owner,V2 p,float altitude=0){
        auto& u=actor(id);u.kind=k;u.owner=owner;u.pos=u.goal=p;u.y=g.world.ground(p)+altitude;
        u.yaw=u.turret=Pi*.5f;u.previous={u.pos,u.y,u.yaw,u.turret};u.moving=false;u.motion=0;u.hp=spec(k).hp;
        u.members=k==Kind::Rifle?5:k==Kind::AntiTank?3:1;u.linked=true;need(issue(owner,id,Action::Stop).ok,"cannot restore controller");return u;
    }
    void park(Id id,int i){place(id,Kind::Jammer,0,{5.f+i*1.6f,15});}
    void step(int ticks=1){g.world.effects.clear();g.sounds.clear();g.step(SimulationStep*ticks);need(g.status==Status::Running,"encounter unexpectedly ended");}
    Image still(const std::string& name){
        auto file=dir/(name+".bmp");renderer.draw(g,view,0);need(renderer.capture(file.wstring()),"backbuffer capture failed");
        renderer.present(false);g.world.effects.clear();g.world.acknowledge();
        BITMAPFILEHEADER bmp{};BITMAPINFOHEADER info{};std::ifstream in(file,std::ios::binary);
        in.read(reinterpret_cast<char*>(&bmp),sizeof bmp);in.read(reinterpret_cast<char*>(&info),sizeof info);
        need(in&&bmp.bfType==0x4d42&&info.biWidth==W&&info.biHeight==-H&&info.biBitCount==32,"unexpected capture format");
        in.seekg(bmp.bfOffBits);Image pixels(size_t(W)*H);in.read(reinterpret_cast<char*>(pixels.data()),std::streamsize(pixels.size()*4));need(bool(in),"incomplete capture");return pixels;
    }
    int changed(const Image& a,const Image& b,V3 p,float radius)const{
        auto center=view.camera.project(p,W,H);int r=int(std::ceil(radius*H/view.camera.span)),count=0;
        for(int j=std::max(0,int(center.y)-r);j<std::min(H,int(center.y)+r+1);++j)for(int i=std::max(0,int(center.x)-r);i<std::min(W,int(center.x)+r+1);++i){
            auto x=a[i+j*W],y=b[i+j*W];for(int shift:{0,8,16})if(std::abs(int((x>>shift)&255)-int((y>>shift)&255))>8){++count;break;}
        }return count;
    }
    const WorldFx* at(FxKind k,V2 point)const{for(const auto& e:g.world.effects)if(e.kind==k&&len(xz(e.pos)-point)<2.9f)return &e;return nullptr;}
    const WorldFx* from(FxKind k,Id id)const{for(const auto& e:g.world.effects)if(e.kind==k&&e.source.actor==id)return &e;return nullptr;}
    int remains(Kind k)const{return int(std::count_if(g.casualties.begin(),g.casualties.end(),[&](const auto& c){return c.kind==k;}));}
    int compareRemains(const std::string& title,V3 at,float span,float radius){
        view.camera.center=at;view.camera.span=span;
        std::deque<Casualty> saved;saved.swap(g.casualties);auto empty=still(title+"-control");saved.swap(g.casualties);
        auto present=still(title);return changed(empty,present,at,radius);
    }
};
void verifyBarrelRelease(const Game& g,const Unit& u,const Fx& flash){
    auto yaw=[](V3 v,float a){float s=std::sin(a),c=std::cos(a);return V3{c*v.x+s*v.z,v.y,c*v.z-s*v.x};};
    const auto& release=u.previous;
    need(std::abs(u.turret-release.turret)>.3f,"staged shot did not turn in its firing tick");
    const V3 socket=tankDischargeSocket(u,g.players[u.owner].faction,&g.world);
    need(len(socket-flash.pos)<.003f,"flash came from the end-of-tick, default tube, wrong owner or wrong pivot");
    bool smoke=false,skirt=false,tracer=false;int flashes=0;
    auto lip=xz(socket+yaw({0,0,.28f},release.turret));
    for(const auto& e:g.world.effects){
        if(e.kind==FxKind::Flash&&e.source.actor==u.id)++flashes;
        smoke|=e.kind==FxKind::Smoke&&len(e.pos-socket)<.003f;
        skirt|=e.kind==FxKind::Dust&&len(xz(e.pos)-lip)<.003f&&std::abs(e.pos.y-g.world.ground(lip)-.045f)<.003f;
        tracer|=e.kind==FxKind::Tracer&&len(e.pos+e.velocity-socket)<.003f;
    }
    for(const auto& shot:g.shots)tracer|=shot.source==u.kind&&shot.owner==u.owner&&len(shot.prev-socket)<.003f;
    need(flashes==1&&smoke&&skirt&&tracer,"release cluster and first streak did not share exactly one barrel tip");
}
void droneArrival(Field& r,Kind k){
    for(int i=0;i<110;++i){
        auto shot=std::find_if(r.g.shots.begin(),r.g.shots.end(),[&](const Shot& s){return s.source==k;});
        need(shot!=r.g.shots.end(),"drone skipped its final flight before contact");V3 last=shot->pos;
        r.step();
        auto hull=std::find_if(r.g.casualties.begin(),r.g.casualties.end(),[&](const Casualty& c){return c.kind==k&&c.inbound;});
        if(hull==r.g.casualties.end())continue;
        need(len(hull->previous-last)<.001f&&len(last-hull->pos)>.001f&&hull->arrival>0,"terminal airframe jumped instead of carrying its last flying segment");
        const auto* fuel=r.at(FxKind::Fuel,xz(hull->pos));float start=r.g.time-SimulationStep;
        need(fuel&&std::abs(fuel->born-start-hull->arrival*SimulationStep)<.001f,"impact fire preceded the travelling drone");
        V3 mid=(last+hull->pos)*.5f;
        std::vector<Part> before,after;
        appendAftermathParts(r.g,start+.5f*hull->arrival*SimulationStep,before,[&](V3 p){return len(p-mid)<.001f;});
        appendAftermathParts(r.g,r.g.time,after,[&](V3 p){return len(p-hull->pos)<.001f;});
        need(!before.empty()&&!after.empty()&&before.front().color!=after.front().color,"drone was already a burnt wreck halfway to contact");
        return;
    }
    throw std::runtime_error("drone did not reach its contact");
}
void roofLanding(Field& r,V2 pad){
    // One occupied roof course with empty air underneath. The aircraft cannot
    // land on terrain until this course is actually removed.
    auto& w=r.g.world;int roof=int(w.ground(pad)/Pitch)+15,x=int(pad.x/Pitch),z=int(pad.z/Pitch);
    auto course=[&](Mat m){for(int j=-18;j<=18;++j)for(int i=-18;i<=18;++i)w.set(x+i,roof,z+j,m);};
    course(Mat::Steel);float deck=(roof+1)*Pitch;
    auto& c=*std::find_if(r.g.casualties.begin(),r.g.casualties.end(),[](const Casualty& v){return v.kind==Kind::Plane;});
    for(int i=0;i<40&&!c.landed;++i)r.step();
    const auto* fuel=r.at(FxKind::Fuel,xz(c.pos));
    need(c.landed&&std::abs(c.pos.y-deck)<.001f&&fuel&&std::abs(fuel->pos.y-deck-.045f)<.001f,
         "airframe or impact fire fell through a surviving roof");
    r.view.camera.center=c.pos;r.view.camera.span=4.8f;r.view.screen=Screen::Pause;
    auto hold=r.still("roof-contact-held");auto again=r.still("roof-contact-held-again");
    need(r.changed(hold,again,c.pos,1.4f)==0,"held roof impact advanced without simulation time");
    r.view.screen=Screen::Battle;course(Mat::Air);r.step();
    need(!c.landed&&c.pos.y<deck&&c.pos.y>w.ground(xz(c.pos)),"breached roof failed to release the resting airframe naturally");
    r.step(16);need(c.pos.y==w.ground(xz(c.pos)),"fallen roof wreck did not find the exposed floor");
}
void signatureSweep(Field& r){
    const char* labels[]={"rifle","support","tank","battery","scout","wing-drone","quad","jet","rotor","carrier"};
    const FxKind first[]={FxKind::Burst,FxKind::Exhaust,FxKind::Flash,FxKind::Pressure,FxKind::Dust,FxKind::Slipstream,FxKind::RotorWash,FxKind::Exhaust,FxKind::Burst,FxKind::Dust};
    for(int i=0;i<int(Kind::Count);++i){
        Kind k=Kind(i);Id id=r.slots[i];V2 p{23.f+(i%5)*6.f,28.f+(i/5)*8.f};
        int owner=k==Kind::Tank?1:0;auto saved=r.g.players[owner].faction;
        if(k==Kind::Tank)r.g.players[owner].faction=Faction::NATO; // studio art follows the faction, not player slot zero
        auto& staged=r.place(id,k,owner,p,spec(k).airborne?4.4f:0);
        const float stagedY=staged.y;
        if(k==Kind::Tank){staged.yaw=-.63f;staged.turret-=.47f;}
        auto* weapon=groundWeaponSpec(k,r.g.players[owner].faction,false);
        float reach=weapon?std::min(4.f,weaponRangeWorld(*weapon)*.80f):3.f;
        auto order=r.issue(owner,id,Action::FireGround,p+V2{reach,0});r.step();
        if(!weapon){
            need(!order.ok&&r.actor(id).firedAt<0&&!r.at(FxKind::Flash,p)&&!r.at(FxKind::Burst,p),"unarmed vehicle produced a gun cue");
            if(k==Kind::Recon)need(!r.actor(id).moving&&std::abs(r.actor(id).y-stagedY)<.001f,
                                   "a stopped scout climbed out of its restored hover over open ground");
        }else{
            need(order.ok,"valid ground-fire rejected");const auto* fx=r.from(first[i],id);
            need(fx!=nullptr,std::string(labels[i])+" missing its event at release");V3 at=fx->pos;
            if(k==Kind::Tank)verifyBarrelRelease(r.g,r.actor(id),*fx);
            if(k==Kind::Rifle||k==Kind::Heli)need(r.from(FxKind::Casing,id)!=nullptr,"burst did not eject cases");
            if(k==Kind::Tank||k==Kind::Artillery||k==Kind::AntiTank)need(r.from(FxKind::Dust,id)&&r.from(FxKind::Smoke,id),"missing paired airborne and bed-level clouds");
            if(afx::drone(k))need(!r.g.unit(id)&&!r.at(FxKind::Flash,p)&&!r.at(FxKind::Burst,p)&&r.remains(k)==0,"drone faked a gun or left a second hull at launch");
            else need(std::abs(r.actor(id).firedAt-fx->born)<.001f,"effect detached from the actual shot tick");
            r.view.camera.center=at;r.view.camera.span=4.5f;
            // Compare only the same-pose native frame with and without *these*
            // incoming release events. Prior active smoke/tracers remain in both.
            std::vector<WorldFx> saved;saved.swap(r.g.world.effects);auto control=r.still(std::string(labels[i])+"-control");saved.swap(r.g.world.effects);
            auto photo=r.still(labels[i]);int changed=r.changed(control,photo,at,1.25f);
            need(changed>=6,std::string(labels[i])+" discharge missing from lit pixels");r.out<<"    "<<labels[i]<<": "<<changed<<" changed socket-neighbourhood pixels\n";
            if(k==Kind::Plane){
                r.view.screen=Screen::Pause;auto held=r.still("paused-exhaust");r.view.screen=Screen::Battle;
                need(r.changed(photo,held,at,1.25f)==0,"held release replayed or aged on pause");
            }
        }
        if(!afx::drone(k)){
            r.actor(id).hp=0;r.step();need(!r.g.unit(id),"clean failed to retire disabled unit");
            if(!afx::infantry(k)){
                need(r.remains(k)==1&&r.at(FxKind::Fuel,p)&&r.at(FxKind::Blast,p),"vehicle failed to leave its hull, smoke and short hot impulse");
                if(k==Kind::Plane){auto hot=r.at(FxKind::Fuel,p)->pos;r.view.camera.center=hot;r.view.camera.span=6.2f;r.still("jet-breakup");roofLanding(r,p);}
            }else need(r.remains(k)==(k==Kind::Rifle?5:3),"squad-sized tombstone instead of surviving uniformed bodies");
        }
        else droneArrival(r,k);
        r.g.players[owner].faction=saved;
    }
    for(int i=0;i<140&&(!r.g.shots.empty()||std::any_of(r.g.casualties.begin(),r.g.casualties.end(),[](const auto& c){return !c.landed;}));++i)r.step();
    for(int i=0;i<int(Kind::Count);++i){Kind k=Kind(i);need(r.remains(k)==(k==Kind::Rifle?5:k==Kind::AntiTank?3:1),"missing or duplicated terminal aftermath");}
    r.step(55); // let the terminal fuel columns clear the small drone silhouettes
    // Every wreck has to read in the actual actor/depth pass, not merely exist
    // in the simulation queue. Capture an overhead contact sheet at one clock.
    auto camera=r.view.camera;r.view.camera.span=23;r.view.camera.center={36,2.3f,32};r.view.camera.yaw=0;r.view.camera.elevation=1.03f;
    std::deque<Casualty> records;records.swap(r.g.casualties);auto ground=r.still("wreck-field-control");records.swap(r.g.casualties);
    auto atlas=r.still("wreck-field");
    for(const auto& c:r.g.casualties)if(!afx::infantry(c.kind)){
        int pixels=r.changed(ground,atlas,c.pos,.68f);need(pixels>=3,"grounded chassis is absent from the real-frame contact sheet");
    }
    r.view.camera=camera;
    for(auto& c:r.g.casualties)need(c.landed&&c.pos.y==r.g.world.ground(xz(c.pos)),"airframe or casualty still suspended");
}
void engagements(Field& r){
    for(int defender:{1,0}){
        Id striker=r.slots[10+2*defender],victim=r.slots[11+2*defender];
        V2 a{32.f,46.f+defender*5.f},b=a+V2{6,0};
        Kind targetKind=defender?Kind::Recon:Kind::Jammer;
        r.place(striker,Kind::Tank,1-defender,a);auto& wounded=r.place(victim,targetKind,defender,b,defender?2.3f:0.f);wounded.hp=1;
        need(r.issue(1-defender,striker,Action::Attack,b,victim).ok,"observed damaged vehicle was not attackable");
        bool fuel=false,burst=false;for(int i=0;i<12&&r.g.unit(victim);++i){r.step();fuel|=r.at(FxKind::Fuel,b)!=nullptr;burst|=r.at(FxKind::RoofPulse,a)!=nullptr;}
        if(defender)need(burst,"air contact triggered the heavy cannon instead of a cupola burst");
        need(!r.g.unit(victim)&&fuel&&!r.issue(1-defender,striker,Action::Attack,b,victim).ok,"dead vehicle retained targeting or missed death FX");
        const auto& wreck=r.g.casualties.back();need(wreck.kind==targetKind&&wreck.faction==r.g.players[defender].faction&&len(xz(wreck.pos)-b)<1,"combat kill did not retain the victim chassis");
        r.actor(striker).hp=0;r.step();
    }
    for(int i=0;i<2;++i){
        Kind k=i?Kind::FPV:Kind::Loiter;Id id=r.slots[16+i];V2 pos{35.f+i*4,36};
        int earlier=r.remains(k);r.place(id,k,1,pos,3.8f).hp=0;r.step();
        need(!r.g.unit(id)&&r.remains(k)==earlier+1&&r.at(FxKind::Blast,pos)&&r.at(FxKind::Fuel,pos),
             "intercepted drone disappeared as if already expended");
    }
    // Resolve a saved airborne squad token over an exposed, full rifle section.
    // This loses a member through the damage path without retiring the squad.
    auto id=r.slots[14];V2 p{37,42};r.place(id,Kind::Rifle,1,p);
    need(r.issue(1,id,Action::Move,p+V2{5,0}).ok,"could not move exposed section");r.step(4);
    auto& squad=r.actor(id);p=squad.pos;int count=r.remains(Kind::Rifle),members=squad.members;
    auto before=squad.squadState.walk;size_t first=r.g.casualties.size();
    GameGrenade q;q.owner=0;q.age=.70f;q.origin=q.destination=q.previous=q.pos={p.x,squad.y+.39f,p.z};r.g.grenades.push_back(q);r.step();
    int survivors=r.actor(id).members;
    need(survivors>0&&survivors<members&&r.remains(Kind::Rifle)==count+members-survivors,"partial losses missing or duplicated clothed bodies");
    for(int i=survivors;i<members;++i){const auto& c=r.g.casualties[first+i-survivors];
        need(c.arrival==0&&len(xz(c.pos)-before.members[i].current.pos)<.001f,"boundary loss jumped to the next stride");}
    r.actor(id).hp=0;r.step();need(!r.g.unit(id)&&r.remains(Kind::Rifle)==count+members,"last cleanup double-counted earlier casualties");
    r.step(65); // all particles from the late encounter expired; hold on the remains
    for(const auto& c:r.g.casualties){
        if(c.kind==Kind::Plane){
            need(r.compareRemains("rested-airframe",c.pos+V3{0,.10f,0},5.1f,1.5f)>110,"burnt airframe invisible at rest");break;
        }
    }
    int body=r.compareRemains("fallen-section",{p.x,r.g.world.ground(p)+.10f,p.z},3.3f,1.0f);need(body>80,"no readable clothed silhouettes at rest");
    // Lower the actual supporting bed, after the model has long since landed.
    auto it=std::find_if(r.g.casualties.begin(),r.g.casualties.end(),[](const auto& c){return c.kind==Kind::Plane;});
    need(it!=r.g.casualties.end(),"missing retained aircraft");auto plane=it->pos;int cx=int(plane.x/Pitch),cz=int(plane.z/Pitch),top=int(std::round(plane.y/Pitch));
    for(int z=cz-12;z<=cz+12;++z)for(int x=cx-12;x<=cx+12;++x)for(int y=top-4;y<top;++y)r.g.world.set(x,y,z,Mat::Air);
    r.step(11);need(it->pos.y<=plane.y-.36f&&it->pos.y==r.g.world.ground(xz(it->pos)),"settled wreck floated over a new depression");
    auto grounded=it->pos;r.step(7);need(len(grounded-it->pos)==0,"settled wreck continued sliding");
    // Withdraw all sight; a known distant casualty must not be repainted through fog.
    r.g.orbit.recon[0]=false;r.park(r.slots[15],0);r.step(7);
    need(!r.g.visibleTo(0,xz(grounded)),"fog boundary fixture retained sight");
    need(r.compareRemains("intel-lost",grounded,5,1.4f)==0,"old airframe remained visible through fog");
    r.place(r.slots[15],Kind::Recon,0,xz(grounded)+V2{4,2},3);r.step(7);need(r.g.visibleTo(0,xz(grounded)),"returning scout failed to observe the crash bed");
    need(r.compareRemains("intel-returned",grounded,5,1.4f)>110,"returning sight did not recover the grounded silhouette");
    r.out<<"  Both teams lost a vehicle to Attack; dead targets rejected. Partial squad "<<members<<" -> "<<survivors<<", fallen-section pixels "<<body<<". Terrain settled from Y "<<plane.y<<" to "<<grounded.y<<".\n";
}
void foggedRelease(Field& r){
    auto& g=r.g;g.orbit.recon[0]=false;r.step(7); // settle live sight from the remaining observers
    Unit battery;battery.kind=Kind::Artillery;
    V2 root{},dir{};bool found=false;
    for(int z=2;z<(g.world.size-6)/3&&!found;++z)for(int x=2;x<(g.world.size-6)/3&&!found;++x)
        for(V2 f:{V2{0,1},V2{0,-1},V2{1,0},V2{-1,0}}){
            V2 p=V2{3*x+1.5f,3*z+1.5f}+f*1.375f;
            if(g.visibleTo(0,p)||g.world.height(p)!=g.world.ground(p))continue;
            float yaw=std::atan2(f.x,f.z);battery.previous={p,g.world.ground(p),yaw,yaw};
            V3 muzzle=tankDischargeSocket(battery,g.players[1].faction,&g.world);
            if(g.visibleTo(0,xz(muzzle))&&muzzle.y>g.world.height(xz(muzzle))){
                root=p;dir=f;found=true;break;
            }
        }
    need(found,"no artillery-length fog boundary on the staged field");
    Id id=r.slots[18];auto& u=r.place(id,Kind::Artillery,1,root);u.yaw=u.turret=std::atan2(dir.x,dir.z);
    need(r.issue(1,id,Action::FireGround,root+dir*3.8f).ok,"could not fire across the sight boundary");r.step();
    const auto* flash=r.from(FxKind::Flash,id);
    need(flash&&flash->source.actor==id&&g.visibleTo(0,xz(flash->pos))&&!flash->source.witnessed&&
         !g.presentVisible(0,r.actor(id),g.pose(r.actor(id))),"hidden actor / visible muzzle fixture was not straddling fog");
    auto p=flash->pos;r.view.camera.center=p;r.view.camera.span=4.2f;
    std::vector<WorldFx> release;for(const auto& e:g.world.effects)if(e.source.actor==id)release.push_back(e);
    g.world.effects.clear();auto control=r.still("unseen-gun-control");g.world.effects=release;
    need(!r.changed(control,r.still("unseen-gun"),p,1.1f),"muzzle or spill betrayed a hidden shooter across the cell edge");
    g.orbit.recon[0]=true;r.step(7);need(g.visibleTo(0,root),"failed to reacquire the source");
    r.view.screen=Screen::Pause;g.world.effects.clear();control=r.still("reacquired-control");g.world.effects=release;
    need(!r.changed(control,r.still("reacquired"),p,1.1f),"first sight replayed smoke from an unwitnessed release");
    r.view.screen=Screen::Battle;g.orbit.recon[0]=false;r.park(id,18);r.step(7);
}
// One remaining walker is removed entirely by a real flight. Its inbound
// airframe provides an independent contact clock after the actor has gone.
void movingLoss(Field& r){
    auto& g=r.g;auto depot=std::find_if(g.buildings.begin(),g.buildings.end(),[](const Building& b){return !b.owner&&b.kind==Build::Barracks;});
    need(depot!=g.buildings.end(),"no crew source for moving encounter");
    Id id=r.readyCrew(*depot);V2 lane=g.map.starts[0]+V2{2,9},goal=lane+V2{9,0};
    auto& subject=r.place(id,Kind::AntiTank,1,lane);subject.hp=1;subject.members=1;
    subject.squadState.volleys=0;subject.reloadAt=g.time+10; // restored empty magazine; uninterrupted walk
    Id drone=r.readyCrew(*depot);r.park(drone,21);
    need(r.issue(1,id,Action::Move,goal).ok,"walking order rejected");r.step(4);
    Unit live=r.actor(id);
    auto start=live.squadState.walk.members[0].current;
    V2 next=live.pos+(live.pos-live.previous.pos);
    r.place(drone,Kind::FPV,0,next,1.03f);
    need(r.issue(1,id,Action::Move,goal).ok&&r.issue(0,drone,Action::Attack,live.pos,id).ok,"moving contact orders rejected");
    r.step();
    auto hull=std::find_if(g.casualties.begin(),g.casualties.end(),[](const Casualty& c){return c.kind==Kind::FPV&&c.inbound;});
    auto body=std::find_if(g.casualties.begin(),g.casualties.end(),[&](const Casualty& c){return c.loss.actor==id&&c.loss.member==0;});
    need(!g.unit(id)&&hull!=g.casualties.end()&&body!=g.casualties.end(),"moving contact did not retire its last member");
    auto& c=*body;const float hit=hull->arrival;
    auto end=c.loss.current;V2 stride=end.pos-start.pos,contact=start.pos+stride*hit;
    need(hit>.02f&&hit<.98f&&len(stride)>.08f&&len(c.loss.previous.pos-start.pos)<.001f,"contact did not split a real walking stride");
    need(std::abs(c.arrival-hit)<.0001f&&len(xz(c.pos)-contact)<.001f,"body missed the displayed member at contact");
    const auto puff=std::find_if(g.world.effects.begin(),g.world.effects.end(),[&](const WorldFx& e){return e.kind==FxKind::Dust&&e.source.actor==id;});
    const float t0=g.time-SimulationStep;
    need(puff!=g.world.effects.end()&&len(xz(puff->pos)-contact)<.001f&&std::abs(puff->born-(t0+hit*SimulationStep))<.001f,"cloth cue preceded or missed contact");
    auto vicinity=[&](V3 p){return len(xz(p)-start.pos)<1.f&&p.y<start.y+.70f;}; // exclude the separate inbound airframe
    auto sample=[&](float fraction,auto covers){std::vector<Part> parts;appendAftermathParts(g,t0+fraction*SimulationStep,parts,covers);return parts;};
    const float early=.5f*hit,late=.5f*(1+hit);
    auto p=afx::memberAt(start,end,early);auto seen=sample(early,vicinity);std::vector<Part> walking;
    auto& reference=live.squadState.walk.members[0];reference.previous=reference.current=p;
    squadParts(g,live,c.faction,teamColor(live.owner,g.players[live.owner].team,g.players[0].team),t0+early*SimulationStep,walking);
    need(!walking.empty()&&seen.size()==walking.size(),"missing or double figure before contact");
    for(size_t i=0;i<walking.size();++i)need(seen[i].mesh==walking[i].mesh&&len(seen[i].center-walking[i].center)<.002f&&
        std::abs(seen[i].pitch-walking[i].pitch)<.003f,"lost member no longer matched the walking pose");
    need(!sample(early,[&](V3 q){return len(q-V3{p.pos.x,p.y,p.pos.z})<.002f;}).empty(),"moving sole culled at the later contact station");
    auto fallen=sample(late,vicinity);std::vector<Part> prone;
    if(!afx::sourceRemnant(c,c.pos,0,c.bank,t0+late*SimulationStep,false,prone))
        afx::bodyParts({prone,c.pos,c.yaw,c.bank},c,false);
    need(!prone.empty()&&fallen.size()==prone.size(),"missing or double figure after contact");
    for(size_t i=0;i<prone.size();++i)need(prone[i].mesh==fallen[i].mesh&&len(prone[i].center-fallen[i].center)<.002f,"contact failed to replace the walking pose");
    // The cached repose must not silently replace this wearer's dyed uniform
    // with the default member's clean clothes between animation samples.
    for(const auto& part:prone){
        auto it=std::find_if(walking.begin(),walking.end(),[&](const Part& a){return a.mesh==part.mesh;});
        if(it!=walking.end())need(it->color==part.color,"garment changed color at handover");
    }
    // Restore that birth interval with one endpoint outside actual live sight.
    V2 fog=g.map.starts[1]-V2{3,3};
    need(!g.visibleTo(0,fog)&&g.visibleTo(0,contact),"moving handoff fog fixture did not straddle sight");
    for(V2* endpoint:{&c.loss.previous.pos,&c.loss.current.pos,&c.loss.previousAnchor,&c.lossAnchor}){
        auto saved=*endpoint;*endpoint=fog;
        need(sample(early,vicinity).empty()&&sample(late,vicinity).empty(),"walking or prone model leaked a hidden loss endpoint");
        *endpoint=saved;
    }
    r.step(16);
    need(c.landed&&std::abs(c.pos.y-afx::supportBelow(g.world,c.pos))<.001f,"moving member did not settle on the post-impact bed");
    r.out<<"  Moving last member: "<<len(stride)<<" stride, switched at "<<hit<<" of the display tick.\n";
}
void longMatch(Field& r){
    // Restore an at-capacity late battle, then let a real five-member removal
    // exercise eviction: exactly the five oldest marks must go, not recent ones.
    auto& list=r.g.casualties;auto sample=list.back();list.clear();
    auto old=r.g.map.starts[0]+V2{3,3},fog=r.g.map.starts[1]-V2{3,3};
    sample.landed=true;sample.lossAnchor=old;sample.pos=sample.previous={old.x,r.g.world.ground(old),old.z};sample.velocity={};
    need(r.g.visibleTo(0,old)&&!r.g.visibleTo(0,fog),"cap fixture requires an observed bank and an unseen casualty");
    for(size_t i=0;i<CasualtyLimit;++i){sample.seed=uint32_t(i);list.push_back(sample);}
    r.place(r.slots[18],Kind::Rifle,1,fog).hp=0;r.step();
    need(list.size()==CasualtyLimit&&list.front().seed==0&&list.back().seed==CasualtyLimit-1,"hidden squad losses evicted the visible remains");
    r.place(r.slots[15],Kind::Rifle,0,old).hp=0;r.step();
    need(list.size()==CasualtyLimit&&list.front().seed==5&&list[CasualtyLimit-6].seed==CasualtyLimit-1,"long-battle cap evicted fresh remains or leaked records");
    r.g.start(Config{});need(r.g.casualties.empty(),"previous battlefield survived a new deployment");
}
} // namespace
bool aftermath(const std::filesystem::path& output,std::ostream& out){
    Field r(output,out);signatureSweep(r);engagements(r);foggedRelease(r);movingLoss(r);longMatch(r);return true;
}
} // namespace fgcheck
