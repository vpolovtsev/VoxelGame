#include "app.hpp"
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
namespace fs = std::filesystem;
constexpr int AtlasEdge = 1280, PhotoWidth = 1792, PhotoHeight = 1152;
constexpr float PhotoAspect = float(PhotoWidth) / PhotoHeight;
enum Cue : unsigned { Roof=1, Crown=2, Paved=4, Earth=8, Wet=16, Rock=32, Green=64, Relief=128, Base=256 };
struct Scene {
    Biome biome;
    const char* region;
    Cue subject, context, contrast;
    const char* groundTarget;
    V3 referenceCamera; // recorded captures/realism/art poses, not rescored after a layout change
};
// One registry drives the native captures, trace and exported review sheets.
constexpr Scene Scenes[] = {
    {Biome::City, "city", Roof, Paved, Crown, "Street junction, mixed roof frontages and rear yards", {104.5f,3.8f,85.5f}},
    {Biome::Desert, "desert", Roof, Relief, Crown, "Settled lots at the transition from dry wash to scrub shelf", {104.5f,3.8f,77.5f}},
    {Biome::Forest, "forest", Crown, Earth, Rock, "Woodland service track and clearing at the edge of a stand", {172.5f,5.3f,141.5f}},
    {Biome::Tundra, "tundra", Roof, Wet, Rock, "Shore-facing settlement, open water or ice and dry rock", {90.5f,3.8f,117.5f}},
    {Biome::Village, "village", Roof, Earth, Green, "Farm-lane frontage at neighboring field interiors", {128.5f,4.8f,45.5f}}
};
constexpr const char* Force[] = {"nato", "china", "russia", "iran"};
static_assert(std::size(Scenes) == size_t(Biome::Count) && std::size(Force) == size_t(Faction::Count));

