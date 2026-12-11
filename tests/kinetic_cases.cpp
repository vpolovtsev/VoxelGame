#include "app.hpp"
#include "unit_shapes.hpp"
#include "clay_encounter.hpp"
#include <filesystem>
#include <fstream>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
using S=art::Shape;
namespace fs=std::filesystem;
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
std::vector<Part> sample(const Unit& u,float time){
    std::vector<Part> p;unitParts(u,Faction::NATO,0x42d8ff,time,p);return p;
}
const Part& pick(const std::vector<Part>& p,S s){
    for(const auto& part:p)if(part.mesh==uint16_t(s))return part;
    throw std::runtime_error("Missing subject in kinetic study");
}
bool samePose(const Part& a,const Part& b){
    return a.mesh==b.mesh&&len(a.center-b.center)<.00001f&&std::abs(a.yaw-b.yaw)<.00001f&&
           std::abs(a.pitch-b.pitch)<.00001f&&std::abs(a.roll-b.roll)<.00001f;
}
const StudioMount* mount(const StudioTankRig* rig,uint16_t mesh){
    if(rig)for(const auto& m:rig->mounts)if(m.mesh==mesh)return &m;
    return nullptr;
}
// A point on the drawn Part, with the same Y/X/Z rotation convention as
// the native renderer. `v` is in game units relative to its geometry center.
V3 point(const Part& p,V3 v){
    float cr=std::cos(p.roll),sr=std::sin(p.roll),cp=std::cos(p.pitch),sp=std::sin(p.pitch),cy=std::cos(p.yaw),sy=std::sin(p.yaw);
    float x=cr*v.x-sr*v.y,y=sr*v.x+cr*v.y,z=sp*y+cp*v.z;
    return p.center+V3{cy*x+sy*z,cp*y-sp*v.z,-sy*x+cy*z};
}
struct Atlas{
    std::vector<MeshVertex> v;std::vector<uint32_t> i;std::vector<MeshRange> r;
    Atlas(){unitMeshAtlas(v,i,r);}
    struct Stamp {V3 p;float u,v;};
    std::vector<Stamp> sole(const Part& p,float bodyZ)const{
        const auto range=r.at(p.mesh);auto bounds=std::minmax_element(i.begin()+range.first,i.begin()+range.first+range.count);
        std::vector<Stamp> out;
        for(uint32_t j=*bounds.first;j<=*bounds.second;++j){
            auto& s=v[j];V3 w=point(p,{p.half.x*s.pos.x,p.half.y*s.pos.y,p.half.z*s.pos.z});
            if(w.y<.024f && std::abs(w.z-bodyZ)<.48f*p.half.z)out.push_back({w,s.u,s.v});
        }
        return out;
    }
};
void barrelClip(const StudioTankRig* rig,const Atlas& atlas){
    Unit u;u.kind=Kind::Tank;u.pos={24,17};u.y=2;u.yaw=1.20f;u.turret=-.82f;u.firedAt=4;
    u.previous={u.pos,u.y,u.yaw,u.turret};
    const V3 socket=tankDischargeSocket(u,Faction::NATO),forward{std::sin(u.turret),0,std::cos(u.turret)};
    auto nose=[&](float time){
        auto parts=sample(u,time);float fore=-1e5f,gap=1e5f;
        for(const Part& p:parts){
            auto* m=mount(rig,p.mesh);if(rig?(!m||m->joint!=StudioJoint::Gun):p.mesh!=uint16_t(S::Bell))continue;
            const auto range=atlas.r.at(p.mesh);
            auto bound=std::minmax_element(atlas.i.begin()+range.first,atlas.i.begin()+range.first+range.count);
            for(uint32_t i=*bound.first;i<=*bound.second;++i){
                V3 v=atlas.v[i].pos;
                V3 d=point(p,{p.half.x*v.x,p.half.y*v.y,p.half.z*v.z})-socket;
                fore=std::max(fore,dot(d,forward));gap=std::min(gap,len(d));
            }
        }
        if(time==u.firedAt)require(gap<.09f&&std::abs(fore)<.06f,"Discharge socket missed the authored gun mouth on traverse");
        return fore;
    };
    const float rest=nose(4),back=nose(4.045f),settled=nose(4.30f);
    require(rest-back>.10f&&std::abs(settled-rest)<.008f,"Actual barrel profile did not retract and return to its socket");
}
void donorTrain(const StudioTankRig& rig,const Atlas& atlas){
    Unit u;u.kind=Kind::Tank;
    constexpr float advance=.012f;Unit roll=u;roll.pos.z=roll.travelPhase=advance;
    const auto moving=sample(roll,0);
    const auto rest=sample(u,0);
    for(const auto& p:rest){
        const auto* m=mount(&rig,p.mesh);if(!m)continue;
        if(m->joint==StudioJoint::Wheel){
            // Follow the SAME point on the rim through one small roll.
            // Testing pitch alone would miss opposite world rotation on a mirrored side.
            const Part& spun=pick(moving,S(m->mesh));
            V3 delta=m->pivot-m->center;float s=std::sin(m->yaw),c=std::cos(m->yaw);
            V3 rim{delta.x*c-delta.z*s,delta.y-p.half.y,delta.x*s+delta.z*c};
            require(std::abs(point(spun,rim).z-point(p,rim).z)<advance*.08f,"Lower face of a donor wheel moved with or against its tread");
        }else if(m->joint==StudioJoint::Belt){
            require(m->frames>1,"Fitted donor belt cannot circulate");
            // Sample at a frame boundary but clear of rounding. Measure the
            // physical registration of the authored UV seams on the straight
            // lower run, not an array index, triangle order or painted label.
            float travel=m->cycle*(float(std::max(1,3*m->frames/8))+.015f)/m->frames;
            Unit b=u;b.pos.z=b.travelPhase=travel;auto moved=sample(b,0);
            auto at=std::find_if(moved.begin(),moved.end(),[&](const Part& part){auto* n=mount(&rig,part.mesh);return n&&n->joint==StudioJoint::Belt&&n->side==m->side;});
            require(at!=moved.end(),"Moving hull lost one track loop");
            const auto before=atlas.sole(p,0),after=atlas.sole(*at,travel);
            require(!before.empty()&&!after.empty(),"Fitted treads have no authored surface on the ground");
            int planted=0;
            for(auto& a:before)for(auto& n:after){
                if(std::abs(a.u-n.u)<.002f&&std::abs(a.v-n.v)<.002f&&len(a.p-n.p)<travel*.25f){++planted;break;}
            }
            require(planted*2>=int(before.size()),"Moving tread dragged its lower shoes along the ground");
        }
    }
}

