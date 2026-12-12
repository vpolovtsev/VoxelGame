#include "native_driver.hpp"
#include "../src/freight_pose.hpp"
#include <fstream>
#include <iomanip>
#include <iterator>
#include <ostream>

namespace fgcheck {
namespace {
std::ostream& operator<<(std::ostream& out, V2 p) { return out << '(' << p.x << ',' << p.z << ')'; }
std::ostream& operator<<(std::ostream& out, Pixel p) { return out << '(' << p.x << ',' << p.y << ')'; }

void identify(std::ostream& out) {
    wchar_t path[32768];
    const auto n = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
    require(n && n < std::size(path), "Could not identify the running FieldglassCheck");
    std::ifstream image(fs::path(path), std::ios::binary);
    uint64_t hash = 14695981039346656037ULL;
    char bytes[8192];
    while (image) {
        image.read(bytes, sizeof bytes);
        for (std::streamsize i = 0; i < image.gcount(); ++i)
            hash = (hash ^ static_cast<unsigned char>(bytes[i])) * 1099511628211ULL;
    }
    require(image.eof() && !image.bad(), "Could not fingerprint the complete executable");
    out << "  Executable: " << fs::path(path) << " fnv1a64=" << std::hex << hash << std::dec << '\n';
}

struct FieldPoint { Pixel pixel; V2 ground; };

struct RoadGrade {
    int low=WorldHeight*BrickEdge, high=0, surveyError=0, obstructions=0;
};
struct RepairWatch {
    int orders=0;
    bool waiting=false;
    V2 stopped{};
    LaunchPhase phase=LaunchPhase::Idle;
    float elapsed=0;
};

struct Journey {
    Driver d;
    const Game& g;
    const View& v;
    std::ostream& out;
    Id producer = 0, trench = 0, bunker = 0, runner = 0;
    std::vector<Id> starters;
    V2 home{}, flank{}, station{}, yard{};
    size_t central = 0;
    float lastDraw = 0;
    int attempt = 0, reliefOrders = 0;

    Journey(const fs::path& output, std::ostream& stream)
        : d(fs::absolute(output)), g(d.app.match()), v(d.app.view()), out(stream) {}

