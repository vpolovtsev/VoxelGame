#include "app.hpp"
#include "aftermath_render.hpp"
#include <fstream>
#include <iomanip>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
namespace fs=std::filesystem;
constexpr int W=768,H=432,N=66;
constexpr float Level=2.f;
void need(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
struct Window {
    HWND h=CreateWindowExW(0,L"STATIC",L"Fieldglass reflection study",WS_OVERLAPPEDWINDOW,0,0,W,H,
                            nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Window(){if(h)DestroyWindow(h);}
};
using Photo=std::vector<uint32_t>;
struct Rig {
    Window win;Renderer renderer;View v;fs::path dir;std::ostream& log;bool passed=true;
    Rig(const fs::path& output,std::ostream& out):dir(output/"specular-study"),log(out){
        need(win.h!=nullptr,"Cannot create reflection study window");fs::create_directories(dir);std::string error;
        if(!renderer.init(win.h,W,H,error))throw std::runtime_error(error);
        log<<"  Controlled optical fixture, NOT a player journey. "<<renderer.adapter()<<"; "<<dir<<'\n';
        need(renderer.maxSampling()>0,"BLOCKED: hardware D3D11 required; WARP is not native GPU evidence");
        v.width=W;v.height=H;v.screen=Screen::Battle;v.cleanView=true;v.sampling=0;
    }
    void result(bool ok,const char* criterion){log<<"    "<<(ok?"PASS ":"FAIL ")<<criterion<<'\n';passed&=ok;}
    void size(int scale){std::string error;if(!renderer.resize(W*scale,H*scale,error))throw std::runtime_error(error);
        v.width=W*scale;v.height=H*scale;}
    void draw(Game& g){renderer.draw(g,v,0);g.world.acknowledge();}
    Photo shoot(Game& g,const char* name){
        draw(g);auto extent=renderer.worldExtent();
        if(v.sampling==0)need(extent==std::make_pair(v.width,v.height),"Native plate did not have a native-resolution world raster");
        if(v.sampling==-2)need(extent.first<v.width/2&&extent.second<v.height,"Performance plate did not use the checker raster");
        const fs::path path=dir/(std::string(name)+".bmp");
        if(!renderer.capture(path.wstring()))throw std::runtime_error("Could not read back "+path.string());renderer.present(false);
        std::ifstream in(path,std::ios::binary);BITMAPFILEHEADER file{};BITMAPINFOHEADER info{};
        in.read(reinterpret_cast<char*>(&file),sizeof(file));in.read(reinterpret_cast<char*>(&info),sizeof(info));
        need(in&&file.bfType==0x4d42&&info.biWidth==v.width&&info.biHeight==-v.height&&info.biBitCount==32&&
             info.biCompression==BI_RGB&&info.biSizeImage==4u*unsigned(v.width*v.height),"Unexpected native BGRA capture");
        auto& c=v.camera;log<<"    "<<path.filename()<<" "<<v.width<<'x'<<v.height<<" traced "<<extent.first<<'x'<<extent.second
            <<" XYZ="<<c.center.x<<','<<c.center.y<<','<<c.center.z<<" yaw/el/span="<<c.yaw<<'/'<<c.elevation<<'/'<<c.span
            <<" sun shadows="<<v.shadows<<" t="<<g.presentationTime()<<'\n';
        Photo p(W*H);in.seekg(file.bfOffBits);
        if(v.width==W)in.read(reinterpret_cast<char*>(p.data()),std::streamsize(p.size()*4));
        else { // The file is the untouched 4K backbuffer. Read just corresponding pixel centers for the numerical witness.
            const int k=v.width/W;need(k==5&&v.height==k*H,"Unexpected high-resolution plate aspect");std::vector<uint32_t> row(v.width);
            for(int y=0;y<H;++y){in.seekg(std::streamoff(file.bfOffBits)+4LL*v.width*(k*y+k/2));
                in.read(reinterpret_cast<char*>(row.data()),v.width*4);for(int x=0;x<W;++x)p[x+y*W]=row[k*x+k/2];}
        }
        need(bool(in),"Incomplete reflection framebuffer");return p;
    }
};
int channel(uint32_t v,int shift){return int((v>>shift)&255u);}
int peak(uint32_t a,uint32_t b){return std::max({std::abs(channel(a,16)-channel(b,16)),std::abs(channel(a,8)-channel(b,8)),std::abs(channel(a,0)-channel(b,0))});}
struct Rect {int l,t,r,b;};
struct Diff {
    int count=0,changed=0,highest=0;double red=0,blue=0,amplitude=0;
    void add(uint32_t a,uint32_t b){int d=peak(a,b);++count;changed+=d>=3;highest=std::max(highest,d);amplitude+=d;
        red+=channel(a,16)-channel(b,16);blue+=channel(a,0)-channel(b,0);}
    double fraction()const{return double(changed)/std::max(1,count);}
    double mean()const{return amplitude/std::max(1,count);}
    double warmth()const{return (red-blue)/std::max(1,count);}
};
Diff difference(const Photo& a,const Photo& b,Rect r){Diff d;for(int y=r.t;y<r.b;++y)for(int x=r.l;x<r.r;++x)d.add(a[x+y*W],b[x+y*W]);return d;}
void describe(Rig& rig,const char* name,const Diff& d){rig.log<<"    "<<name<<": n="<<d.count<<", mean dR/dB="<<d.red/std::max(1,d.count)<<'/'<<d.blue/std::max(1,d.count)
    <<", mean/peak max-channel delta="<<d.mean()<<'/'<<d.highest<<", fraction >=3 display codes="<<d.fraction()<<'\n';}

// A cardinal local frame: a increases screen-right, b towards the camera. All edits below
// address real fine cells. The survey is frozen before removing anything.
struct Site {
    V2 front,back;
    V2 right()const{return {back.z,-back.x};}
    V3 at(float a,float y,float b)const{V2 v=front+right()*a+back*b;return {v.x,y,v.z};}
    Camera lens(V3 center,float el,float span)const{Camera c;c.center=center;c.elevation=el;c.span=span;c.yaw=std::atan2(back.x,back.z);return c;}
};
void solid(World& w,const Site& s,float a0,float a1,float y0,float y1,float b0,float b1,Mat m){
    auto p=s.at(a0,y0,b0),q=s.at(a1,y1,b1);auto cell=[](float t){return int(std::lround(t/Pitch));};
    for(int z=cell(std::min(p.z,q.z));z<cell(std::max(p.z,q.z));++z)
        for(int y=cell(y0);y<cell(y1);++y)for(int x=cell(std::min(p.x,q.x));x<cell(std::max(p.x,q.x));++x)w.set(x,y,z,m);
}
void yard(Game& g,const Site& s,bool facade){
    auto& w=g.world;w.reset(N);std::vector<Tile> tiles(N*N,{Level,Mat::Asphalt});
    for(int z=0;z<N;++z)for(int x=0;x<N;++x){V2 p=V2{x+.5f,z+.5f}-s.front;
        if(!facade||(dot(p,s.right())>=-1.f&&dot(p,s.right())<12&&dot(p,s.back)>=.5f&&dot(p,s.back)<15))tiles[x+N*z].material=Mat::Water;}
    w.fillTerrain(tiles);
    if(facade){solid(w,s,-3.5f,3.5f,Level,Level+3.25f,-.875f,-.625f,Mat::MarkBlue);
        solid(w,s,-3.25f,3.25f,Level,Level+3.f,-.375f,0,Mat::MarkRed);}
    else for(auto& film:w.surface)film.wet=1; // damp, level basin; clear sky, no precipitation or advancing ripples
    w.freezeSurvey();
}
void aperture(Game& g,const Site& s,bool privacy=false){solid(g.world,s,privacy?-1.25f:-2.875f,privacy?1.25f:1.f,
    Level+.625f,Level+2.625f,-.375f,0,Mat::Air);}
Camera poolCamera(const Site& s){return s.lens(s.at(0,Level,4),.40f,2.65f);}
Rect bounds(const Camera& c,V3 p,V3 q){auto a=c.project(p,W,H),b=c.project(q,W,H);
    Rect r{int(std::ceil(std::min(a.x,b.x))),int(std::ceil(std::min(a.y,b.y))),int(std::floor(std::max(a.x,b.x))),int(std::floor(std::max(a.y,b.y)))};
    need(r.l>=0&&r.t>=0&&r.r<=W&&r.b<=H&&r.r>r.l&&r.b>r.t,"Projected witness is outside the plate");return r;}
Rect patch(const Site& s,const Camera& c,float low,float high){return bounds(c,s.at(low,Level,3.65f),s.at(high,Level,4.22f));}
V3 reflected(V3 v,V3 n){return v-n*(2.f*dot(v,n));}
void witness(const Game& g,const Site& s,const Camera& c,float a,Mat receiver,Mat sender,bool survey){
    // Independent CPU primary + reflected world rays. No shader, depth buffer or hand-picked screen pixel supplies this mask.
    for(float b:{3.65f,4.22f}){V3 p=s.at(a,Level,b);auto px=c.project(p,W,H);auto ray=c.ray(px.x,px.y,W,H);
        auto h=g.world.castView(ray,CameraDepthRange,survey,g.air,g.config.biome,g.presentationTime());
        need(h.hit&&h.material==receiver&&h.normal.y>.99f&&len(h.point-p)<.04f,"Primary ray does not land on the promised level receiver");
        V3 d=reflected(ray.dir,h.normal);Ray bounce{h.point+V3{0,.003f,0},d};auto wall=survey?g.world.castSurvey(bounce,20):g.world.cast(bounce,20);
        need(wall.hit&&wall.material==sender&&dot(xz(wall.normal),s.back)>.98f,"Reflected physical ray missed the promised facade or opening");}
}
Site publicSite(const Game& g){
    // Nearest fully observed patch to the fixed home inspection bay; never choose a site by pixel score.
    Site best{};float score=1.e9f;
    for(int z=7;z<N-14;++z)for(int x=7;x<N-7;++x){float d=float((x-24)*(x-24)+(z-21)*(z-21));if(d>=score)continue;
        bool known=true;for(int b=-2;b<=10&&known;++b)for(int a=-6;a<=6&&known;++a)known=g.visibleTo(0,{x+a+.25f,z+b+.25f});
        if(known){best={{float(x),float(z)},{0,1}};score=d;}}
    need(score<1.e9f,"Deployment has no observed bay wide enough for the fixed lenses");return best;
}
Site intelEdge(const Game& g){
    // One real, interior, three-cell fog transect: unknown sender cell, two consecutive known cells.
    for(int z=7;z<N-9;z+=3)for(int x=7;x<N-9;x+=3){V2 p{x+.5f,z+.5f};if(g.visibleTo(0,p))continue;
        for(V2 d:{V2{0,1},V2{1,0},V2{0,-1},V2{-1,0}}){V2 end=p+d*10;
            if(end.x<3||end.x>N-3||end.z<3||end.z>N-3)continue;
            if(g.visibleTo(0,p+d*3)&&g.visibleTo(0,p+d*6))return {p,d};}}
    throw std::runtime_error("Deployment has no suitable live/survey boundary");
}
void staticPlates(Game& g,Rig& rig,const Site& s){
    yard(g,s,true);auto& c=rig.v.camera;const Camera close=poolCamera(s),context=s.lens(s.at(0,Level+1.05f,.7f),.40f,7.8f);
    rig.log<<"  Red front at XZ "<<s.front.x<<','<<s.front.z<<", blue backing 0.625 behind; center incident ray from 4 units in front toward -Z. Left dry pavement, center/right water.\n";
    need(close.project(s.at(0,Level,0),W,H).y<0,"Facade bottom enters the receiver-only lens");
    c=context;auto front=rig.shoot(g,"01-facade-intact");c=close;
    const Rect wet=patch(s,c,-.45f,.22f),dry=patch(s,c,-2.17f,-1.61f),jamb=patch(s,c,1.66f,2.15f);
    for(float a:{-.45f,.22f,1.66f,2.15f})witness(g,s,c,a,Mat::Water,Mat::MarkRed,false);
    witness(g,s,c,-1.85f,Mat::Asphalt,Mat::MarkRed,false);
    auto intact=rig.shoot(g,"02-water-intact");aperture(g,s);
    for(float a:{-.45f,.22f}){witness(g,s,c,a,Mat::Water,Mat::MarkBlue,false);witness(g,s,c,a,Mat::Water,Mat::MarkRed,true);}
    witness(g,s,c,1.86f,Mat::Water,Mat::MarkRed,false);witness(g,s,c,-1.85f,Mat::Asphalt,Mat::MarkBlue,false);
    auto cut=rig.shoot(g,"03-water-through-cut");auto w=difference(intact,cut,wet),p=difference(intact,cut,dry),j=difference(intact,cut,jamb);
    describe(rig,"red minus cut, reflected water",w);describe(rig,"same cut, dry pavement",p);describe(rig,"outside opening, uncut water jamb",j);
    rig.result(w.red>w.count&&w.blue<-w.count&&w.warmth()>4&&w.fraction()>.4,"Off-camera cut exchanges red for blue in the geometrically predicted water patch");
    rig.result(w.mean()>3*std::max(p.mean(),j.mean())+1,"Water response exceeds both the dry receiver and neighboring uncut water");
    rig.size(5);auto large=rig.shoot(g,"04-water-through-cut-native-4k");rig.size(1);
    auto k=difference(intact,large,wet),stable=difference(cut,large,wet),other=difference(intact,large,jamb);
    describe(rig,"4K cut vs native short intact",k);describe(rig,"4K cut vs native short cut",stable);
    rig.result(k.warmth()-other.warmth()>3&&k.mean()>stable.mean()+1,"3840x2160 native changed scene agrees with the breached rather than intact wet sample");
    c=context;auto breach=rig.shoot(g,"05-facade-through-cut");auto face=difference(front,breach,bounds(c,s.at(-.55f,Level+1.18f,0),s.at(.38f,Level+2.02f,0)));
    describe(rig,"direct front before minus after",face);rig.result(face.red>face.count&&face.blue<-face.count&&face.fraction()>.8,"Front camera sees the actual opening and cool rear face");
}
void privateWall(Game& g,Rig& rig,const Site& s,bool knownReceiver){
    yard(g,s,true);auto& c=rig.v.camera;c=poolCamera(s);auto wet=patch(s,c,-.30f,.30f);
    for(float a:{-1.24f,0.f,1.24f})for(float b:{-.374f,-.001f})need(g.visibleTo(0,xz(s.at(a,Level,b)))!=knownReceiver,"Private aperture straddles viewer intel");
    for(float a:{-.30f,.30f})for(float b:{3.65f,4.22f})need(g.visibleTo(0,xz(s.at(a,Level,b)))==knownReceiver,"Receiver witness straddles viewer intel");
    witness(g,s,c,0,Mat::Water,Mat::MarkRed,false);
    auto before=rig.shoot(g,knownReceiver?"06-unseen-sender-intact":"08-survey-water-intact");aperture(g,s,true);
    witness(g,s,c,0,Mat::Water,Mat::MarkRed,true);witness(g,s,c,0,Mat::Water,Mat::MarkBlue,false);
    auto after=rig.shoot(g,knownReceiver?"07-unseen-sender-cut":"09-survey-water-live-cut");auto d=difference(before,after,wet);describe(rig,"native protected water before/after",d);
    rig.result(d.highest==0,knownReceiver?"Visible water did not reveal a hidden facade edit":"Surveyed water did not consult the edited visible sender");
}

struct Flight {Unit first,last;Pose a,b;};
Flight deployment(Game& g){
    auto& w=g.world;w.reset(N);w.fillTerrain(std::vector<Tile>(N*N,{Level,Mat::Asphalt}));w.freezeSurvey();
    Config cfg;cfg.seed=17091;cfg.side=1;cfg.biome=Biome::City;cfg.climate=Climate::Clear;cfg.startHour=14;
    MapInfo info;info.title="Controlled reflection basin";info.starts={{24,24},{54,53}};info.nodes={{19,30},{43,39},{34,34}};info.launchPad={34,34};info.satelliteWorks={37,43};g.deploy(cfg,std::move(info));
    // Finish a staged aircraft job through the real spawn/controller path, then issue a real Move.
    // No timing, pose, fog or rendering code is replaced. Only the film-stage offset/lift is set below.
    for(auto& b:g.buildings)if(b.owner==1&&b.kind==Build::HQ)b.queue.push_back({Kind::Plane,1,1});
    g.step(SimulationStep);auto it=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return u.owner==1&&u.kind==Kind::Plane;});
    need(it!=g.units.end(),"Staged aircraft did not deploy");const Id id=it->id;
    Order move;move.action=Action::Move;move.units={id};move.point=it->pos+V2{-9,-3};auto reply=g.issue(it->owner,move);if(!reply.ok)throw std::runtime_error(reply.message);
    g.step(SimulationStep);Flight f;f.first=*g.unit(id);f.a=g.pose(f.first);
    for(int i=0;i<20;++i){g.step(SimulationStep);const Unit* u=g.unit(id);need(u!=nullptr,"Lost the aircraft before recording its move");
        f.b=g.pose(*u);if(len(f.b.pos-f.a.pos)>=2.65f){f.last=*u;break;}}
    need(f.last.id==id&&f.b.travelPhase>f.a.travelPhase,"The move did not advance the displayed aircraft");
    // Keep that genuine deployment's viewer mask and clock. These are controlled observation snapshots,
    // not a live 1v1; no further simulation tick consumes the isolated actor or any replaced world.
    g.units.clear();g.buildings.clear();g.sectors.clear();g.shots.clear();g.grenades.clear();g.casualties.clear();g.surfaceMarks={};g.map={};g.orbit={};g.air.wind={};return f;
}
Unit placed(Unit u,Pose p,V2 pos){
    u.pos=u.goal=p.pos=pos;u.y=p.y=Level+1.375f;u.yaw=p.yaw;u.turret=p.turret;u.travelPhase=p.travelPhase;
    u.driveBlend=p.driveBlend;u.turnBlend=p.turnBlend;u.secondaryYaw=p.secondaryYaw;u.secondaryPitch=p.secondaryPitch;u.previous=p;return u;
}
struct Outline {std::vector<uint8_t> bits;Rect box{W,H,0,0};int ink=0;};
Outline reciprocalMask(const Photo& craft,const Photo& blank){
    // Orthographic reciprocity: the silhouette from the opposite azimuth is seen along the same
    // *line* as the reflected ray, from the other end. About a lens centered on the water plane,
    // rotating that DIRECT silhouette 180 degrees gives the predicted image of the underside.
    // We only measure coverage; we never put reference colors or mask pixels in any photograph.
    Outline o;o.bits.resize(W*H);
    for(int y=0;y<H/2;++y)for(int x=0;x<W;++x)if(peak(craft[x+y*W],blank[x+y*W])>=6){
        int xx=W-1-x,yy=H-1-y;o.bits[xx+W*yy]=1;++o.ink;o.box.l=std::min(o.box.l,xx);o.box.r=std::max(o.box.r,xx+1);
        o.box.t=std::min(o.box.t,yy);o.box.b=std::max(o.box.b,yy+1);}
    need(o.ink>100&&o.box.l>1&&o.box.r<W-1&&o.box.t>H/2+1&&o.box.b<H-1,"Reciprocal direct silhouette missing, clipped, or overlapping the receiver");return o;
}
struct Silhouette {float x=0,y=0;int count=0;double correlation=0,reverse=0;};
Silhouette compareShape(const Outline& o,const Photo& with,const Photo& empty){
    // Integrate in cells over the actual direct outline, not its AABB alone. A uniformly
    // filled proxy has no correlation; an oval cannot distinguish the nose from the tail.
    constexpr int X=10,Y=7;std::array<double,X*Y> ref{},seen{};std::array<int,X*Y> n{};Silhouette s;
    for(int y=H/2;y<H;++y)for(int x=0;x<W;++x){int i=x+y*W;bool covered=peak(with[i],empty[i])>=3;
        if(covered){s.x+=x+.5f;s.y+=y+.5f;++s.count;}
        if(x>=o.box.l&&x<o.box.r&&y>=o.box.t&&y<o.box.b){int k=X*((y-o.box.t)*Y/(o.box.b-o.box.t))+(x-o.box.l)*X/(o.box.r-o.box.l);
            ref[k]+=o.bits[i];seen[k]+=covered;++n[k];}}
    s.x/=std::max(1,s.count);s.y/=std::max(1,s.count);double mr=0,ms=0;
    for(int i=0;i<X*Y;++i){ref[i]/=std::max(1,n[i]);seen[i]/=std::max(1,n[i]);mr+=ref[i]/(X*Y);ms+=seen[i]/(X*Y);}
    double a=0,b=0;for(int i=0;i<X*Y;++i){double r=ref[i]-mr,d=seen[i]-ms;a+=r*r;b+=d*d;s.correlation+=r*d;s.reverse+=(ref[X*Y-1-i]-mr)*d;}
    double norm=std::sqrt(a*b);if(norm>1.e-6){s.correlation/=norm;s.reverse/=norm;}return s;
}
void flightPlates(Game& g,Rig& rig,const Site& s,const Flight& f){
    yard(g,s,false);auto& c=rig.v.camera;V3 middle=s.at(0,Level,3);V2 delta=f.b.pos-f.a.pos;
    Unit first=placed(f.first,f.a,xz(middle)-delta*.5f),last=placed(f.last,f.b,xz(middle)+delta*.5f);
    auto& units=g.units;units.assign(1,first);need(g.presentVisible(0,first,g.pose(first))&&g.presentVisible(0,last,g.pose(last)),"Both flight poses must be in sight");
    Camera main=s.lens(middle,.42f,6.75f),reverse=main;reverse.yaw+=Pi;
    rig.v.shadows=false; // isolate reflected actor radiance, NOT its direct or screen-space cast shadow
    rig.log<<"  Real Move, aircraft #"<<first.id<<" ("<<label(g.players[first.owner].faction)<<"); two recorded poses re-centered at XZ "
        <<first.pos.x<<','<<first.pos.z<<" -> "<<last.pos.x<<','<<last.pos.z<<" at a staged low clearance of "<<first.y-Level<<". Same clock, light and water.\n";
    c=main;units[0].hp=0;auto empty=rig.shoot(g,"10-basin-without-aircraft");units[0]=first;auto a=rig.shoot(g,"11-crossing-first-pose");units[0]=last;auto b=rig.shoot(g,"12-crossing-next-pose");
    c=reverse;units[0].hp=0;auto back=rig.shoot(g,"13-reciprocal-empty");units[0]=first;auto sa=reciprocalMask(rig.shoot(g,"14-reciprocal-first-silhouette"),back);
    units[0]=last;auto sb=reciprocalMask(rig.shoot(g,"15-reciprocal-next-silhouette"),back);c=main;
    auto m=compareShape(sa,a,empty),n=compareShape(sb,b,empty);
    rig.log<<"    Reflected changed pixels / direct silhouette area: "<<m.count<<'/'<<sa.ink<<", "<<n.count<<'/'<<sb.ink
        <<". Cell coverage correlation (correct / reversed in box): "<<m.correlation<<'/'<<m.reverse<<", "<<n.correlation<<'/'<<n.reverse<<'\n';
    auto shaped=[](const Silhouette& m,const Outline& o){return m.count>.28*o.ink&&m.count<2.1*o.ink&&m.correlation>.45&&m.correlation>m.reverse+.045;};
    rig.result(shaped(m,sa)&&shaped(n,sb),"Both water silhouettes resolve the actual airframe outline and its asymmetry");
    auto mirrored=[&](const Unit& u){return c.project({u.pos.x,2*Level-u.y,u.pos.z},W,H);};auto p=mirrored(first),q=mirrored(last);
    V2 prediction{q.x-p.x,q.y-p.y},observed{n.x-m.x,n.y-m.y};
    rig.log<<"    Projected / observed mirror displacement, px: ("<<prediction.x<<','<<prediction.z<<") / ("<<observed.x<<','<<observed.z<<")\n";
    rig.result(m.count&&n.count&&len(prediction-observed)<.26f*len(prediction),"Mirror follows the aircraft's measured displacement at fixed camera");
    std::vector<Part> parts;auto& player=g.players[last.owner];vehicleParts(g.world,last,g.pose(last),player.faction,teamColor(last.owner,player.team,g.players[0].team),g.presentationTime(),parts);
    need(!parts.empty(),"No native airframe assembly for blocker placement");float frontZ=last.pos.z;for(const auto& part:parts)frontZ=std::max(frontZ,part.center.z+len(part.half));
    float z=std::ceil(frontZ/Pitch)*Pitch+Pitch,top=Level+1.875f;Site barrier{{std::round(last.pos.x/Pitch)*Pitch,z},{0,1}};
    solid(g.world,barrier,-4,4,Level,top,0,.25f,Mat::Concrete);
    auto blocked=rig.shoot(g,"16-crossing-behind-quay-wall");units[0].hp=0;auto wall=rig.shoot(g,"17-quay-wall-without-aircraft");
    Diff clear,occluded;for(int y=sb.box.t;y<sb.box.b;++y)for(int x=sb.box.l;x<sb.box.r;++x){int i=x+y*W;if(!sb.bits[i])continue;
        auto ray=c.ray(x+.5f,y+.5f,W,H);auto water=ray.origin+ray.dir*((Level-ray.origin.y)/ray.dir.y);auto r=reflected(ray.dir,{0,1,0});
        float t=(z+.25f-water.z)/r.z;if(t<=.12f)continue;auto hit=water+r*t;
        if(hit.y>=top-.18f||std::abs(hit.x-barrier.front.x)>=3.8f)continue;
        clear.add(b[i],empty[i]);occluded.add(blocked[i],wall[i]);}
    describe(rig,"before wall, predicted blocked subset",clear);describe(rig,"after wall, same water subset",occluded);
    auto direct=difference(blocked,wall,{0,0,W,H/2});
    rig.result(clear.count>.16*sb.ink&&clear.fraction()>.28&&occluded.mean()<.10*clear.mean()+.2&&direct.changed>100,
               "Closer editable wall blocks actor radiance on water while direct actor remains visible");units.clear();
}
void privateFlight(Game& g,Rig& rig,const Site& edge,const Flight& f){
    yard(g,edge,false);auto& c=rig.v.camera;rig.v.shadows=false;auto& units=g.units;
    V3 unseen=edge.at(0,Level,0);Unit hidden=placed(f.last,f.b,xz(unseen));c=edge.lens(unseen,.42f,6.75f);
    need(!g.presentVisible(0,hidden,g.pose(hidden))&&g.visibleTo(0,xz(unseen)+edge.back*((hidden.y-Level)/std::tan(c.elevation))),"Hidden aircraft is not opposite observed water");
    units.assign(1,hidden);auto present=rig.shoot(g,"18-unseen-aircraft");units[0].hp=0;auto absent=rig.shoot(g,"19-unseen-aircraft-absent");
    auto d=difference(present,absent,{0,0,W,H});describe(rig,"unseen actor present minus absent, entire native image",d);rig.result(!d.highest,"Unobserved enemy has neither a direct image nor a reflection on visible water");
    // Two matched checker histories. The plate AFTER loss is the first draw, not a settled image.
    // The authoritative aircraft has crossed the real boundary while interpolation still puts
    // its displayed pose over known ground. The other replay never had an aircraft in either parity.
    V3 seen=edge.at(0,Level,3);Unit live=placed(f.last,f.b,xz(seen));Unit departed=live;departed.pos=xz(unseen);
    need(g.presentVisible(0,live,g.pose(live))&&g.visibleTo(0,g.pose(departed).pos)&&!g.presentVisible(0,departed,g.pose(departed)),"Departure does not exercise the authoritative vs displayed fog gate");
    const Camera held=edge.lens(seen,.42f,6.75f);Photo control,lit,firstHidden;
    for(bool priorActor:{false,true}){
        rig.v.sampling=0;c=held;units[0]=live;units[0].hp=priorActor?live.hp:0;rig.draw(g); // restart both replays at the same raster phase
        rig.v.sampling=-2;c.center=c.center+c.right()*.035f;rig.draw(g);c=held;
        if(priorActor)lit=rig.shoot(g,"21-checker-last-visible");else rig.draw(g);
        units[0]=departed;if(!priorActor)units[0].hp=0;
        if(priorActor)firstHidden=rig.shoot(g,"22-checker-first-hidden");else control=rig.shoot(g,"20-checker-never-present");
    }
    for(int half=0;half<2;++half){Diff formerly,residual;for(int y=half*H/2;y<(half+1)*H/2;++y)for(int x=0;x<W;++x){int i=x+y*W;
            if(peak(lit[i],control[i])<4)continue;formerly.add(lit[i],control[i]);residual.add(firstHidden[i],control[i]);}
        describe(rig,half?"first hidden checker, former reflection":"first hidden checker, former direct image",residual);
        rig.result(formerly.count>60&&residual.mean()<.45&&residual.fraction()<.012,
                   half?"Performance first hidden frame retains no recognizable previous-parity reflection":"Performance first hidden frame retains no previous direct enemy");}
    units.clear();
}
// A retained rectangular sheet, also used for the calibrated glass and inclined eave.
void stockPanel(World& w,const Site& s,V3 center,float halfW,float halfH,float halfD,float rise,float stock){
    const auto right=s.right();
    w.stampBackedPanel({{center.x,center.y,center.z,0},{halfW*right.x,0,halfW*right.z,stock},
                        {0,halfH,0,0},{halfD*s.back.x,rise,halfD*s.back.z,0}});
}
double fieldNoiseUpper(V2 lo,V2 hi);
void printPlates(Game& g,Rig& rig,const Site& s){
    auto& w=g.world;auto& c=rig.v.camera;rig.v.sampling=0;rig.v.shadows=true;
    // Obtain BOTH pressings and their folded retainers from the shipping prop
    // factories. Translate them onto the optical bench: no rescale, substituted
    // material, made-up supporting slab, or loose projected decal.
    yard(g,s,false);w.prop(Prop::BusStop,s.front+V2{-4,0},0,9);w.prop(Prop::Shop,s.front+V2{4,0},0,2);
    struct Tray {ShellShape sheet;std::vector<ShellShape> clips;float x,width,height,depth;Mat carrier;};
    auto factory=[&](StreetPrint print,Mat carrier,float x){
        auto it=std::find_if(w.shellShapes.begin(),w.shellShapes.end(),[&](const ShellShape& k){return k.streetPrint()==print;});
        need(it!=w.shellShapes.end()&&int(it->centerKind[3])==5&&Mat(int(it->axisXMat[3]))==carrier,"Missing installed thin printed carrier");
        V3 ext=it->boxExtent();Tray t{*it,{},x,2*it->axisXMat[0]*ext.x,2*it->axisYSurvey[1]*ext.y,it->axisZ[2]*ext.z,carrier};
        need(t.depth>0&&2*t.depth<Pitch&&it->axisZ[2]>Pitch*.5f,"Installed print must have sub-pitch skin and two real backing courses at this grid phase");
        for(const auto& k:w.shellShapes){
            if(k.axisXMat[3]!=float(carrier)||int(k.centerKind[3])!=5||k.centerKind[0]!=it->centerKind[0])continue;
            float dy=std::abs(k.centerKind[1]-it->centerKind[1]),dz=std::abs(k.centerKind[2]-it->centerKind[2]);
            if(std::abs(dy-.5f*t.height)<Pitch&&dz<Pitch&&k.axisXMat[0]>=it->axisXMat[0])t.clips.push_back(k);
        }
        need(t.clips.size()==2,"Installed printed tray is missing its two edge retainers");return t;
    };
    const Tray trays[]={factory(StreetPrint::Market,Mat::Steel,-.625f),factory(StreetPrint::Coffee,Mat::Wood,.875f)};
    const float height=Level+.55f;
    c=s.lens(s.at(.30f,Level,0),.45f,1.75f);const V3 incoming=c.back()*(-1.f),d=reflected(incoming,{0,1,0});
    auto water=[&](V3 p){return p-d*((p.y-Level)/d.y);};
    c.center=water(s.at(.30f,Level+1,0));
    auto face=[&](const Tray& t,V2 uv){return s.at(t.x+(uv.x-.5f)*t.width,height+(.5f-uv.z)*t.height,t.depth);};
    for(auto& t:trays)need(c.project(face(t,{.5f,1}),W,H).y<0,"Direct print intrudes into receiver-only plate");
    // Source-art landmarks, not pixels picked from a rendered difference.
    // The cup is only a few centimetres across. Trace the calm water's normal
    // wave (pbr.hlsli) at the held clock; admit the source UV only when BOTH
    // limits of the damp-film normal fall inside its interior swatch.
    // The last glyph of "Ochre Cup", including its counter and descender:
    // outward-rounded type bounds [569,83]..[620,151] in the 660x220 art.
    const V2 uv[]={{.22f,.57f},{.75f,.375f},{.135f,.54f},{.86f,.69f},{594.5f/660,117.f/220}};
    const V2 radius[]={{.060f,.042f},{.055f,.040f},{.041f,.046f},{.043f,.029f},{25.5f/660,34.f/220}};
    constexpr int marks=sizeof(uv)/sizeof(uv[0]);std::vector<int> footprints[marks];
    const V2 along=norm(V2{.83f,.55f}+g.air.wind*.13f),crosswind{along.z,-along.x};
    const float time=g.presentationTime();
    for(int j=0;j<marks;++j){const auto& t=trays[j<2?0:1];V3 mark=face(t,uv[j]);
        // Search the entire physically reachable swath; no framebuffer enters this mask.
        float travel=(mark.y-Level+.18f)/d.y,margin=.11f*travel+.04f;
        V3 dx{t.width*radius[j].x+margin,t.height*radius[j].z+margin,0};
        auto lo=c.project(water(mark-dx),W,H),hi=c.project(water(mark+dx),W,H);
        int l=std::max(0,int(std::floor(std::min(lo.x,hi.x)))),r=std::min(W,int(std::ceil(std::max(lo.x,hi.x))));
        int a=std::max(0,int(std::floor(std::min(lo.y,hi.y)))),b=std::min(H,int(std::ceil(std::max(lo.y,hi.y))));
        for(int y=a;y<b;++y)for(int x=l;x<r;++x){
            auto ray=c.ray(x+.5f,y+.5f,W,H);V3 q=ray.origin+ray.dir*((Level-ray.origin.y)/ray.dir.y);
            V2 p=xz(q),n0=p*.105f+V2{Level*.024f,Level*.024f},n1=p*.247f+V2{5,13};
            float macro=float(.68*fieldNoiseUpper(n0,n0)+.32*fieldNoiseUpper(n1,n1));
            V2 wave=along*(.038f*std::cos(dot(p,along)*7.9f-time*1.1f+macro*3.1f))
                   +crosswind*(.018f*std::cos(dot(p,crosswind)*12.2f+time*.82f));
            bool inside=true;
            for(float film:{.76f,1.f}){
                V3 rdir=reflected(ray.dir,norm(V3{film*wave.x,1,film*wave.z}));V3 launch=q+V3{0,.003f,0};
                V3 hit=launch+rdir*(dot(xz(mark-launch),s.back)/dot(xz(rdir),s.back));
                inside&=std::abs(dot(xz(hit-mark),s.right()))<radius[j].x*t.width && std::abs(hit.y-mark.y)<radius[j].z*t.height;
            }
            if(inside)footprints[j].push_back(x+y*W);
        }
        need(footprints[j].size()>=24,"Too few independently predicted water samples inside a print landmark");
    }
    auto stamp=[&](const Tray& t,ShellShape k){
        V3 pos=s.at(t.x,height,0);for(int i=0;i<3;++i){float target=i==0?pos.x:i==1?pos.y:pos.z;k.centerKind[i]+=target-t.sheet.centerKind[i];}
        w.stampBackedPanel(k,1); // same column frame as the yaw-zero installed donors
    };
    auto sheet=[&](const Tray& t,StreetPrint ink){auto k=t.sheet;k.axisXMat[3]=float(t.carrier)+float(ink)/4096.f;stamp(t,k);};
    auto witnessBoard=[&](bool cut){for(int j=0;j<marks;++j){
        const auto& t=trays[j<2?0:1];bool shaved=cut&&(j==0||j==2);
        for(float u:{-radius[j].x,radius[j].x})for(float v:{-radius[j].z,radius[j].z}){
            V3 p=face(t,uv[j]+V2{u,v}),q=water(p);auto px=c.project(q,W,H);auto primary=c.ray(px.x,px.y,W,H);
            auto receiver=w.castView(primary,CameraDepthRange,false,g.air,g.config.biome,g.presentationTime());
            need(receiver.material==Mat::Water&&receiver.normal.y>.999f&&len(receiver.point-q)<.015f&&g.visibleTo(0,xz(q)),"Print primary missed observed water");
            Ray bounce{q+d*.002f,d};auto raw=w.cast(bounce,10),h=w.castView(bounce,10,false,g.air,g.config.biome,g.presentationTime());
            // The geometric front is flat, but a cut's actual reconstructed
            // normal can round toward the missing neighbour at the raw rim.
            need(raw.hit&&raw.material==t.carrier&&dot(xz(raw.normal),s.back)>.99f&&h.hit&&h.material==t.carrier&&
                 dot(xz(h.normal),s.back)>(shaved?0.f:.98f)&&g.visibleTo(0,xz(h.point)),
                 "Secondary ray missed the installed carrier or its exposed substrate");
            float rawDepth=dot(xz(raw.point)-s.front,s.back),skinDepth=dot(xz(h.point)-s.front,s.back);
            if(shaved)need(std::abs(rawDepth)<.001f&&skinDepth<t.depth-.0005f&&dot(xz(raw.cellCenter)-s.front,s.back)<0,
                           "Shave did not expose the rear control instead of the original ink plane");
            else need(std::abs(rawDepth-Pitch)<.001f&&len(h.point-p)<.003f,"Intact ray missed the inset finish behind the front collision course");
        }
    }};
    auto mount=[&](StreetPrint transit,bool coffee){yard(g,s,false);
        for(const auto& t:trays)for(const auto& k:t.clips)stamp(t,k);
        sheet(trays[0],transit);sheet(trays[1],coffee?StreetPrint::Coffee:StreetPrint::None);witnessBoard(false);
    };
    auto shave=[&](){for(const auto& t:trays)solid(w,s,t.x-.5f*t.width-Pitch,t.x,height-.5f*t.height-Pitch,
        height+.5f*t.height+Pitch,0,Pitch,Mat::Air);witnessBoard(true);};
    auto compare=[&](const Photo& a,const Photo& b,int j){Diff result;for(int p:footprints[j])result.add(a[p],b[p]);return result;};
    rig.log<<"  Two unscaled production trays remounted at original gauge over water: shelter (seed 9) Steel and cafe (seed 2) Wood.\n";
    for(const auto& t:trays){V3 p=face(t,{.5f,.5f});rig.log<<"    "<<(t.carrier==Mat::Steel?"Steel":"Wood")<<" +Z front XYZ "
        <<p.x<<','<<p.y<<','<<p.z<<" size "<<t.width<<'x'<<t.height<<" skin thickness "<<2*t.depth<<'\n';}
    mount(StreetPrint::None,false);auto plain=rig.shoot(g,"23-print-bare-steel-and-wood");
    shave();auto cutPlain=rig.shoot(g,"27-print-plain-shaved-control");
    mount(StreetPrint::Market,true);auto market=rig.shoot(g,"24-print-market");
    sheet(trays[0],StreetPrint::None);auto coverMarket=rig.shoot(g,"24b-print-market-plain-steel-overlay");
    mount(StreetPrint::Ferry,true);auto ferry=rig.shoot(g,"25-print-ferry");
    sheet(trays[0],StreetPrint::None);auto coverFerry=rig.shoot(g,"25b-print-ferry-plain-steel-overlay");
    mount(StreetPrint::Ferry,true);shave();auto cut=rig.shoot(g,"26-print-ferry-shaved");
    auto tomato=compare(market,ferry,0),sun=compare(market,ferry,1),marketInk=compare(market,plain,0),ferryInk=compare(ferry,plain,1);
    describe(rig,"Steel Market minus Ferry at tomato/harbour",tomato);describe(rig,"Steel Market minus Ferry at ochre/sun",sun);
    auto visible=[](const Diff& v){return v.mean()>2&&v.fraction()>.35;};
    rig.result(visible(marketInk)&&visible(ferryInk)&&visible(tomato)&&tomato.warmth()>2&&tomato.red>tomato.count&&sun.red<-.45*sun.count,
               "Steel shelter resolves the two front-print landmarks: red fruit and the brighter Ferry sun");
    auto cup=compare(ferry,plain,2),plum=compare(ferry,plain,3),title=compare(ferry,plain,4);
    describe(rig,"Wood Coffee minus bare joinery at porcelain cup",cup);describe(rig,"Wood Coffee minus bare joinery at plum enamel",plum);
    describe(rig,"Wood Coffee minus bare joinery across cream title's final p",title);
    // Plum and plain timber can return nearly the same radiance. Require
    // both light landmarks to stand out against that measured field, not the
    // dark field itself to stand out against a similarly dark bare carrier.
    double fieldRed=plum.red/plum.count;
    rig.result(visible(cup)&&visible(title)&&cup.red/cup.count>fieldRed+2&&title.red/title.count>fieldRed+2&&
               !compare(market,ferry,2).highest&&!compare(market,ferry,3).highest&&!compare(market,ferry,4).highest,
               "Wood cafe reflects the light cup and cream lettering against plum; changing the shelter edition leaves all three unchanged");
    for(int j:{0,2}){int uncut=j?4:1;auto removed=compare(ferry,cut,j),exposed=compare(cut,cutPlain,j),kept=compare(cut,cutPlain,uncut);
        describe(rig,j?"Wood shaved cup, before minus after":"Steel shaved harbour, before minus after",removed);
        describe(rig,"fresh core vs matched shaved plain core",exposed);
        describe(rig,j?"retained cream title vs matched shaved plain wood":"uncut sun vs matched shaved plain steel",kept);
        bool retained=visible(kept);
        if(j){auto still=compare(cut,ferry,uncut),stillPlum=compare(cut,ferry,3);
            describe(rig,"retained plum vs matched shaved plain wood",compare(cut,cutPlain,3));describe(rig,"retained cream title before/after shaving the cup",still);
            retained&=!still.highest&&!stillPlum.highest;}
        rig.result(visible(removed)&&!exposed.highest&&retained,j?"Shaved wood loses its cup; retained lettering still contrasts with bare wood and both it and the plum field are unchanged":"Shaved steel has no inherited harbour; retained sun survives");}
    auto hiddenFruit=compare(coverMarket,coverFerry,0),hiddenSun=compare(coverMarket,coverFerry,1),blocked=compare(ferry,coverFerry,1);
    describe(rig,"two older editions beneath same newer bare steel, fruit",hiddenFruit);describe(rig,"beneath same cover, sun",hiddenSun);
    describe(rig,"Ferry sun before minus after fitting bare overlay",blocked);
    rig.result(!hiddenFruit.highest&&!hiddenSun.highest&&visible(blocked)&&!compare(coverFerry,ferry,2).highest&&!compare(coverFerry,ferry,3).highest&&!compare(coverFerry,ferry,4).highest,
               "Newer coplanar plain steel wins over either printed sheet without erasing any neighbouring cafe ink");
}