void supports(){
    Atlas atlas;const auto* tankRig=studioTankRig();
    barrelClip(tankRig,atlas);
    require(tankRig,"Production kinetic study needs the licensed M1");
    donorTrain(*tankRig,atlas);
    using J=RosterJoint;
    for(Kind k:{Kind::Rifle,Kind::AntiTank,Kind::Artillery,Kind::Jammer}){
        auto* rig=rosterRig(k,Faction::NATO);require(rig,"No production binding for kinetic subject");
        Unit u;u.kind=k;u.members=1;u.yaw=.43f;u.turret=-.36f;
        auto rest=sample(u,.25f);
        bool planted=false,breathing=false;
        for(float t:{.49f,.87f,1.26f,1.55f,1.93f}){
            auto now=sample(u,t);
            for(const auto& m:rig->mounts){
                auto old=std::find_if(rest.begin(),rest.end(),[&](const Part& p){return p.mesh==m.mesh;});
                if(old==rest.end())continue; // inactive tread frame
                const auto& p=pick(now,S(m.mesh));
                if(m.joint==J::Foot||m.joint==J::Wheel||m.joint==J::Steer||m.joint==J::Track){
                    require(samePose(*old,p),"Idle animation dragged a planted boot, tire or lower tread");planted=true;
                }
                if(m.joint==J::Head||m.joint==J::Gun||m.joint==J::Dish)
                    breathing|=len(point(p,{.03f,.06f,.11f})-point(*old,{.03f,.06f,.11f}))>.0014f;
            }
        }
        require(planted&&breathing,"Ground rig lost either its planted base or independently moving upper silhouette");
    }
    Unit crossing;crossing.kind=Kind::Rifle;crossing.motion=.5f;crossing.turret=Pi-.0001f;
    auto left=sample(crossing,.7f);crossing.turret=-Pi+.0001f;auto right=sample(crossing,.7f);
    for(const auto& m:rosterRig(crossing.kind,Faction::NATO)->mounts)if(m.joint==J::Foot)
        require(len(pick(left,S(m.mesh)).center-pick(right,S(m.mesh)).center)<.00015f,
                "Trooper jumped across the heading seam inside a stride");
    Unit jet;jet.kind=Kind::Plane;jet.goal={5,1};auto parked=sample(jet,1);
    jet.goal={-5,1};auto redirected=sample(jet,2);
    jet.motion=1;jet.turnBlend=.8f;auto banked=sample(jet,2);
    auto* rig=rosterRig(jet.kind,Faction::NATO);require(rig,"Jet has no fitted airframe");
    for(const auto& m:rig->mounts)if(m.joint==J::Body){
        const auto& a=pick(parked,S(m.mesh));
        require(samePose(a,pick(redirected,S(m.mesh))),"Setting a destination tipped an idle jet");
        require(pick(banked,S(m.mesh)).roll<-.25f,"Main lifting surface failed to bank with its turn");
    }
}