struct Window {
    HWND handle = CreateWindowExW(0, L"STATIC", L"Fieldglass art capture", WS_OVERLAPPEDWINDOW, 0, 0,
                                  AtlasEdge, AtlasEdge, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ~Window() { if (handle) DestroyWindow(handle); }
};

struct CameraRig {
    Window window;
    Renderer renderer;
    View view;
    fs::path dir;
    std::ostream& out;
    CameraRig(const fs::path& output, std::ostream& trace, const char* folder="art") : dir(output / folder), out(trace) {
        if (!window.handle) throw std::runtime_error("Cannot create art capture window");
        fs::create_directories(dir);
        std::string error;
        if (!renderer.init(window.handle, AtlasEdge, AtlasEdge, error)) throw std::runtime_error(error);
        view.width = view.height = AtlasEdge;
        view.screen = Screen::Setup; // public all-field preview lighting/visibility, without drawing the setup UI
        view.shadows = true;
        view.sampling=renderer.maxSampling()?1:0; // keep atlas plate comparisons at their original photographic setting
        // The optical studies intentionally select their own sampling. Let
        // the production art cameras record the exact player profile as well.
        char tier[16]{};
        const DWORD count=GetEnvironmentVariableA("FIELDGLASS_ART_LIGHTING",tier,sizeof(tier));
        if(count>=sizeof(tier))throw std::runtime_error("Artwork lighting selector too long");
        if(count){
            if(!std::strcmp(tier,"high"))view.nativeLighting=1;
            else if(!std::strcmp(tier,"fast"))view.nativeLighting=0;
            else if(std::strcmp(tier,"film"))throw std::runtime_error("FIELDGLASS_ART_LIGHTING expects high, fast or film");
            view.sampling=0;
        }
        out << "  Production renderer: " << renderer.adapter() << "; full-field preview, shadows on, no HUD. " << dir << '\n';
    }
    void format(int width, int height) {
        if (view.width == width && view.height == height) return;
        std::string error;
        if (!renderer.resize(width, height, error)) throw std::runtime_error(error);
        view.width = width; view.height = height;
    }
    void shoot(Game& g, const std::string& name) {
        const auto path = dir / (name + ".bmp");
        renderer.draw(g, view, 0);
        if (!renderer.capture(path.wstring())) throw std::runtime_error("Production backbuffer capture failed: " + path.string());
        renderer.present(false);
        g.world.acknowledge();
        const Camera& c = view.camera;
        out << "    " << path.filename() << ' ' << view.width << 'x' << view.height << " center XYZ=(" << c.center.x << ','
            << c.center.y << ',' << c.center.z << ") yaw/elevation(rad)=" << c.yaw << '/' << c.elevation
            << " sampling=" << view.sampling << " lighting=" << view.nativeLighting
            << " span=" << c.span << ", footprint at center height (across x along)=" << c.span * view.width / view.height
            << 'x' << c.span / std::sin(c.elevation) << " map units\n";
    }
};

Mat topMaterial(const World& w, V2 p, float top) {
    return w.get(int(p.x / Pitch), int(std::lround(top / Pitch)) - 1, int(p.z / Pitch));
}

// Read the exposed world once per tile. Score a district by separated patches
// of its subject AND a landscape transition, not the largest central prop.
struct SurveyCell { float grade; unsigned cues; };
struct District { V2 center; int occupiedZones, subjectHits; };
District neighborhood(const Game& g, const Camera& c, const Scene& scene) {
    const World& w=g.world;
    std::vector<SurveyCell> survey(size_t(w.size)*w.size);
    for (int z=0; z<w.size; ++z) for (int x=0; x<w.size; ++x) {
        V2 p{x+.5f,z+.5f};
        const float ground=w.ground(p), top=w.height(p), rise=top-ground;
        const Mat m=topMaterial(w,p,top);
        unsigned cues=0;
        if (rise>.65f) {
            if (m==Mat::Leaf || m==Mat::Succulent || (m==Mat::Wood && rise>2.f)) cues|=Crown;
            if (m==Mat::RoofSheet || m==Mat::TileRoof ||
                (rise>1.4f && (m==Mat::Plaster || m==Mat::Steel || m==Mat::Concrete || m==Mat::Brick || m==Mat::Fabric))) cues|=Roof;
        } else {
            if (m==Mat::Asphalt) cues|=Paved;
            if (m==Mat::Soil || m==Mat::Clay || (scene.biome==Biome::Village && m==Mat::Sand) ||
                (scene.biome==Biome::Forest && m==Mat::Aggregate)) cues|=Earth;
            if (m==Mat::Water || m==Mat::Ice) cues|=Wet;
            if (m==Mat::Rock || m==Mat::Bedrock) cues|=Rock;
            if (m==Mat::Grass) cues|=Green;
        }
        survey[x+z*w.size]={ground,cues};
    }
    // A civilian street may lead towards a base: omit its actual footprint
    // from the evidence rather than excluding that whole side of town.
    for (const auto& b:g.buildings) {
        const Stamp& s=b.stamp;
        int x0=std::max(0,s.x0/BrickEdge), z0=std::max(0,s.z0/BrickEdge);
        int x1=std::min(w.size,(s.x1+BrickEdge-1)/BrickEdge), z1=std::min(w.size,(s.z1+BrickEdge-1)/BrickEdge);
        for (int z=z0;z<z1;++z) for (int x=x0;x<x1;++x) survey[x+z*w.size].cues=Base;
    }
    constexpr int cols=12, rows=9;
    struct Probe { int offset, zone; };
    std::array<Probe,cols*rows> probes{};
    const V2 across=xz(c.right()), away=norm(xz(c.up()));
    const float halfW=c.span*PhotoAspect*.5f, halfD=c.span*.5f/std::sin(c.elevation);
    const int marginX=int(std::ceil(std::abs(across.x)*halfW+std::abs(away.x)*halfD))+1;
    const int marginZ=int(std::ceil(std::abs(across.z)*halfW+std::abs(away.z)*halfD))+1;
    for (int j=0;j<rows;++j) for (int i=0;i<cols;++i) {
        V2 d=across*(halfW*((i+.5f)*2/cols-1))+away*(halfD*((j+.5f)*2/rows-1));
        probes[i+j*cols]={int(std::lround(d.x))+w.size*int(std::lround(d.z)),i/(cols/3)+3*(j/(rows/3))};
    }
    District result{};
    float best=-std::numeric_limits<float>::infinity();
    for (int z=marginZ;z<w.size-marginZ;z+=2) for (int x=marginX;x<w.size-marginX;x+=2) {
        const int origin=x+z*w.size;
        std::array<bool,9> zones{};
        int hits=0, context=0, contrast=0, bases=0;
        bool centerBase=false;
        float low=float(WorldHeight), high=0.f;
        for (const auto& p:probes) {
            const auto& s=survey[origin+p.offset];
            if (s.cues&Base) { ++bases; centerBase|=p.zone==4; continue; }
            if (s.cues&scene.subject) { ++hits; zones[p.zone]=true; }
            context+=(s.cues&scene.context)!=0; contrast+=(s.cues&scene.contrast)!=0;
            low=std::min(low,s.grade); high=std::max(high,s.grade);
        }
        if (!hits || centerBase) continue;
        const int spread=int(std::count(zones.begin(),zones.end(),true));
        const float subject=.6f*sat(spread/6.f)+.4f*sat(hits/19.f);
        const float seam=scene.context==Relief?sat((high-low)/2.8f):sat(context/12.f);
        const float score=2.f*std::min(subject,seam)+subject+.5f*seam+.45f*sat(contrast/8.f)-.075f*bases
                        -.0002f*(std::abs(x-w.size/2)+std::abs(z-w.size/2));
        if (score>best) { best=score; result={{x+.5f,z+.5f},spread,hits}; }
    }
    if (!std::isfinite(best)) throw std::runtime_error("No in-bounds civilian district subject on "+g.map.title);
    return result;
}

constexpr float DisplayYaw = -.32f, DisplayElevation = .69f, DisplayTime = 1.25f;
struct Slot {
    Kind kind; float lift, heading;
    float x0=0, x1=0, y0=0, y1=0, radius=0;
    V2 offset{};
};
struct Card {
    const char* prefix;
    std::vector<Slot> slots;
    int columns;
    float span=0;
};

Unit displayUnit(const Slot& s, int owner, V2 p, float land) {
    Unit u;
    u.id = 10000 + Id(s.kind); u.kind = s.kind; u.owner = owner;
    u.pos = u.goal = p; u.y = land + s.lift; u.yaw = u.turret = DisplayYaw + s.heading;
    u.previous = {p, u.y, u.yaw, u.turret}; // no interpolation from (0,0) in a still frame
    u.hp = spec(s.kind).hp;
    u.members = s.kind == Kind::Rifle ? 5 : s.kind == Kind::AntiTank ? 3 : 1;
    return u;
}

// Bound the production Part envelopes for framing ONLY. Neither the renderer's mesh
// data nor the size/pitch of a single part is touched. All four armies use the same
// clearance, lens, camera, light and low, explicitly staged display heights.
void arrange(Card& card, const Camera& c) {
    const V3 right = c.right(), up = c.up();
    const V2 across = xz(right), away = norm(xz(up));
    std::vector<Part> parts;
    float cellW=0, cellH=0;
    for (Slot& s : card.slots) {
        auto u = displayUnit(s, 0, {}, -s.lift);
        for (int f=0; f<int(Faction::Count); ++f) {
            parts.clear(); unitParts(u, Faction(f), teamColor(0,0,0), DisplayTime, parts);
            if (parts.empty()) throw std::runtime_error("No production model for a staged subject");
            for (const auto& p : parts) {
                const float r = len(p.half); // conservative under any authored mesh rotation
                float x = dot(p.center,right), y = dot(p.center,up);
                s.x0=std::min(s.x0,x-r); s.x1=std::max(s.x1,x+r);
                s.y0=std::min(s.y0,y-r); s.y1=std::max(s.y1,y+r);
                s.radius=std::max(s.radius,len(xz(p.center))+r);
            }
        }
        cellW=std::max(cellW,s.x1-s.x0); cellH=std::max(cellH,s.y1-s.y0);
    }
    cellW += .50f; cellH += .48f;
    const int rows = int(card.slots.size()) / card.columns;
    card.span = std::max((card.columns * cellW + .8f) / PhotoAspect, rows * cellH + .65f);
    for (size_t i=0; i<card.slots.size(); ++i) {
        Slot& s=card.slots[i];
        float x=(int(i)%card.columns - (card.columns-1)*.5f)*cellW - (s.x0+s.x1)*.5f;
        float upOffset=(int(i)/card.columns - (rows-1)*.5f)*cellH - (s.y0+s.y1)*.5f;
        s.offset=across*x + away*((upOffset-s.lift*up.y)/std::sin(c.elevation));
    }
}

// Find an actual level outdoor hardstand with some background relief. Test visibility
// toward the lens from each subject's footprint; a tall foreground roof must not win
// simply because the floor beneath the units is flat. Leave the generated world intact.
V2 yard(const World& w, const Camera& c, const std::array<Card,2>& cards) {
    const V2 across=xz(c.right()), away=norm(xz(c.up()));
    const V3 back=c.back();
    float reach=0;
    for (const auto& card:cards) for (const auto& s:card.slots) reach=std::max(reach,len(s.offset)+s.radius);
    const float margin=reach+6.f, rayLength=WorldHeight/back.y;
    V2 result{}; float best=-std::numeric_limits<float>::infinity();
    for (float z=margin; z<w.size-margin; z+=1.5f) for (float x=margin; x<w.size-margin; x+=1.5f) {
        V2 p{x,z}; float ground=w.ground(p);
        const Mat groundMat=topMaterial(w,p,ground);
        if (w.height(p)>ground+Pitch) continue;
        // A street/yard edge in the back of the frame gives scale while keeping the foreground quiet.
        float score=0;
        for (int j=0;j<2;++j) for (int i=-3;i<=3;++i) {
            V2 q=p+away*(reach+1.5f+j*1.7f)+across*(i*1.3f);
            if (q.x<=0 || q.z<=0 || q.x>=w.size || q.z>=w.size) continue;
            float top=w.height(q);
            score+=std::min(2.f,top-w.ground(q));
            if (topMaterial(w,q,top)!=groundMat) score+=.25f;
        }
        score-=.003f*len(p-V2{w.size*.5f,w.size*.5f});
        if (score<=best) continue;
        bool clear=true;
        for (const auto& card:cards) for (const auto& s:card.slots) {
            if (!clear) break;
            V2 base=p+s.offset;
            const int n=std::max(1,int(std::ceil(s.radius/.75f)));
            for (int j=-n; j<=n && clear; ++j) for (int i=-n;i<=n;++i) {
                V2 q=base+V2{i*s.radius/n,j*s.radius/n};
                float h=w.ground(q);
                if (std::abs(h-ground)>.25f || w.height(q)>h+Pitch ||
                    w.cast({{q.x,h+Pitch,q.z},back},rayLength).hit) { clear=false; break; }
            }
        }
        if (clear) { best=score; result=p; }
    }
    if (!std::isfinite(best)) throw std::runtime_error("Could not frame an unobstructed generated outdoor display yard");
    return result;
}

void portraits(Game& g, CameraRig& rig) {
    std::array<Card,2> cards{{
        {"motorpool", {{Kind::Tank,0,.94f},{Kind::Artillery,0,.94f},{Kind::Plane,.38f,.85f},{Kind::Heli,.52f,1.02f}}, 2},
        {"field-team", {{Kind::Rifle,0,.52f},{Kind::AntiTank,0,.60f},{Kind::Jammer,0,.96f},
                        {Kind::Recon,.66f,.68f},{Kind::Loiter,.72f,.83f},{Kind::FPV,.70f,.72f}}, 3}
    }};
    Camera& c = rig.view.camera;
    c.yaw=DisplayYaw; c.elevation=DisplayElevation; rig.view.realTime=DisplayTime;
    for (auto& card:cards) arrange(card,c);
    V2 p=yard(g.world,c,cards); c.center={p.x,g.world.ground(p),p.z};
    rig.out << "  ROSTER ONLY: staged units, not deployment/gameplay. Unmodified generated city yard at (" << p.x << ',' << p.z
            << "); production parts, finishes, world scale and team marks. Fixed low display poses. No simulation tick after staging.\n";
    for (int f=0;f<int(Faction::Count);++f) {
        auto it=std::find_if(g.players.begin(),g.players.end(),[f](const Player& player){return int(player.faction)==f;});
        if (it==g.players.end()) throw std::runtime_error("Requested faction missing from 3v3 art field");
        const int owner=int(it-g.players.begin());
        for (const auto& card:cards) {
            c.span=card.span; g.units.clear();
            rig.out << "    " << label(Faction(f)) << " slot=" << owner << " order (bottom row first, left to right):";
            for (const auto& s:card.slots) {
                V2 q=p+s.offset;
                g.units.push_back(displayUnit(s,owner,q,g.world.ground(q)));
                rig.out << ' ' << unitName(s.kind,Faction(f)) << ';';
            }
            rig.out << '\n'; rig.shoot(g,std::string(card.prefix)+'-'+Force[f]);
            const Camera overview=c;
            // Keep the actual yard and production unit, but don't let
            // neighbors from the contact sheet intrude into a close-up.
            std::vector<Unit> lineup;lineup.swap(g.units);
            g.units.reserve(1);
            for(auto& subject:lineup){
                g.units.clear();
                const auto& u=g.units.emplace_back(std::move(subject));
                const bool person=u.kind==Kind::Rifle || u.kind==Kind::AntiTank;
                const bool small=u.kind==Kind::Recon||u.kind==Kind::Loiter||u.kind==Kind::FPV;
                c.yaw=u.yaw+.57f;c.elevation=person?.37f:.52f;
                c.center={u.pos.x,u.y+(small?.06f:person?.29f:.42f),u.pos.z};
                c.span=person?1.55f:small?1.15f:3.3f;
                rig.shoot(g,std::string("detail-")+Force[f]+'-'+std::to_string(int(u.kind)));
                // A kit can share its uniform with another role while the
                // loaded pose, keep-clear envelope and straps still differ.
                c.yaw+=Pi;
                rig.shoot(g,std::string("reverse-")+Force[f]+'-'+std::to_string(int(u.kind)));
            }
            c=overview;
        }
    }
}

// A separate empty Game supplies the shipping renderer; no skirmish, roster
// or player save is constructed or modified for this controlled study.
void surfaceStudy(CameraRig& rig) {
    Game g;
    constexpr int size=28;
    constexpr V2 house{13.5f,13.5f};
    constexpr float yaw=-.40f;
    constexpr uint32_t houseSeed=17091, cornerSeed=31701, vergeSeed=31702;
    g.config.biome=Biome::Village; g.config.climate=Climate::Clear; g.config.seed=houseSeed;
    g.air.wind={0,0};
    World& w=g.world;
    w.reset(size);
    const V2 front{std::sin(yaw),std::cos(yaw)}, right{front.z,-front.x};
    auto local=[&](float u,float v){return house+right*u+front*v;};
    auto laneEdge=[](float u){return 2.82f+.16f*std::sin(.73f*u);};
    {
        std::vector<Tile> tiles(size*size);
        for (int z=0;z<size;++z) for (int x=0;x<size;++x) {
            V2 d=V2{x+.5f,z+.5f}-house;
            tiles[x+size*z]={3.1f+.045f*d.x-.032f*d.z+.09f*std::sin(.42f*d.x+.3f*d.z),Mat::Grass};
        }
        w.fillTerrain(tiles);
    }
    for (int z=0;z<size*BrickEdge;++z) for (int x=0;x<size*BrickEdge;++x) {
        V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch}, d=p-house;
        const float across=dot(d,front)-laneEdge(dot(d,right));
        if (across<-.46f || across>3.2f) continue;
        int y=int(std::lround(w.ground(p)/Pitch))-1;
        bool asphalt=across>=0 && across<2.80f;
        w.set(x,y,z,asphalt?Mat::Asphalt:Mat::Soil);
        if (asphalt) w.set(x,y-1,z,Mat::Asphalt);
    }
    const float floor=w.ground(house);
    w.prop(Prop::House,house,yaw,houseSeed);
    w.freezeSurvey();
    rig.format(1344,840); rig.view.realTime=0;
    Camera& c=rig.view.camera;
    V2 framing=local(.38f,.80f);
    c.center={framing.x,floor+1.08f,framing.z}; c.yaw=.44f; c.elevation=.56f; c.span=7.25f;
    rig.out << "  Construction/destruction study: shipping renderer, controlled prop not skirmish. Original inclined-roof"
            << " House, seed=" << houseSeed << ", XZ=(" << house.x << ',' << house.z << "), prop yaw=" << yaw
            << ", gently sloping lawn and fine-grid asphalt/soil verge. Same camera, light and clear weather in both frames.\n";
    rig.shoot(g,"surface-intact");