    void photo(const std::string& stage) {
        const fs::path name("expansion-" + stage + ".bmp");
        d.capture(name.c_str());
        out << "    frame t=" << g.time << ' ' << d.dir / name << '\n';
    }
    void flightPhoto(const std::string& stage) { photo("flight" + std::to_string(attempt) + '-' + stage); }
    void state(const char* event) const {
        out << "  " << event << " at t=" << g.time << " screen=" << int(v.screen) << " result=" << int(g.status);
        if (!g.players.empty()) out << " bank=" << g.players[0].credits << " income=" << g.players[0].income;
        if (central < g.sectors.size()) {
            const auto& s = g.sectors[central];
            out << " flag(team/present/claim/progress)=" << s.team << '/' << s.present << '/' << s.claim << '/' << s.progress;
        }
        out << " job=" << phaseName(g.orbit.phase) << " owner=" << g.orbit.owner << " seconds=" << g.orbit.elapsed
            << '/' << g.orbit.duration << " freight=" << g.orbit.cargo << " health=" << g.orbit.health
            << " laneBlocked=" << g.orbit.laneBlocked << " desk=" << v.orbitalDesk << " toast='" << v.toast << "'\n";
    }
    void tick() {
        require(g.status == Status::Running && v.screen == Screen::Battle, "Match ended before the next objective");
        const float before = g.time;
        d.pump();
        d.app.advance(.18f); // The shipping frame's capped clock: never step/mutate the Game directly.
        require(g.time > before, "Battle clock stopped");
        if (g.time - lastDraw >= 1.8f || v.screen != Screen::Battle) {
            d.draw();
            lastDraw = g.time;
        }
    }
    void key(UINT keycode, bool down) { SendMessageW(d.app.window(), down ? WM_KEYDOWN : WM_KEYUP, keycode, 0); }
    void remember(char n) { key(VK_CONTROL,true); d.press(n); key(VK_CONTROL,false); }
    void closeDesk() {
        if (v.orbitalDesk) { d.press('L'); require(!v.orbitalDesk, "L did not dismiss the orbital desk"); }
    }
    void openDesk(bool button = false) {
        if (v.orbitalDesk) return;
        auto saved = v.selected;
        if (button) d.button(UiCmd::Spaceport); else d.press('L');
        V2 middle = (g.map.launchPad + g.map.satelliteWorks) * .5f;
        require(v.orbitalDesk && v.selected == saved && len(xz(v.camera.center)-middle) < .1f,
                "Spaceport control failed to frame both sites or discarded the field selection");
    }
    void chart(V2 at) { d.mapCenter(at * (1.f / g.world.size)); }
    bool field(V2 at, FieldPoint& result) const {
        const float y = g.visibleTo(0, at) ? g.world.ground(at) : g.world.surveyedGround(at);
        auto p = d.screen(at,y);
        p = {std::round(p.x),std::round(p.y)};
        if (!d.exposed(p)) return false;
        const auto ray = v.camera.ray(p.x,p.y,v.width,v.height);
        const auto hit = pickField(g,ray); // Same live/survey choice as the normal player reticle.
        if (!hit.hit) return false;
        result = {p,xz(hit.point + ray.dir * (.03f*Pitch))};
        return len(result.ground-at) < .65f;
    }
    FieldPoint destination(V2 at) {
        FieldPoint target;
        auto find = [&] {
            for (float radius : {0.f, .7f, 1.4f}) {
                for (int i = 0; i < (radius ? 12 : 1); ++i) {
                    const float a = 2*Pi*i/12;
                    if (field(at + V2{std::cos(a),std::sin(a)}*radius,target)) return true;
                }
            }
            return false;
        };
        if (!find()) { chart(at); require(find(), "No exposed field pixel near the ordered destination"); }
        return target;
    }
    void deploy() {
        require(v.screen == Screen::Setup, "Expected a fresh, disposable skirmish");
        d.choose(UiCmd::Biome,int(Biome::Desert));
        d.choose(UiCmd::Mode,int(Mode::Teams));
        d.choose(UiCmd::Side,1);
        d.choose(UiCmd::Faction,int(Faction::Russia));
        d.choose(UiCmd::Climate,int(Climate::Clear));
        const auto seed = v.draft.seed;
        d.button(UiCmd::Start);
        require(v.screen == Screen::Battle && g.status == Status::Running && g.time == 0 && g.players.size() == 2 &&
                g.config.side == 1 && g.config.mode == Mode::Teams && g.config.biome == Biome::Desert &&
                g.config.faction == Faction::Russia && g.config.seed == seed && g.air.weather == Weather::Clear,
                "Briefing did not deploy the selected clear desert 1v1");
        d.press('P'); d.speed(4); d.button(UiCmd::Resume);
        require(BattlePaces[v.pace].rate == 4 && v.screen == Screen::Battle, "4x simulation not available via Pause / Resume");
        out << "  Fresh 1v1 " << g.map.title << " / " << label(g.config.biome) << " / " << label(g.config.faction)
            << " / clear, seed=" << seed << " size=" << g.world.size << " bank=" << g.players[0].credits
            << " 4x sound off, client=" << v.width << 'x' << v.height << " shadows=" << v.shadows
            << " sampling=" << v.sampling << " adapter=" << d.app.adapter() << " captures=" << d.dir << '\n';
        const V2 base = g.map.starts.front(), pad = g.map.launchPad;
        require(g.sectors.size() >= 3 && len(pad-g.map.satelliteWorks)>5, "Missing central sector or distinct satellite works");
        auto nearest = [&](V2 p) { return std::min_element(g.sectors.begin(),g.sectors.end(),[&](auto& a,auto& b){
            return len(a.pos-p)<len(b.pos-p);
        }); };
        const auto port = nearest(pad);
        require(len(port->pos-pad)<.25f && port->team<0 && spaceportTeam(g)<0, "Port did not start as a neutral capture site");
        central = size_t(port-g.sectors.begin());
        home = nearest(base)->pos;
        // Give the first new squad a second income site on our side of the map.
        float best = 1.e9f;
        for (const auto& s : g.sectors) {
            if (len(s.pos-home)<s.radius || len(s.pos-pad)<s.radius) continue;
            const float distance = len(s.pos-base);
            if (distance<best) { best=distance; flank=s.pos; }
        }
        require(best < 1.e9f, "No second income site for the opening rally");
        V2 lane = norm(pad-g.map.satelliteWorks);
        station = pad + V2{-lane.z,lane.x} * (port->radius*.43f);
        for (const auto& u : g.units) if (u.owner==0 && u.hp>0 && !spec(u.kind).airborne) starters.push_back(u.id);
        require(starters.size()>=2, "Expected a player ground group at deployment");
    }

