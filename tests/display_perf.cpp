#include "app.hpp"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <limits>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr int Warm = 36, Frames = 96;
constexpr double Budget = 1000./120.;
constexpr float Dt = 1.f/120;

double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double,std::milli>(b-a).count();
}
void need(bool yes, std::string_view why) { if (!yes) throw std::runtime_error(std::string(why)); }
struct Window {
    HWND previous=GetForegroundWindow(),h=nullptr;HMONITOR target=nullptr;MONITORINFOEXA monitor{};RECT bounds{};
    struct Search {int w,h;const char* device;HMONITOR found;};
    static BOOL CALLBACK fits(HMONITOR m,HDC,LPRECT r,LPARAM arg) {
        auto& s=*reinterpret_cast<Search*>(arg);if(r->right-r->left<s.w||r->bottom-r->top<s.h)return TRUE;
        if(s.device){MONITORINFOEXA info{};info.cbSize=sizeof(info);if(!GetMonitorInfoA(m,&info)||_stricmp(info.szDevice,s.device))return TRUE;}
        s.found=m;return FALSE;
    }
    Window(int w,int height){
        // Match App::open's default monitor, not the terminal that happened to launch the probe.
        monitor.cbSize=sizeof(monitor);target=MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY);
        char named[CCHDEVICENAME]{};auto chars=GetEnvironmentVariableA("FIELDGLASS_PERF_DISPLAY",named,sizeof(named));
        need(chars<sizeof(named),"Display selector exceeds a Windows display device name");
        if(chars){Search s{w,height,named,nullptr};EnumDisplayMonitors(nullptr,nullptr,fits,reinterpret_cast<LPARAM>(&s));target=s.found;
            need(target!=nullptr,"Requested display not attached, or smaller than the requested client");}
        need(GetMonitorInfoA(target,&monitor)!=FALSE,"Read target display bounds");
        if(monitor.rcMonitor.right-monitor.rcMonitor.left<w||monitor.rcMonitor.bottom-monitor.rcMonitor.top<height){
            Search s{w,height,nullptr,nullptr};EnumDisplayMonitors(nullptr,nullptr,fits,reinterpret_cast<LPARAM>(&s));target=s.found;
            need(target&&GetMonitorInfoA(target,&monitor),"No attached display can show the entire requested client extent");
        }
        auto instance=GetModuleHandleW(nullptr);WNDCLASSW cls{};cls.lpfnWndProc=DefWindowProcW;cls.hInstance=instance;
        cls.lpszClassName=L"FieldglassDisplayMeasurement";cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        need(RegisterClassW(&cls)||GetLastError()==ERROR_CLASS_ALREADY_EXISTS,"Register native battle measurement window");
        h=CreateWindowExW(0,cls.lpszClassName,L"Fieldglass display measurement",WS_POPUP,monitor.rcMonitor.left,monitor.rcMonitor.top,w,height,nullptr,nullptr,instance,nullptr);
        need(h!=nullptr,"Create activatable borderless battle window");
        ShowWindow(h,SW_SHOW);activate();UpdateWindow(h);
    }
    ~Window() {if(h){if(GetForegroundWindow()==h&&IsWindow(previous))SetForegroundWindow(previous);DestroyWindow(h);}}
    void activate() const {
        if(foreground())return;
        const DWORD me=GetCurrentThreadId(),other=GetWindowThreadProcessId(GetForegroundWindow(),nullptr);
        const bool attached=other&&other!=me&&AttachThreadInput(me,other,TRUE);
        BringWindowToTop(h);SetForegroundWindow(h);SetActiveWindow(h);SetFocus(h);
        if(attached)AttachThreadInput(me,other,FALSE);
    }
    void pump() const {
        MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){need(m.message!=WM_QUIT,"Display measurement cancelled");TranslateMessage(&m);DispatchMessageW(&m);}
        need(IsWindow(h)!=FALSE,"Display measurement window closed");
    }
    void extent(int w,int hgt) {
        need(SetWindowPos(h,nullptr,monitor.rcMonitor.left,monitor.rcMonitor.top,w,hgt,SWP_NOACTIVATE|SWP_NOZORDER)!=0,"Resize measurement window");
        RECT r{};need(GetClientRect(h,&r) && r.right==w && r.bottom==hgt,"OS did not grant the requested client pixel extent");
        pump();need(GetWindowRect(h,&bounds)&&MonitorFromWindow(h,MONITOR_DEFAULTTONULL)==target&&bounds.left>=monitor.rcMonitor.left&&bounds.top>=monitor.rcMonitor.top
                    &&bounds.right<=monitor.rcMonitor.right&&bounds.bottom<=monitor.rcMonitor.bottom,"Display client not completely on the chosen monitor");
    }
    bool foreground()const{return GetForegroundWindow()==h&&GetFocus()==h&&IsWindowVisible(h)&&!IsIconic(h);}
    bool exposed()const{
        // Flip-model Present may not return DXGI_STATUS_OCCLUDED. Also probe the
        // center and four interior corners, without forcing a topmost window.
        for(const POINT& p:{POINT{1,1},POINT{9,1},POINT{5,5},POINT{1,9},POINT{9,9}}){
            POINT q{bounds.left+p.x*(bounds.right-bounds.left)/10,bounds.top+p.y*(bounds.bottom-bounds.top)/10};
            if(GetAncestor(WindowFromPoint(q),GA_ROOT)!=h)return false;
        }return true;
    }
};
struct Exposure {
    int background=0,covered=0,probes=0,occluded=0;
    void observe(const Window& w,int frame){background+=!w.foreground();if(frame%8==0){++probes;covered+=!w.exposed();}}
    bool valid()const{return !background&&!covered&&!occluded;}
    void report(std::ostream& out,int n)const{
        out<<"foreground+focused "<<n-background<<'/'<<n<<", uncovered probes "<<probes-covered<<'/'<<probes<<", DXGI occluded "<<occluded<<'/'<<n;
        if(!valid())out<<" (INVALID player-window evidence)";
    }
};