    auto fabric=[&]{
        std::array<int,int(Mat::Count)> count{};
        // Fixed volume around the house, including the eaves and veranda.
        for (int z=int((house.z-3.5f)/Pitch);z<int((house.z+3.5f)/Pitch);++z)
            for (int x=int((house.x-3.5f)/Pitch);x<int((house.x+3.5f)/Pitch);++x)
                for (int y=int((floor-.5f)/Pitch);y<int((floor+5.f)/Pitch);++y) ++count[int(w.get(x,y,z))];
        return count;
    };
    auto roofing=[](Mat m){return m==Mat::TileRoof || m==Mat::RoofSheet;};
    auto facade=[](Mat m){return m==Mat::Wood || m==Mat::Brick || m==Mat::Plaster || m==Mat::Glass;};
    const auto intact=fabric();
    const V2 corner=local(1.04f,.82f);
    const Pixel px=c.project({corner.x,w.height(corner)-Pitch*.35f,corner.z},rig.view.width,rig.view.height);
    auto ray=[&](float x,float y){return c.ray(x,y,rig.view.width,rig.view.height);};
    const Ray atCorner=ray(px.x,px.y);
    const Hit roof=w.cast(atCorner,CameraDepthRange);
    if (!roof.hit || !roofing(roof.material)) throw std::runtime_error("Camera-facing roof corner is not exposed in surface-intact.bmp");
    struct Sight { Ray r; float depth; };
    std::vector<Sight> frontFace;
    for (int j=-4;j<=4;++j) for (int i=-5;i<=5;++i) {
        Ray r=ray(px.x+i*14.f,px.y+j*14.f);
        Hit h=w.cast(r,CameraDepthRange);
        if (h.hit && (roofing(h.material)||facade(h.material))) frontFace.push_back({r,h.distance});
    }
    const V2 verge=local(1.8f,laneEdge(1.8f)-.06f);
    const V3 roadHit{verge.x,w.ground(verge)-Pitch*.25f,verge.z};
    struct Grade { V2 p; float y; Mat coat; };
    std::vector<Grade> originalGrade;
    for (int z=int((verge.z-1.2f)/Pitch);z<=int((verge.z+1.2f)/Pitch);++z)
        for (int x=int((verge.x-1.2f)/Pitch);x<=int((verge.x+1.2f)/Pitch);++x) {
            V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch}, d=p-verge;
            if (dot(d,d)>1.2f*1.2f) continue;
            float y=w.ground(p);
            Mat coat=topMaterial(w,p,y);
            if (w.height(p)==y && (coat==Mat::Asphalt || coat==Mat::Soil)) originalGrade.push_back({p,y,coat});
        }
    w.impact(roof.cellCenter,atCorner.dir,3.35f,Blow::Blast,cornerSeed);
    w.impact(roadHit,{0,-1,0},2.85f,Blow::Blast,vergeSeed);
    w.step(4.f,g.air); // 40 deterministic production world ticks, including physical collapse and debris deposition
    w.effects.clear(); // don't present four seconds of already elapsed particle events as a new flash
    rig.shoot(g,"surface-breached");

    const auto breached=fabric();
    int opened=0;
    for (const Sight& s:frontFace) {
        Hit h=w.cast(s.r,CameraDepthRange);
        opened+=!h.hit || h.distance>s.depth+4*Pitch;
    }
    int cutAsphalt=0, cutSoil=0;
    float deepest=0, oldGrade=0, newGrade=0; V2 crater{};
    for (const Grade& s:originalGrade) {
        float y=w.ground(s.p), drop=s.y-y;
        if (drop<Pitch) continue;
        if (s.coat==Mat::Asphalt) ++cutAsphalt; else ++cutSoil;
        if (drop>deepest) { deepest=drop; oldGrade=s.y; newGrade=y; crater=s.p; }
    }
    int roofBefore=0, roofAfter=0, wallBefore=0, wallAfter=0;
    for (int i=0;i<int(Mat::Count);++i) {
        if (roofing(Mat(i))) { roofBefore+=intact[i]; roofAfter+=breached[i]; }
        if (facade(Mat(i))) { wallBefore+=intact[i]; wallAfter+=breached[i]; }
    }
    rig.out << "    Controlled game impulses: roof corner XYZ=(" << roof.cellCenter.x << ',' << roof.cellCenter.y << ',' << roof.cellCenter.z
            << "), seed=" << cornerSeed << "; verge XYZ=(" << roadHit.x << ',' << roadHit.y << ',' << roadHit.z << "), seed=" << vergeSeed
            << "; settled 4.0 s. Intact -> settled roof voxels " << roofBefore << " -> " << roofAfter
            << " (tile " << intact[int(Mat::TileRoof)] << " -> " << breached[int(Mat::TileRoof)]
            << "; sheet " << intact[int(Mat::RoofSheet)] << " -> " << breached[int(Mat::RoofSheet)] << "); wall/porch/glass "
            << wallBefore << " -> " << wallAfter << "; camera rays seeing at least four cells deeper " << opened << '/' << frontFace.size()
            << ". Lowered verge columns: asphalt=" << cutAsphalt << ", soil=" << cutSoil
            << "; deepest XZ=(" << crater.x << ',' << crater.z << "), original floor " << oldGrade << " -> " << newGrade
            << ", drop=" << deepest << " map units.\n";
    if (!roofAfter || roofAfter>=roofBefore || !wallAfter || wallAfter>=wallBefore || opened<9 ||
        !cutAsphalt || !cutSoil || deepest<2*Pitch)
        throw std::runtime_error("Surface study did not expose a partial camera-facing breach and a settled two-material crater");
}
} // namespace