// Upper bound, not a reference image: the calm pane's roughness is driven by
// two smooth value-noise fields (terrain.hlsl / glassBacking). On each lattice
// square the eased weights are monotone; a clipped rectangle attains its limits
// at its corners. Allow floating-point contraction in the scene.hlsli hash;
// if its final frac could wrap, take the entire [0,1] range for that corner.
double fieldNoiseUpper(V2 lo,V2 hi){
    auto corner=[](int i,int j){
        auto frac=[](float v){return double(v-std::floor(v));};
        double x=frac(i*.1031f),y=frac(j*.1030f),z=frac(i*.0973f);
        double a=x*(y+33.33f)+y*(z+33.33f)+z*(x+33.33f),v=(x+y+2*a)*(z+a);
        // Positive dot/products (no cancellation); 32 float epsilons enclose
        // the sum/product error including both occurrences of the dot.
        double e=32*std::numeric_limits<float>::epsilon()*(1+v);
        return std::floor(v-e)!=std::floor(v+e)?1.:v+e-std::floor(v+e);
    };
    auto weight=[](double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);};
    double upper=0;
    for(int z=int(std::floor(lo.z));z<=int(std::floor(hi.z));++z)for(int x=int(std::floor(lo.x));x<=int(std::floor(hi.x));++x){
        double a=corner(x,z),b=corner(x+1,z),c=corner(x,z+1),d=corner(x+1,z+1);
        for(double u:{weight(lo.x-x),weight(hi.x-x)})for(double v:{weight(lo.z-z),weight(hi.z-z)})
            upper=std::max(upper,(1-v)*((1-u)*a+u*b)+v*((1-u)*c+u*d));
    }
    return upper;
}
void eavePlates(Game& g,Rig& rig,const Site& s,const Flight& f){
    yard(g,s,false);auto& w=g.world;auto& c=rig.v.camera;auto& units=g.units;
    rig.v.sampling=0;rig.v.shadows=false; // only the posed layer, not shadows, may change in a presence pair
    const float glass=Level+Pitch;
    stockPanel(w,s,s.at(0,Level+.5f*Pitch,5),3,.5f*Pitch,5,0,float(Mat::Glass));
    Unit u=placed(f.last,f.b,xz(s.at(0,glass,1)));u.y+=3*Pitch;u.previous.y=u.y;
    need(g.presentVisible(0,u,g.pose(u)),"Eave witness aircraft is not observed");
    std::vector<Part> parts;const auto& owner=g.players[u.owner];
    vehicleParts(w,u,g.pose(u),owner.faction,teamColor(u.owner,owner.team,g.players[0].team),g.presentationTime(),parts);
    need(!parts.empty(),"No posed geometry for the eave witness");
    float nearB=0,volume=-1;V3 body{};
    for(const auto& p:parts){
        nearB=std::max(nearB,dot(xz(p.center)-s.front,s.back)+len(p.half));
        float size=p.half.x*p.half.y*p.half.z;if(size>volume){volume=size;body=p.center;}
    }
    c=s.lens(s.at(0,glass,0),.40f,2.8f);V3 dir=reflected(c.back()*(-1.f),{0,1,0});
    c.center=body-dir*((body.y-glass)/dir.y);
    // The entire inclined eave is nearer than the assembly's bounding spheres.
    // Its front upper corner overhangs the last Y and Z voxel boundaries by
    // less than half a control. The band it covers is measured below, not assumed.
    const float overhang=.375f*Pitch,bGrid=std::ceil(nearB/Pitch)*Pitch+5*Pitch;
    const float lipB=bGrid+overhang,k=std::tan(c.elevation);
    const float lipY=std::round((body.y+(dot(xz(body)-s.front,s.back)-lipB)*k)/Pitch)*Pitch+overhang;
    const float halfW=2.f,halfD=2*Pitch,halfH=Pitch,rise=.75f*Pitch;
    need(lipY-2*(halfH+rise)>glass&&g.visibleTo(0,xz(c.center))&&len(body-c.center)<10,
         "The supported eave or aircraft lies outside the usable near-mirror volume");
    units.assign(1,u);units[0].hp=0;auto bare=rig.shoot(g,"28-eave-open-glass-empty");
    units[0]=u;auto flying=rig.shoot(g,"29-eave-open-glass-aircraft");
    stockPanel(w,s,s.at(0,lipY-halfH-rise,lipB-halfD),halfW,halfH,halfD,rise,float(Mat::RoofSheet));
    for(int end:{-1,1}){float x=end*(halfW-Pitch);solid(w,s,x-Pitch,x+Pitch,glass,lipY-halfH-rise,bGrid-2*Pitch,bGrid-Pitch,Mat::Wood);}
    auto covered=rig.shoot(g,"30-eave-installed-aircraft");units[0].hp=0;auto empty=rig.shoot(g,"31-eave-installed-empty");
    auto virtualLip=[&](float x,float y){return s.at(x,2*glass-y,lipB);};
    Rect band=bounds(c,virtualLip(-halfW+4*Pitch,lipY-Pitch),virtualLip(halfW-4*Pitch,lipY+1.5f*Pitch));
    // The raw and authored witnesses are independent CPU ray queries. The
    // center ray alone cannot classify a finite-footprint mirror at a lip.
    auto kind=[&](float px,float py){
        auto ray=c.ray(px,py,W,H);V3 q=ray.origin+ray.dir*((glass-ray.origin.y)/ray.dir.y);
        if(dot(xz(q)-s.front,s.back)<=lipB||!g.visibleTo(0,xz(q)))return 0;
        auto pane=w.castView({q-ray.dir*Pitch,ray.dir},2*Pitch,false,g.air,g.config.biome,g.presentationTime());
        if(pane.material!=Mat::Glass||pane.normal.y<.999f||len(pane.point-q)>.01f)return 0;
        V3 r=reflected(ray.dir,pane.normal);Ray bounce{pane.point+r*.003f,r};
        if(w.cast(bounce,10).hit)return 0;
        auto h=w.castView(bounce,10,false,g.air,g.config.biome,g.presentationTime());
        if(!h.hit)return 1; // completely open beside the same authored lip
        return h.material==Mat::RoofSheet&&g.visibleTo(0,xz(h.point))?2:0;
    };
    const V3 across=c.right(),up=norm(cross(across,dir));
    const float pixel=c.span/H,pad=std::min(6.f,.22f*c.span+.45f);
    // The short native study is below the mirrored target's cap; include its
    // actual padded texel pitch, not the unpadded native display pixel.
    const float texY=(c.span+2*pad)/H,texX=(c.span*W/H+2*pad)/W;
    const float tol=16*std::numeric_limits<float>::epsilon()*CameraRayRoof;
    auto onPane=[&](float x,float y){auto r=c.ray(x,y,W,H);return r.origin+r.dir*((glass-r.origin.y)/r.dir.y);};
    V2 lo=xz(onPane(band.l-2.f,band.t-2.f))-V2{tol,tol},hi=xz(onPane(band.r+2.f,band.b+2.f))+V2{tol,tol};
    V2 a{glass*.024f,glass*.024f},b{5,13};
    const double macro=.68*fieldNoiseUpper(lo*.105f+a,hi*.105f+a)+.32*fieldNoiseUpper(lo*.247f+b,hi*.247f+b);
    const float rough=float(.074+.086*macro)+tol;
    const float sine=dir.y,cosine=-dot(xz(dir),s.back),grain=.013f*.5f; // calm glass bump is across the lip
    const float steer=2*sine*cosine*grain*grain; // |dot(reflected direction,up)|, second-order, not a vertical ripple
    constexpr int stride=2;enum {Clear,Core,Edge};int eligible[3]{},partial=0;Diff before[3],after[3];
    float coreGap=10,voxelGap=10;int coreFirst=H,coreLast=0,edgeFirst=H,edgeLast=0;
    for(int y=band.t;y<band.b;++y){
        bool closed=true,open=true,hasSkin=false,hasAir=false;float faceGap=10,rawGap=10;
        // Native resolve may use either neighboring row. Every sheet/control
        // is continuous across X in this strip, including the support below.
        for(int dy:{-1,0,1}){
            V3 o=onPane(W*.5f,y+.5f+dy)+V3{0,.003f,0};float j0=dot(o-c.center,up),start=.5f*H-j0/texY;
            float minDepth=10,maxDepth=0;for(const auto& p:parts){float z=dot(p.center-o,dir),r=len(p.half);minDepth=std::min(minDepth,z-r);maxDepth=std::max(maxDepth,z+r);}
            minDepth-=tol;maxDepth+=tol;need(minDepth>0&&maxDepth<10,"Posed lens-depth bounds leave the calibrated ten-unit segment");
            float tmax=std::max(1.f,maxDepth/(1-2*sine*sine*grain*grain));
            float span=std::clamp(rough*rough*tmax*.32f/texY,1.f,8.f),shift=(steer*tmax+tol)/texY;
            float yl=start-shift,yh=start+shift;int first=H,last=-1;
            // Collect EVERY possible tap row, without consulting the GPU atlas
            // depth or weights. Between half-texel crossings its pre-floor
            // coordinate is bilinear in reprojected ordinate and filter span.
            for(int k=int(std::floor(yl-.5f));k<=int(std::floor(yh-.5f));++k)
                for(float q:{std::max(yl,k+.5f),std::min(yh,k+1.5f)})for(float width:{1.f,span})for(int side:{0,1}){
                    float tap=q+(side-(q-.5f-k))*width;
                    first=std::min(first,int(std::floor(tap-.001f)));last=std::max(last,int(std::floor(tap+.001f)));}
            float xSupport=pixel+2*sine*grain*tmax+std::max(texX,rough*rough*tmax*.32f)+.5f*texX+tol;
            need(xSupport<2*Pitch,"Full filter footprint reaches an end post");
            // In the vertical plane these extrema enclose every possible tap
            // direction (uncertain tap center AND aircraft depth). All rays rise
            // while the eave recedes downhill; a front hit cannot skip through.
            for(int row:{first,last})for(float depth:{minDepth,maxDepth}){
                V3 r=norm(dir*depth+up*((.5f*H-row-.5f)*texY-j0));Ray test{o,r};
                float travelB=-dot(xz(r),s.back),originB=dot(xz(o)-s.front,s.back);
                float atLip=o.y+(originB-lipB)*r.y/travelB,atGrid=o.y+(originB-bGrid)*r.y/travelB;
                auto voxel=w.cast(test,10),skin=w.castView(test,10,false,g.air,g.config.biome,g.presentationTime());
                bool onlySkin=!voxel.hit&&skin.material==Mat::RoofSheet,air=!voxel.hit&&!skin.hit;
                hasSkin|=onlySkin;hasAir|=air;faceGap=std::min(faceGap,lipY-atLip);rawGap=std::min(rawGap,atGrid-(lipY-overhang));
                closed&=onlySkin&&atLip>lipY-2*halfH+tol&&atLip<lipY-tol&&atGrid>lipY-overhang+tol;
                open&=air&&atLip>lipY+tol;
            }
        }
        int j=closed?Core:open?Clear:Edge;if(j==Edge&&!(hasSkin&&hasAir))continue;
        if(closed){coreGap=std::min(coreGap,faceGap);voxelGap=std::min(voxelGap,rawGap);coreFirst=std::min(coreFirst,y);coreLast=y;}
        for(int x=band.l;x<band.r;x+=stride){
            if(kind(x+.5f,y+.5f)!=(j==Clear?1:2))continue; // edge evidence on the nominally obstructed side only
            ++eligible[j];int i=x+y*W,signal=peak(flying[i],bare[i]);if(signal<3)continue;
            before[j].add(flying[i],bare[i]);after[j].add(covered[i],empty[i]);
            if(j==Edge){edgeFirst=std::min(edgeFirst,y);edgeLast=y;int residual=peak(covered[i],empty[i]);partial+=residual>0&&residual<signal;}
        }
    }
    auto lip=s.at(0,lipY,lipB);rig.log<<"  Inclined sheet front lip XYZ "<<lip.x<<','<<lip.y<<','<<lip.z
        <<"; display/atlas Y pitch "<<pixel<<'/'<<texY<<", bounded glass roughness "<<rough
        <<". Full-footprint raw-clear core rows "<<coreFirst<<".."<<coreLast<<", minimum vertical clearance below retained lip / above raw controls "
        <<coreGap<<'/'<<voxelGap<<"; nominally covered filter-edge rows "<<edgeFirst<<".."<<edgeLast<<".\n"
        <<"    Admitted raw-clear samples (core/edge/open) "<<eligible[Core]<<'/'<<eligible[Edge]<<'/'<<eligible[Clear]
        <<"; partially attenuated edge samples "<<partial<<'/'<<before[Edge].count<<".\n";
    describe(rig,"authored-only full footprint before eave",before[Core]);describe(rig,"same full footprint after eave",after[Core]);
    describe(rig,"edge footprint before eave",before[Edge]);describe(rig,"edge footprint after eave (not interior leakage)",after[Edge]);
    describe(rig,"adjacent fully open rays before eave",before[Clear]);describe(rig,"adjacent fully open rays after eave",after[Clear]);
    const float controlHeight=Pitch*H/c.span,minimum=.5f*controlHeight*controlHeight/stride;
    rig.result(before[Core].count>=minimum&&!after[Core].highest,"Every fully covered aircraft witness is bit-identical to bare glass where all raw rays miss");
    rig.result(before[Edge].count>=minimum&&after[Edge].mean()<.80*before[Edge].mean(),"A nominally covered finite filter straddling the lip attenuates the aircraft; its residual is reported separately");
    rig.result(before[Clear].count>=minimum&&after[Clear].fraction()>.65&&after[Clear].mean()>.45*before[Clear].mean(),"Adjacent fully open glass retains the reflected aircraft");
    units.clear();
}
#include "specular_receivers.inl"
} // namespace

