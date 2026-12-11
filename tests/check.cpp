#include "native_driver.hpp"
#include "materials.hpp"
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace vf;
namespace vf { bool testMeshImports(std::ostream&);bool testMapExtents(std::ostream&); }
namespace fgcheck {
bool voxelImage(const fs::path&, std::ostream&);
bool art(const fs::path&, std::ostream&);
bool loadCase(std::ostream&);
bool orbital(std::ostream&);
bool freightIntercept(std::ostream&);
bool animation(std::ostream&);
bool orbitArt(const fs::path&,std::ostream&);
bool expansionJourney(const fs::path&,std::ostream&);
bool displayPerf(const fs::path&,std::ostream&);
bool scalePace(const fs::path&,std::ostream&);
bool solar(const fs::path&,std::ostream&);
bool siteworks(const fs::path&,std::ostream&);
bool aftermath(const fs::path&,std::ostream&);
bool kinetic(const fs::path&,std::ostream&);
bool deploymentLight(const fs::path&,std::ostream&);
bool localFlash(const fs::path&,std::ostream&);
bool artAudition(const fs::path&,std::ostream&);
bool squadWalk(const fs::path&,std::ostream&);
bool rosterPose(std::ostream&);
bool gaitStudy(std::ostream&);
bool specularStudy(const fs::path&,std::ostream&);
bool fieldWalk(const fs::path&,std::ostream&);
bool soundField(const fs::path&,std::ostream&);
bool spawnClearance(std::ostream&);
bool facadeLife(std::ostream&);
bool streetLife(std::ostream&);
bool paperWeather(std::ostream&);
bool tankSecondary(std::ostream&);
bool streetStudy(const fs::path&,std::ostream&);
bool fieldPhotos(const fs::path&,std::ostream&);
bool fieldContact(const fs::path&,std::ostream&);
bool terrainRelief(std::ostream&);
bool surfaceMarks(std::ostream&);
bool reliefStudy(const fs::path&,std::ostream&);
} // namespace fgcheck
using fgcheck::Driver;
using fgcheck::require;
namespace {
using Clock = std::chrono::steady_clock;
bool scenarios(std::ostream& out) {
    for (int side = 1; side <= 5; ++side)
        for (auto mode : {Mode::Teams, Mode::FFA}) {
            Game game;
            Config c;
            c.side = side;
            c.mode = mode;
            c.seed = 17091 + side;
            c.biome = Biome((side - 1 + (mode == Mode::FFA ? 2 : 0)) % int(Biome::Count));
            c.faction = Faction((side + int(mode)) % int(Faction::Count));
            const bool outerMarch = side == 5 && mode == Mode::Teams;
            if (outerMarch) { c.climate = Climate::Clear; c.startHour = 14; }
            game.start(c);
            require(game.players.size() == size_t(2 * side) && game.map.starts.size() == game.players.size(),
                    "Wrong number of command slots");
            require(game.players.front().faction == c.faction, "Local faction not applied");
            std::set<int> teams;
            for (unsigned i = 0; i < game.players.size(); ++i) {
                teams.insert(game.players[i].team);
                auto h = std::find_if(game.buildings.begin(), game.buildings.end(),
                                      [=](auto& b) { return b.kind == Build::HQ && b.owner == int(i); });
                require(h != game.buildings.end() && h->progress == 1 &&
                            game.world.integrity(h->stamp) > .75f,
                        "Missing viable voxel headquarters");
                auto soldier = std::find_if(game.units.begin(), game.units.end(),
                                            [=](auto& u) { return u.owner == int(i); });
                require(soldier != game.units.end() && game.visibleTo(int(i), soldier->pos),
                        "Commander without visible starter force");
            }
            require(teams.size() == size_t(mode == Mode::Teams ? 2 : side * 2),
                    "Team/FFA grouping differs from setup");
            if (mode == Mode::Teams)
                for (int t : teams)
                    require(std::count_if(game.players.begin(), game.players.end(),
                                          [=](auto& p) { return p.team == t; }) == side,
                            "Unbalanced starting teams");
            auto t = Clock::now();
            for (int n = 0; n < 15; ++n) {
                game.step(1.f / 30);
                game.world.acknowledge();
                game.sounds.clear();
                game.world.effects.clear();
            }
            double ms = std::chrono::duration<double, std::milli>(Clock::now() - t).count() / 15;
            require(game.status == Status::Running && !game.sectors.empty(),
                    "Skirmish ended at deployment or lacks sectors");
            out << "  " << (mode == Mode::Teams ? "teams" : "FFA") << " " << side * 2 << " slots, "
                << label(c.biome) << ", extent=" << game.world.size << ", forces=" << game.units.size()
                << ", sectors=" << game.sectors.size() << ", opening ms/30Hz input step=" << std::fixed
                << std::setprecision(2) << ms << '\n';
            if (outerMarch) {
                const V2 home = game.map.starts.front(), front = game.map.launchPad - home;
                const float frontDistance = len(front);
                const auto section = std::find_if(game.units.begin(), game.units.end(), [](const Unit& u) {
                    return !u.owner && u.kind == Kind::Rifle;
                });
                out << "    Outer march: " << game.map.title << ", seed=" << c.seed << ", "
                    << game.world.size << " square, clear 14:00, home=(" << home.x << ',' << home.z << ")\n";
                require(section != game.units.end(), "Local commander has no starting rifle section for the march");
                const Id id = section->id; // Production can relocate the unit vector during the trip.
                const V2 start = section->pos;
                if (game.world.size != MaxTheaterEdge || frontDistance < .45f * game.world.size || len(start - home) > 12) {
                    out << "    t=" << game.time << ", zone=none, last pose=(" << start.x << ',' << start.z << ")\n";
                    throw std::runtime_error("Long march did not start beside the outer HQ in the largest theater");
                }
                const V2 forward = front * (1.f / frontDistance), across{forward.z, -forward.x};
                size_t zone = game.sectors.size();
                V2 destination{};
                float distance = 2.f * game.world.size;
                // Do not pick a neighboring base's opening flag, or march all the way
                // to the port. Take the nearest vacant sector forward on this approach.
                for (size_t i = 0; i < game.sectors.size(); ++i) {
                    const auto& s = game.sectors[i];
                    const V2 delta = s.pos - home;
                    const float advance = dot(delta, forward);
                    if (s.team >= 0 || s.present != -1 || advance < 100 || advance >= frontDistance - s.radius ||
                        std::abs(dot(delta, across)) > advance) continue;
                    const V2 p{std::floor(s.pos.x) + .5f, std::floor(s.pos.z) + .5f};
                    const float d = len(p - start);
                    if (d >= 100 && d < distance && len(p - s.pos) < s.radius && !game.world.walkOverlap(p)) {
                        distance = d; zone = i; destination = p;
                    }
                }
                if (zone == game.sectors.size()) {
                    out << "    t=" << game.time << ", zone=none, last pose=(" << start.x << ',' << start.z << ")\n";
                    throw std::runtime_error("No forward unowned sector with standing ground for a 100-unit march");
                }
                Order move; move.action = Action::Move; move.units = {id}; move.point = destination;
                Order stop; stop.action = Action::Stop; stop.units = {id};
                const auto reply = game.issue(0, move);
                const auto& target = game.sectors[zone];
                const float sent = game.time, allowance = 15.f + 2.f * distance / spec(Kind::Rifle).speed;
                V2 last = start, goal = destination;
                float remaining = distance, best = distance, lastAdvance = sent, offRange = 0, offGain = 0;
                bool linked = section->linked, refused = false, arrived = false;
                const char* failure = reply.ok ? nullptr : reply.message.c_str();
                while (!failure && game.time - sent < allowance) {
                    game.step(SimulationStep);
                    game.world.acknowledge(); game.world.effects.clear(); game.sounds.clear();
                    const auto* u = game.unit(id);
                    if (!u || game.status != Status::Running) { failure = "Section or skirmish lost en route"; break; }
                    last = u->pos; goal = u->goal; remaining = len(destination - last);
                    if (!u->linked) {
                        if (linked) offRange = remaining;
                        offGain = std::max(offGain, offRange - remaining);
                        if (remaining > target.radius) {
                            if (!refused) {
                                if (game.issue(0, stop).ok) { failure = "Disconnected section accepted Stop"; break; }
                                refused = true;
                            }
                            if (len(goal - destination) > .5f) { failure = "Link loss replaced the issued destination"; break; }
                        }
                    }
                    linked = u->linked;
                    if (!u->moving && remaining < .5f && len(last - target.pos) < target.radius) {
                        for (int m = 0; m < u->members; ++m)
                            arrived |= len(u->squadState.walk.members[m].current.pos - target.pos) < target.radius;
                        if (arrived) break;
                    }
                    if (remaining < best - 1) { best = remaining; lastAdvance = game.time; }
                    if (game.time - lastAdvance > 30) failure = "No new ground toward the sector for 30 simulated seconds";
                }
                if (!failure && !arrived) failure = "Move did not arrive within the travel allowance";
                if (!failure && (!refused || offGain < 1.f)) failure = "No retained movement after a naturally denied Stop";
                out << "    #" << id << " from (" << start.x << ',' << start.z << ") to zone " << zone
                    << " (" << target.pos.x << ',' << target.pos.z << "), distance=" << distance
                    << ", elapsed=" << game.time - sent << "s, remaining=" << remaining
                    << ", last pose=(" << last.x << ',' << last.z << "), goal=(" << goal.x << ',' << goal.z
                    << "), linked=" << linked << ", Stop denied=" << refused << ", offline advance=" << offGain << '\n';
                if (failure) throw std::runtime_error(failure);
            }
        }
    return true;
}
bool journey(const fs::path& path, std::ostream& out) {
    Driver d(path, true);
    auto& g = d.app.match();
    auto& v = d.app.view();
    d.capture(L"01-briefing.bmp");
    auto audio = v.audio;
    d.button(UiCmd::Audio);
    require(v.audio != audio, "Audio bank toggle ignored");
    d.button(UiCmd::Audio);
    require(v.audio == audio, "Cannot return to synthesized bank");
    d.press(VK_F1);
    require(v.help, "Field manual did not open");
    d.press(VK_ESCAPE);
    d.choose(UiCmd::Biome, int(Biome::Forest));
    d.draw(.1f);
    d.draw(.12f);
    require(g.config.biome == Biome::Forest && v.screen == Screen::Setup,
            "Briefing did not regenerate the selected landscape");
    d.choose(UiCmd::Biome, int(Biome::Village));
    d.button(UiCmd::Start);
    require(v.screen == Screen::Battle, "Launch did not deploy");
    d.capture(L"02-deployment.bmp");
    float elevation = v.camera.elevation;
    SendMessageW(d.app.window(), WM_KEYDOWN, VK_NEXT, 0);
    d.draw(.12f);
    SendMessageW(d.app.window(), WM_KEYUP, VK_NEXT, 0);
    require(v.camera.elevation < elevation - .05f, "Camera did not tilt toward the horizon");
    SendMessageW(d.app.window(), WM_KEYDOWN, VK_PRIOR, 0);
    d.draw(.12f);
    SendMessageW(d.app.window(), WM_KEYUP, VK_PRIOR, 0);
    d.press(VK_F3);
    d.draw();
    require(v.cleanView && d.app.interface().hit(10, 10).cmd == UiCmd::None,
            "Clean battlefield view retained HUD hit regions");
    d.capture(L"02-deployment-clean.bmp");
    d.press(VK_F3);
    d.draw();
    require(!v.cleanView, "Could not restore the command HUD");
    auto quality = v.sampling;
    std::set<int> available;
    for (int next = 0; next < (d.app.maxSampling()?6:1); ++next) {
        d.press(VK_F4);d.draw();
        require(available.insert(v.sampling).second, "Sampling cycle skipped a profile or stalled");
    }
    require(v.sampling==quality && available.count(0), "Sampling cycle cannot restore the starting mode or native resolution");
    auto sync=v.verticalSync;d.press(VK_F6);require(v.verticalSync!=sync,"Could not switch display pacing");
    d.press(VK_F6);require(v.verticalSync==sync,"Could not restore display pacing");
    Id selected = 0;
    for (auto& u : g.units) {
        if (u.owner || spec(u.kind).airborne)
            continue;
        Pixel p = d.screen(u.pos, u.y + spec(u.kind).radius * .6f);
        if (!d.exposed(p))
            continue;
        d.click(p);
        if (!v.selected.empty()) {
            selected = v.selected.front();
            break;
        }
    }
    require(selected && g.unit(selected), "Cannot pick a starting unit in the actual viewport");
    V2 initial = g.unit(selected)->pos;
    d.mouse(WM_MOUSEMOVE, v.cursor);
    SendMessageW(d.app.window(), WM_KEYDOWN, VK_CONTROL, 0);
    d.press('1');
    SendMessageW(d.app.window(), WM_KEYUP, VK_CONTROL, 0);
    d.press('H');
    require(v.building, "Headquarters hotkey failed");
    d.press('1');
    require(v.selected.size() == 1 && v.selected.front() == selected,
            "Control group did not restore selection");
    bool moved = false;
    for (int i = 0; i < 12 && !moved; ++i) {
        float a = 2 * Pi * i / 12;
        V2 pos = initial + V2{std::cos(a), std::sin(a)} * 4.f;
        if (!g.world.passable(pos, spec(g.unit(selected)->kind).tracked))
            continue;
        Pixel p = d.screen(pos, g.world.height(pos));
        if (!d.exposed(p))
            continue;
        d.click(p, true);
        for (int t = 0; t < 4; ++t)
            d.draw(.16f);
        auto u = g.unit(selected);
        require(u != nullptr, "Starter destroyed before issuing orders");
        moved = len(u->pos - initial) > .12f;
    }
    require(moved, "Context order did not produce visible unit movement");
    d.press('A');
    require(v.aiming == Action::AttackMove, "Attack-move not armed");
    d.press(VK_ESCAPE);
    require(v.aiming == Action::None && v.screen == Screen::Battle, "Escape did not cancel targeting");
    d.press('A');
    d.press('H');
    require(v.aiming == Action::None && v.selected.empty(), "Changing command context kept a stale order");
    Id hq = v.building;
    const auto base = g.building(hq)->pos;
    d.button(UiCmd::Build, int(Build::Barracks));
    d.press('R');
    require(v.aiming == Action::Build && v.buildYaw > 1, "Cannot rotate construction footprint");
    Id facility = 0;
    for (float r = 5; r < 19 && !facility; r += 1.5f)
        for (int j = 0; j < 32 && !facility; ++j) {
            float a = 2 * Pi * j / 32;
            V2 point = base + V2{std::cos(a), std::sin(a)} * r;
            if (!g.canBuild(0, Build::Barracks, point, v.buildYaw))
                continue;
            auto p = d.screen(point, g.world.ground(point));
            if (!d.exposed(p))
                continue;
            size_t before = g.buildings.size();
            d.click(p);
            if (g.buildings.size() > before)
                for (auto& b : g.buildings)
                    if (b.kind == Build::Barracks && b.owner == 0 && len(b.pos - point) < 2)
                        facility = b.id;
        }
    require(facility, "Could not place a valid rotated production building through the HUD");
    d.capture(L"03-construction.bmp");
    d.press('P');
    d.speed(4);
    d.button(UiCmd::Resume);
    for (int n = 0; n < 650 && g.building(facility) && g.building(facility)->progress < 1; n++)
        d.draw(.18f);
    auto b = g.building(facility);
    require(b && b->progress >= 1 && g.world.integrity(b->stamp) > .65f,
            "Placed building did not complete as intact voxel geometry");
    V2 bpos = b->pos;
    for (float off : {0.f, 1.f, -1.f}) {
        V2 p = bpos + V2{off, 0};
        Pixel s = d.screen(p, g.world.height(p));
        if (d.exposed(s))
            d.click(s);
        if (v.building == facility)
            break;
    }
    require(v.building == facility, "Unable to select completed factory from the map");
    auto oldUnits = std::count_if(g.units.begin(), g.units.end(),
                                  [](auto& u) { return u.owner == 0 && u.kind == Kind::Rifle; });
    Pixel train;
    require(d.find(UiCmd::Train, int(Kind::Rifle), train), "New barracks does not offer rifle squads");
    SendMessageW(d.app.window(), WM_KEYDOWN, 'P', 0);
    SendMessageW(d.app.window(), WM_KEYUP, 'P', 0);
    d.mouse(WM_LBUTTONDOWN, train, MK_LBUTTON);
    d.mouse(WM_LBUTTONUP, train);
    require(v.screen == Screen::Pause && g.building(facility)->queue.empty(),
            "Stale battle controls placed an order behind the pause menu");
    d.draw();
    d.button(UiCmd::Resume);
    d.click(train);
    d.mouse(WM_LBUTTONDBLCLK, train, MK_LBUTTON);
    d.mouse(WM_LBUTTONUP, train);
    d.draw();
    require(g.building(facility)->queue.size() == 2, "Native double-click did not enqueue two squads");
    for (int n = 0; n < 600 && !g.building(facility)->queue.empty(); ++n)
        d.draw(.18f);
    auto nowUnits = std::count_if(g.units.begin(), g.units.end(),
                                  [](auto& u) { return u.owner == 0 && u.kind == Kind::Rifle; });
    require(nowUnits > oldUnits, "Queued production did not deploy a new squad");
    d.mapCenter({bpos.x / g.world.size, bpos.z / g.world.size});
    d.press('P');
    require(v.screen == Screen::Pause, "Pause failed");
    float frozen = g.time;
    d.draw(.18f);
    require(g.time == frozen, "Simulation advanced while paused");
    d.button(UiCmd::Resume);
    require(v.screen == Screen::Battle, "Cannot resume from pause menu");
    d.capture(L"04-command.bmp");
    RECT compact{0, 0, 960, 600};
    AdjustWindowRectExForDpi(&compact, DWORD(GetWindowLongPtrW(d.app.window(), GWL_STYLE)), FALSE,
                             DWORD(GetWindowLongPtrW(d.app.window(), GWL_EXSTYLE)),
                             GetDpiForWindow(d.app.window()));
    SetWindowPos(d.app.window(), nullptr, 0, 0, compact.right - compact.left, compact.bottom - compact.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    d.draw();
    Pixel bunker;
    require(v.width == 960 && v.height == 600 && d.find(UiCmd::Build, int(Build::Bunker), bunker),
            "Resized swap chain/HUD did not expose compact construction controls");
    d.mapCenter({.5f, .5f});
    d.capture(L"05-compact.bmp");
    out << "  Native HWND input -> loadout, audio banks, field manual, deployment, world picking, group "
           "recall, contextual move, attack-move cancel, rotated voxel construction, production queue -> new "
           "squad, minimap, pause/resume. Captures: "
        << path.string() << '\n';
    return true;
}
bool resolution(const fs::path& dir, std::ostream& out) {
    Driver d(dir);
    d.choose(UiCmd::Biome, int(Biome::Desert));
    d.choose(UiCmd::Climate, int(Climate::Clear));
    d.button(UiCmd::Start);
    d.press('P');
    d.speed(4);
    d.button(UiCmd::Resume);
    const auto& g = d.app.match();
    require(g.config.biome==Biome::Desert && g.config.climate==Climate::Clear && g.config.seed==17091 &&
            g.config.mode==Mode::Teams && g.players.size()==2 && g.world.size==800,
            "Resolution requires the full 800-unit desert 1v1");
    const float separation=len(g.map.starts[1]-g.map.starts[0]);
    // Budget an opening minute and two ordinary crossings: the first arrivals
    // can be stopped before paid reinforcements complete their own journey.
    const float deadline=60+2*separation/spec(Kind::Tank).speed;
    const Id lastStarter = g.units.back().id;
    float heldAt=-1, reinforcedAt=-1, damagedAt=-1, commsAt=-1;
    size_t peak = 0;
    for (int frame=0; g.status==Status::Running && g.time<deadline; ++frame) {
        require(d.app.window() && d.app.view().screen==Screen::Battle,"Battle window stopped advancing");
        const float before=g.time;
        d.pump();
        d.app.advance(.18f); // The normal 4x player clock, including every fixed simulation step.
        require(g.time>before,"Battle clock stopped before the after-action screen");
        if ((frame+1)%16==0) d.draw(); // A long unattended match need not present each clock sample.
        for (const auto& sector : g.sectors)
            if (heldAt<0 && sector.team==g.players[1].team) heldAt=g.time;
        for (const auto& u : g.units)
            if (reinforcedAt<0 && u.owner==1 && u.id>lastStarter) reinforcedAt=g.time;
        for (const auto& b : g.buildings)
            if (damagedAt<0 && b.owner==0 && b.kind==Build::HQ && b.health<.99f) damagedAt=g.time;
        if (commsAt<0 && g.orbit.comms[g.players[1].team]) commsAt=g.time;
        peak = std::max(peak, g.units.size());
    }
    out << "  " << g.world.size << "x" << g.world.size << " desert 1v1, seed " << g.config.seed
        << ", no player orders. Yard separation=" << separation << ", simulation deadline=" << deadline
        << ", game seconds=" << g.time << ", peak units=" << peak
        << "\n  First hostile sector/reinforcement/comms/HQ damage (game seconds; -1 = not seen): "
        << heldAt << '/' << reinforcedAt << '/' << commsAt << '/' << damagedAt << '\n';
    if (g.status==Status::Running) {
        const Unit* nearest=nullptr;float gap=g.world.size*2.f;int linked=0,fielded=0;
        for (const auto& u : g.units) if (u.owner==1) {
            ++fielded;linked+=u.linked;
            const float distance=len(u.pos-g.map.starts[0]);
            if (distance<gap) {gap=distance;nearest=&u;}
        }
        out << "  Hostile links=" << linked << '/' << fielded << ", income=" << g.players[1].income;
        if (nearest) out << ", nearest #" << nearest->id << " at (" << nearest->pos.x << ',' << nearest->pos.z
                         << "), goal=(" << nearest->goal.x << ',' << nearest->goal.z << "), gap=" << gap;
        out << '\n';
    }
    require(heldAt>=0 && reinforcedAt>=0 && damagedAt>=0 && g.status==Status::Defeat &&
                d.app.view().screen == Screen::Result,
            "Computer did not convert open territory and production into a completed assault");
    d.capture(L"06-after-action.bmp");
    d.button(UiCmd::Setup);
    require(d.app.view().screen==Screen::Setup,"After-action control did not reopen the briefing");
    d.button(UiCmd::Start);
    require(d.app.view().screen==Screen::Battle && g.time==0 && g.status==Status::Running && g.players[0].alive,
            "A completed game could not redeploy a fresh match");
    out << "  AI victory: player defeat / after-action captured; reopened briefing and redeployed at t=" << g.time << ".\n";
    return true;
}
bool atlas(const fs::path& dir, std::ostream& out) {
    Driver d(dir);
    for (int i = 0; i < int(Biome::Count); ++i) {
        auto biome = Biome(i);
        d.choose(UiCmd::Biome, i);
        require(d.app.match().config.biome==biome,"First displayed atlas frame retained the previous theater");
        d.choose(UiCmd::Side, i + 1);
        d.choose(UiCmd::Mode, i % 2);
        d.choose(UiCmd::Faction, i % 4);
        d.choose(UiCmd::Climate, int(i == 3 ? Climate::Snow : (i == 2 ? Climate::Rain : Climate::Clear)));
        d.button(UiCmd::Start);
        auto& g = d.app.match();
        require(g.config.biome == biome && g.players.size() == size_t(2 * (i + 1)),
                "Briefing choices were not applied");
        V2 start = g.map.starts.front();
        V2 focus = start + norm(V2{g.world.size * .5f, g.world.size * .5f} - start) * 8.f;
        d.mapCenter(focus * (1.f / g.world.size));
        for (int t = 0; t < 5; t++)
            d.draw(.16f);
        std::wstring file = L"biome-" + std::to_wstring(i) + L".bmp";
        d.capture(file.c_str());
        out << "  " << g.map.title << ": " << label(biome) << ", " << g.players.size() << " slots, "
            << label(g.air.weather) << '\n';
        d.press('P');
        d.button(UiCmd::Setup);
        require(d.app.view().screen == Screen::Setup, "Cannot return to briefing");
    }
    return true;
}
bool benchmark(std::ostream& out) {
    Driver d(fs::path{});
    d.choose(UiCmd::Side, 5);
    d.choose(UiCmd::Biome, int(Biome::City));
    d.choose(UiCmd::Climate, int(Climate::Clear));
    d.button(UiCmd::Start);
    V2 origin = d.app.match().map.starts.front();
    d.mapCenter(origin * (1.f / d.app.match().world.size));
    out << "  " << d.app.adapter() << ", " << d.app.view().width << 'x' << d.app.view().height
        << ", 5v5 city, seed " << d.app.match().config.seed << ", camera span " << d.app.view().camera.span
        << ", fixed time, vsync off\n";
    for (int quality = 0; quality <= std::min(1,d.app.maxSampling()); ++quality) {
        while (d.app.view().sampling != quality)
            d.press(VK_F4);
        out << "  " << (quality == 0 ? "native 1x" : "fine 1.5x") << " world sampling\n";
        if (!d.app.view().shadows) {
            d.press('P');
            d.button(UiCmd::Shadows);
            d.button(UiCmd::Resume);
        }
        for (int pass = 0; pass < 2; ++pass) {
            if (pass) {
                d.press('P');
                d.button(UiCmd::Shadows);
                d.button(UiCmd::Resume);
            }
            for (int i = 0; i < 4; ++i)
                d.draw();
            d.app.finishRendering();
            std::array<double, 3> batches{};
            for (double& b : batches) {
                auto t = Clock::now();
                for (int i = 0; i < 8; ++i)
                    d.draw();
                d.app.finishRendering();
                b = std::chrono::duration<double, std::milli>(Clock::now() - t).count() / 8;
            }
            std::sort(batches.begin(), batches.end());
            out << "  sun rays " << (d.app.view().shadows ? "ON  " : "OFF ") << std::fixed
                << std::setprecision(2) << batches[1]
                << " ms/frame (median of three 8-frame GPU-completed batches)\n";
        }
    }
    return true;
}
} // namespace
int wmain(int argc, wchar_t** argv) {
    std::cout.setf(std::ios::unitbuf);
    if (argc < 2) {
        std::cerr << "FieldglassCheck world|maps|game|models|materials|audio|scenarios|journey|engagement|"
                     "resolution|atlas|art|view|bench|load|orbital|animation|orbitart|expansion|displayperf|"
                     "meshimport|roster-pose|kinetic|aftermath|siteworks|scalepace|squadwalk|spawn-clearance|fieldwalk|soundfield|solar|deploymentlight|lightspill|audition|"
                     "facade-life|street-life|paper-weather|tank-secondary|street-study|field-photos|field-contact|map-extents|terrain-relief|surface-marks|relief-study|specular-study|gait-study [capture directory]\n";
        return 2;
    }
    try {
        auto exe = App::executableDir();
        auto dir = argc >= 3 ? fs::absolute(argv[2]) : fs::path(FIELDGLASS_CAPTURE_ROOT);
        fs::current_path(exe);
        std::wstring domain = argv[1];
        bool ok = false;
        if (domain == L"world")
            ok = testWorld(std::cout);
        else if (domain == L"maps")
            ok = testMaps(std::cout);
        else if (domain == L"map-extents")
            ok = vf::testMapExtents(std::cout);
        else if (domain == L"terrain-relief")
            ok = fgcheck::terrainRelief(std::cout);
        else if (domain == L"surface-marks")
            ok = fgcheck::surfaceMarks(std::cout);
        else if (domain == L"relief-study")
            ok = fgcheck::reliefStudy(dir,std::cout);
        else if (domain == L"game")
            ok = testGame(std::cout);
        else if (domain == L"models")
            ok = testModels(std::cout);
        else if (domain == L"audio")
            ok = testAudio((exe / L"assets").wstring(), std::cout);
        else if (domain == L"soundfield")
            ok = fgcheck::soundField(dir,std::cout);
        else if (domain == L"spawn-clearance")
            ok = fgcheck::spawnClearance(std::cout);
        else if (domain == L"facade-life")
            ok = fgcheck::facadeLife(std::cout);
        else if (domain == L"street-life")
            ok = fgcheck::streetLife(std::cout);
        else if (domain == L"paper-weather")
            ok = fgcheck::paperWeather(std::cout);
        else if (domain == L"tank-secondary")
            ok = fgcheck::tankSecondary(std::cout);
        else if (domain == L"street-study")
            ok = fgcheck::streetStudy(dir,std::cout);
        else if (domain == L"field-photos")
            ok = fgcheck::fieldPhotos(dir,std::cout);
        else if (domain == L"field-contact")
            ok = fgcheck::fieldContact(dir,std::cout);
        else if (domain == L"materials")
            ok = testMaterials(std::cout);
        else if (domain == L"art")
            ok = fgcheck::art(dir, std::cout);
        else if (domain == L"scenarios")
            ok = scenarios(std::cout);
        else if (domain == L"journey")
            ok = journey(dir, std::cout);
        else if (domain == L"engagement")
            ok = fgcheck::engagement(dir, std::cout);
        else if (domain == L"view")
            ok = fgcheck::voxelImage(dir, std::cout);
        else if (domain == L"resolution")
            ok = resolution(dir, std::cout);
        else if (domain == L"atlas")
            ok = atlas(dir, std::cout);
        else if (domain == L"bench")
            ok = benchmark(std::cout);
        else if (domain == L"load")
            ok = fgcheck::loadCase(std::cout);
        else if (domain == L"orbital")
            ok = fgcheck::orbital(std::cout) && fgcheck::freightIntercept(std::cout);
        else if (domain == L"animation")
            ok = fgcheck::animation(std::cout);
        else if (domain == L"orbitart")
            ok = fgcheck::orbitArt(dir,std::cout);
        else if (domain == L"expansion")
            ok = fgcheck::expansionJourney(dir,std::cout);
        else if (domain == L"displayperf")
            ok = fgcheck::displayPerf(dir,std::cout);
        else if (domain == L"meshimport")
            ok = vf::testMeshImports(std::cout);
        else if (domain == L"roster-pose")
            ok = fgcheck::rosterPose(std::cout);
        else if (domain == L"gait-study")
            ok = fgcheck::gaitStudy(std::cout);
        else if (domain == L"specular-study")
            ok = fgcheck::specularStudy(dir,std::cout);
        else if (domain == L"fieldwalk")
            ok = fgcheck::fieldWalk(dir,std::cout);
        else if (domain == L"kinetic")
            ok = fgcheck::kinetic(dir,std::cout);
        else if (domain == L"aftermath")
            ok = fgcheck::aftermath(dir,std::cout);
        else if (domain == L"siteworks")
            ok = fgcheck::siteworks(dir,std::cout);
        else if (domain == L"scalepace")
            ok = fgcheck::scalePace(dir,std::cout);
        else if (domain == L"squadwalk")
            ok = fgcheck::squadWalk(dir,std::cout);
        else if (domain == L"solar")
            ok = fgcheck::solar(dir,std::cout);
        else if (domain == L"deploymentlight")
            ok = fgcheck::deploymentLight(dir,std::cout);
        else if (domain == L"lightspill")
            ok = fgcheck::localFlash(dir,std::cout);
        else if (domain == L"audition")
            ok = fgcheck::artAudition(dir,std::cout);
        else
            throw std::runtime_error("Unknown check");
        std::cout << (ok ? "PASS" : "FAIL") << '\n';
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