// Stage reinforcements through completed jobs so the simulation allocates genuine control
// records and flight/motion state. Only the financing, production time and initial positions
// are staged. Everything after deployment (including AI, visibility and damage) is live.
V2 deploy(Game& g, View& v) {
    Config cfg;cfg.side=5;cfg.biome=Biome::Forest;cfg.climate=Climate::Rain;cfg.mode=Mode::Teams;cfg.seed=17091;
    g.start(cfg);
    // Let all ten bases run normally before staging the encounter. The timed
    // route begins around 4 s, after the CPU opponents' opening planning delay.
    g.step(3.f);
    for (auto& b:g.buildings) if (b.kind==Build::HQ) {
        Kind support=(b.owner%5==1||b.owner%5==3)?Kind::Jammer:Kind::Rifle;
        for (Kind k:{Kind::Recon,Kind::AntiTank,Kind::Heli,support}) b.queue.push_back({k,1,1});
    }
    g.step(.4f);
    V2 center=(g.map.launchPad+g.map.satelliteWorks)*.5f;
    v.camera.span=39;v.camera.elevation=.87f;v.camera.yaw=.68f;
    V2 right=xz(v.camera.right()),up=norm(xz(v.camera.up()));
    std::array<int,10> ordinal{};std::vector<V2> occupied;
    for (auto& u:g.units) {
        const int row=ordinal[u.owner]++,col=u.owner%5;float side=g.players[u.owner].team?1.f:-1.f;
        V2 ideal=center+right*((col-2)*4.85f+.6f*(row%2))+up*(side*(2.f+row*1.9f));
        V2 q=ideal;
        if (!spec(u.kind).airborne) {
            bool found=false;
            for (int i=0;i<180 && !found;++i) {
                float a=i*2.399963f,rad=.61f*std::sqrt(float(i));
                q=ideal+V2{std::cos(a)*rad,std::sin(a)*rad};
                if (!g.world.passable(q,spec(u.kind).tracked)) continue;
                found=std::none_of(occupied.begin(),occupied.end(),[&](V2 p){return dot(p-q,p-q)<1.25f;});
            }
            need(found,"Could not deploy the live ground formations on passable terrain");occupied.push_back(q);
        }
        u.pos=u.goal=q;u.y=spec(u.kind).airborne?g.world.height(q)+2.7f:g.world.ground(q);
        u.yaw=u.turret=.68f+(side>0?3.14159f:0.f);u.previous={u.pos,u.y,u.yaw,u.turret};
        Order o;o.action=Action::AttackMove;o.units={u.id};o.point=q-up*(side*5.f);g.issue(u.owner,o);
        if (u.owner==0 && v.selected.size()<3) v.selected.push_back(u.id);
    }
    need(g.units.size()>=40 && !v.selected.empty(),"Dense ten-player deployment did not form");
    v.screen=Screen::Battle;v.shadows=true;v.cursor={v.width*.55f,v.height*.51f};
    for (int i=0;i<5;++i) {
        V2 q=center+right*(i*2.5f-5.f)+up*(i%2?3.f:-2.f);
        g.world.impact({q.x,g.world.ground(q)+.03f,q.z},{0,-1,0},1.65f,Blow::Blast,0x3241u+i);
        g.world.track(q,.36f,true);
    }
    g.step(.3f); // new positions own their ordinary team vision masks
    v.camera.center={center.x,g.world.ground(center)+2.2f,center.z};return center;
}
struct Sample {
    double full=0,sim=0,world=0,hud=0,present=0,finish=0,gpu=0;
    std::array<double,5> pass{};float clock=0;size_t units=0,shots=0,fx=0,edits=0;
    std::array<double,2> native{};
    uint64_t sceneBytes=0;
};
struct Stats { double median,p95,worst;int samples,within; };
template<class Rows,class F> Stats stats(const Rows& rows,F metric) {
    std::array<double,Frames> a;int n=0,within=0;
    for (const auto& r:rows) {double v=metric(r);if (std::isfinite(v)) {a[n++]=v;within+=v<=Budget;}}
    need(n!=0,"No valid GPU clock interval after warm-up");std::sort(a.begin(),a.begin()+n);
    return {(.5*a[(n-1)/2]+.5*a[n/2]),a[size_t(std::ceil(.95*n))-1],a[n-1],n,within};
}
struct Tier { int w,h,sampling;const char* name;int lighting=2; };
constexpr Tier cases[]={{3840,2160,0,"4k-native"},{3840,2160,-1,"4k-balanced"},{3840,2160,-2,"4k-performance"},
                        {2560,1440,-1,"1440p-balanced"},{2560,1440,-2,"1440p-performance"},
                        {1920,1080,-1,"1080p-balanced"},{1920,1080,-2,"1080p-performance"},{3840,2160,-3,"4k-quality"},
                        {3840,2160,0,"4k-realtime",1},{3840,2160,0,"4k-fast",0},
                        {2560,1440,0,"1440p-realtime",1},{1920,1080,0,"1080p-realtime",1}};
