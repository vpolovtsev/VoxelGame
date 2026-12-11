#include "app.hpp"
#include <chrono>
#include <iomanip>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
// Render-only workload, deliberately staged so the same camera sees every vehicle family and dense weather.
// Unlike the native player journeys, it is not a simulation of how quickly either side can afford these
// units.
bool loadCase(std::ostream& out) {
    using namespace vf;
    constexpr int width = 1280, height = 800;
    struct Window {
        HWND h;
        ~Window() {
            if (h)
                DestroyWindow(h);
        }
    } win{CreateWindowExW(0, L"STATIC", L"Fieldglass load measurement", WS_OVERLAPPEDWINDOW, 0, 0, width,
                          height, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr)};
    if (!win.h)
        throw std::runtime_error("Cannot allocate renderer measurement window");
    Renderer renderer;
    std::string error;
    if (!renderer.init(win.h, width, height, error))
        throw std::runtime_error(error);
    Game g;
    Config c;
    c.biome = Biome::Forest;
    c.side = 5;
    c.seed = 17091;
    c.climate = Climate::Rain;
    g.start(c);
    View v;
    v.width = width;
    v.height = height;
    v.screen = Screen::Setup;
    v.shadows = true;
    v.sampling = std::min(1,renderer.maxSampling());
    V2 mid{g.world.size * .5f, g.world.size * .5f};
    v.camera.center = {mid.x, g.world.ground(mid) + 2.5f, mid.z};
    v.camera.span = 39;
    v.camera.elevation = .87f;
    v.camera.yaw = .68f;
    g.units.clear();
    uint32_t seed = 0x16ab91u;
    auto rand = [&] {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return float(seed >> 8) / 16777216.f;
    };
    V2 right = xz(v.camera.right()), up = norm(xz(v.camera.up()));
    for (int j = 0; j < 10; ++j)
        for (int i = 0; i < 12; ++i) {
            Unit u;
            u.id = 2000u + uint32_t(i + j * 12);
            u.kind = Kind((i + 3 * j) % int(Kind::Count));
            u.owner = (i + j) % int(g.players.size());
            u.pos = mid + right * ((i - 5.5f) * 3.75f + (rand() - .5f) * 1.1f) +
                    up * ((j - 4.5f) * 3.1f + (rand() - .5f) * 1.1f);
            u.y = spec(u.kind).airborne ? g.world.height(u.pos) + 2.5f + rand() : g.world.ground(u.pos);
            u.yaw = (rand() - .5f) * Pi * 1.7f;
            u.turret = u.yaw + .17f;
            u.hp = spec(u.kind).hp;
            u.mud = rand() * .7f;
            u.members = (u.kind == Kind::Rifle || u.kind == Kind::AntiTank) ? 5 : 1;
            u.motion = .54f;
            u.travelPhase = (u.id%37)*.081f;
            u.previous = {u.pos, u.y, u.yaw, u.turret};
            u.previous.travelPhase = u.travelPhase;
            g.units.push_back(u);
        }
    // Make genuine craters and wet/scuffed ground once. Keep GPU batch timing free of fixture preparation.
    for (int i = 0; i < 8; ++i) {
        V2 q = mid + right * ((rand() - .5f) * 32) + up * ((rand() - .5f) * 22);
        V3 p{q.x, g.world.ground(q) + .05f, q.z};
        g.world.impact(p, {0, -1, 0}, 1.8f, Blow::Blast, seed);
        g.world.track(q, .3f, true);
    }
    auto draw = [&] {
        v.realTime += 1.f / 60;
        renderer.draw(g, v, 1.f / 60);
        renderer.present(false);
        g.world.acknowledge();
        g.world.effects.clear();
    };
    for (int i = 0; i < 5; ++i)
        draw();
    renderer.finish();
    std::array<double, 3> timings{};
    for (auto& value : timings) {
        auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 8; ++i)
            draw();
        renderer.finish();
        value =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 8;
    }
    std::sort(timings.begin(), timings.end());
    const auto extent=renderer.worldExtent();
    out << "  " << renderer.adapter()
        << ", output 1280x800, world " << extent.first << 'x' << extent.second << " (" << (v.sampling ? "1.5x" : "native")
        << "), traced sun, 5v5 forest rain seed 17091, span 39.\n  120 staged formations, "
           "8 impacted sites, wind and precipitation, no HUD or simulation; "
        << std::fixed << std::setprecision(2) << timings[1]
        << " ms/frame (median of three 8-frame GPU-completed batches; rendering only)\n";
    return true;
}
} // namespace fgcheck
