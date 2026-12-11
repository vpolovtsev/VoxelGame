#include "native_driver.hpp"
#include <fstream>
#include <ostream>

namespace fgcheck {
namespace {
float patch(const fs::path& file,Pixel at) {
    std::ifstream in(file,std::ios::binary);BITMAPFILEHEADER fp{};BITMAPINFOHEADER info{};
    in.read(reinterpret_cast<char*>(&fp),sizeof(fp));in.read(reinterpret_cast<char*>(&info),sizeof(info));
    int x=int(at.x),y=int(at.y);require(in && fp.bfType==0x4d42 && info.biBitCount==32 && info.biHeight<0 && x>=6 && x+6<info.biWidth && y>=6 && y+6<-info.biHeight,"Light probe outside captured field");
    unsigned long long sum=0;std::array<uint8_t,11*4> row{};
    for(int j=-5;j<=5;++j){in.seekg(std::streamoff(fp.bfOffBits)+4LL*((y+j)*info.biWidth+x-5));
        in.read(reinterpret_cast<char*>(row.data()),row.size());for(unsigned i=0;i<row.size();i+=4)sum+=54*row[i+2]+183*row[i+1]+19*row[i];}
    require(bool(in),"Incomplete frame for light probe");return float(sum)/(121*256);
}
}
bool localFlash(const fs::path& output,std::ostream& out) {
    const auto dir=output/"flash-spill";fs::create_directories(dir);
    struct Window{HWND h;~Window(){if(h)DestroyWindow(h);}}win{CreateWindowExW(0,L"STATIC",L"Fieldglass light transport",WS_OVERLAPPEDWINDOW,0,0,800,640,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    require(win.h,"Could not create graphics check window");Renderer renderer;std::string error;require(renderer.init(win.h,800,640,error),error);
    Game g;g.config.startHour=18;g.air.wind={}; View v;v.screen=Screen::Setup;v.width=800;v.height=640;v.sampling=0;v.shadows=true;
    v.camera.center={16,3,16};v.camera.yaw=0;v.camera.elevation=Pi*.5f;v.camera.span=7;
    const V3 lamp{15.03f,4.13f,16.2f},openPoint{14.2f,3,15.00f},shadowPoint{17.05f,3,16.25f};
    const Pixel openPx=v.camera.project(openPoint,800,640),shadowPx=v.camera.project(shadowPoint,800,640);
    struct Reading{float open,behind;};
    auto sample=[&](const char* name){renderer.draw(g,v,0);auto path=dir/(std::string(name)+".bmp");require(renderer.capture(path.wstring()),"Read local illumination frame");renderer.present(false);g.world.acknowledge();g.world.effects.clear();return Reading{patch(path,openPx),patch(path,shadowPx)};};
    auto fixture=[&](bool gap){
        constexpr int n=32;auto& w=g.world;w.reset(n);w.fillTerrain(std::vector<Tile>(n*n,Tile{3,Mat::Concrete}));
        for(int z=11*8;z<21*8;++z)for(int y=24;y<44;++y)for(int x=128;x<130;++x)w.set(x,y,z,Mat::Brick);
        w.freezeSurvey();
        if(gap){for(int z=15*8;z<17*8;++z)for(int y=24;y<44;++y)for(int x=128;x<130;++x)w.set(x,y,z,Mat::Air);}
        auto dark=sample(gap?"03-breach":"01-wall");
        WorldFx light;light.kind=FxKind::Flash;light.material=Mat::Steel;light.pos=lamp;light.velocity={0,.12f,1};light.strength=1.8f;light.seed=713;
        w.effects.push_back(light);auto bright=sample(gap?"04-breach-flash":"02-wall-flash");
        return Reading{bright.open-dark.open,bright.behind-dark.behind};
    };
    auto wall=fixture(false),gap=fixture(true);
    out<<"  Flash-only luminance gain / 255, sampled away from muzzle particles: intact wall near/far "<<wall.open<<'/'<<wall.behind<<"; after opening the same wall "<<gap.open<<'/'<<gap.behind<<".\n";
    require(wall.open>4 && gap.open>4,"The flash did not actually illuminate nearby ground");
    require(gap.behind>3 && std::abs(wall.behind)<std::max(1.5f,gap.behind*.18f),"Local light ignored physical cover or did not travel through the breach");
    auto transient=[&](FxKind kind,float age,const char* file){
        constexpr int n=32;auto& w=g.world;w.reset(n);w.fillTerrain(std::vector<Tile>(n*n,Tile{3,Mat::Concrete}));w.freezeSurvey();
        v.realTime=6;auto dark=sample("05-transient-unlit");
        WorldFx light;light.kind=kind;light.material=Mat::Steel;light.pos=lamp;light.velocity={0,.12f,1};light.strength=2;light.seed=713;light.born=v.realTime-age;
        w.effects.push_back(light);return sample(file).open-dark.open;
    };
    auto pulse=transient(FxKind::Burst,.105f,"06-third-pulse");
    auto fuel=transient(FxKind::Fuel,.20f,"07-fuel-without-blast");
    auto cool=transient(FxKind::Burst,.22f,"08-ended-burst");
    out<<"  Third burst / isolated burning fuel / extinguished burst patch gain: "<<pulse<<" / "<<fuel<<" / "<<cool<<".\n";
    require(pulse>2 && fuel>3 && std::abs(cool)<1.5f,"Late discharge or isolated fuel illumination does not follow its visible hot phase");
    return true;
}
} // namespace fgcheck