std::string setting(const char* name) {
    char value[80];DWORD n=GetEnvironmentVariableA(name,value,sizeof(value));
    need(n<sizeof(value),"Display benchmark selector too long");return std::string(value,n);
}
// Put captions outside the measured crop. The two halves remain exact
// byte-for-byte native-pixel copies; GDI only draws the small title strip.
void captions(std::ostream& out,int halfWidth,int height,const char* rightTitle){
    HDC dc=CreateCompatibleDC(nullptr);need(dc!=nullptr,"Creating comparison label context");
    BITMAPINFO info{};auto& h=info.bmiHeader;h.biSize=sizeof(h);h.biWidth=2*halfWidth;h.biHeight=-height;h.biPlanes=1;h.biBitCount=32;h.biCompression=BI_RGB;
    void* data=nullptr;auto image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);bool drawn=false;
    if(image){
        auto old=SelectObject(dc,image);PatBlt(dc,0,0,h.biWidth,height,BLACKNESS);SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(242,244,250));RECT left{12,0,halfWidth,height},right{halfWidth+12,0,h.biWidth,height};
        drawn=DrawTextA(dc,"4k-native  |  1:1",-1,&left,DT_SINGLELINE|DT_VCENTER)!=0 && DrawTextA(dc,rightTitle,-1,&right,DT_SINGLELINE|DT_VCENTER)!=0;
        GdiFlush();if(drawn)out.write(static_cast<const char*>(data),size_t(h.biWidth)*height*4);
        SelectObject(dc,old);DeleteObject(image);
    }
    DeleteDC(dc);need(drawn&&out,"Writing 1:1 view captions");
}
// A 1:1 crop of the same central engagement. Write rows directly; don't
// allocate two 32 MB images or rescale one side to make the difference vanish.
std::string compare4k(const fs::path& dir,const Tier& comparison) {
    constexpr int width=768,height=480,strip=24;const std::string tier=comparison.name;
    const std::string fileName="4k-detail-native-"+tier.substr(3)+".bmp";
    std::ifstream input[2]={std::ifstream(dir/"4k-native.bmp",std::ios::binary),std::ifstream(dir/(tier+".bmp"),std::ios::binary)};
    std::ofstream output(dir/fileName,std::ios::binary);
    BITMAPFILEHEADER file[2]{};BITMAPINFOHEADER info[2]{};
    for(int i=0;i<2;++i){
        input[i].read(reinterpret_cast<char*>(&file[i]),sizeof(file[i]));input[i].read(reinterpret_cast<char*>(&info[i]),sizeof(info[i]));
        need(input[i] && file[i].bfType==0x4d42 && info[i].biWidth==3840 && info[i].biHeight==-2160 && info[i].biBitCount==32,"Capture is not a full 4K 32-bit top-down framebuffer");
    }
    auto header=file[0];auto desc=info[0];desc.biWidth=width*2;desc.biHeight=-(height+strip);desc.biSizeImage=desc.biWidth*(height+strip)*4;
    header.bfOffBits=sizeof(header)+sizeof(desc);header.bfSize=header.bfOffBits+desc.biSizeImage;
    output.write(reinterpret_cast<const char*>(&header),sizeof(header));output.write(reinterpret_cast<const char*>(&desc),sizeof(desc));
    captions(output,width,strip,(tier+"  |  1:1").c_str());
    std::array<unsigned char,2*width*4> row;double error=0;
    for(int y=0;y<height;++y){
        for(int i=0;i<2;++i){input[i].seekg(file[i].bfOffBits+4*((y+(2160-height)/2)*3840+(3840-width)/2));
            input[i].read(reinterpret_cast<char*>(row.data()+i*width*4),width*4);need(bool(input[i]),"Reading native-pixel comparison crop");}
        for(int x=0;x<width;++x)for(int c=0;c<3;++c){int e=int(row[x*4+c])-row[(x+width)*4+c];error+=e*e;}
        output.write(reinterpret_cast<const char*>(row.data()),row.size());
    }
    output.close();need(bool(output),"Writing 4K comparison crop");std::ostringstream text;
    text<<"  "<<fileName<<": same "<<width<<'x'<<height<<" battle crop at 1:1, native full trace on left, "<<tier<<" on right; RGB RMS delta "
        <<std::fixed<<std::setprecision(2)<<std::sqrt(error/(width*height*3))<<" code values (0..255), not a perceptual quality grade.\n";return text.str();
}
struct RunResult { bool valid,meetsBudget; };
RunResult record(const Tier& tier,int frameCount,Renderer& renderer,Ui& ui,Window& win,Game& g,const fs::path& dir,std::ostream& csv,std::ostream& report,const std::string& bank) {
    ui.releaseTarget();win.extent(tier.w,tier.h);std::string error;if(!renderer.resize(tier.w,tier.h,error))throw std::runtime_error(error);
    View v;v.width=tier.w;v.height=tier.h;v.sampling=tier.sampling;v.nativeLighting=tier.lighting;
    std::unique_ptr<Audio> mix;
    if(bank!="off"){
        mix=std::make_unique<Audio>();if(!mix->init((App::executableDir()/L"assets").wstring(),error))throw std::runtime_error("Benchmark audio endpoint: "+error);
        v.audio=bank=="library"?AudioMode::Library:AudioMode::Generated;mix->mode(v.audio);
    }
    V2 center=deploy(g,v);win.activate();win.pump();auto camera=v.camera.center;size_t starting=g.units.size();
    std::vector<Sample> rows(frameCount);size_t projectiles=0,worldEvents=0,motion=0;int minVisible=int(starting),maxVisible=0;
    uint64_t firstUpload=0;
    int minFriendly=int(starting),minOpposing=int(starting);bool visibleCombat=false,visibleDamage=false;
    // Pick the impact before measuring. It must still be observed when it occurs;
    // there is no visibility override or hidden geometry used as a source.
    V2 wanted=center+V2{1.6f,2.3f},impact{};float best=100.f;
    for(int z=-9;z<=9;++z)for(int x=-9;x<=9;++x){float d=float(x*x+z*z);V2 p=wanted+V2{float(x),float(z)};
        if(d<best && g.visibleTo(0,p) && g.world.passable(p,false)){best=d;impact=p;}}
    need(best<100,"No observed ground for the live damage event");
    auto simulate=[&](int frame){
        v.realTime+=Dt;
        // Identical short pan/turn for every tier. Do not benchmark a paused setup screen.
        v.camera.yaw=.68f+.10f*v.realTime;v.camera.center.x=camera.x+v.realTime*2.4f;
        v.camera.center.z=camera.z-v.realTime*1.15f;
        if (frame==Warm+16) {
            need(g.visibleTo(0,impact),"Timed impact left the observed encounter");
            g.world.impact({impact.x,g.world.ground(impact)+.02f,impact.z},{0,-1,0},1.75f,Blow::Blast,771u);
            visibleDamage=!g.world.dirtyDir.empty()||!g.world.dirtyBrick.empty()||!g.world.dirtySkinTiles.empty();
        }
        g.step(Dt);
        v.selected.erase(std::remove_if(v.selected.begin(),v.selected.end(),[&](Id id){return !g.unit(id);}),v.selected.end());
        Hit pick=pickField(g,v.camera.ray(v.cursor.x,v.cursor.y,v.width,v.height));v.pointValid=pick.hit;if (pick.hit)v.point=xz(pick.point);
        if(mix){for(const auto& s:g.sounds)mix->play(s,v.camera);mix->ambience(g,v.camera,Dt);}
    };
    auto drawHud=[&]{ui.draw(renderer.overlay(),g,v);need(!ui.targetLost(),"Native battle HUD target lost");};
    auto housekeeping=[&]{g.world.acknowledge();g.world.effects.clear();g.sounds.clear();};
    Exposure strict;
    for (int frame=0;frame<Warm+frameCount;++frame) {
        win.pump();const bool probe=frame>=Warm;Sample row;
        if(probe)strict.observe(win,frame-Warm);
        if(probe || frame==Warm-1)renderer.startProfile();
        const auto a=Clock::now();simulate(frame);
        const auto b=Clock::now();renderer.draw(g,v,Dt);const auto c=Clock::now();
        drawHud();const auto d=Clock::now();
        // Capture an identical live moment outside the measured interval; keep advancing to
        // warm up again after readback. Native and reconstructed 4K BMPs are directly comparable.
        if (frame==Warm/2) need(renderer.capture((dir/(std::string(tier.name)+".bmp")).wstring()),"Read back the display comparison frame");
        renderer.markCompletion();const bool submitted=renderer.present(false);const auto presented=Clock::now();
        row.clock=g.time;row.units=g.units.size();row.shots=g.shots.size();row.fx=g.world.effects.size();row.edits=g.world.dirtyBrick.size()+g.world.dirtyDir.size();
        row.sceneBytes=renderer.sceneUploadBytes();if(frame==0)firstUpload=row.sceneBytes;
        housekeeping();renderer.waitCompletion();const auto end=Clock::now();
        if (probe || frame==Warm-1) row.pass=renderer.endProfile();
        if (!probe) continue;
        if(tier.lighting<2)row.native=renderer.nativeStages();
        strict.occluded+=!submitted;
        row.full=ms(a,end);row.sim=ms(a,b);row.world=ms(b,c);row.hud=ms(c,d);row.present=ms(d,presented);row.finish=ms(presented,end);
        row.gpu=std::accumulate(row.pass.begin(),row.pass.end(),0.);rows[frame-Warm]=row;
        projectiles+=row.shots;worldEvents+=row.fx;
        int onscreen=0,friendly=0,opposing=0;for(const auto& u:g.units){auto pose=g.pose(u);auto p=v.camera.project({pose.pos.x,pose.y,pose.pos.z},v.width,v.height);
            if (p.x<0||p.x>=v.width||p.y<0||p.y>=v.height||!g.presentVisible(0,u,pose))continue;
            ++onscreen;motion+=len(u.pos-u.previous.pos)>.0001f;
            if(g.visibleTo(0,pose.pos)){
                (g.players[u.owner].team==g.players[0].team?friendly:opposing)++;
                visibleCombat|=u.firedAt>=0 && u.firedAt>=g.presentationTime()-.45f;
            }
        }
        minVisible=std::min(minVisible,onscreen);maxVisible=std::max(maxVisible,onscreen);
        minFriendly=std::min(minFriendly,friendly);minOpposing=std::min(minOpposing,opposing);
    }
    auto extent=renderer.worldExtent();
    need(tier.sampling>=0 ? extent==std::make_pair(tier.w,tier.h) : extent.second<tier.h,"Measured terrain dimensions disagree with selected preset");
    std::size_t hidden=0;for (auto mask:g.visionMask())hidden+=(mask&(1u<<g.players.front().team))==0;
    need(visibleDamage,"No terrain change at the observed impact");
    const bool staggered=tier.sampling==-1||tier.sampling==-2;const int gridWidth=extent.first*(staggered?2:1);
    for(size_t i=0;i<rows.size();++i){const auto& r=rows[i];csv<<tier.name<<','<<tier.w<<','<<tier.h<<','<<extent.first<<','<<extent.second<<','<<gridWidth<<','<<extent.second<<','<<(staggered?"two_phase_checkerboard":"full_grid")<<','<<i<<','<<r.clock<<','<<r.units<<','<<r.shots<<','<<r.fx<<','<<r.edits<<','<<r.full<<','<<r.sim<<','<<r.world<<','<<r.hud<<','<<r.present<<','<<r.finish<<','<<r.gpu;
        for(auto v:r.pass)csv<<','<<v;csv<<','<<r.sceneBytes<<','<<r.native[0]<<','<<r.native[1]<<'\n';}
    Stats all=stats(rows,[](const auto& r){return r.full;});auto gpu=stats(rows,[](const auto& r){return r.gpu;});
    const auto metric=[&](auto field){auto s=stats(rows,field);report<<s.median<<'/'<<s.p95;};
    report<<tier.name<<": output/actors/HUD "<<tier.w<<'x'<<tier.h<<", traced terrain input "<<extent.first<<'x'<<extent.second;
    if(staggered)report<<" per frame (alternating checkerboard on "<<gridWidth<<'x'<<extent.second<<" terrain grid)";
    report<<", "<<minVisible<<".."<<maxVisible<<" projected visible formations ("<<starting<<" deployed), "<<worldEvents<<" effect events, "<<projectiles<<" projectile-frames, "<<hidden<<" hidden intel cells.\n"
          <<"  Minimum on-screen formations inside actual allied vision: "<<minFriendly<<" friendly, "<<minOpposing<<" opposing. Timed live simulation: "<<rows.front().clock<<".."<<rows.back().clock<<" s (opponent planning active).\n"
          <<"  Serial GPU-completed frame median/p95 "<<all.median<<'/'<<all.p95<<" ms; worst "<<all.worst<<" ms; "<<all.within<<'/'<<all.samples<<" within 8.33 ms. "
          <<(!strict.valid()?"INVALID: visibility/focus":all.p95<=Budget?"MEETS":"MISSES")<<" 120 target. ";strict.report(report,frameCount);report<<".\n"
          <<"  Scene CPU uploads (voxels/surface/intel/imprints): first draw "<<firstUpload/(1024.*1024.)<<" MiB, timed median/p95 ";
    metric([](const auto& r){return r.sceneBytes/(1024.*1024.);});report<<" MiB. End-of-route memory snapshot: "<<renderer.adapter()<<".\n"
          <<"  GPU world median/p95 "<<gpu.median<<'/'<<gpu.p95<<" ms ("<<gpu.samples<<" valid). Uploads / sun+reflected meshes / rays / actors+cover+effects / reconstruction+resolve median/p95 ms: ";
    for(size_t i=0;i<rows.front().pass.size();++i){if(i)report<<", ";metric([i](const auto& r){return r.pass[i];});}
    if(tier.lighting<2){
        report<<".\n  Full-resolution visibility / material + lighting median/p95 ms: ";
        metric([](const auto& r){return r.native[0];});report<<", ";metric([](const auto& r){return r.native[1];});
    }
    report<<".\n  Host stage median/p95 ms: step+pick ";metric([](const auto& r){return r.sim;});report<<", draw submission ";metric([](const auto& r){return r.world;});report<<", UI ";metric([](const auto& r){return r.hud;});report<<", present ";metric([](const auto& r){return r.present;});report<<", housekeeping+completion ";metric([](const auto& r){return r.finish;});report<<".\n";
    need(hidden && g.status==Status::Running && minVisible>=12 && motion && worldEvents,"Missing live visibility, movement, damage or on-screen formations in display case");
    need(minFriendly>0 && minOpposing>0 && visibleCombat,"Both teams and active combat must be observed on screen, not merely present on the map");
    // Independent throughput leg: no per-frame query, timestamp readback,
    // capture or sleep. All Present calls and the final drawn HUD must finish.
    const int streamFrames=frameCount==Frames?48:24;
    struct Flip {double elapsed=0,interval=0,submit=0;float time=0;};
    std::vector<Flip> flips(streamFrames);Exposure streaming;
    const auto streamStart=Clock::now();auto prior=streamStart;
    for(int i=0;i<streamFrames;++i){
        win.pump();streaming.observe(win,i);simulate(Warm+frameCount+i);
        renderer.draw(g,v,Dt);drawHud();
        if(i+1==streamFrames)renderer.markCompletion();
        const auto pre=Clock::now();streaming.occluded+=!renderer.present(false);const auto post=Clock::now();
        flips[i]={ms(streamStart,post),ms(prior,post),ms(pre,post),g.time};prior=post;housekeeping();
    }
    renderer.waitCompletion();const auto drained=Clock::now();
    const auto cadence=stats(flips,[](const Flip& f){return f.interval;});const double total=ms(streamStart,drained);
    report<<"  Ordinary overlapping submission: "<<streamFrames<<" frames, including final GPU drain in "<<total<<" ms = "<<1000.*streamFrames/total<<" completed FPS; host Present-return interval median/p95/worst "
          <<cadence.median<<'/'<<cadence.p95<<'/'<<cadence.worst<<" ms, final drain/housekeeping "<<ms(prior,drained)<<" ms. Not scanout. ";
    streaming.report(report,streamFrames);report<<".\n";
    std::ofstream streamLog(dir/(std::string(tier.name)+"-continuous.csv"));streamLog<<std::fixed<<std::setprecision(5)<<"frame,sim_s,host_present_return_since_start_ms,host_interval_ms,present_call_ms\n";
    for(size_t i=0;i<flips.size();++i){const auto& f=flips[i];streamLog<<i<<','<<f.time<<','<<f.elapsed<<','<<f.interval<<','<<f.submit<<'\n';}
    streamLog.close();need(bool(streamLog),"Writing continuous host cadence CSV");
    return {strict.valid()&&streaming.valid(),all.p95<=Budget&&total<=streamFrames*Budget};
}
}

