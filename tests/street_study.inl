// Included beside CameraRig so both studies use the same shipping renderer,
// color pipeline and capture path. No art or map metadata just for this camera.
#include "street_grade.hpp"
namespace fgcheck {
namespace {
V3 xyz(const std::array<float,4>& p) { return {p[0],p[1],p[2]}; }
void inspectionCost(Game& g,CameraRig& rig,const char* subject){
    if(!rig.renderer.maxSampling())return;
    std::array<double,9> times{};int samples=0;
    for(size_t i=0;i<times.size();++i){
        rig.renderer.startProfile();rig.renderer.draw(g,rig.view,0);rig.renderer.present(false);
        const auto passes=rig.renderer.endProfile();double total=0;for(double ms:passes)total+=ms;
        if(std::isfinite(total))times[samples++]=total;
    }
    if(!samples)throw std::runtime_error("No valid inspection GPU timestamp");
    std::sort(times.begin(),times.begin()+samples);auto extent=rig.renderer.worldExtent();
    rig.out<<"  "<<subject<<": "<<rig.view.width<<'x'<<rig.view.height<<" output, "<<extent.first<<'x'<<extent.second
           <<" traced per draw, "<<samples<<" warm stationary GPU world samples, median "<<times[samples/2]<<" ms; no HUD, not frame/present latency.\n";
}
void photographTransit(Game& g,CameraRig& rig,const std::string& region) {
    Camera& c=rig.view.camera;
    const ShellShape* picked=nullptr;float best=1.e10f;int count=0;
    for(const auto& s:g.world.shellShapes) {
        if(s.ink()!=CivicInk::Transit)continue;
        ++count;const V3 p=xyz(s.centerKind);V2 d=xz(p)-g.map.starts.front();
        Camera face=c;face.center=p;face.span=6.1f;face.elevation=.50f;face.yaw=std::atan2(s.axisZ[0],s.axisZ[2])+.33f;
        // A fascia hidden behind a taller building is a poor inspection shot.
        const auto sight=g.world.cast(face.ray(.5f,.5f,1,1),CameraDepthRange);
        float score=dot(d,d)+((!sight.hit||len(sight.point-p)>1.f)?10000.f:0.f);
        if(score<best){picked=&s;best=score;}
    }
    if(!picked)throw std::runtime_error("No built transit stop found on the generated "+region+" field");
    const auto p=xyz(picked->centerKind);const float yaw=std::atan2(picked->axisZ[0],picked->axisZ[2]);
    c.center={p.x,g.world.ground(xz(p))+.65f,p.z};c.yaw=yaw+.33f;c.elevation=.68f;c.span=18.f;
    rig.shoot(g,region+"-in-context");c.span=5.9f;c.elevation=.50f;rig.shoot(g,region+"-at-the-stop");
    rig.out<<"  Generated "<<g.map.title<<", 1v1 clear seed "<<g.config.seed<<": "<<count<<" built transit stops; camera on an installed frontage at ("<<p.x<<','<<p.z<<"), yaw "<<yaw<<". No repositioned props or units.\n";
    if(region=="city"){
        // A separate *battle* plate: first find an installed piece of print
        // inside genuine allied vision, not merely a good all-field preview.
        const ShellShape* advertisement=nullptr;float distance=1.e20f;
        for(const auto& s:g.world.shellShapes){
            if(s.streetPrint()==StreetPrint::None)continue;
            V3 pos=xyz(s.centerKind);if(!g.visibleTo(0,xz(pos)))continue;
            // Prefer the actual shelter we just photographed to a lone
            // warehouse fascia. A different observed print remains eligible
            // when that stop is in fog on another deployment.
            V2 d=xz(pos)-g.map.starts.front(),fromStop=xz(pos-p);
            float score=dot(d,d)+(dot(fromStop,fromStop)<4.f?0.f:10000.f);
            if(score>=distance)continue;
            Camera face=c;face.center=pos;face.elevation=.35f;face.yaw=std::atan2(s.axisZ[0],s.axisZ[2])+.32f;
            auto hit=g.world.cast(face.ray(.5f,.5f,1,1),CameraDepthRange);
            if(hit.hit&&len(hit.point-pos)<.28f){advertisement=&s;distance=score;}
        }
        if(!advertisement)throw std::runtime_error("No unobstructed installed print in the player's initial city vision");
        const auto& s=*advertisement;const bool clean=rig.view.cleanView;const int sampling=rig.view.sampling,w=rig.view.width,h=rig.view.height;
        rig.format(3840,2160);rig.view.screen=Screen::Battle;rig.view.cleanView=true;rig.view.sampling=0;
        c.center=xyz(s.centerKind);c.span=4.3f;c.elevation=.35f;c.yaw=std::atan2(s.axisZ[0],s.axisZ[2])+.32f;
        rig.shoot(g,"city-printed-frontage-4k");
        inspectionCost(g,rig,"Native printed frontage");
        rig.out<<"  Native 4K battle view; installed edition "<<int(s.streetPrint())<<", allied vision, no relocated objects or HUD.\n";
        rig.view.screen=Screen::Setup;rig.view.cleanView=clean;rig.view.sampling=sampling;rig.format(w,h);
    }
}

// A short, controlled block with a crowned road and two surface transitions;
// native scenery, not a substitute for the independently generated map plates.
void corner(Game& g) {
    auto& w=g.world;constexpr int n=36;w.reset(n);g.config.biome=Biome::City;g.setClimate(Climate::Clear);
    std::vector<Tile> land(n*n);
    for(int z=0;z<n;++z)for(int x=0;x<n;++x){
        float verge=19.12f+.23f*std::sin(.7f*x)+.18f*std::sin(.32f*x);
        float approach=std::clamp((z-18.f)/6.f,0.f,1.f);
        land[x+n*z]={3.10f+.20f*approach+.025f*std::sin(.32f*x)*(1-approach),
            z>=15&&z<19?Mat::Asphalt:z<verge&&z>=18?Mat::Aggregate:z<15&&z>=12?Mat::Concrete:Mat::Grass};
    }
    w.fillTerrain(land);
    // Same cross section as an actual generated city road. The shallow,
    // discontinuous low spots are in the asphalt itself, even in dry weather.
    for(int z=15*BrickEdge;z<16*BrickEdge;++z)for(int x=0;x<n*BrickEdge;++x){
        const float drop=vf::streetDepression((z+.5f)*Pitch-15.f,(x+.5f)*Pitch-16.5f);
        if(drop<=0)continue;
        float original=float(w.landSkin[x+z*n*BrickEdge]&65535u)/1024.f;
        w.terrainColumn(x,z,original-drop,Mat::Asphalt);
        const int cap=int(std::lround((original-drop)*BrickEdge))-1;w.set(x,cap-2,z,Mat::Aggregate);
    }
    // Use fine-column coats rather than a renderer-only overlay: the asphalt
    // seam, dirt and subbase exposed below it can be excavated in this shot.
    for(int z=18*BrickEdge;z<22*BrickEdge;++z)for(int x=0;x<n*BrickEdge;++x){
        float u=(x+.5f)*Pitch,v=(z+.5f)*Pitch,edge=18.85f+.14f*std::sin(u*.90f)+.05f*std::cos(u*2.73f);
        auto m=v<edge?Mat::Asphalt:v<edge+.48f?Mat::Aggregate:v<edge+1.15f+.16f*std::cos(u*.7f)?Mat::Soil:Mat::Grass;
        int y=int(std::lround(w.ground({u,v})/Pitch))-1;w.set(x,y,z,m);
        if(m==Mat::Asphalt){w.set(x,y-1,z,m);w.set(x,y-2,z,Mat::Aggregate);}
    }
    for(float x=2;x<n;x+=3.3f)w.roadMarks.push_back({{x,16.75f},{1,0},{.029f,.84f},0,.46f});
    w.prop(Prop::BusStop,{16.5f,13.8f},0,140);
    w.prop(Prop::Shop,{15.6f,9.6f},0,2);w.prop(Prop::Apartment,{21.4f,9.1f},.02f,913);
    w.prop(Prop::House,{10.9f,9.35f},.05f,721);
    w.prop(Prop::Refuse,{19.15f,13.0f},-.18f,608);w.prop(Prop::Crates,{12.6f,11.95f},.08f,519);
    w.prop(Prop::Hedge,{22.0f,12.33f},.03f,90);w.prop(Prop::Heath,{21.7f,20.4f},.38f,72);
    w.prop(Prop::ParkedCar,{12.5f,15.49f},Pi*.5f+.04f,105);w.prop(Prop::ParkedCar,{23.1f,15.56f},Pi*.5f,113);
    w.prop(Prop::Wreck,{18.8f,18.18f},-Pi*.5f-.12f,711);w.prop(Prop::StreetLamp,{12.0f,13.55f},0,18);
    w.prop(Prop::Broadleaf,{7.6f,12.2f},.1f,62);w.prop(Prop::Broadleaf,{24.8f,7.7f},.4f,75);
    constexpr V2 scatter[]={{15.70f,14.78f},{16.45f,15.19f},{17.24f,14.96f},{15.96f,15.46f},{17.82f,15.18f}};
    for(unsigned i=0;i<std::size(scatter);++i)w.addPaper(scatter[i],17331+19*i);
}

void looseWeather(Game& g,CameraRig& rig) {
    auto& w=g.world;auto& c=rig.view.camera;
    if(w.papers().empty())throw std::runtime_error("No newspapers on the dry curb");
    const auto initial=w.papers().front();g.air.wind={1.55f,.36f};
    c.yaw=.22f;c.span=4.3f;c.elevation=.62f;
    c.center={initial.pos.x+.50f,initial.pos.y+.10f,initial.pos.z};
    rig.format(1280,720);rig.shoot(g,"paper-on-curb");
    wchar_t value[32768];DWORD n=GetEnvironmentVariableW(L"FIELDGLASS_PAPER_FRAMES",value,DWORD(std::size(value)));
    if(n>=std::size(value))throw std::runtime_error("Paper clip directory path too long");
    fs::path frames=n?fs::path(value):fs::path{};if(n)fs::create_directories(frames);
    const auto sheet=[&]()->const PaperSheet&{
        const auto& sheets=w.papers(true);
        const auto it=std::find_if(sheets.begin(),sheets.end(),[&](const auto& p){return p.seed==initial.seed;});
        if(it==sheets.end())throw std::runtime_error("Tracked newspaper vanished on the inspection block");
        return *it;
    };
    auto step=[&](float dt){w.stepPaperPreview(dt,g.air);w.step(dt,g.air);rig.view.realTime+=dt;};
    // A simulated 0.5x presentation, not frame interpolation by the encoder.
    constexpr float dt=.5f/24.f;float travel=0,peak=0;V3 prev=initial.pos;
    for(int i=0;i<144;++i){
        const auto& p=sheet();travel+=len(p.pos-prev);prev=p.pos;peak=std::max(peak,p.pos.y-w.ground(xz(p.pos)));
        if(i==96)rig.shoot(g,"paper-in-wind");
        if(n){wchar_t name[32];swprintf_s(name,L"%04d.bmp",i);rig.renderer.draw(g,rig.view,dt);
            if(!rig.renderer.capture((frames/name).wstring()))throw std::runtime_error("Cannot capture street film frame");
            rig.renderer.present(false);w.acknowledge();w.effects.clear();}
        step(dt);
    }
    rig.out<<"  Dry curb, 3 simulation seconds with wind (1.55,0.36): tracked sheet travelled "<<travel<<" map units, peak center height above terrain "<<peak<<".\n";
    if(travel<.08f)throw std::runtime_error("Dry newspaper did not travel in the captured gust");
    g.setClimate(Climate::Rain);g.air.wind={1.55f,.36f};
    for(int i=0;i<180;++i)step(.1f);
    const auto& damp=sheet();c.center={damp.pos.x,w.ground(xz(damp.pos))+.12f,damp.pos.z};
    rig.shoot(g,"paper-after-rain");
    if(damp.wetness<.4f)throw std::runtime_error("Rain did not soak the tracked newspaper");
    rig.out<<"  Same sheet after 18 seconds of production rain, same wind: wetness "<<damp.wetness<<", speed "<<len(damp.velocity)<<". Camera recentered on the sheet.\n";
}
} // namespace

bool streetStudy(const std::filesystem::path& output,std::ostream& out){
    CameraRig rig(output,out,"street-study");rig.format(1536,960);
    Game field;Config cfg;cfg.seed=17091;cfg.side=1;cfg.climate=Climate::Clear;
    for(auto biome:{Biome::City,Biome::Village}){cfg.biome=biome;field.start(cfg);photographTransit(field,rig,biome==Biome::City?"city":"village");}
    Game g;corner(g);g.world.freezeSurvey();auto& c=rig.view.camera;
    // Keep the exact same lot, shutters and room occupancy as the wide view.
    const auto hour=g.config.startHour;
    c.center={21.38f,5.52f,11.18f};c.yaw=.32f;c.elevation=.31f;c.span=3.65f;
    rig.shoot(g,"upper-windows");
    g.config.startHour=19;rig.shoot(g,"upper-windows-evening");g.config.startHour=hour;
    c.center={23.1f,3.48f,15.56f};c.yaw=-.71f;c.elevation=.38f;c.span=2.6f;
    rig.shoot(g,"curb-reverse");
    c.center={16.8f,3.95f,14.05f};c.yaw=.34f;c.elevation=.60f;c.span=10.8f;
    rig.shoot(g,"block-face");c.center={16.5f,3.82f,13.95f};c.span=3.35f;c.yaw=-.43f;c.elevation=.43f;rig.shoot(g,"shelter");
    c.center={18.7f,3.48f,18.30f};c.span=3.95f;c.yaw=.70f;c.elevation=.49f;rig.shoot(g,"burned-shell");
    c.center={12.5f,3.45f,15.51f};c.yaw=.93f;rig.shoot(g,"parked-car");
    c.center={19.15f,3.57f,13.02f};c.span=3.65f;c.yaw=.30f;c.elevation=.57f;rig.shoot(g,"refuse");
    c.center={21.8f,3.42f,12.32f};c.span=4.05f;c.yaw=-.12f;rig.shoot(g,"hedgerow");
    c.center={18.8f,3.2f,19.66f};c.span=3.5f;c.yaw=-.62f;rig.shoot(g,"verge");
    looseWeather(g,rig);
    // A sunbreak after the shower changes the incident light, not the water
    // already present on the road. Return to the original rain for the matched café.
    const auto rain=g.air;const auto climate=g.config.climate;g.setClimate(Climate::Clear);
    c.center={16.28f,3.80f,15.38f};c.yaw=-.33f;c.elevation=.26f;c.span=5.25f;
    const int sampling=rig.view.sampling,oldW=rig.view.width,oldH=rig.view.height;
    rig.format(3840,2160);rig.view.sampling=0;rig.shoot(g,"after-the-shower");
    inspectionCost(g,rig,"Native wet street");
    rig.view.sampling=-2;inspectionCost(g,rig,"Performance wet street");rig.view.sampling=sampling;rig.format(oldW,oldH);
    g.setClimate(climate);g.air=rain;
    // Preserve the wet street and light; a physical impact, not a mesh swap,
    // takes the near corner out of its skylit cafe. All other frontage stays.
    c.center={15.6f,4.16f,10.05f};c.yaw=.56f;c.elevation=.60f;c.span=5.25f;
    rig.shoot(g,"cafe-intact");
    const V2 cornerXZ{16.5f,10.5f};
    auto& w=g.world;const auto roof=w.cast({{cornerXZ.x,WorldHeight-.1f,cornerXZ.z},{0,-1,0}},WorldHeight);
    if(!roof.hit || roof.point.y-w.ground(cornerXZ)<.75f)throw std::runtime_error("Cafe roof not under the cutaway camera");
    w.impact(roof.cellCenter,{-.17f,-.97f,-.16f},3.05f,Blow::Blast,61031);w.step(2.6f,g.air);w.effects.clear();
    auto survey=w.castSurvey({{cornerXZ.x,WorldHeight-.1f,cornerXZ.z},{0,-1,0}},WorldHeight);
    if(!survey.hit || std::abs(survey.point.y-roof.point.y)>Pitch || w.height(cornerXZ)>=roof.point.y-Pitch)
        throw std::runtime_error("Cafe cut did not change the live roof independently of its survey");
    rig.shoot(g,"cafe-breached");return true;
}
} // namespace fgcheck
