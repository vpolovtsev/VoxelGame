#include "app.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fgcheck {
// Isolated graphics check. The native player journey separately exercises destruction via orders.
bool voxelImage(const std::filesystem::path& output, std::ostream& out) {
    using namespace vf;
    namespace fs = std::filesystem;
    struct Window {
        HWND h;
        ~Window() {
            if (h)
                DestroyWindow(h);
        }
    } window{CreateWindowExW(0, L"STATIC", L"Fieldglass graphics check", WS_OVERLAPPEDWINDOW, 0, 0, 640, 480,
                             nullptr, nullptr, GetModuleHandleW(nullptr), nullptr)};
    if (!window.h)
        throw std::runtime_error("Cannot create the renderer check window");
    Renderer renderer;
    std::string error;
    if (!renderer.init(window.h, 640, 480, error))
        throw std::runtime_error(error);
    Game g;
    Config c;
    c.climate = Climate::Clear;
    g.start(c);
    View v;
    v.width = 640;
    v.height = 480;
    v.screen = Screen::Battle;
    v.camera.span = 14;
    V2 p = g.map.starts.back() + V2{4.f, 2.f};
    if (g.visibleTo(0, p))
        throw std::runtime_error("Probe must be outside allied vision");
    v.camera.center = {p.x, g.world.ground(p) + 3.2f, p.z};
    fs::create_directories(output);
    auto snapshot = [&](const char* name) {
        g.world.effects.clear();
        renderer.draw(g, v, 0);
        auto path = output / name;
        if (!renderer.capture(path.wstring()))
            throw std::runtime_error("GPU pixel readback failed");
        renderer.present(false);
        g.world.acknowledge();
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        auto n = f.tellg();
        if (n < std::streamoff(v.width)*v.height*4)
            throw std::runtime_error("Incomplete GPU capture");
        std::vector<char> bytes(static_cast<size_t>(n));
        f.seekg(0);
        f.read(bytes.data(), n);
        return bytes;
    };
    auto changed = [](const std::vector<char>& a, const std::vector<char>& b) {
        if (a.size() != b.size())
            throw std::runtime_error("Framebuffer extent changed");
        size_t n = 0;
        for (size_t i = 54; i < a.size(); ++i)
            n += a[i] != b[i];
        return n;
    };
    Ray overhead{{p.x, WorldHeight - .01f, p.z}, {0, -1, 0}};
    Hit surveyed = g.world.castSurvey(overhead, WorldHeight);
    if (!surveyed.hit)
        throw std::runtime_error("Civilian survey contains no ground at the probe");
    auto checkSurveyPick = [&] {
        Hit h = pickField(g, overhead);
        if (!h.hit || h.material != surveyed.material || std::abs(h.point.y - surveyed.point.y) > .002f)
            throw std::runtime_error("Hidden command pick does not land on immutable civilian geometry");
    };
    checkSurveyPick();
    auto hidden = snapshot("vision-unknown.bmp");
    int x = int(p.x / Pitch), z = int(p.z / Pitch);
    float top = 0;
    for (int j = -7; j <= 7; ++j)
        for (int i = -7; i <= 7; ++i) {
            V2 at{(x + i + .5f) * Pitch, (z + j + .5f) * Pitch};
            if (g.visibleTo(0, at))
                throw std::runtime_error("Probe straddles the intel boundary");
            top = std::max(top, g.world.height(at));
        }
    int y = int(std::ceil(top / Pitch));
    auto column = [&](Mat m) {
        for (int h = y; h < y + 42; ++h)
            for (int j = -7; j <= 7; ++j)
                for (int i = -7; i <= 7; ++i)
                    g.world.set(x + i, h, z + j, m);
    };
    column(Mat::Brick);
    auto live = g.world.cast(overhead, WorldHeight);
    if (!live.hit || live.point.y < surveyed.point.y + 3)
        throw std::runtime_error("Test failed to alter live geometry");
    checkSurveyPick();
    auto hiddenEdit = snapshot("vision-unknown-edit.bmp");
    size_t leak = changed(hidden, hiddenEdit);
    v.screen = Screen::Setup;
    auto lit = snapshot("vision-survey-full.bmp");
    v.shadows = false;
    auto unshadowed = snapshot("vision-without-rays.bmp");
    size_t shadow = changed(lit, unshadowed);
    v.shadows = true;
    column(Mat::Air);
    auto gone = snapshot("vision-column-removed.bmp");
    size_t visible = changed(lit, gone);
    out << "  GPU bytes changed: unscouted edit=" << leak << ", visible edit=" << visible
        << ", traced shadows=" << shadow << '\n';
    if (leak || visible < 256 || shadow < 128)
        throw std::runtime_error(
            "Hidden edit leaked, or visible geometry/shadows did not affect the actual framebuffer");
    // Excavate only visible ground. A ray crossing the intel boundary must hit the old bank,
    // not continue through a hidden excavation and not return a synthetic matte/survey plane.
    int n = (g.world.size + 2) / 3;
    const auto& fog = g.visionMask();
    bool sideHit = false;
    for (int row = 1; row < n - 1 && !sideHit; ++row)
        for (int col = 1; col < n - 2 && !sideHit; ++col) {
            bool left = (fog[col + row * n] & 1) != 0, right = (fog[col + 1 + row * n] & 1) != 0;
            if(left!=right){
                Unit enemy;enemy.owner=int(g.players.size())-1;
                V2 seen{3.f*(col+(left?0:1))+1.5f,3.f*row+1.5f},unseen{3.f*(col+(left?1:0))+1.5f,seen.z};
                Pose display;enemy.pos=seen;display.pos=unseen;
                if(g.presentVisible(0,enemy,display))throw std::runtime_error("In-fog interpolated enemy leaked after entry");
                enemy.pos=unseen;display.pos=seen;
                if(g.presentVisible(0,enemy,display))throw std::runtime_error("Departed enemy still rendered after leaving vision");
            }
            if (left == right)
                continue;
            int dir = left ? 1 : -1;
            float edge = 3.f * (col + 1), zAt = 3.f * row + 1.5f;
            Ray down{{edge + dir * .06f, WorldHeight - .01f, zAt}, {0, -1, 0}};
            auto bank = g.world.castSurvey(down, WorldHeight);
            if (!bank.hit || bank.point.y < .75f)
                continue;
            int yb = int(std::floor(bank.point.y / Pitch)) - 3;
            for (int xi = int(edge / Pitch) - 6; xi <= int(edge / Pitch) + 6; ++xi)
                for (int yi = yb - 1; yi <= yb + 2; ++yi)
                    g.world.set(xi, yi, int(zAt / Pitch), Mat::Air);
            float rayY = (yb + .4f) * Pitch;
            auto expected = g.world.castSurvey({{edge + dir * .001f, rayY, zAt}, {float(dir), 0, 0}}, Pitch);
            if (!expected.hit || expected.distance > .002f)
                continue;
            auto h = pickField(g, {{edge - dir * .45f, rayY, zAt}, {float(dir), 0, 0}});
            if (!h.hit || h.material != expected.material || std::abs(h.point.x - edge) > .002f)
                throw std::runtime_error("CPU pick crossed the intact bank in the civilian survey");
            sideHit = true;
        }
    if (!sideHit)
        throw std::runtime_error("No visibility boundary in test field");
    Ray artificialSide{{-.7f,.42f,2.41f},norm(V3{1,-.07f,.01f})};
    if(pickField(g,artificialSide).hit)
        throw std::runtime_error("Ground commands selected an invisible wall under the landscape apron");
    Ui overlay;
    overlay.draw(renderer.overlay(), g, v);
    overlay.releaseTarget();
    renderer.restoreOverlay();
    overlay.draw(renderer.overlay(), g, v);
    bool deploy = false;
    for (int iy = 3; iy < v.height && !deploy; iy += 5)
        for (int ix = 3; ix < v.width && !deploy; ix += 5)
            deploy = overlay.hit(float(ix), float(iy)).cmd == UiCmd::Start;
    if (overlay.targetLost() || !deploy)
        throw std::runtime_error("Restored surface did not draw a functional command UI");
    // Same pavement with/without one surveyed stripe. Excavate one asphalt voxel
    // in depth: the next course is still asphalt, but its surface was never painted.
    g.units.clear();g.buildings.clear();
    v.screen=Screen::Setup;v.camera.center={8,2,8};v.camera.span=6;v.camera.elevation=Pi*.5f;v.camera.yaw=0;
    std::vector<char> unmarked,cutUnmarked;
    for(int marked=0;marked!=2;++marked) {
        g.world.reset(16);g.world.fillTerrain(std::vector<Tile>(256,{2,Mat::Asphalt}));
        // Keep the same buffers bound on both passes. On some drivers
        // specializing the null-buffer path changes unrelated lighting by
        // one code value. The control stripe at x=2 is outside [4,12].
        g.world.roadMarks.push_back({{marked?8.f:2.f,8},{0,1},{.065f,1.5f},0,.25f});
        g.world.freezeSurvey();
        auto intact=snapshot(marked?"street-painted.bmp":"street-seal.bmp");
        for(int z=48;z<=79;++z)for(int x=60;x<=67;++x)g.world.set(x,15,z,Mat::Air);
        if(g.world.get(64,14,64)!=Mat::Asphalt)throw std::runtime_error("Missing fresh asphalt course in test");
        auto cut=snapshot(marked?"street-painted-cut.bmp":"street-seal-cut.bmp");
        if(!marked){unmarked=std::move(intact);cutUnmarked=std::move(cut);continue;}
        auto pigment=changed(unmarked,intact),bleed=changed(cutUnmarked,cut);
        out<<"  Road paint GPU bytes: surviving original cap="<<pigment<<", newly exposed asphalt="<<bleed<<'\n';
        if(pigment<256||bleed)throw std::runtime_error("Road marking missing on original cap or painted onto fresh excavation");
    }
    // A fine surveyed edge away from a map-tile boundary. At this scale a
    // column is ten pixels. Outside the nearest half-column a straight
    // bilinear join is indistinguishable from two unbroken beds. Real wear
    // should reach beyond it in both directions, but not tint the interiors.
    {
        const auto sampling=v.sampling;
        v.sampling=0;v.camera.center.x=7.75f;
        auto bed=[&](int firstStone,const char* name){
            auto& w=g.world;
            w.reset(16);w.fillTerrain(std::vector<Tile>(256,{2,Mat::Soil}));
            for(int z=0;z<128;++z)for(int x=firstStone;x<128;++x)w.set(x,15,z,Mat::Aggregate);
            w.freezeSurvey();
            return snapshot(name);
        };
        const auto soil=bed(128,"verge-soil.bmp"),stone=bed(0,"verge-aggregate.bmp"),joint=bed(62,"verge-join.bmp");
        auto affected=[&](int sign,int first,int last){
            const auto& intact=sign<0?soil:stone;
            int pixels=0;
            for(int row=40;row<v.height-40;++row)for(int offset=first;offset<last;++offset){
                const int col=v.width/2+(sign<0?-offset-1:offset);
                const size_t i=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+4*(col+row*v.width);
                for(int k=0;k<3;++k)
                    if(std::abs(int(uint8_t(intact[i+k]))-int(uint8_t(joint[i+k])))>5){++pixels;break;}
            }
            return pixels;
        };
        const int left=affected(-1,9,17),right=affected(1,9,17),interior=affected(-1,100,108)+affected(1,100,108);
        out<<"  Worn edge pixels beyond the nearest half-column: soil="<<left<<", aggregate="<<right
           <<", changed interior="<<interior<<'\n';
        if(std::min(left,right)<100 || interior>16)
            throw std::runtime_error("Surveyed verge became a rigid stripe or spread into the unbroken bed");
        v.sampling=sampling;
    }
    // A replacement may own exactly the same cell centers while its continuous
    // face is somewhere else. Compare the rebuilt facade to one with no history.
    v.camera.center={8.12f,2.80f,8};v.camera.span=3.2f;v.camera.elevation=.48f;v.camera.yaw=-1.13f;
    auto panelCells=[&](Mat m){
        for(int iy=16;iy<29;++iy)for(int iz=53;iz<75;++iz)for(int ix=64;ix<66;++ix)g.world.set(ix,iy,iz,m);
    };
    auto shell=[&](float shift){g.world.addShellShape({{8.125f+shift,22.5f*Pitch,8,0},{Pitch,0,0,float(Mat::Brick)},
                                                        {0,6.5f*Pitch,0,0},{0,0,11*Pitch,0}});};
    std::vector<char> original,rebuilt;
    for(int history=1;history>=0;--history) {
        g.world.reset(16);g.world.fillTerrain(std::vector<Tile>(256,{2,Mat::Soil}));
        if(history){panelCells(Mat::Brick);shell(0);}
        g.world.freezeSurvey();
        if(history){original=snapshot("wall-original.bmp");panelCells(Mat::Air);}
        panelCells(Mat::Brick);shell(.040f);
        auto image=snapshot(history?"wall-rebuilt.bmp":"wall-fresh.bmp");
        if(history){rebuilt=std::move(image);continue;}
        auto shifted=changed(original,rebuilt),ghost=changed(rebuilt,image);
        out<<"  Same-material rebuild GPU bytes: shifted face="<<shifted<<", difference from independently built replacement="<<ghost<<'\n';
        if(shifted<256||ghost)throw std::runtime_error("A rebuilt facade retained a historical surface at a different position");
    }
    // Hanging matter, not a decal projector: compare the *same* stock plain
    // and printed, from both sides and again with its front course shaved off.
    {
        v.screen=Screen::Setup;v.sampling=0;auto& camera=v.camera;
        camera.center={8,3.25f,8.125f};camera.span=3.1f;camera.elevation=.25f;
        std::vector<char> frontPlain,rearPlain,cutPlain;
        auto patch=[&](const std::vector<char>& a,const std::vector<char>& b,float x){
            Pixel p=camera.project({x,3.25f,8.25f},v.width,v.height);unsigned count=0;
            for(int j=int(p.y)-21;j<=int(p.y)+21;++j)for(int i=int(p.x)-21;i<=int(p.x)+21;++i){
                size_t k=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+4*(i+j*v.width);
                for(int c=0;c<3;++c)if(std::abs(int(uint8_t(a[k+c]))-int(uint8_t(b[k+c])))>4){++count;break;}
            }
            return count;
        };
        for(int ink=0;ink<2;++ink){
            auto& w=g.world;w.reset(16);w.fillTerrain(std::vector<Tile>(256,{2,Mat::Soil}));
            for(int y=18;y<34;++y)for(int z=64;z<66;++z)for(int x=58;x<70;++x)w.set(x,y,z,Mat::Plaster);
            float stock=float(Mat::Plaster)+(ink?float(StreetPrint::Market)/4096.f:0.f);
            w.addShellShape({{8,3.25f,8.125f,0},{.75f,0,0,stock},{0,1,0,0},{0,0,.125f,0}});w.freezeSurvey();
            camera.yaw=0;auto front=snapshot(ink?"print-front.bmp":"plain-front.bmp");
            camera.yaw=Pi;auto rear=snapshot(ink?"print-back.bmp":"plain-back.bmp");
            camera.yaw=0;for(int y=18;y<34;++y)for(int x=64;x<70;++x)w.set(x,y,65,Mat::Air);
            auto cut=snapshot(ink?"print-shaved.bmp":"plain-shaved.bmp");
            if(!ink){frontPlain=std::move(front);rearPlain=std::move(rear);cutPlain=std::move(cut);continue;}
            const auto inked=patch(front,frontPlain,8.34f),survived=patch(cut,cutPlain,7.66f),exposed=patch(cut,cutPlain,8.34f);
            out<<"  Mounted poster: changed pixels in original / surviving / newly cut face: "<<inked<<" / "<<survived<<" / "<<exposed<<"; back difference "<<changed(rearPlain,rear)<<" bytes\n";
            if(inked<400||survived<400||exposed||changed(rearPlain,rear))throw std::runtime_error("Printed poster missing, painted backwards, or projected onto a fresh interior face");
        }
    }
    // Same authoritative frame, first through two pending weather phases,
    // then through a forced bulk upload. The camera straddles the boundary:
    // one band has an isolated worn patch, the next has heterogeneous snow.
    // One short band and one large enough for striped simulation and upload.
    for(int edge:{64,520}){
        auto& w=g.world;const int split=edge/8,bandRows=edge*split;
        w.reset(edge);w.fillTerrain(std::vector<Tile>(edge*edge,{2,Mat::Asphalt}));w.freezeSurvey();
        for(int z=0;z<edge;++z)for(int x=0;x<edge;++x){
            auto& s=w.surface[x+edge*z];s.heat=-7;
            s.snow=z>=split&&z<2*split?.22f+.10f*((x+z)%5):.46f;
        }
        for(int x=31;x<=33;++x){
            auto& s=w.surface[x+(split-1)*edge];s.snow=.02f;s.wet=.80f;s.track=.95f;s.trackX=.6f;s.trackZ=.8f;s.scuff=.9f;
        }
        ++w.surfaceVersion;
        v.sampling=0;v.shadows=false;v.camera.center={32,2,float(split)};v.camera.span=7;v.camera.elevation=Pi*.5f;v.camera.yaw=0;
        auto before=snapshot(edge==64?"snow-bands-before.bmp":"snow-wide-before.bmp");
        Atmos snow;snow.weather=Weather::Snow;snow.intensity=1;snow.temperature=-7;
        w.step(.20f,snow); // phases 0 and 1, no renderer acknowledgement between them
        auto banded=snapshot(edge==64?"snow-bands-updated.bmp":"snow-wide-updated.bmp");auto cpuBytes=renderer.sceneUploadBytes();
        ++w.surfaceVersion;
        auto bulk=snapshot(edge==64?"snow-bands-bulk.bmp":"snow-wide-bulk.bmp");
        auto shift=changed(before,banded),difference=changed(banded,bulk);
        out<<"  Mixed climate strips: visible changed bytes="<<shift<<", difference from full Surface upload="<<difference
           <<", incremental scene upload="<<cpuBytes<<" bytes\n";
        if(shift<256||difference||cpuBytes>=2*bandRows*sizeof(Surface))
            throw std::runtime_error("Climate band transfer lost deposits/track data or uploaded both dense bands in full");
    }
    // Use the generated 5v5 field and the shipping maximum span. Scale the
    // native capture along with the field: comparing a fraction of a tank
    // pixel at 640x480 would not establish actor/terrain occlusion.
    c.side=5;c.biome=Biome::Desert;g.start(c);
    v.screen=Screen::Battle;v.sampling=0;v.shadows=false;
    v.camera.elevation=.48f;
    v.width=3200;v.height=2400;
    if(!renderer.resize(v.width,v.height,error))throw std::runtime_error(error);
    Hit cap;
    const int fieldEdge=g.world.size;
    for(int z=fieldEdge-32;z<fieldEdge-12 && !cap.hit;++z)for(int x=fieldEdge-32;x<fieldEdge-12 && !cap.hit;++x){
        V2 at{x+.375f,z+.375f};
        if(g.visibleTo(0,at))continue;
        Hit h=pickField(g,{{at.x,WorldHeight,at.z},{0,-1,0}});
        if(!h.hit || h.point.y<1.8f || h.normal.y<.98f || std::abs(h.point.y-g.world.surveyedGround(at))>.07f)continue;
        bool clear=true;
        for(float yaw:{Pi*.25f,-Pi*.75f}){
            v.camera.yaw=yaw;const auto b=v.camera.back();
            auto local=pickField(g,{h.point+b*64.f,b*(-1.f)});
            if(!local.hit || local.material!=h.material || len(local.point-h.point)>.03f){clear=false;break;}
        }
        if(clear)cap=h;
    }
    if(!cap.hit)throw std::runtime_error("No unobstructed opposing-quadrant ground cap in the 5v5 field");
    auto subject=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return u.kind==Kind::Tank && u.owner==0;});
    if(subject==g.units.end())throw std::runtime_error("Missing player vehicle for native depth test");
    const Unit parked=*subject;
    auto place=[&](V3 p){
        subject->pos=subject->previous.pos=xz(p);subject->y=subject->previous.y=p.y;
        subject->yaw=subject->previous.yaw=-Pi*.25f;
    };
    // Lower the *actual six wheel-support samples*, not just the actor's
    // pose.y: the fitted suspension otherwise puts the tank back on the hill.
    // Two small excavations behind the same intact civilian survey locate
    // the tank along each camera ray. The original cap itself is untouched.
    std::array<V3,2> beds{};
    const float floor=Pitch*std::max(1,int((cap.point.y-3.f)/Pitch));
    for(int end=0;end<2;++end){
        v.camera.yaw=end?Pi*.25f:-Pi*.75f;
        beds[end]=cap.point-v.camera.back()*((cap.point.y-floor)/v.camera.back().y);
        V3 q=beds[end];constexpr float apron=1.4f;
        for(int z=int((q.z-apron)/Pitch);z<=int((q.z+apron)/Pitch);++z)
            for(int x=int((q.x-apron)/Pitch);x<=int((q.x+apron)/Pitch);++x){
                V2 cell{(x+.5f)*Pitch,(z+.5f)*Pitch};
                if(g.visibleTo(0,cell))throw std::runtime_error("Burial would change the rendered civilian cap");
                for(int y=int(g.world.height(cell)/Pitch)-1;y>=int(floor/Pitch);--y)g.world.set(x,y,z,Mat::Air);
            }
        q.y=g.world.ground(xz(q));beds[end]=q;
        if(q.y>floor+.001f || cap.point.y-q.y<1.6f)throw std::runtime_error("Live suspension did not descend beneath the surveyed grade");
    }
    auto distinct=[&](const std::vector<char>& a,const std::vector<char>& b,Pixel pixel,int radius){
        int pixels=0;
        for(int y=std::max(0,int(pixel.y)-radius);y<=std::min(v.height-1,int(pixel.y)+radius);++y)
            for(int x=std::max(0,int(pixel.x)-radius);x<=std::min(v.width-1,int(pixel.x)+radius);++x){
                size_t i=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+4*(x+y*v.width);
                for(int k=0;k<3;++k)if(std::abs(int(uint8_t(a[i+k]))-int(uint8_t(b[i+k])))>4){++pixels;break;}
            }
        return pixels;
    };
    for(int end=0;end<2;++end){
        v.camera.yaw=end?Pi*.25f:-Pi*.75f;v.camera.span=overviewSpan(v,fieldEdge);
        const float offset=std::min(fieldEdge-35.f,(.5f*v.camera.span-10)/(std::sqrt(2.f)*std::sin(v.camera.elevation)));
        v.camera.center={cap.point.x-offset,cap.point.y+.6f,cap.point.z-offset};
        auto px=[&](V3 p){return v.camera.project(p,v.width,v.height);};
        const Pixel pixel=px(cap.point);
        if(pixel.x<5 || pixel.y<5 || pixel.x>=v.width-5 || pixel.y>=v.height-5)
            throw std::runtime_error("Wide-field ground probe is not on screen");
        auto hit=pickField(g,v.camera.ray(pixel.x,pixel.y,v.width,v.height));
        if(!hit.hit || hit.material!=cap.material || len(hit.point-cap.point)>.03f)
            throw std::runtime_error("Opposite-quadrant command ray missed the exposed ground");
        subject->hp=0;
        const auto bare=snapshot(end?"camera-near-ground.bmp":"camera-far-ground.bmp");
        *subject=parked;place(cap.point);
        const auto surface=snapshot(end?"camera-near-surface.bmp":"camera-far-surface.bmp");
        const auto actorPixel=px(cap.point+V3{0,.6f*spec(subject->kind).radius,0});
        if(pickObject(g,v,actorPixel,PickScope::Player).unit!=subject->id)throw std::runtime_error("Exposed friendly tank not selectable in the opposing quadrant");
        place(beds[end]);
        const auto buried=snapshot(end?"camera-near-occluded.bmp":"camera-far-occluded.bmp");
        if(pickObject(g,v,px(beds[end]+V3{0,.6f*spec(subject->kind).radius,0}),PickScope::Player).unit==subject->id)
            throw std::runtime_error("Selected a tank behind the civilian bank");
        int shown=distinct(surface,bare,pixel,8),leak=distinct(buried,bare,pixel,8);
        out<<"  "<<fieldEdge<<" field "<<(end?"near":"far")<<" native "<<v.width<<'x'<<v.height<<": span="<<v.camera.span
           <<", axis="<<dot(cap.point-v.camera.center,v.camera.back())<<", ground=("<<cap.point.x<<','<<cap.point.y<<','<<cap.point.z
           <<"), surface/occluded vehicle pixels="<<shown<<'/'<<leak<<'\n';
        if(shown<2 || leak)throw std::runtime_error("Native terrain/model depth failed at the opposite-quadrant pixel");
    }
    auto weatherDraws=[&](bool strategic){
        const Camera saved=v.camera;const Atmos air=g.air;float mid=fieldEdge*.5f;
        v.camera.center={mid,g.world.ground({mid,mid}),mid};v.camera.elevation=1.565f;v.camera.yaw=Pi*.25f;
        v.camera.span=strategic?overviewSpan(v,fieldEdge):39.f;
        for(auto weather:{Weather::Rain,Weather::Snow}){
            g.air.weather=weather;g.air.intensity=1;
            renderer.draw(g,v,0);renderer.present(false);
            uint32_t count=renderer.weatherInstances();
            out<<"  Native overhead "<<(strategic?"maximum":"tactical")<<" span "<<v.camera.span<<", "
               <<(weather==Weather::Rain?"rain":"snow")<<": "<<count<<" submitted weather quads\n";
            if(count<500 || (strategic&&count>37000))throw std::runtime_error("Weather draw lost its local population or exceeded the strategic instance budget");
        }
        v.camera=saved;g.air=air;
    };
    weatherDraws(true);
    // Check the other intel source at a real inspection zoom. Find a patch
    // of observed ground near home, independently of the wide-view survey.
    v.width=640;v.height=480;v.camera.span=8;v.camera.elevation=.72f;
    if(!renderer.resize(v.width,v.height,error))throw std::runtime_error(error);
    Hit observed;
    for(int z=-10;z<=10&&!observed.hit;++z)for(int x=-10;x<=10&&!observed.hit;++x){
        V2 at=g.map.starts.front()+V2{float(x)+.375f,float(z)+.375f};if(!g.visibleTo(0,at))continue;
        Hit h=pickField(g,{{at.x,WorldHeight,at.z},{0,-1,0}});
        if(!h.hit||std::abs(h.point.y-g.world.ground(at))>.1f||h.normal.y<.97f)continue;
        auto ahead=pickField(g,{h.point+v.camera.back()*16.f,v.camera.back()*(-1.f)});
        if(ahead.hit&&len(ahead.point-h.point)<.03f)observed=h;
    }
    if(!observed.hit)throw std::runtime_error("No open observed ground for the close camera");
    place(observed.point);v.camera.center=observed.point+V3{0,.4f,0};
    auto at=v.camera.project(observed.point,v.width,v.height);
    auto local=pickField(g,v.camera.ray(at.x,at.y,v.width,v.height));
    if(!local.hit||len(local.point-observed.point)>.025f)throw std::runtime_error("Close observed ground ray lost precision");
    subject->hp=0;const auto clear=snapshot("camera-close-ground.bmp");subject->hp=parked.hp;
    auto actor=snapshot("camera-close-surface.bmp");
    auto pick=v.camera.project(observed.point+V3{0,.6f*spec(subject->kind).radius,0},v.width,v.height);
    int closePixels=distinct(clear,actor,pick,90);
    if(closePixels<64||pickObject(g,v,pick,PickScope::Player).unit!=subject->id)throw std::runtime_error("Close observed silhouette missing or not selectable");
    out<<"  Close observed view: "<<closePixels<<" tank pixels. "<<renderer.adapter()<<"; mixed pool "<<g.world.bricks.size()*sizeof(Brick)/(1024*1024)<<" MiB.\n";
    weatherDraws(false);
    return true;
}
} // namespace fgcheck