    Id fortify(Build kind) {
        const auto& s = spec(kind);
        d.button(UiCmd::Build,int(kind));
        require(v.aiming==Action::Build && v.blueprint==kind,"Construction button did not arm its blueprint");
        const V2 ahead = norm(g.map.launchPad-home), side{ahead.z,-ahead.x};
        FieldPoint site;
        bool located=false;
        // Keep the route through the supply flag open; put works on opposite shoulders.
        for (float r : {3.1f,2.2f,4.f,1.2f}) {
            for (int j=0; j<32 && !located; ++j) {
                const float a = 2*Pi*((j+1)/2)*(j%2 ? 1.f : -1.f)/32;
                const V2 dir = (side*std::cos(a)+ahead*std::sin(a))*(kind==Build::Trench?1.f:-1.f);
                if (!field(home+dir*r,site) || !g.canBuild(0,kind,site.ground,v.buildYaw)) continue;
                located=true;
            }
            if (located) break;
        }
        require(located,std::string("No legal, visible plot on the home flag for ")+s.name);
        d.mouse(WM_MOUSEMOVE,site.pixel); d.app.advance(0);
        require(v.pointValid && len(v.point-site.ground)<Pitch,"Preview and field picker disagreed on the construction site");
        struct Column { int x,z,y; float floor,top; Mat old; };
        std::array<Column,9> probes{};
        const V2 at=v.point, forward{std::sin(v.buildYaw),std::cos(v.buildYaw)}, right{forward.z,-forward.x};
        int k=0;
        for (int z : {-1,0,1}) for (int x : {-1,0,1}) {
            V2 q=at+right*(x*s.half.x*.45f)+forward*(z*Pitch);
            const float floor=g.world.ground(q);
            int vx=int(q.x/Pitch),vz=int(q.z/Pitch),vy=int(floor/Pitch)-2;
            probes[k++]={vx,vz,vy,floor,g.world.height(q),g.world.get(vx,vy,vz)};
        }
        const float bank=g.players[0].credits;
        d.click(site.pixel);
        auto b=std::find_if(g.buildings.begin(),g.buildings.end(),[&](const Building& b){
            return b.kind==kind && b.owner==0 && len(b.pos-at)<Pitch;
        });
        require(b!=g.buildings.end() && std::abs(bank-g.players[0].credits-s.cost)<.03f,
                std::string("HUD placement did not create and charge for ")+s.name+": "+v.toast);
        const Id siteId=b->id;
        require(b->progress<1 && (kind==Build::Trench
                    ? g.world.get(probes[4].x,probes[4].y,probes[4].z)==probes[4].old
                    : b->stamp.y1*Pitch<=g.world.ground(at)+.25f),
                "Placement delivered the finished excavation or roof before its crew worked");
        photo(kind==Build::Trench?"01a-trench-first-cut":"01b-bunker-first-pour");
        for(float deadline=g.time+s.seconds+2.f;g.time<deadline;){
            const auto* live=g.building(siteId);
            require(live!=nullptr,"Fieldwork lost before handover");
            if(live->progress>=1)break;
            tick();
        }
        const auto* complete=g.building(siteId);
        require(complete&&complete->progress>=1,"Fieldwork never reached handover");
        int excavated=0,roof=0;
        float deepest=0,tallest=0;
        for (const auto& c:probes) {
            V2 q{(c.x+.5f)*Pitch,(c.z+.5f)*Pitch};
            float drop=c.floor-g.world.ground(q);
            if(c.old!=Mat::Air && g.world.get(c.x,c.y,c.z)==Mat::Air && drop>=Pitch){++excavated;deepest=std::max(deepest,drop);}
            auto h=g.world.cast({{q.x,WorldHeight+.5f,q.z},{0,-1,0}},WorldHeight+1.f);
            if(h.hit && h.material!=Mat::Air && h.point.y>c.top+2*Pitch && g.world.belongs(complete->stamp,h.cellCenter)){
                ++roof; tallest=std::max(tallest,h.point.y-c.top);
            }
        }
        out << "  HQ / Build " << s.name << " / LMB " << site.pixel << " -> #" << siteId << " at " << complete->pos
            << " bank " << bank << " -> " << g.players[0].credits << "; subterranean solid->air columns=" << excavated
            << " deepest cut=" << deepest << "; new owned overhead voxel contacts=" << roof << " rise=" << tallest << '\n';
        require(kind==Build::Trench ? excavated>=2 : roof>=2,
                kind==Build::Trench ? "Trench failed to open and lower previously solid ground" : "Bunker has no physical raised roof over the former ground");
        return siteId;
    }
    void fieldworks() {
        d.press('H'); chart(home);
        photo("01-before-fieldworks");
        trench=fortify(Build::Trench); bunker=fortify(Build::Bunker);
        photo("02-placed-fieldworks");
    }
    void selectProduction() {
        auto b=std::find_if(g.buildings.begin(),g.buildings.end(),[](const Building& b){return b.owner==0 && b.kind==Build::Barracks && b.progress>=1;});
        require(b!=g.buildings.end(),"No operational barracks at deployment");
        producer=b->id;
        d.press('H');
        for(int z:{0,-1,1}) for(int x:{0,1,-1}) {
            V2 q=b->pos+V2{float(x),float(z)}*.66f;
            auto p=d.screen(q,g.world.height(q)-.02f);
            if(!d.exposed(p)) continue;
            d.click(p);
            if(v.building==producer){ remember('2');return; }
        }
        require(false,"Could not select the player's production building through its roof");
    }
    void producerDesk() {
        closeDesk(); d.press('2');
        require(v.building==producer && g.building(producer),"Player lost the barracks or its saved command group");
    }
    void rally(V2 at) {
        auto p=destination(at);
        d.button(UiCmd::Rally); d.click(p.pixel);
        const auto* b=g.building(producer);
        require(b && len(b->rally-p.ground)<Pitch,"Rally click did not change the production destination");
        out << "  Barracks / Rally / LMB " << p.pixel << " -> " << b->rally << '\n';
    }
    void buyUnit(Kind kind) {
        const size_t n=g.building(producer)->queue.size();
        d.button(UiCmd::Train,int(kind));
        const auto& queue=g.building(producer)->queue;
        require(queue.size()==n+1 && queue.back().kind==kind,"Reinforcement purchase refused: "+v.toast);
        out << "  Barracks / train " << unitName(kind,g.config.faction) << " t=" << g.time << " bank=" << g.players[0].credits << '\n';
    }
    void selectStarters() {
        d.press('H');
        Pixel lo{float(v.width),float(v.height)},hi{};
        for(Id id:starters){
            const auto& u=*g.unit(id); auto pose=g.pose(u); auto p=d.screen(pose.pos,pose.y+.38f);
            lo.x=std::min(lo.x,p.x-5);lo.y=std::min(lo.y,p.y-5);hi.x=std::max(hi.x,p.x+5);hi.y=std::max(hi.y,p.y+5);
        }
        require(d.exposed(lo) && d.exposed(hi),"Starting troops obscured by the command HUD");
        d.mouse(WM_LBUTTONDOWN,lo,MK_LBUTTON);d.mouse(WM_MOUSEMOVE,hi,MK_LBUTTON);d.mouse(WM_LBUTTONUP,hi);d.draw();
        require(v.selected.size()==starters.size() && std::all_of(starters.begin(),starters.end(),[&](Id id){
            return std::find(v.selected.begin(),v.selected.end(),id)!=v.selected.end();
        }),"Viewport drag did not select the actual player ground group");
        remember('1');
        out << "  Box select " << lo << ".." << hi << ":";
        for(Id id:v.selected)out << " #" << id << '=' << unitName(g.unit(id)->kind,g.config.faction) << '@' << g.unit(id)->pos;
        out << '\n';
    }
    void moveToPort(V2 destinationPoint) {
        auto p=destination(destinationPoint);
        d.click(p.pixel,true);
        bool accepted=false;
        for(Id id:v.selected) if(auto u=g.unit(id);u && u->moving && len(u->goal-g.map.launchPad)<g.sectors[central].radius) accepted=true;
        require(accepted,"RMB did not give a selected ground unit a destination inside the pad sector: "+v.toast);
        out << "  Group / RMB " << p.pixel << " -> sector approach " << p.ground << '\n';
    }
    void opening() {
        selectProduction(); chart(flank); rally(flank); buyUnit(Kind::Rifle); buyUnit(Kind::AntiTank);
        selectStarters(); openDesk(true);
        for(V2 at:{g.map.launchPad,g.map.satelliteWorks}){
            auto p=d.screen(at,g.world.surveyedGround(at));
            require(d.exposed(p),"Central site covered or out of frame after using the spaceport button");
        }
        Pixel p;
        require(!d.find(UiCmd::OrbitOrder,int(OrbitOrder::BuildRecon),p),"Neutral port offered an actionable paid satellite");
        out << "  Spaceport button: neutral pad=" << g.map.launchPad << " works=" << g.map.satelliteWorks
            << " focus=" << xz(v.camera.center) << " span=" << v.camera.span << "; purchase unavailable\n";
        photo("03-central-sites"); moveToPort(station);
        // Start the long march and production before waiting for the two
        // construction crews. Neither job needs the field group to stay home.
        fieldworks();
        // The first reinforcement follows the original flank rally. Re-point further production, not its unit state.
        while(!runner && g.time<18){
            tick();
            for(const auto& u:g.units) if(u.owner==0 && u.kind==Kind::Rifle && std::find(starters.begin(),starters.end(),u.id)==starters.end()) runner=u.id;
        }
        require(runner!=0,"First purchased squad never left the barracks");
        const auto* t=g.building(trench);const auto* b=g.building(bunker);
        require(t && b && t->progress>=1 && b->progress>=1 && g.world.integrity(t->stamp)>0 && g.world.integrity(b->stamp)>0,
                "Paid fieldworks did not complete as live structures");
        out << "  PASS fieldworks: completed #" << trench << " / #" << bunker << " at t=" << g.time << '\n';
        // Marshal later squads in open ground between the HQ and the home
        // flag. Sending them straight north from the barracks points every
        // exit at the same narrow gap beside the neighbouring buildings.
        const V2 rear=norm(g.map.starts.front()-home),side{rear.z,-rear.x};
        bool found=false;
        for(float offset:{0.f,2.f,-2.f,4.f,-4.f}){
            FieldPoint p;
            if(!field(home+rear*3.6f+side*offset,p) || !g.visibleTo(0,p.ground))continue;
            bool open=true;
            for(V2 d:{V2{},rear,side,rear*(-1.f),side*(-1.f)})
                if(!g.world.passable(p.ground+d,true)){open=false;break;}
            if(open){yard=p.ground;found=true;break;}
        }
        require(found,"No clear, visible assembly point on the home approach");
        producerDesk();rally(yard);d.press('1');openDesk();
    }
    void supply(bool purchased) {
        const auto* b=g.building(producer);
        if(!b || b->queue.size()>=2)return;
        size_t fielded=b->queue.size();
        float march=1.e9f;
        for(const auto& u:g.units) if(u.owner==0 && u.id!=runner && !spec(u.kind).airborne && u.hp>0){
            ++fielded;
            march=std::min(march,len(u.pos-station)/spec(u.kind).speed);
        }
        // A replacement ordered at capture would spend the whole launch
        // crossing the map. Send relief now, reserving the commission by ETA.
        const Kind kind=fielded%2?Kind::Rifle:Kind::AntiTank;
        const auto& me=g.players[0];
        if(fielded>=8 || me.credits<spec(kind).cost ||
           (!purchased && me.credits+me.income*march<satelliteCost(SatKind::Recon)+spec(kind).cost))return;
        producerDesk();buyUnit(kind);d.press('1');openDesk();
    }
    void sendRelief() {
        const Unit* ready=nullptr;
        for(const auto& u:g.units){
            if(u.owner || u.id==runner || !u.linked || u.moving || spec(u.kind).airborne ||
               std::find(starters.begin(),starters.end(),u.id)!=starters.end())continue;
            if(len(u.pos-yard)<1.5f){ready=&u;break;}
        }
        if(!ready)return;
        // Box actual members, not just the marker; an empty formation centre
        // is not a reliable single-click target. H also closes the port desk.
        d.press('H');
        Pixel lo{float(v.width),float(v.height)},hi{};
        for(int i=0;i<ready->members;++i){
            auto m=g.memberPose(*ready,i);auto p=d.screen(m.pos,m.y+.38f);
            lo.x=std::min(lo.x,p.x-8);lo.y=std::min(lo.y,p.y-8);hi.x=std::max(hi.x,p.x+8);hi.y=std::max(hi.y,p.y+8);
        }
        require(d.exposed(lo)&&d.exposed(hi),"Relief group obscured by the command HUD");
        d.mouse(WM_LBUTTONDOWN,lo,MK_LBUTTON);d.mouse(WM_MOUSEMOVE,hi,MK_LBUTTON);d.mouse(WM_LBUTTONUP,hi);d.draw();
        require(std::find(v.selected.begin(),v.selected.end(),ready->id)!=v.selected.end(),
                "The staged relief squad was not selected");
        openDesk();
        const auto& port=g.sectors[central];
        const V2 lane=norm(port.pos-g.map.satelliteWorks);
        moveToPort(port.pos+lane*(port.radius*(reliefOrders%2?-.62f:.62f)));
        require(ready->moving && len(ready->goal-port.pos)<port.radius,"Relief squad did not accept its port order");
        ++reliefOrders;
        out<<"  Relief #"<<ready->id<<" sent from "<<ready->pos<<" at t="<<g.time<<'\n';
    }
    void purchase(SatKind type) {
        auto& o=g.orbit;
        openDesk();d.draw();
        const float before=g.players[0].credits;
        d.button(UiCmd::OrbitOrder,int(type==SatKind::Recon?OrbitOrder::BuildRecon:OrbitOrder::BuildComms));
        out << "  Orbital desk / build " << (type==SatKind::Recon?"recon":"comms") << ": bank " << before << " -> " << g.players[0].credits << '\n';
        require(o.owner==0 && o.payload==type && o.phase==LaunchPhase::Fabricating && o.duration>0 &&
                len(o.cargo-g.map.satelliteWorks)<Pitch && satelliteCost(type)>0 &&
                std::abs(before-g.players[0].credits-satelliteCost(type))<.05f,"Purchase did not debit the player's treasury and start that payload at the works");
    }
    V2 hiddenWitness() const {
        // Prefer a recognizable surveyed deployment yard, not an anonymous corner.
        const V2 yard=g.map.starts.back();
        if(!g.visibleTo(0,yard))return yard;
        for(int z=1;z<g.world.size-1;z+=3)for(int x=1;x<g.world.size-1;x+=3){
            V2 q{x+.5f,z+.5f};if(!g.visibleTo(0,q))return q;
        }
        throw std::runtime_error("No fogged field location before the reconnaissance grant");
    }
    V2 roadDeck() const {
        const auto& o=g.orbit;
        if(o.phase!=LaunchPhase::Loading)return o.cargo;
        V2 axis=norm(g.map.launchPad-g.map.satelliteWorks);
        return o.cargo+V2{axis.z,-axis.x}*freight::sidingOffset(o.elapsed/o.duration);
    }
    // Independently measure the live support across both shoulders, chassis and nose,
    // including the next short stride. A centerline sample misses shoulder craters.
    RoadGrade measureRoad(V2 stopped, LaunchPhase phase) const {
        const bool lateral=phase==LaunchPhase::Loading;
        const auto body=phase==LaunchPhase::Transferring?FreightDolly:FreightLauncher;
        const V2 axis=norm(g.map.launchPad-g.map.satelliteWorks), across{axis.z,-axis.x};
        const float cellHalf=.5f*Pitch*(std::abs(axis.x)+std::abs(axis.z));
        const float nose=body.front+(lateral?0.f:2*Pitch), left=body.halfWidth+(lateral?2*Pitch:0.f);
        const float reach=std::max(nose,body.rear)+left+2*cellHalf;
        RoadGrade grade;
        for(int z=int(std::floor((stopped.z-reach)/Pitch));z<int(std::ceil((stopped.z+reach)/Pitch));++z)
            for(int x=int(std::floor((stopped.x-reach)/Pitch));x<int(std::ceil((stopped.x+reach)/Pitch));++x){
                V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch}, delta=p-stopped;
                const float along=dot(delta,axis), side=dot(delta,across);
                if(along < -body.rear-cellHalf || along > nose+cellHalf || side < -left-cellHalf || side>body.halfWidth+cellHalf)continue;
                const int support=int(std::lround(g.world.ground(p)/Pitch));
                grade.low=std::min(grade.low,support);grade.high=std::max(grade.high,support);
                grade.surveyError+=std::abs(support-int(std::lround(g.world.surveyedGround(p)/Pitch)));
                const int top=std::min(int(std::lround(g.world.height(p)/Pitch)),support+int(std::ceil(body.height/Pitch)));
                for(int y=support;y<top;++y){
                    Mat m=g.world.get(x,y,z);
                    if(m!=Mat::Air && m!=Mat::Leaf && m!=Mat::Fabric)++grade.obstructions;
                }
            }
        return grade;
    }
    void roadCrew(RepairWatch& watch,bool ourPort) {
        const auto& o=g.orbit;
        if(watch.waiting){
            const V2 axis=norm(g.map.launchPad-g.map.satelliteWorks), now=roadDeck();
            const V2 direction=watch.phase==LaunchPhase::Loading?V2{-axis.z,axis.x}:axis;
            const float advance=dot(now-watch.stopped,direction);
            if(advance>1.e-5f && (o.phase!=watch.phase || o.elapsed>watch.elapsed)){
                out << "  PASS resumed " << phaseName(watch.phase) << " on the match clock at t=" << g.time
                    << ": freight " << watch.stopped << " -> " << now << " (advance " << advance << ")\n";
                flightPhoto("repair"+std::to_string(watch.orders)+"-moving");
                watch.waiting=false;
            }
        }
        if(!o.laneBlocked || !ourPort || g.players[0].credits<roadRepairCost())return;
        require(o.phase==LaunchPhase::Transferring || o.phase==LaunchPhase::Loading || o.phase==LaunchPhase::Rollout,
                "Blocked freight is not on the road or loading siding");
        openDesk();
        const V2 anchor=o.cargo;
        watch.stopped=roadDeck();watch.phase=o.phase;watch.elapsed=o.elapsed;
        const auto before=measureRoad(watch.stopped,watch.phase);
        const float bank=g.players[0].credits;
        const std::string prefix="repair"+std::to_string(++watch.orders);
        state("Contested-match road damage: freight stopped");
        flightPhoto(prefix+"-blocked"); // Also refreshes the contextual HUD before the click.
        d.button(UiCmd::OrbitOrder,int(OrbitOrder::RepairLane));
        const auto after=measureRoad(watch.stopped,watch.phase);
        out << "  Orbital desk / repair lane: bank " << bank << " -> " << g.players[0].credits
            << " (fee " << roadRepairCost() << "); support min..max in voxel pitches "
            << before.low << ".." << before.high << " -> " << after.low << ".." << after.high
            << "; total absolute departure from surveyed grade " << before.surveyError << " -> " << after.surveyError
            << "; obstructing aboveground cells " << before.obstructions << " -> " << after.obstructions
            << "; reply='" << v.toast << "'\n";
        require(roadRepairCost()>0 && std::abs(bank-g.players[0].credits-roadRepairCost())<.05f,
                "Road repair did not debit the displayed fee from the player: "+v.toast);
        require(after.surveyError<before.surveyError || after.high-after.low<before.high-before.low || after.obstructions<before.obstructions,
                "Paid repair produced no measurable physical improvement under the stopped freight");
        require(o.owner==0 && o.phase==watch.phase && o.elapsed==watch.elapsed &&
                len(o.cargo-anchor)<1.e-5f && len(roadDeck()-watch.stopped)<1.e-5f,
                "Road repair moved the carrier or advanced its clock at the instant of purchase");
        flightPhoto(prefix+"-regraded");
        watch.waiting=true; // Only subsequent travel along this leg completes the check.
    }
    void launch() {
        const auto& o=g.orbit;const int team=g.players[0].team;
        bool occupied=false,controlled=false,paid=false,fabricating=false,moving=false,arrived=false,flew=false;
        V2 hidden{};size_t unseen=0;
        auto unknown=[&]{const auto& fog=g.visionMask();return size_t(std::count_if(fog.begin(),fog.end(),[&](uint16_t cell){return !(cell&(1u<<team));}));};
        RepairWatch repair;
        float serviceAt=0,reportAt=20;
        while(!o.recon[team] && g.time<240){
            tick();
            for(Id id:starters)if(auto u=g.unit(id);u && len(u->pos-g.map.launchPad)<=g.sectors[central].radius)occupied=true;
            const bool ourPort=spaceportTeam(g)==team;
            if(occupied && ourPort && !controlled){controlled=true;state("PASS physical sector capture");photo("04-secured");}
            if(paid && o.owner!=0 && !o.recon[team]){state("Player freight lost; re-fund from held sectors");paid=false;}
            if(!paid && controlled && ourPort && o.phase==LaunchPhase::Idle && g.players[0].credits>=satelliteCost(SatKind::Recon)){
                purchase(SatKind::Recon);++attempt;paid=true;fabricating=moving=arrived=flew=false;
                repair={};
            }
            if(paid && o.owner==0){
                roadCrew(repair,ourPort);
                if(o.phase==LaunchPhase::Fabricating && o.elapsed>=o.duration*.25f && !fabricating){fabricating=true;state("Fabrication progressing");flightPhoto("fabricating");}
                if(o.phase==LaunchPhase::AwaitingTransfer && ourPort){
                    require(fabricating,"Work became dispatchable without observable fabrication progress");
                    openDesk();d.draw();d.button(UiCmd::OrbitOrder,int(OrbitOrder::Dispatch));
                    require(o.phase==LaunchPhase::Transferring && !o.recon[team],"Dispatch button did not release the player's completed freight");
                    state("Player dispatched");
                }
                if(o.phase==LaunchPhase::Transferring && !moving && len(o.cargo-g.map.satelliteWorks)>2){
                    require(len(o.cargo-g.map.launchPad)<len(g.map.satelliteWorks-g.map.launchPad)-1,"Carrier moved away from the pad");
                    moving=true;flightPhoto("crossing");
                }
                if(o.phase==LaunchPhase::Loading && o.elapsed>1 && !arrived){
                    require(moving && len(o.cargo-g.map.launchPad)<len(g.map.satelliteWorks-g.map.launchPad)*.6f,"No physical freight arrival in the loading area");
                    arrived=true;state("Freight arrived");flightPhoto("loading");
                }
                if(o.phase==LaunchPhase::Ascent && o.elapsed>=1 && !flew){
                    require(arrived && !o.recon[team],"Missing arrival or reconnaissance already granted before launch completed");
                    require(!repair.waiting,"Freight reached ascent without observed travel after the paid road repair");
                    hidden=hiddenWitness();unseen=unknown();flew=true;state("Launch in flight");flightPhoto("ascent");
                    closeDesk();chart(hidden);flightPhoto("pre-grant-survey");openDesk();
                }
            }
            if(g.time>=serviceAt){serviceAt=g.time+4; supply(paid);}
            sendRelief();
            if(g.time>=reportAt){reportAt=g.time+20;state("Checkpoint");}
        }
        require(reliefOrders>0,"No trained relief squad received a field order from the assembly point");
        require(controlled && paid && flew && o.recon[team],"No completed player launch with recon online in this match");
        for(int i=0;i<3 && unknown();++i)tick(); // Allow the normal intel publication tick.
        require(unseen && !unknown() && g.visibleTo(0,hidden),"Recon flag set, but live whole-map sight did not reach the previously fogged field");
        out << "  PASS recon: pre-ascent hidden sight cells " << unseen << " -> 0 / " << g.visionMask().size()
            << "; t=" << g.time << " remote field " << hidden << " now visible\n";
        closeDesk();chart(hidden);photo("05-global-sight");openDesk();
        // Exercise the other paid button without requiring an entire second campaign. The domain case owns its flight.
        const float deadline=g.time+55;
        while((spaceportTeam(g)!=team || g.players[0].credits<satelliteCost(SatKind::Comms)) && g.time<deadline){
            tick();if(spaceportTeam(g)!=team){supply(false);sendRelief();}
        }
        require(spaceportTeam(g)==team && g.players[0].credits>=satelliteCost(SatKind::Comms),"Could not hold and fund the second commission");
        purchase(SatKind::Comms);
        require(o.recon[team] && !o.comms[team],"A second commission erased reconnaissance or granted radio before launch");
        photo("06-comms-commission");out << "  PASS comms purchase (not a second launch)\n";
    }

