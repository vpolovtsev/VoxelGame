#include "app.hpp"
#include "solar.hpp"
#include <fstream>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
constexpr int W=480,H=320;
struct Window {
    HWND handle=CreateWindowExW(0,L"STATIC",L"Fieldglass lighting capture",WS_OVERLAPPEDWINDOW,
                                0,0,W,H,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Window(){if(handle)DestroyWindow(handle);}
};
void expect(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Photo {
    std::vector<uint32_t> pixels;
    V3 mean(int x0,int y0,int x1,int y1)const {
        uint64_t r=0,g=0,b=0;
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            const auto rgb=pixels[size_t(y)*W+x];r+=(rgb>>16)&255;g+=(rgb>>8)&255;b+=rgb&255;
        }
        const float count=float((x1-x0)*(y1-y0));return {float(r)/count,float(g)/count,float(b)/count};
    }
    V3 middle()const{return mean(W/5,H/5,4*W/5,4*H/5);}
    float patch(const Camera& camera,V3 p)const {
        const Pixel q=camera.project(p,W,H);int x=int(q.x),y=int(q.y);
        expect(x>=5&&x<W-5&&y>=5&&y<H-5,"Shadow witness outside photograph");
        return dot(mean(x-5,y-5,x+6,y+6),V3{.213f,.715f,.072f});
    }
};
struct Capture {
    Window window;Renderer renderer;View v;std::filesystem::path dir;
    explicit Capture(const std::filesystem::path& output):dir(output/"solar"){
        std::filesystem::create_directories(dir);std::string error;
        expect(window.handle!=nullptr,"Cannot create solar check window");
        if(!renderer.init(window.handle,W,H,error))throw std::runtime_error(error);
        v.width=W;v.height=H;v.shadows=true;v.screen=Screen::Battle;v.sampling=-1;
    }
    Photo shoot(Game& g,const char* name,float wall=0){
        auto path=dir/name;renderer.draw(g,v,wall);
        expect(renderer.capture(path.wstring()),"Solar backbuffer capture failed");renderer.present(false);g.world.acknowledge();g.world.effects.clear();
        std::ifstream file(path,std::ios::binary);BITMAPFILEHEADER header{};BITMAPINFOHEADER info{};
        file.read(reinterpret_cast<char*>(&header),sizeof(header));file.read(reinterpret_cast<char*>(&info),sizeof(info));
        expect(header.bfType==0x4d42&&info.biWidth==W&&info.biHeight==-H&&info.biBitCount==32,"Unexpected solar capture format");
        Photo p;p.pixels.resize(size_t(W)*H);file.seekg(header.bfOffBits);
        expect(bool(file.read(reinterpret_cast<char*>(p.pixels.data()),W*H*4)),"Truncated solar pixels");return p;
    }
};
}

