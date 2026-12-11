#include "native_driver.hpp"
#include <fstream>
#include <iomanip>
#include <limits>
#include <ostream>

namespace fgcheck {
namespace {
std::ostream& operator<<(std::ostream& out, V2 p) { return out << '(' << p.x << ',' << p.z << ')'; }
std::ostream& operator<<(std::ostream& out, V3 p) { return out << '(' << p.x << ',' << p.y << ',' << p.z << ')'; }
std::ostream& operator<<(std::ostream& out, Pixel p) { return out << '(' << p.x << ',' << p.y << ')'; }

const char* material(Mat m) {
    static constexpr const char* names[]{"air", "bedrock", "rock", "soil", "grass", "sand", "clay", "asphalt",
        "brick", "concrete", "wood", "leaf", "steel", "glass", "water", "ice", "char", "rubble", "fabric",
        "blue marking", "red marking", "gold marking", "green marking","succulent","plaster","roof sheet","roof tile","loose asphalt"};
    static_assert(sizeof(names) / sizeof(*names) == size_t(Mat::Count));
    return names[int(m)];
}

void identifyBuild(std::ostream& out) {
    wchar_t name[32768];
    const DWORD n = GetModuleFileNameW(nullptr, name, DWORD(sizeof(name) / sizeof(*name)));
    require(n && n < sizeof(name) / sizeof(*name), "Cannot identify the running check executable");
    const fs::path exe(name);
    std::ifstream image(exe, std::ios::binary);
    require(image.is_open(), "Cannot read the running check executable for its build fingerprint");
    uint64_t hash = 14695981039346656037ULL;
    std::array<char, 8192> block;
    while (image) {
        image.read(block.data(), block.size());
        for (std::streamsize i = 0; i < image.gcount(); ++i)
            hash = (hash ^ static_cast<unsigned char>(block[size_t(i)])) * 1099511628211ULL;
    }
    require(image.eof() && !image.bad(), "Incomplete executable fingerprint");
    out << "  Executable: " << exe << " fnv1a64=" << std::hex << hash << std::dec << '\n';
}

Pixel rounded(Pixel p) { return {std::round(p.x), std::round(p.y)}; }
int cell(float x) { return int(std::floor(x / Pitch)); }

// Frame the local field using the player's selection-center and wheel controls.
void frameSelection(Driver& d) {
    d.press(VK_SPACE);
    const auto& v = d.app.view();
    POINT p{v.width / 2, v.height / 2};
    require(ClientToScreen(d.app.window(), &p) != FALSE, "Cannot position the zoom gesture");
    SendMessageW(d.app.window(), WM_MOUSEWHEEL, MAKEWPARAM(0, 2 * WHEEL_DELTA), MAKELPARAM(p.x, p.y));
    d.draw();
}

struct Mark {
    Pixel pixel{};
    Hit seen{}, nearSurface{};
    bool prop = false;
};

// Scout in map space, but use the first surface under a rounded, HUD-exposed client pixel.
// Exclude occupied sites. A clear view from the unit to the neighborhood avoids accidentally
// testing a shot into the near wall of the player's own headquarters.
bool findMark(const Driver& d, const Unit& u, bool prop, const Mark* avoid, Mark& result) {
    const auto& g = d.app.match();
    const auto& w = g.world;
    const auto& v = d.app.view();
    const auto* armament = groundWeaponSpec(u.kind, g.players[u.owner].faction, u.weapon != 0);
    if (!armament) return false;
    const float reach = weaponRangeWorld(*armament) - .35f;
    const V3 eye{u.pos.x, u.y + spec(u.kind).radius, u.pos.z};
    const float stride = prop ? 2 * Pitch : 1.f;
    // Leave a full fixed tick of visible travel before contact. Range alone
    // does not say which part of that envelope the crew can see from here.
    const float minDistance=armament->muzzleVelocityMps*(SimulationStep*ProjectileTimeScale/OperationalMetersPerUnit)+2.f;
    for (float z = u.pos.z - reach; z <= u.pos.z + reach; z += stride) {
        for (float x = u.pos.x - reach; x <= u.pos.x + reach; x += stride) {
            V2 q{x, z};
            const float dist2 = dot(q - u.pos, q - u.pos);
            if (dist2 < minDistance * minDistance || dist2 > reach * reach || !g.visibleTo(0, q)) continue;
            const float top = w.height(q);
            if ((top > w.ground(q) + 3 * Pitch) != prop) continue;
            const Pixel p = rounded(d.screen(q, top));
            if (!d.exposed(p)) continue;
            auto h = pickField(g,v.camera.ray(p.x,p.y,v.width,v.height));
            if (!h.hit || len(xz(h.point) - q) > .4f) continue;
            q = xz(h.point);
            if (len(q - u.pos) > reach || !g.visibleTo(0, q) || h.material == Mat::Water) continue;
            if (avoid && len(q - xz(avoid->nearSurface.point)) < 8.f) continue;
            bool occupied = false;
            for (const auto& b : g.buildings) {
                const auto& s = b.stamp;
                if (q.x >= s.x0 * Pitch - 2 && q.x <= s.x1 * Pitch + 2 &&
                    q.z >= s.z0 * Pitch - 2 && q.z <= s.z1 * Pitch + 2) occupied = true;
            }
            for (const auto& other : g.units)
                if (len(q - other.pos) < 2.f) occupied = true;
            if (occupied) continue;
            const V3 sight = V3{q.x, w.ground(q) + Pitch, q.z} - eye;
            auto nearSurface = w.cast({eye, sight}, len(sight) + 3.f);
            if (!nearSurface.hit || len(xz(nearSurface.point) - q) > (prop ? 1.4f : 2.6f)) continue;
            const V3 inside=nearSurface.cellCenter;
            if ((inside.y >= w.ground(xz(inside))) != prop) continue;
            const Pixel impact = d.screen(xz(nearSurface.point), nearSurface.point.y);
            const float margin = v.height / v.camera.span;
            if (!d.exposed(impact) || !d.exposed({impact.x, impact.y - margin}) ||
                !d.exposed({impact.x, impact.y + margin})) continue;
            result = {p, h, nearSurface, prop};
            return true;
        }
    }
    return false;
}

struct Change {
    int before = 0, after = 0, removed = 0, added = 0, aboveGround = 0;
    std::array<int, int(Mat::Count)> lost{};
    V3 witness{};
    Mat was = Mat::Air;
    float nearest2 = std::numeric_limits<float>::max();
};

// A bounded lattice sample, not renderer colors, dirty flags, surface height or structure HP.
// Remember the old support in each column so excavated soil cannot stand in for a broken prop.
struct Sample {
    static constexpr int radius = 8, side = 2 * radius + 1;
    int x0, y0, z0;
    V3 at;
    std::array<Mat, side * side * side> old;
    std::array<int, side * side> land;
    Sample(const World& w, V3 p) : x0(cell(p.x) - radius), y0(cell(p.y) - radius), z0(cell(p.z) - radius), at(p) {
        for (int z = 0; z < side; ++z) for (int x = 0; x < side; ++x) {
            const int col = z * side + x;
            land[col] = cell(w.ground({(x0 + x + .5f) * Pitch, (z0 + z + .5f) * Pitch}));
            for (int y = 0; y < side; ++y) old[col * side + y] = w.get(x0 + x, y0 + y, z0 + z);
        }
    }
    Change compare(const World& w) const {
        Change c;
        for (int z = 0; z < side; ++z) for (int x = 0; x < side; ++x) for (int y = 0; y < side; ++y) {
            const int col = z * side + x;
            const Mat prev = old[col * side + y], now = w.get(x0 + x, y0 + y, z0 + z);
            c.before += prev != Mat::Air;
            c.after += now != Mat::Air;
            c.added += prev == Mat::Air && now != Mat::Air;
            if (prev == Mat::Air || now != Mat::Air) continue;
            ++c.removed;
            ++c.lost[int(prev)];
            c.aboveGround += y0 + y >= land[col];
            V3 center{(x0 + x + .5f) * Pitch, (y0 + y + .5f) * Pitch, (z0 + z + .5f) * Pitch};
            float d2 = dot(center - at, center - at);
            if (d2 < c.nearest2) { c.nearest2 = d2; c.witness = center; c.was = prev; }
        }
        return c;
    }
};

const Shot* localShot(const Game& g, Kind kind) {
    for (const auto& s : g.shots) if (s.owner == 0 && s.source == kind) return &s;
    return nullptr;
}
} // namespace

bool engagement(const fs::path& output, std::ostream& out) {
    identifyBuild(out);
    Driver d(output);
    const Game& g = d.app.match();
    const View& v = d.app.view();
    require(v.screen == Screen::Setup, "Expected a fresh briefing, not an existing match");
    d.choose(UiCmd::Biome, int(Biome::Forest));
    d.choose(UiCmd::Mode, int(Mode::Teams));
    d.choose(UiCmd::Side, 1);
    d.choose(UiCmd::Faction, int(Faction::NATO));
    d.choose(UiCmd::Climate, int(Climate::Rain));
    const auto seed = v.draft.seed;
    d.button(UiCmd::Start);
    out << std::fixed << std::setprecision(3) << "  Fresh skirmish: " << g.map.title << ", " << label(g.config.biome)
        << ", " << label(g.config.faction) << ", seed=" << g.config.seed << ", slots=" << g.players.size()
        << ", climate=" << label(g.config.climate) << ", weather=" << label(g.air.weather) << ", intensity=" << g.air.intensity
        << ", " << v.width << 'x' << v.height << ", " << d.app.adapter() << ", shadows=" << v.shadows
        << ", speed=" << BattlePaces[v.pace].label << ", sound output off; captures=" << output << '\n';
    require(v.screen == Screen::Battle && g.status == Status::Running && g.config.biome == Biome::Forest &&
        g.config.mode == Mode::Teams && g.config.side == 1 && g.players.size() == 2 && g.config.faction == Faction::NATO &&
        g.config.seed == seed && g.config.climate == Climate::Rain && g.air.weather == Weather::Rain && g.air.intensity > 0,
        "Expected the selected rainy 1v1 forest skirmish to deploy");

    const auto starter = std::find_if(g.units.begin(), g.units.end(), [](const Unit& u) {
        return u.owner == 0 && u.kind == Kind::Tank && u.hp > 0 && u.linked;
    });
    require(starter != g.units.end(), "No linked player armor available at deployment");
    const Id shooter = starter->id;
    const Kind kind = starter->kind;
    const V2 origin = starter->pos;
    const auto* armament = groundWeaponSpec(kind, g.players[starter->owner].faction, starter->weapon != 0);
    require(armament, "Starter armor has no public-spec ground munition");
    Pixel select = rounded(d.screen(origin, starter->y + spec(kind).radius * .6f));
    if (!d.exposed(select)) {
        d.mapCenter(origin * (1.f / g.world.size));
        select = rounded(d.screen(origin, starter->y + spec(kind).radius * .6f));
    }
    out << "  LMB select " << unitName(kind, g.config.faction) << " #" << shooter << " at " << origin << ", client=" << select << '\n';
    require(d.exposed(select), "Starter is covered by the HUD after centering");
    d.click(select);
    require(v.selected.size() == 1 && v.selected.front() == shooter, "Projected unit click did not select the designated armor");
    frameSelection(d);
    d.button(UiCmd::FireGround);
    require(v.aiming == Action::FireGround, "Ground fire on the selected unit's HUD did not arm");

    Mark target, control;
    if (!findMark(d, *starter, true, nullptr, target))
        require(findMark(d, *starter, false, nullptr, target), "Neither visible natural cover nor an open crater site is in range");
    require(findMark(d, *starter, false, &target, control), "No separate exposed ground patch for the rain/cancel control");
    const V2 rainSite = xz(control.seen.point);
    const Sample quiet(g.world, control.nearSurface.point);
    const float wet0 = g.world.conditions(rainSite).wet;
    d.mouse(WM_MOUSEMOVE, target.pixel);
    d.draw();
    out << "  Space, wheel +2; camera center=" << v.camera.center << ", span/yaw/elevation=" << v.camera.span << '/'
        << v.camera.yaw << '/' << v.camera.elevation << ". HUD Ground fire -> LMB " << target.pixel << ", "
        << (target.prop ? "natural aboveground cover" : "exposed ground") << ", picked " << material(target.seen.material)
        << " at " << target.seen.point << ", reticle XZ=" << v.point << ", t=" << g.time << '\n';
    require(v.pointValid && len(v.point - xz(target.seen.point)) < Pitch, "Reticle does not resolve to the selected map surface");
    d.capture(L"engagement-01-before.bmp");
    const V2 ordered = v.point;
    require(!localShot(g, kind), "The selected unit type already had a shot in flight before LMB");
    d.click(target.pixel);
    require(v.aiming == Action::None && v.selected.size() == 1 && v.selected.front() == shooter,
        "Target click was not acknowledged or lost the firing selection: " + v.toast);

    // Observe a real outgoing shot, not an order acknowledgement. Sample its first solid
    // intersection *before* it arrives, then compare immediately after the tracer ends.
    constexpr float frame = .05f;
    for (int i = 0; i < 40 && !localShot(g, kind); ++i) d.draw(frame);
    const auto* live = localShot(g, kind);
    require(live, "No player armor tracer appeared following the field click: " + v.toast);
    Shot last = *live;
    const float launch = g.time;
    out << "  Salvo t=" << launch << ", owner=" << last.owner << ", " << unitName(last.source, g.config.faction)
        << ", segment=" << last.prev << " -> " << last.pos << '\n';
    d.capture(L"engagement-02-salvo.bmp");
    require(len(xz(last.prev) - origin) < 2.f && len(last.pos - last.prev) > Pitch,
        "Observed tracer did not depart from the selected unit");
    // A curved shot's first tick is not its terminal direction. Observe the
    // final swept segment before App::frame consumes it and intersect that
    // segment with the untouched civilian survey of the marked patch.
    const Sample intact(g.world, target.nearSurface.point);
    for (int i = 0; i < 40 && localShot(g, kind); ++i) {
        d.pump();
        d.app.advance(frame);
        if (const auto* s = localShot(g, kind)) last = *s;
        else {
            const auto tracer=std::find_if(g.world.effects.begin(),g.world.effects.end(),[&](const WorldFx& fx){
                return fx.kind==FxKind::Tracer && len(fx.pos+fx.velocity-last.pos)<.01f;
            });
            require(tracer!=g.world.effects.end(),"Lost the terminal segment of the observed shot");
            const float distance=len(tracer->velocity);
            auto contact=g.world.castSurvey({last.pos,tracer->velocity*(-1.f)},distance+.02f);
            require(contact.hit && std::abs(contact.distance-distance)<.025f && len(xz(contact.point)-ordered)<3.f,
                    "Terminal segment did not meet surveyed material in the designated neighborhood");
            out << "  Observed terminal contact: " << material(contact.material) << " at " << contact.point << '\n';
        }
        d.draw();
    }
    const Change hit = intact.compare(g.world);
    out << "  Impact t=" << g.time << ", last tracer=" << last.pos << ", " << Sample::side << "^3 fine cells from ["
        << intact.x0 << ',' << intact.y0 << ',' << intact.z0 << "]: occupied " << hit.before << " -> " << hit.after
        << ", opened=" << hit.removed << ", filled=" << hit.added << ", aboveground opened=" << hit.aboveGround
        << ", net excavated map volume=" << (hit.before - hit.after) * Pitch * Pitch * Pitch << "; opened by material:";
    for (int m = 1; m < int(Mat::Count); ++m) if (hit.lost[m]) out << ' ' << material(Mat(m)) << '=' << hit.lost[m];
    if (hit.removed) out << "; nearest opened voxel center=" << hit.witness << ' ' << material(hit.was) << " -> air";
    out << '\n';
    d.capture(L"engagement-03-impact.bmp");
    require(!localShot(g, kind), "Tracer failed to resolve at the target");
    require(hit.after < hit.before && hit.nearest2 < (3 * Pitch) * (3 * Pitch),
        "Expected net solid-volume loss and a solid-to-air witness at the observed tracer contact");
    require(!target.prop || hit.aboveGround > 0, "Aimed at cover, but only the soil changed");

    // Let impact effects disperse and the shooter become ready before trying to cancel.
    const float settledAt = std::max(g.time + 4.f, launch + armament->reloadSeconds + .3f);
    constexpr float settleFrame=.15f;
    const int settleFrames=int(std::ceil((settledAt-g.time+SimulationStep)/(settleFrame*BattlePaces[v.pace].rate)))+1;
    for (int i=0;i<settleFrames && v.screen==Screen::Battle && g.time<settledAt;++i)d.draw(settleFrame);
    require(g.time >= settledAt && v.screen == Screen::Battle, "Match stopped before the wet, settled field could be observed");
    const Change settled = intact.compare(g.world);
    const float wet1 = g.world.conditions(rainSite).wet;
    const auto untouched = quiet.compare(g.world);
    out << "  Settled t=" << g.time << ": " << settled.removed << " originally occupied target cells still open ("
        << settled.aboveGround << " aboveground). Unshot open-ground XZ="
        << rainSite << ": wet " << wet0 << " -> " << wet1 << ", occupied " << untouched.before << " -> " << untouched.after
        << ", weather=" << label(g.air.weather) << '\n';
    d.capture(L"engagement-04-after.bmp");
    require(settled.removed > 0, "No persistent material opening after the impact effects dispersed");
    require(g.air.weather == Weather::Rain && wet1 > wet0 + .001f, "Rain did not increase measured wetness on unshot open ground");
    require(!untouched.removed && !untouched.added, "The remote control patch changed volume without being fired upon");

    d.press('F');
    d.mouse(WM_MOUSEMOVE, control.pixel);
    d.draw();
    require(v.aiming == Action::FireGround && v.pointValid && len(v.point - rainSite) < Pitch,
        "Follow-up ground-fire hotkey did not acquire the fresh control site");
    d.press(VK_ESCAPE);
    require(v.screen == Screen::Battle && v.aiming == Action::None && v.selected.size() == 1 && v.selected.front() == shooter,
        "Escape from targeting paused the match or lost the active unit");
    d.click(control.pixel);
    const float canceledAt = g.time;
    bool ghost = localShot(g, kind) != nullptr;
    for (int i = 0; i < 24; ++i) { d.draw(frame); ghost |= localShot(g, kind) != nullptr; }
    const Change canceled = quiet.compare(g.world);
    out << "  F -> hover " << control.pixel << " -> Esc -> ordinary LMB; t=" << canceledAt << ".." << g.time
        << ", expected no follow-up salvo/crater, observed player tracer=" << ghost << ", opened=" << canceled.removed
        << ", filled=" << canceled.added << '\n';
    require(g.time > canceledAt && !ghost && !canceled.removed && !canceled.added,
        "A canceled designation fired, altered the control volume, or failed to return to live play");
    return true;
}
} // namespace fgcheck