bool displayPerf(const std::filesystem::path& captures,std::ostream& out) {
    using namespace vf;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto name=setting("FIELDGLASS_PERF_CASE"),micro=setting("FIELDGLASS_PERF_MICRO");
    auto bank=setting("FIELDGLASS_PERF_AUDIO");if(bank.empty())bank="generated";
    need(bank=="generated"||bank=="library"||bank=="off","FIELDGLASS_PERF_AUDIO expects generated, library or off");
    need(micro.empty()||micro=="0"||micro=="1","FIELDGLASS_PERF_MICRO expects 0 or 1");
    const int count=micro=="1"?24:Frames;
    const Tier* selected=nullptr;
    if(!name.empty()){
        auto it=std::find_if(std::begin(cases),std::end(cases),[&](const Tier& tier){return tier.name==name;});
        need(it!=std::end(cases),"Unknown FIELDGLASS_PERF_CASE");selected=it;
    }
    int firstW=selected?selected->w:cases[0].w, firstH=selected?selected->h:cases[0].h;
    Window win(firstW,firstH);win.extent(firstW,firstH);
    Renderer renderer;std::string error;if(!renderer.init(win.h,firstW,firstH,error))throw std::runtime_error(error);
    const std::string adapter=renderer.adapter();need(renderer.maxSampling()!=0,"Display benchmark needs a hardware adapter, got "+adapter);
    auto dir=captures/"display-perf";if(count!=Frames)dir/="micro";else if(selected)dir/="single";
    if(selected)dir/=selected->name;std::filesystem::create_directories(dir);
    std::ofstream csv(dir/"frames.csv"),summary(dir/"summary.txt");need(csv&&summary,"Open display performance logs");
    csv<<std::fixed<<std::setprecision(5)<<"case,out_w,out_h,terrain_traced_w,terrain_traced_h,terrain_grid_w,terrain_grid_h,terrain_pattern,frame,game_s,units,projectiles,effect_events,dirty_bricks_and_words,full_completed_ms,step_pick_ms,draw_submit_ms,hud_submit_ms,present_ms,housekeeping_completion_ms,world_gpu_ms,upload_gpu_ms,sun_gpu_ms,raytrace_gpu_ms,actors_fx_gpu_ms,reconstruct_resolve_gpu_ms,scene_cpu_upload_bytes,native_visibility_ms,native_shading_ms\n";
    std::ostringstream settings;settings<<adapter<<" | "<<sizeof(void*)*8<<"-bit";
    DEVMODEA mode{};mode.dmSize=sizeof(mode);const auto& m=win.monitor;
    settings<<" | "<<m.szDevice<<" monitor ["<<m.rcMonitor.left<<','<<m.rcMonitor.top<<".."<<m.rcMonitor.right<<','<<m.rcMonitor.bottom<<']';
    if(EnumDisplaySettingsA(m.szDevice,ENUM_CURRENT_SETTINGS,&mode))settings<<" desktop "<<mode.dmPelsWidth<<'x'<<mode.dmPelsHeight<<" @ "<<mode.dmDisplayFrequency<<" Hz (reported)";
    settings<<" | initial foreground+focus "<<(win.foreground()?"yes":"no")<<", exposed "<<(win.exposed()?"yes":"no");
#ifdef NDEBUG
    settings<<" | NDEBUG";
#else
    settings<<" | assertions enabled";
#endif
    if(count!=Frames)settings<<" | MICRO DIAGNOSTIC, not a final target measurement";
    if(selected)settings<<" | single case: "<<selected->name;
    settings<<"\n5v5 forest rain, seed 17091, span 39. Same pan, turn, combat, craters, shadows, fog, wind and native HUD at each exact client extent. Audio: "<<bank<<(bank=="off"?"":" (XAudio2, positional motor, weather and battle voices)")<<". No OS timer change. Borderless player window, Present(0); strict test marks completed drawing after EndDraw and before Present, waits after submission. Separate continuous submission only drains the final frame. Neither measures scanout. "<<Warm<<" warm-up + "<<count<<" strict frames at fixed sim dt 1/120 s per case. Percentiles are per-frame nearest-rank.\n";
    out<<settings.str();summary<<settings.str();Ui ui;Game g;
    auto run=[&](Tier t){std::ostringstream report;report<<std::fixed<<std::setprecision(2);RunResult result=record(t,count,renderer,ui,win,g,dir,csv,report,bank);
        out<<report.str()<<std::flush;summary<<report.str()<<std::flush;csv.flush();need(csv&&summary,"Writing display measurements");
        need(result.valid,"Invalid display measurement: gameplay window lost focus, was covered or was occluded");return result.meetsBudget;};
    const bool reference=adapter.find("GeForce RTX 5090")!=std::string::npos;
    if(selected){bool hit=run(*selected);out<<"  Single-case evidence: "<<dir.string()<<"\n";return !reference||count!=Frames||selected->sampling==0||hit;}
    // Native reference is a measurement, not a promise that a fully native ray pass takes 8 ms.
    run(cases[0]);
    auto comparison=[&](const Tier& t){const auto text=compare4k(dir,t);out<<text;summary<<text;};
    run(cases[8]);comparison(cases[8]);
    bool at4k=run(cases[1]);comparison(cases[1]);
    if (!at4k){at4k=run(cases[2]);comparison(cases[2]);}
    bool at1440=run(cases[3]);if (!at1440) at1440=run(cases[4]);
    bool at1080=run(cases[5]);if (!at1080) at1080=run(cases[6]);
    out<<"  Frame CSV, summary and uncompressed comparison captures: "<<dir.string()<<"\n";
    if (!reference) out<<"  Non-reference adapter: descriptive timings only; no RTX 5090 result inferred.\n";
    return !reference || count!=Frames || (at4k && at1440 && at1080);
}
} // namespace fgcheck