bool solar(const std::filesystem::path& output,std::ostream& out){
    using namespace vf;
    Capture rig(output);auto& v=rig.v;Game g;Config c;c.climate=Climate::Clear;c.startHour=14;
    g.start(c);g.step(SimulationStep);g.air.wind={};
    const float tickZero=g.time;
    // Restore only the saved simulation clock. The actors and weather remain in
    // the same encounter; no wall sleeps or thousands of unrelated AI ticks.
    auto seconds=[&](float t){g.time=tickZero+t;};
    auto shoot=[&](const char* name){return rig.shoot(g,name);};
    const V2 home=g.map.starts.front();v.camera.center={home.x,g.world.ground(home)+.7f,home.z};v.camera.span=20;
    const auto day=shoot("01-day.bmp").middle();
    seconds(SolarDaySeconds*3.75f/24);const auto dusk=shoot("02-dusk.bmp").middle();
    seconds(SolarDaySeconds*10/24);v.screen=Screen::Pause;const auto night=shoot("03-night.bmp");
    v.realTime+=121.f;const auto pause=rig.shoot(g,"04-night-held.bmp",121.f);
    size_t unstable=0;for(size_t i=0;i<night.pixels.size();++i)unstable+=night.pixels[i]!=pause.pixels[i];
    // A small tolerance for coplanar blades in unordered compute append order.
    expect(unstable<night.pixels.size()/1000,"Wall time advanced the held night image");
    const V3 tube=night.middle();expect(tube.y>tube.x+15&&tube.y>tube.z+8&&tube.y>38,"Full night did not produce readable phosphor gain");
    expect(dot(day-dusk,V3{.213f,.715f,.072f})>7,"Dusk did not visibly reduce daylight on the deployed field");
    v.screen=Screen::Battle;seconds(SolarDaySeconds*16.5f/24);shoot("05-dawn.bmp");
    seconds(SolarDaySeconds);const auto back=shoot("06-day-return.bmp").middle();
    expect(len(back-day)<9,"Returning daylight retained the night response");
    out<<"  "<<rig.renderer.adapter()<<"; "<<rig.dir<<". Midfield RGB, day: "<<day.x<<','<<day.y<<','<<day.z
       <<"; dusk: "<<dusk.x<<','<<dusk.y<<','<<dusk.z<<"; night: "<<tube.x<<','<<tube.y<<','<<tube.z<<"; changed pixels while held="<<unstable<<'\n';

    // Retain the actual intel texture and map size, but isolate the physical
    // receiver on flat, textured concrete. Find a visible -> unseen boundary.
    const int n=g.world.size;int edge=0,row=0;
    for(int z=3;!edge&&z+6<n;z+=3)for(int x=6;x+6<n;x+=3){
        if(g.visibleTo(0,{x-.5f,z+1.5f})&&!g.visibleTo(0,{x+.5f,z+1.5f})){edge=x;row=z;break;}
    }
    expect(edge!=0,"No east-facing intel boundary for the hidden bounce sender");
    g.units.clear();g.buildings.clear();g.sectors.clear();g.shots.clear();g.grenades.clear();g.map={};g.orbit={};
    g.world.reset(n);g.world.fillTerrain(std::vector<Tile>(size_t(n)*n,{2,Mat::Concrete}));
    // Keep the GPU ray domain identical across edits so the fog witness
    // measures scene leakage rather than top-bound numerical roundoff.
    g.world.set(2,36,2,Mat::Brick);g.world.freezeSurvey();
    const float wallX=edge+Pitch,wallZ=row+1.5f;
    auto wall=[&](Mat m){for(int z=row*8;z<(row+3)*8;++z)for(int x=edge*8+1;x<edge*8+5;++x)
        for(int y=16;y<36;++y)g.world.set(x,y,z,m);};
    seconds(0);g.config.startHour=0;v.sampling=-1;v.camera.yaw=0;v.camera.elevation=.5f*Pi;
    v.camera.span=6;v.camera.center={wallX,2,wallZ};
    shoot("07-intel-warm.bmp");seconds(.04f);
    auto unseen=shoot("07-night-intel-before.bmp");wall(Mat::MarkRed);++g.visionRevision; // same observer bits
    expect(unseen.pixels==shoot("08-night-intel-hidden-wall.bmp").pixels,"Unseen structural edit or unchanged intel revision affected reconstructed terrain");
    v.screen=Screen::Pause;
    expect(unseen.pixels==rig.shoot(g,"08-night-paused-history.bmp",1).pixels,"Pausing changed a valid battlefield reconstruction");
    v.screen=Screen::Battle;

    // Same parity at onset. Inside the sphere the correct output is purely
    // current, while outside it the previously verified checker samples stay.
    WorldFx flash;flash.kind=FxKind::Flash;flash.pos={edge-1.3f,3,wallZ};flash.strength=1;flash.seed=872;flash.born=0;
    g.world.effects.push_back(flash);auto bright=shoot("08-flash-onset.bmp");
    auto spatial=[&](const char* name){
        v.shadows=false;rig.renderer.draw(g,v,0);rig.renderer.present(false);
        v.shadows=true;return shoot(name);
    };
    auto brightReference=spatial("08-flash-onset-spatial.bmp");
    auto difference=[&](const Photo& a,const Photo& b,V3 at,int half){
        Pixel q=v.camera.project(at,W,H);size_t pixels=0;
        for(int y=int(q.y)-half;y<=int(q.y)+half;++y)for(int x=int(q.x)-half;x<=int(q.x)+half;++x)
            pixels+=a.pixels[x+W*y]!=b.pixels[x+W*y];
        return pixels;
    };
    const V3 nearLamp{edge-2.f,2,wallZ+.62f},farLamp{edge+3.2f,2,wallZ};
    expect(bright.patch(v.camera,nearLamp)>unseen.patch(v.camera,nearLamp)+5 &&
           !difference(bright,brightReference,nearLamp,6) && !difference(bright,unseen,farLamp,8),
           "Flash onset left stale checker samples near the lamp or reset a remote receiver");
    // On hardware Balanced actually has a second parity: ensure the far
    // comparison wasn't accidentally a globally spatial reconstruction.
    if(rig.renderer.worldExtent().first<W)
        expect(difference(bright,brightReference,farLamp,8)>0,"Transient lighting discarded healthy history outside its footprint");
    seconds(.15f);auto after=shoot("08-flash-expired.bmp"),afterReference=spatial("08-flash-expired-spatial.bmp");
    expect(!difference(after,afterReference,nearLamp,6)&&bright.patch(v.camera,nearLamp)>after.patch(v.camera,nearLamp)+5,
           "Expired lamp remained baked into the opposite checker parity");
    v.sampling=0;

    // The same geometry in the public preview. The west and east floor patches
    // trade a direct shadow when the key crosses the roof. Compare each against
    // its own no-ray photograph; the concrete albedo need not be uniform.
    v.screen=Screen::Setup;v.realTime=0;
    const V3 west={wallX-.80f,2,wallZ},east={wallX+1.30f,2,wallZ};
    auto shadowPair=[&](float hour,const char* onName,const char* offName){
        g.config.startHour=hour;v.shadows=true;auto on=shoot(onName);
        v.shadows=false;auto off=shoot(offName);v.shadows=true;
        return V2{off.patch(v.camera,west)-on.patch(v.camera,west),off.patch(v.camera,east)-on.patch(v.camera,east)};
    };
    auto am=shadowPair(9,"09-occluder-morning.bmp","09-morning-no-rays.bmp");
    auto pm=shadowPair(15,"10-occluder-afternoon.bmp","10-afternoon-no-rays.bmp");
    expect(am.x>am.z+7&&pm.z>pm.x+7,"Traced occluder did not cast on opposite floor patches over the day");

    // Tight overhead lens: the colored wall is BEYOND the right edge of every
    // pixel, its geometry unchanged between photographs. A screen-space blur,
    // global time-of-day tint, AO-only ray or shadow map cannot pass this pair.
    v.camera.center={wallX-.94f,2,wallZ};v.camera.span=1.05f;
    auto red=shoot("11-offscreen-red-bounce.bmp").middle();wall(Mat::MarkBlue);
    auto blue=shoot("12-offscreen-blue-bounce.bmp").middle();
    expect(red.x>blue.x+.7f&&blue.z>red.z+.7f,"Changing the offscreen sender pigment did not recolor the visible receiver");
    v.camera.center.x-=4.f;auto farBlue=shoot("13-beyond-bounce-blue.bmp");wall(Mat::MarkRed);
    expect(farBlue.pixels==shoot("14-beyond-bounce-red.bmp").pixels,"Sender pigment changed a receiver outside local transport reach");
    g.setClimate(Climate::Rain);auto storm=shoot("15-overcast-hardstand.bmp").middle();
    expect(len(storm-farBlue.middle())>3,"Rain and overcast did not change captured light on the same receiver");
    out<<"  Occlusion (west/east, display luma codes): morning="<<am.x<<'/'<<am.z<<", afternoon="<<pm.x<<'/'<<pm.z
       <<". Offscreen pigment transfer delta (red,blue codes)="<<red.x-blue.x<<','<<blue.z-red.z<<". Far and hidden receiver controls unchanged.\n";
    // Finish a friendly recon ascent on a fixed tick. The preceding fog test
    // deliberately used only the deployment patrol's sight; it need not cover
    // both ends of a hundred-unit shadow. Never write the intel texture here.
    wall(Mat::Air);g.setClimate(Climate::Clear);g.air.wind={};
    const V2 pad={n-12.f,.5f*n};g.map.launchPad=pad;g.map.satelliteWorks=pad+V2{0,12};
    auto& orbit=g.orbit;
    auto ascent=[&](SatKind payload,float elapsed){
        orbit.owner=0;orbit.phase=LaunchPhase::Ascent;orbit.payload=payload;
        orbit.previousCargo=orbit.cargo=pad;orbit.duration=5;orbit.elapsed=elapsed;
    };
    ascent(SatKind::Recon,5.f-.5f*SimulationStep);g.step(SimulationStep);
    expect(orbit.phase==LaunchPhase::Idle&&orbit.recon[g.players.front().team],"Recon ascent did not deploy before the shadow capture");

    // At 07:00 the light points east. Place the camera DOWN-sun of the pad:
    // intersect the ray from the interpolated mid-hull with the actual slab.
    constexpr float flight=.70f,shipMiddle=.91f+2.14f+flight*flight*(38+10*flight);
    g.config.startHour=7;v.screen=Screen::Battle;v.camera.span=4;
    const float t=g.presentationTime(),slab=g.world.height(pad);
    const V3 sun=solarAt(t,g.config.startHour).direction;
    const V2 floor=pad-xz(sun)*((g.world.ground(pad)+shipMiddle-slab)/sun.y);
    expect(floor.x>4&&floor.x<n-4&&floor.z>4&&floor.z<n-4&&
           g.visibleTo(0,floor)&&g.visibleTo(0,pad),"Recon does not cover the in-bounds shadow pair");
    v.camera.center={floor.x,slab,floor.z};
    const Pixel shipPixel=v.camera.project({pad.x,g.world.ground(pad)+shipMiddle,pad.z},W,H);
    expect(shipPixel.x>W+3*H/v.camera.span,"Ascent stack overlaps the receiver's color viewport");
    const auto emptyPad=shoot("16-offscreen-launch-before.bmp");
    ascent(SatKind::Comms,5.f*flight+std::clamp(g.time-t,0.f,SimulationStep));
    const auto flightShade=shoot("17-offscreen-launch-shadow.bmp");
    size_t darkened=0;for(size_t i=0;i<flightShade.pixels.size();++i){
        int before=int((emptyPad.pixels[i]>>8)&255),after=int((flightShade.pixels[i]>>8)&255);
        darkened+=before-after>3;
    }
    out<<"  Observed ascent shadow: pad=("<<pad.x<<','<<pad.z<<"), floor=("<<floor.x<<','<<floor.z
       <<"), separation="<<len(pad-floor)<<" world units, darkened pixels="<<darkened<<'\n';
    expect(darkened>100,"The offscreen ascent stack stopped casting onto its observed receiver");
    return true;
}
}