bool art(const std::filesystem::path& output, std::ostream& out) {
    CameraRig rig(output,out);
    std::ofstream layouts(rig.dir/"layouts.csv");
    layouts.exceptions(std::ios::badbit | std::ios::failbit);
    layouts << "region,mapUnits,frameUnits,seed,side,map,weather,groundX,groundZ,groundYaw,groundElevation,groundAcross,groundDepth,groundTarget,referenceX,referenceY,referenceZ\n"
            << std::fixed << std::setprecision(2);
    Game g; Config cfg;
    cfg.seed=17091; cfg.side=3; cfg.mode=Mode::Teams; cfg.climate=Climate::Clear; cfg.faction=Faction::NATO;
    out << std::fixed << std::setprecision(2) << "  Camera fixture: 3v3 teams, seed=" << cfg.seed
        << ", clear, t=0. Overhead north=-Z up, east=+X right; no image transform.\n";
    surfaceStudy(rig);
    for (const Scene& scene:Scenes) {
        cfg.biome=scene.biome; g.start(cfg);
        rig.format(AtlasEdge,AtlasEdge); rig.view.realTime=0;
        Camera& c=rig.view.camera;
        float middle=g.world.size*.5f; c.center={middle,g.world.ground({middle,middle}),middle};
        c.elevation=Pi*.5f; c.yaw=0; c.span=g.world.size+2.f;
        out << "  " << g.map.title << " | " << label(cfg.biome) << " | " << label(g.air.weather)
            << " | extent=" << g.world.size << " | overhead margin=1 map unit each edge\n";
        const float surveySpan=c.span;
        rig.shoot(g,std::string(scene.region)+"-overhead");
        rig.format(PhotoWidth,PhotoHeight);
        c.yaw=.68f; c.elevation=.87f; c.span=26.f;
        c.center=scene.referenceCamera;
        rig.shoot(g,std::string(scene.region)+"-matched");
        const auto district=neighborhood(g,c,scene);
        V2 p=district.center;
        c.center={p.x,g.world.ground(p)+.8f,p.z};
        out << "    Ground target: " << scene.groundTarget << "; subject at " << district.subjectHits
            << "/108 probes across " << district.occupiedZones << "/9 frame zones\n";
        rig.shoot(g,std::string(scene.region)+"-ground");
        layouts << scene.region << ',' << g.world.size << ',' << surveySpan << ',' << g.config.seed << ',' << g.config.side
                << ',' << std::quoted(g.map.title,'"','"') << ',' << label(g.air.weather) << ',' << p.x << ',' << p.z
                << ',' << c.yaw << ',' << c.elevation << ',' << c.span*PhotoAspect << ',' << c.span/std::sin(c.elevation)
                << ',' << std::quoted(scene.groundTarget,'"','"') << ',' << scene.referenceCamera.x << ',' << scene.referenceCamera.y << ',' << scene.referenceCamera.z << '\n';
        if (cfg.biome==Biome::City) portraits(g,rig); // untouched atlas/crop already captured; next Game::start resets units
    }
    layouts.close();
    return true;
}
} // namespace fgcheck

#include "street_study.inl"
#include "relief_study.inl"
#include "field_photos.inl"