    void camera() {
        if(v.screen==Screen::Result){d.button(UiCmd::Setup);d.button(UiCmd::Start);}
        require(v.screen==Screen::Battle,"No battlefield for the camera check");
        closeDesk();openDesk();closeDesk();
        const Camera before=v.camera;
        Pixel a{std::round(v.width*.53f),std::round(v.height*.43f)}, b{a.x+61,a.y-28};
        d.mouse(WM_MOUSEMOVE,a);key(VK_CONTROL,true);d.mouse(WM_MBUTTONDOWN,a,MK_MBUTTON|MK_CONTROL);
        d.mouse(WM_MOUSEMOVE,b,MK_MBUTTON|MK_CONTROL);d.mouse(WM_MBUTTONUP,b,MK_CONTROL);key(VK_CONTROL,false);d.draw();
        float rotation=std::remainder(v.camera.yaw-before.yaw,2*Pi), tilt=v.camera.elevation-before.elevation;
        out << "  Ctrl+MMB " << a << " -> " << b << " yaw/tilt delta=" << rotation << '/' << tilt
            << " focus displacement=" << len(v.camera.center-before.center) << '\n';
        require(rotation>.08f && tilt>.03f && len(v.camera.center-before.center)<.01f && std::abs(v.camera.span-before.span)<.01f,
                "Modified drag failed to orbit and tilt around a fixed battlefield point");
        float start=v.camera.yaw;key('Q',true);d.draw(.12f);key('Q',false);float q=v.camera.yaw;
        key('E',true);d.draw(.12f);key('E',false);float e=v.camera.yaw;
        require(std::remainder(q-start,2*Pi)<-.03f && std::remainder(e-q,2*Pi)>.03f &&
                std::abs(std::remainder(e-start,2*Pi))<.02f && len(v.camera.center-before.center)<.01f,"Q and E did not orbit oppositely about the same focus");
        photo("07-orbit-camera");
        // Control release is a user-visible mode boundary: plain middle drag must still pan.
        d.mouse(WM_MBUTTONDOWN,a,MK_MBUTTON);d.mouse(WM_MOUSEMOVE,b,MK_MBUTTON);d.mouse(WM_MBUTTONUP,b);d.draw();
        require(len(v.camera.center-before.center)>.25f && std::abs(v.camera.yaw-e)<.01f,"Ctrl orbit leaked into an ordinary pan gesture");
        out << "  PASS camera: Q/E yaw=" << start << " -> " << q << " -> " << e << "; unmodified MMB panned " << len(v.camera.center-before.center) << '\n';
    }
    void display() {
        HWND window=d.app.window();RECT windowed{},full{},client{},restored{};
        MONITORINFO mi{sizeof(mi)};
        require(GetWindowRect(window,&windowed) && GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mi),"Cannot measure original window/monitor");
        const auto oldStyle=GetWindowLongPtrW(window,GWL_STYLE);const int w=v.width,h=v.height;
        d.press(VK_F11);
        const bool measured=GetWindowRect(window,&full) && GetClientRect(window,&client);
        const auto fullStyle=GetWindowLongPtrW(window,GWL_STYLE);
        bool filled=measured && EqualRect(&full,&mi.rcMonitor) && !(fullStyle&(WS_CAPTION|WS_THICKFRAME)) &&
                    v.width==mi.rcMonitor.right-mi.rcMonitor.left && v.height==mi.rcMonitor.bottom-mi.rcMonitor.top &&
                    client.right==v.width && client.bottom==v.height;
        d.press(VK_F11);
        bool returned=GetWindowRect(window,&restored) && EqualRect(&restored,&windowed) && v.width==w && v.height==h &&
                      (GetWindowLongPtrW(window,GWL_STYLE)&WS_OVERLAPPEDWINDOW)==(oldStyle&WS_OVERLAPPEDWINDOW);
        out << "  F11 client: " << w << 'x' << h << " -> " << client.right << 'x' << client.bottom << " -> " << v.width << 'x' << v.height
            << " monitor covered=" << filled << " window placement restored=" << returned << '\n';
        require(filled && returned,"F11 did not fill the actual monitor and restore the previous client, placement and frame");
        const int highest=d.app.maxSampling(),lowest=highest?-3:0,initial=v.sampling;
        std::array<bool,6> seen{};
        out << "  F4 profiles:";
        for(int i=lowest;i<=highest;++i){
            int mode=v.sampling;
            require(mode>=lowest && mode<=highest && mode+3<int(seen.size()) && !seen[mode+3],"F4 skipped or repeated an available sampling profile");
            seen[mode+3]=true;out << ' ' << samplingLabel(mode);d.press(VK_F4);
        }
        require(v.sampling==initial,"F4 cycle did not restore the original profile");
        out << " -> " << samplingLabel(initial) << "\n  PASS display controls\n";
    }
};
} // namespace

bool expansionJourney(const fs::path& output, std::ostream& out) {
    identify(out);
    Journey j(output,out);
    out << std::fixed << std::setprecision(2);
    j.deploy();
    auto exercise=[&](const char* name,auto action){
        try { action(); return true; }
        catch(const std::exception& e){
            out << "  FAIL " << name << ": " << e.what() << '\n';j.state("Failure");
            for(const auto& u:j.g.units) if(u.owner==0)out << "    player unit #" << u.id << " pos=" << u.pos << " goal=" << u.goal << " link=" << u.linked << '\n';
            j.photo(std::string("failed-")+name);return false;
        }
    };
    const bool play=exercise("spaceport",[&]{j.opening();j.launch();});
    const bool orbit=exercise("camera",[&]{j.camera();});
    const bool modes=exercise("display",[&]{j.display();});
    return play && orbit && modes;
}
} // namespace fgcheck