bool specularStudy(const std::filesystem::path& output,std::ostream& out){
    Rig rig(output,out);Game g;auto flight=deployment(g);auto bay=publicSite(g),edge=intelEdge(g);
    out<<std::fixed<<std::setprecision(3)<<"  Teams 1v1 deployment intel, seed "<<g.config.seed<<", clear City 14:00 start; held simulation t="<<g.presentationTime()
       <<". Unobserved cell center XZ="<<edge.front.x<<','<<edge.front.z<<", toward observed cells="<<edge.back.x<<','<<edge.back.z<<". All photographs are unmodified battle backbuffers; no HUD or overlay.\n";
    staticPlates(g,rig,bay);flightPlates(g,rig,bay,flight);
    rig.v.shadows=true;privateWall(g,rig,edge,true);privateWall(g,rig,{edge.front+edge.back*3,edge.back*(-1.f)},false);
    privateFlight(g,rig,edge,flight);printPlates(g,rig,bay);eavePlates(g,rig,bay,flight);
    // Repeat the full-footprint occlusion witnesses in the separate
    // native program: checking only the reference path missed a local
    // signature that silently wrote depth as a second color output.
    const auto reference=rig.dir;
    rig.dir/="native-high";fs::create_directories(rig.dir);rig.v.nativeLighting=1;
    eavePlates(g,rig,bay,flight);roadReceiverPlates(g,rig,bay);coatReceiverPlates(g,rig,bay,flight);
    rig.dir=reference;rig.v.nativeLighting=2;
    roadReceiverPlates(g,rig,bay);coatReceiverPlates(g,rig,bay,flight);return rig.passed;
}
} // namespace fgcheck