constexpr int W=352,H=208,Caption=22,Cols=5,Rows=7;
struct Window {
    HWND handle=CreateWindowExW(0,L"STATIC",L"Kinetic pose study",WS_OVERLAPPEDWINDOW,0,0,W,H,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Window(){if(handle)DestroyWindow(handle);}
};
struct Sheet {
    BITMAPINFO info{}; HDC dc=CreateCompatibleDC(nullptr);HBITMAP handle=nullptr;HGDIOBJ old=nullptr;void* data=nullptr;
    Sheet(){
        info.bmiHeader={sizeof(BITMAPINFOHEADER),W*Cols,-(H+Caption)*Rows,1,32,BI_RGB};
        handle=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
        require(dc&&handle&&data,"Cannot allocate motion contact sheet");old=SelectObject(dc,handle);
        std::fill_n(static_cast<uint32_t*>(data),W*Cols*(H+Caption)*Rows,0x202526);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(230,230,215));
    }
    ~Sheet(){if(old)SelectObject(dc,old);if(handle)DeleteObject(handle);if(dc)DeleteDC(dc);}
    void add(const std::vector<uint32_t>& pixels,int x,int y,const std::string& label){
        GdiFlush();auto* dst=static_cast<uint32_t*>(data)+y*(H+Caption)*W*Cols+x*W;
        for(int j=0;j<H;++j)std::copy_n(pixels.data()+j*W,W,dst+j*W*Cols);
        TextOutA(dc,x*W+6,y*(H+Caption)+H+3,label.data(),int(label.size()));
    }
    void save(const fs::path& path){
        GdiFlush();DWORD bytes=DWORD(W*Cols*(H+Caption)*Rows*4);BITMAPFILEHEADER fh{};
        fh.bfType=0x4d42;fh.bfOffBits=sizeof(fh)+sizeof(info.bmiHeader);fh.bfSize=fh.bfOffBits+bytes;
        std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<char*>(&fh),sizeof(fh));
        file.write(reinterpret_cast<char*>(&info.bmiHeader),sizeof(info.bmiHeader));file.write(static_cast<char*>(data),bytes);
        require(bool(file),"Cannot save native motion contact sheet");
    }
};
std::vector<uint32_t> capture(Renderer& renderer,const fs::path& path){
    require(renderer.capture(path.wstring()),"Native motion capture failed");renderer.present(false);
    std::ifstream in(path,std::ios::binary);BITMAPFILEHEADER fh{};BITMAPINFOHEADER ih{};
    in.read(reinterpret_cast<char*>(&fh),sizeof(fh));in.read(reinterpret_cast<char*>(&ih),sizeof(ih));
    require(in&&fh.bfType==0x4d42&&ih.biWidth==W&&ih.biHeight==-H&&ih.biBitCount==32,"Unexpected motion BMP layout");
    std::vector<uint32_t> pixels(size_t(W)*H);in.seekg(fh.bfOffBits);
    in.read(reinterpret_cast<char*>(pixels.data()),std::streamsize(pixels.size()*4));require(bool(in),"Incomplete motion frame");return pixels;
}
void gallery(const fs::path& dir,std::ostream& out){
    fs::create_directories(dir);Window window;require(window.handle!=nullptr,"Cannot open capture window");
    Renderer renderer;std::string error;if(!renderer.init(window.handle,W,H,error))throw std::runtime_error(error);
    Game g;Config c;c.side=1;c.climate=Climate::Clear;c.seed=17091;
    deployClayEncounter(g,c,{"Motion yard",{{16,14},{148,148}}});g.players[1].credits=0;
    for(auto& b:g.buildings){b.pos=g.map.starts[b.owner]+V2{b.kind==Build::HQ?0.f:5.8f,0};b.yaw=0;b.stamp=g.world.stamp(b.kind,b.pos,0,b.owner);}
    Id subject=0;for(auto& u:g.units){
        if(!u.owner&&u.kind==Kind::Rifle)subject=u.id;
        u.pos=u.goal=g.map.starts[u.owner]+V2{u.kind==Kind::Tank?4.f:-4.f,5};u.y=g.world.ground(u.pos);u.previous={u.pos,u.y,u.yaw,u.turret};
    }
    require(subject!=0,"No starter actor for motion capture");
    auto actor=[&]()->Unit&{for(auto& u:g.units)if(u.id==subject)return u;throw std::runtime_error("Lost motion subject");};
    auto order=[&](Action action,V2 goal){Order o;o.action=action;o.units={subject};o.point=goal;auto reply=g.issue(0,o);if(!reply.ok)throw std::runtime_error(reply.message);};
    View v;v.width=W;v.height=H;v.shadows=true;v.cleanView=true;v.sampling=0;v.camera.yaw=-1.13f;v.camera.elevation=.36f;
    Sheet sheet;const V2 pad{18,24};
    const Kind kinds[]={Kind::Rifle,Kind::Tank,Kind::Jammer,Kind::Heli,Kind::Artillery,Kind::FPV,Kind::Plane};
    const char* names[]={"squad","tracks","wheels","rotor","battery","quad","jet"};
    const char* labels[]={"rest A","rest B","departure","turn","pause: same tick"};
    out<<"  D3D11 "<<renderer.adapter()<<"; fixed lens per row, tracking camera, staged flat yard with live Move orders.\n";
    for(int row=0;row<Rows;++row){
        auto& u=actor();u.kind=kinds[row];u.pos=u.goal=pad;
        u.y=g.world.ground(pad)+(spec(u.kind).airborne?7.f:0.f);u.yaw=u.turret=0;
        u.travelPhase=u.cover=u.motion=u.driveBlend=u.turnBlend=0;u.linked=true;u.members=row==0?5:1;u.hp=spec(u.kind).hp;
        u.treadBias=u.discDrive={};
        u.previous={pad,u.y,u.yaw,u.turret};order(Action::Stop,pad);
        // Actual wheel-zoom stop of the native player, not a macro model viewer.
        v.screen=Screen::Battle;v.camera.span=2.7f;
        std::vector<uint32_t> previous;
        for(int col=0;col<Cols;++col){
            if(col==2)order(Action::Move,pad+V2{0,7});
            if(col==3)order(Action::Move,pad+V2{6,1});
            if(col<4)g.step(col==0?.35f:col==1?.9f:col==2?.45f:.25f);
            else {v.screen=Screen::Pause;v.realTime+=19.f;} // no simulation step, but another real draw
            const auto pose=g.pose(actor());const auto t=g.presentationTime();
            v.camera.center={pose.pos.x,pose.y+(u.kind==Kind::FPV?.13f:row==0?.32f:.41f),pose.pos.z};
            renderer.draw(g,v,col==4?.47f:0.f);
            auto pixels=capture(renderer,dir/(std::string(names[row])+"-"+std::to_string(col)+".bmp"));g.world.acknowledge();
            if(col==1){int changed=0;for(int y=H/5;y<H*4/5;++y)for(int x=W/5;x<W*4/5;++x){
                size_t i=y*W+x;uint32_t a=pixels[i],b=previous[i];
                for(int k:{0,8,16})if(std::abs(int((a>>k)&255)-int((b>>k)&255))>12){++changed;break;}
            }if(u.kind!=Kind::Plane)require(changed>=6,"Idle cue not visible in native near view");
             out<<"    "<<names[row]<<": idle sample pair changed "<<changed<<" central pixels";}
            if(col==3)require(pose.driveBlend>.05f&&std::abs(pose.turnBlend)>.015f,"Move order did not reach the presented rig");
            if(col==4){require(previous==pixels,"Paused backbuffer changed despite held pose/time");out<<"; paused frame held at "<<t<<" s.\n";}
            sheet.add(pixels,col,row,std::string(names[row])+"  /  "+labels[col]+"  /  "+std::to_string(int(std::lround(t*1000)))+" ms");
            previous=std::move(pixels);
        }
    }
    sheet.save(dir/"kinetic-strip.bmp");
    // Optional short movie uses the ordinary fixed-step Move/Stop path. The
    // two shots have the same lens and scale; only the tracked subject changes.
    wchar_t path[32768];DWORD n=GetEnvironmentVariableW(L"FIELDGLASS_RUNNING_GEAR_FRAMES",path,DWORD(std::size(path)));
    if(n>=std::size(path))throw std::runtime_error("Running gear clip directory path too long");
    if(!n)return;
    const fs::path frames(path);fs::create_directories(frames);
    v.width=960;v.height=540;v.camera.span=2.7f;v.camera.yaw=-1.13f;v.camera.elevation=.36f;
    if(!renderer.resize(v.width,v.height,error))throw std::runtime_error(error);
    int index=0;
    for(Kind kind:{Kind::Tank,Kind::Heli}){
        auto& u=actor();u.kind=kind;u.members=1;u.hp=spec(kind).hp;u.pos=u.goal=pad;
        u.y=g.world.ground(pad)+(spec(kind).airborne?7.f:0.f);u.yaw=u.turret=0;
        u.travelPhase=u.motion=u.driveBlend=u.turnBlend=0;u.treadBias=u.discDrive={};
        u.linked=true;u.previous={pad,u.y,u.yaw,u.turret};
        order(Action::Stop,pad);v.screen=Screen::Battle;
        for(int frame=0;frame<96;++frame,++index){
            if(frame==12)order(Action::Move,pad+V2{0,7});
            if(frame==44)order(Action::Move,pad+V2{6,1});
            if(frame==76)order(Action::Stop,actor().pos);
            if(frame<89)g.step(.5f/24);else v.screen=Screen::Pause;
            const auto pose=g.pose(actor());v.camera.center={pose.pos.x,pose.y+.41f,pose.pos.z};
            renderer.draw(g,v,1.f/24);wchar_t name[32];swprintf_s(name,L"%04d.bmp",index);
            require(renderer.capture((frames/name).wstring()),"Running gear clip readback failed");
            renderer.present(false);g.world.acknowledge();g.world.effects.clear();g.sounds.clear();
        }
    }
    out<<"  192 native exposures, 960x540, 24/s, half speed: tank then helicopter, rest > straight Move > turning Move > Stop > paused hold.\n";
}
} // namespace
bool kinetic(const std::filesystem::path& output,std::ostream& out){
    try{supports();gallery(output/"kinetic",out);return true;}
    catch(const std::exception& e){out<<"  Kinetic: "<<e.what()<<'\n';return false;}
}
} // namespace fgcheck
