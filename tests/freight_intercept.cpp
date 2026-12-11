#include "clay_encounter.hpp"
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;

// A single row of editable voxels across the shot, not a visibility or damage override.
struct ScreenWall {
    int x, y, z;
    void paint(World& w, Mat m) const {
        for (int dx = -12; dx <= 12; ++dx)
            for (int dy = 0; dy < 28; ++dy) w.set(x + dx, y + dy, z, m);
    }
    int concrete(const World& w) const {
        int cells = 0;
        for (int dx = -12; dx <= 12; ++dx)
            for (int dy = 0; dy < 28; ++dy) cells += w.get(x + dx, y + dy, z) == Mat::Concrete;
        return cells;
    }
};

void encounter(std::ostream& out) {
    Config cfg;
    cfg.climate = Climate::Clear;
    Game g;
    const V2 works{40.5f, 40.5f}, pad = works + V2{16, 0}, firingPoint = works - V2{0, 11.5f};
    const V2 reserve{12, 17};
    deployClayEncounter(g, cfg, {"Freight lane", {{11, 11}, {58.5f, 51.5f}}, {pad}, pad, works});
    const int defender = g.players[1].team;
    g.sectors = {{pad, 4.8f, defender, defender, 1.f, defender}};
    auto expect = [&](bool ok, const char* why) {
        if (ok) return;
        const auto& o = g.orbit;
        out << "  t=" << g.time << " status=" << int(g.status) << " phase=" << phaseName(o.phase)
            << ' ' << o.elapsed << '/' << o.duration << " owner=" << o.owner << " hp=" << o.health
            << " cargo=(" << o.cargo.x << ',' << o.cargo.z << ") blocked=" << o.laneBlocked
            << " visible=" << g.visibleTo(0, o.cargo) << '/' << g.visibleTo(1, o.cargo) << '\n';
        for (const auto& s : g.sectors)
            out << "  flag=(" << s.pos.x << ',' << s.pos.z << ") radius=" << s.radius
                << " team=" << s.team << " present=" << s.present << " claim=" << s.claim
                << " progress=" << s.progress << '\n';
        for (const auto& p : g.players)
            out << "  team=" << p.team << " alive=" << p.alive << " credits=" << p.credits
                << " recon=" << o.recon[p.team] << " comms=" << o.comms[p.team] << '\n';
        for (const auto& u : g.units)
            out << "  unit #" << u.id << " owner=" << u.owner << " kind=" << int(u.kind)
                << " pos=(" << u.pos.x << ',' << u.pos.z << ") goal=(" << u.goal.x << ',' << u.goal.z
                << ") hp=" << u.hp << " linked=" << u.linked << " firedAt=" << u.firedAt << '\n';
        for (const auto& b : g.buildings)
            out << "  building #" << b.id << " owner=" << b.owner << " kind=" << int(b.kind)
                << " pos=(" << b.pos.x << ',' << b.pos.z << ") hp=" << b.health << '\n';
        for (const auto& s : g.shots)
            out << "  shot owner=" << s.owner << " source=" << int(s.source) << " pos=("
                << s.pos.x << ',' << s.pos.y << ',' << s.pos.z << ")\n";
        for (const auto& fx : g.world.effects) if (fx.kind == FxKind::Tracer)
            out << "  impact=(" << fx.pos.x << ',' << fx.pos.y << ',' << fx.pos.z << ")\n";
        throw std::runtime_error(why);
    };
    for (auto& b : g.buildings) {
        b.pos = g.map.starts[b.owner] + V2{b.kind == Build::HQ ? 0.f : 6.f, 0};
        b.yaw = 0;
        b.rally = b.pos + V2{0, 5};
        b.stamp = g.world.stamp(b.kind, b.pos, b.yaw, b.owner);
    }

    auto place = [&](Unit& u, V2 p) {
        u.pos = p;
        u.y = g.world.ground(p) + (spec(u.kind).airborne ? 7.f : 0.f);
        u.linked = true;
        Order stop;
        stop.action = Action::Stop;
        stop.units = {u.id};
        expect(g.issue(u.owner, stop).ok, "Could not restore the starter's control slot");
    };
    Id gun = 0, scout = 0, guard = 0;
    for (auto& u : g.units) {
        if (u.owner == 0 && u.kind == Kind::Tank) { gun = u.id; place(u, firingPoint); }
        else if (u.owner == 0) {
            scout = u.id;
            u.kind = Kind::Recon; // Sight relay only; it must not contribute any damage.
            u.hp = spec(u.kind).hp;
            u.members = 1;
            place(u, reserve + V2{-4, 0});
        } else if (u.kind == Kind::Rifle) {
            // Hold the flag in sight of the works, off the freight lane and outside the
            // attacker's opening guard range. The first shot must be the player's order.
            guard = u.id;
            place(u, pad + V2{-3.25f, 2.25f});
        }
        else place(u, g.map.starts[1] + V2{2, 7});
    }
    expect(gun && scout && guard, "Missing a starter needed for the freight encounter");
    auto reposition = [&](Id id, V2 p) {
        for (auto& u : g.units) if (u.id == id) { place(u, p); return; }
        throw std::runtime_error("Freight encounter actor lost");
    };
    auto tick = [&] {
        g.world.effects.clear();
        g.sounds.clear();
        g.step(.1f);
        g.world.acknowledge();
        expect(g.status == Status::Running && spaceportTeam(g) == defender,
               "Encounter lost its defending flag or ended independently of the shot");
    };
    Order attack;
    attack.action = Action::Attack;
    attack.target = PayloadId;
    attack.units = {gun};
    tick();
    expect(g.visibleTo(0, works) && g.unit(gun)->linked, "Shooter cannot see the works");
    expect(!g.issue(0, attack).ok, "Empty freight line accepted an attack");
    g.players[1].credits = satelliteCost(SatKind::Recon);
    expect(orderOrbit(g, 1, OrbitOrder::BuildRecon).ok, "Defender could not commission its load");
    expect(!g.issue(0, attack).ok, "Fabrication inside the visible works accepted an attack");

    // Resume the last fabrication tick, with the shooter withdrawn since the last fog update.
    reposition(gun, reserve);
    attack.point = reserve; // A visible fallback coordinate must not authorize a hidden ID.
    g.orbit.elapsed = g.orbit.duration - .05f;
    tick();
    expect(g.orbit.phase == LaunchPhase::AwaitingTransfer, "Paid payload did not reach the yard");
    expect(g.visibleTo(0, works) && !g.issue(0, attack).ok,
           "A stale sight texel without a live observer authorized a freight strike");
    for (int i = 0; i < 8 && g.visibleTo(0, works); ++i) tick();
    expect(!g.visibleTo(0, works) && !g.issue(0, attack).ok, "Fog allowed an attack by payload ID");
    Order friendly = attack;
    friendly.units = {guard};
    expect(g.unit(guard)->linked && g.visibleTo(1, works) && !g.issue(1, friendly).ok,
           "A linked guard could target its own visible freight");

    reposition(scout, works - V2{8, 0});
    for (int i = 0; i < 8 && !g.visibleTo(0, works); ++i) tick();
    expect(g.visibleTo(0, works), "Returning scout did not restore sight");
    reposition(gun, firingPoint);
    const float full = g.orbit.health;
    expect(full > 0 && g.issue(0, attack).ok && len(g.unit(gun)->goal - works) < .1f,
           "Player could not designate the spotted, waiting freight");
    tick();
    const auto shot = std::find_if(g.shots.begin(), g.shots.end(), [&](const Shot& s) {
        return s.owner == 0 && s.source == g.unit(gun)->kind;
    });
    expect(shot != g.shots.end() && shot->pos.z > firingPoint.z && shot->pos.z < works.z - 2 * Pitch &&
           g.orbit.health == full, "Expected a travelling shot, not immediate freight damage");
    const ScreenWall wall{int(works.x / Pitch), int(g.world.ground(works) / Pitch),
                          int((shot->pos.z + works.z) * .5f / Pitch)};
    wall.paint(g.world, Mat::Concrete);
    const int intact = wall.concrete(g.world);
    for (int i = 0; i < 8 && wall.concrete(g.world) == intact; ++i) tick();
    expect(wall.concrete(g.world) < intact && g.orbit.phase == LaunchPhase::AwaitingTransfer &&
           g.orbit.health == full, "In-flight shot failed to strike the wall and spare the load");
    expect(std::none_of(g.shots.begin(), g.shots.end(), [](const Shot& s) { return s.owner == 0; }),
           "The intercepted projectile continued beyond the wall");

    wall.paint(g.world, Mat::Air);
    expect(orderOrbit(g, 1, OrbitOrder::Dispatch).ok && g.issue(0, attack).ok,
           "Could not order an attack on the departing enemy load");
    bool moved = false, airborneShot = false;
    int damagingImpacts = 0;
    for (int i = 0; i < 220 && g.orbit.phase != LaunchPhase::Idle; ++i) {
        const float hp = g.orbit.health;
        const V2 position = g.orbit.cargo;
        tick();
        expect(g.orbit.phase != LaunchPhase::Ascent, "The designated freight launched before it was lost");
        moved |= g.orbit.phase == LaunchPhase::Transferring && len(g.orbit.cargo - works) > Pitch;
        for (const auto& s : g.shots) airborneShot |= s.owner == 0 && s.source == Kind::Tank;
        if (g.orbit.health < hp) {
            expect(airborneShot && std::any_of(g.world.effects.begin(), g.world.effects.end(), [&](const Fx& fx) {
                return fx.kind == FxKind::Tracer && len(xz(fx.pos) - position) < 4.f;
            }), "Freight health fell without a projectile arriving at the load");
            ++damagingImpacts;
            airborneShot = false;
        }
    }
    expect(moved && damagingImpacts && g.orbit.phase == LaunchPhase::Idle && g.orbit.owner < 0 &&
           g.orbit.health == 0, "Combat did not destroy the dispatched freight and release the line");
    expect(!g.issue(0, attack).ok, "Destroyed freight remained a valid contact");
    expect(std::none_of(g.orbit.recon.begin(), g.orbit.recon.end(), [](bool b) { return b; }) &&
           std::none_of(g.orbit.comms.begin(), g.orbit.comms.end(), [](bool b) { return b; }),
           "Destroying prelaunch freight granted an orbital bonus");
    const float lostAt = g.time;

    // Control save: a second paid load has made it to the final countdown tick.
    // Its live freight ID must cease to be a ground target at liftoff, not at bonus grant.
    g.players[1].credits = satelliteCost(SatKind::Comms);
    expect(orderOrbit(g, 1, OrbitOrder::BuildComms).ok, "The lost payload still occupied the production line");
    g.orbit.phase = LaunchPhase::Countdown;
    g.orbit.cargo = g.orbit.previousCargo = pad;
    g.orbit.duration = .1f;
    g.orbit.elapsed = 0;
    reposition(gun, pad - V2{0, 11.5f});
    expect(g.visibleTo(0, pad) && g.issue(0, attack).ok, "Visible countdown was not a ground target");
    tick();
    expect(g.orbit.phase == LaunchPhase::Ascent && g.orbit.health > 0 && g.visibleTo(0, pad) &&
           g.unit(gun)->linked && !g.issue(0, attack).ok, "The airborne payload still accepted a ground strike");
    out << "  Hidden, friendly and sheltered freight refused; first round stopped in concrete. "
        << damagingImpacts << " damaging impacts before launch; line idle, no satellite at t=" << lostAt
        << "s. A replacement load stopped accepting ground attacks at liftoff.\n";
}
} // namespace

bool freightIntercept(std::ostream& out) {
    try { encounter(out); return true; }
    catch (const std::exception& e) { out << "  Freight intercept: " << e.what() << '\n'; return false; }
}
} // namespace fgcheck
