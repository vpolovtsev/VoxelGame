#include "../src/game.hpp"
#include "../src/orbital.hpp"
#include "../src/freight_pose.hpp"
#include <ostream>
#include <stdexcept>
#include <utility>

namespace fgcheck {
namespace {
using namespace vf;

void expect(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
Order unitOrder(Action a, Id id, V2 p = {}) {
    Order o; o.action = a; o.units = {id}; o.point = p; return o;
}

// A saved forward command post on real surveyed ground. Keep the HQ and
// troop exits off both aprons; the guard will drive from its actual spawn.
V2 forwardPost(const World& w, const MapInfo& map, int slot, float range) {
    const V2 radial=norm(map.starts[slot]-map.launchPad), side{radial.z,-radial.x};
    for (float r : {range,range+3,range+6}) for (int j=0;j<=16;++j) {
        float a=((j+1)/2)*(j%2?1:-1)*(Pi/16);
        V2 dir=radial*std::cos(a)+side*std::sin(a), p=map.launchPad+dir*r;
        float yaw=std::atan2(-dir.x,-dir.z);
        // Leave the works unseen when the guard withdraws to its home garrison.
        if (len(p-map.satelliteWorks)<32) continue;
        if (w.canPlace(Build::HQ,p,yaw) && w.canPlace(Build::Barracks,p+V2{-dir.z,dir.x}*5.6f,yaw) &&
            w.passable(p-dir*4,true)) return p;
    }
    throw std::runtime_error("No usable forward command post outside the spaceport");
}

// Keep the generated freight road, central flag, terrain and real command
// network. Other resource sectors and starting armies aren't in this encounter.
struct Encounter {
    Game& g;
    std::ostream& out;
    Id guard = 0, rifle = 0, rival = 0;
    int opponent;
    bool parkRival;
    V2 pad, works, outward, guardHome, rivalHome;

    Encounter(Game& game, Mode mode, std::ostream& log, bool park=true)
        : g(game), out(log), opponent(mode == Mode::Teams ? 2 : 1), parkRival(park) {
        Config c; c.side = 2; c.mode = mode; c.climate = Climate::Clear;
        auto terrain=generate(g.world,c);
        // Scripted guards need local command but must not see the freight from home.
        // The lone autonomous tank starts on the nearer approach, before reinforcements.
        if (park) terrain.starts[0]=forwardPost(g.world,terrain,0,32);
        if (mode==Mode::FFA) terrain.starts[opponent]=forwardPost(g.world,terrain,opponent,park?76.f:26.f);
        g.deploy(c,std::move(terrain));
        pad = g.map.launchPad; works = g.map.satelliteWorks; outward = norm(works-pad);
        auto otherFlag = [&](const Sector& s){ return len(s.pos-pad) > s.radius; };
        g.sectors.erase(std::remove_if(g.sectors.begin(), g.sectors.end(), otherFlag), g.sectors.end());
        expect(g.sectors.size() == 1, "Spaceport has no unique capturable sector");
        for (auto& p : g.players) p.credits = 0;
        for (auto& u : g.units) {
            if (u.owner == 0 && u.kind == Kind::Tank) { guard = u.id; guardHome = u.pos; }
            else if (u.owner == 0 && u.kind == Kind::Rifle) rifle = u.id;
            else if (u.owner == opponent && u.kind == Kind::Tank) { rival = u.id; rivalHome = u.pos; }
            else { u.hp=0; continue; }
            if (park && u.kind==Kind::Tank) { u.kind=Kind::Jammer; u.hp=spec(u.kind).hp; }
        }
        expect(guard && rifle && rival, "Missing encounter forces");
        tick();
    }

    void stage(Id id, Kind k, V2 p) {
        for (auto& u : g.units) if (u.id == id) {
            expect(g.world.passable(p, k != Kind::Rifle), "Restored actor is not on traversable ground");
            u.kind = k; u.pos = u.goal = p; u.y = g.world.ground(p); u.yaw = u.turret = 0;
            u.previous = {p, u.y, 0, 0}; u.hp = spec(k).hp; u.motion = 0; u.moving = false;
            return;
        }
        throw std::runtime_error("Restored actor is no longer in the match");
    }

    void tick() {
        if (parkRival) { // isolate the hostile actor only in the scripted interception encounters
            auto* u = g.unit(rival);
            if (u && u->linked && u->moving) g.issue(opponent, unitOrder(Action::Stop, rival));
        }
        g.step(.1f);
        expect(g.status == Status::Running, "The encounter ended before resolving its payload");
        g.world.acknowledge(); g.world.effects.clear(); g.sounds.clear();
    }
    void ticks(int n) { while (n-- > 0) tick(); }
    template<class Pred> void until(Pred done, int limit, const char* failure) {
        while (!done() && limit-- > 0) tick();
        expect(done(), failure);
    }
    void phase(LaunchPhase p, int limit) {
        until([&]{ return g.orbit.phase == p; }, limit, phaseName(p));
    }
    void takePort(int owner=0) {
        const Id id=owner==0?guard:rival;
        const auto* u=g.unit(id);
        expect(u && len(u->pos-pad)>g.sectors.front().radius,"Guard must begin its capture outside the flag");
        const V2 start=u->pos, goal=pad+outward*1.5f;
        const float sent=g.time, distance=len(goal-start);
        auto move=g.issue(owner,unitOrder(Action::Move,id,goal));
        if (!move.ok) {
            out << "  Rejected Move for #" << id << " at (" << start.x << ',' << start.z << "), t="
                << sent << ", linked=" << u->linked << ", flag distance=" << distance << '\n';
            throw std::runtime_error("Spaceport Move rejected: "+move.message);
        }
        const bool parked=parkRival;
        if (id==rival) parkRival=false;
        const float deadline=sent+12+2*distance/spec(u->kind).speed;
        while (spaceportTeam(g)!=g.players[owner].team && g.time<deadline) tick();
        parkRival=parked;
        u=g.unit(id);
        out << "  Spaceport guard #" << id << " from (" << start.x << ',' << start.z << ") to flag ("
            << pad.x << ',' << pad.z << "), order distance=" << distance << ", elapsed=" << g.time-sent;
        if (u) out << ", last=(" << u->pos.x << ',' << u->pos.z << "), linked=" << u->linked;
        out << '\n';
        expect(spaceportTeam(g)==g.players[owner].team && u && len(u->pos-pad)<=g.sectors.front().radius,
               "Ground guard never secured the flag");
        auto stop=g.issue(owner,unitOrder(Action::Stop,id));
        if (!stop.ok) throw std::runtime_error("Captured spaceport Stop rejected: "+stop.message);
    }
};

// Both defects are off the centerline. The post must veto grading even
// though the nearby crater is itself repairable under the parked launcher.
void blockedBerth(Encounter& e,V2 bay,V2 side) {
    auto& g=e.g;auto& w=g.world;auto& o=g.orbit;auto& bank=g.players[0].credits;
    // The rear outside corner rests beyond both the main lane and the pad.
    V2 post=bay+side*1.5f,cut=bay+side*2.65f+e.outward*1.5f;
    int x=int(post.x/Pitch),z=int(post.z/Pitch),y=int(w.ground(post)/Pitch);
    int cx=int(cut.x/Pitch),cz=int(cut.z/Pitch),grade=int(w.ground(cut)/Pitch);
    Mat coat=w.get(cx,grade-1,cz);
    expect(w.get(x,y,z)==Mat::Air && (coat==Mat::Asphalt || coat==Mat::Concrete),"No surveyed loading berth");
    w.set(x,y,z,Mat::Steel);
    for(int k=1;k<=6;++k)w.set(cx,grade-k,cz,Mat::Air);
    e.phase(LaunchPhase::Loading,180);
    e.ticks(4);
    expect(o.laneBlocked && o.elapsed==0 && len(o.cargo-bay)<.01f && cargoExposed(o),
           "Loading advanced into a blocked siding or stopped the wrong road leg");
    float before=bank,depth=w.ground(cut);
    expect(before>=roadRepairCost() && !orderOrbit(g,0,OrbitOrder::RepairLane).ok && bank==before &&
           w.get(x,y,z)==Mat::Steel && w.ground(cut)==depth,"Partial siding repair charged through a hard obstruction");
    w.set(x,y,z,Mat::Air);
    e.tick();
    before=bank;
    expect(o.laneBlocked && o.elapsed==0 && orderOrbit(g,0,OrbitOrder::RepairLane).ok &&
           bank==before-roadRepairCost() && w.ground(cut)==grade*Pitch && w.get(cx,grade-1,cz)==coat,
           "Removing a hard post did not make the remaining siding crater serviceable");
    e.tick();
    expect(!o.laneBlocked && o.elapsed>0 && len(o.cargo-bay)<.01f,"Clearing the berth did not restart loading");
}

void blockedSlide(Encounter& e,V2 bay,V2 side) {
    auto& g=e.g;auto& w=g.world;auto& o=g.orbit;auto& ai=g.players[1];
    e.phase(LaunchPhase::Loading,180);
    // Only the forward end of the launcher sweeps here, partway into
    // its slide. A single long clock step must not skip that crossing.
    V2 post=bay+side*.35f-e.outward*2.4f;
    int x=int(post.x/Pitch),z=int(post.z/Pitch),y=int(w.ground(post)/Pitch);
    expect(w.get(x,y,z)==Mat::Air,"Expected a clear approach to the pad");
    w.set(x,y,z,Mat::Steel);
    stepOrbit(g,o.duration);
    V2 stopped=xz(freight::current(g).center);
    float offset=dot(stopped-bay,side),held=o.elapsed,fee=roadRepairCost();
    expect(o.phase==LaunchPhase::Loading && o.laneBlocked && offset<1.97f &&
           offset>dot(post-bay,side)+FreightLauncher.halfWidth && len(o.cargo-bay)<.01f,
           "Launcher did not stop short of the post during the lateral handoff");
    stepOrbit(g,SimulationStep);
    expect(o.laneBlocked && o.elapsed==held && len(xz(freight::current(g).center)-stopped)<.001f,
           "Blocked loading carriage drifted on a retry");
    ai.credits=fee-1;
    expect(ai.income>0 && !planOrbitAI(g,1),"AI saved its income for an unrepairable siding post");
    ai.credits=fee*2;
    expect(!planOrbitAI(g,1) && ai.credits==fee*2 && w.get(x,y,z)==Mat::Steel,
           "AI paid to grade through a hard siding obstruction");
    w.set(x,y,z,Mat::Air);
    for(int k=1;k<=6;++k)w.set(x,y-k,z,Mat::Air);
    ai.credits=fee-1;
    expect(planOrbitAI(g,1) && ai.credits==fee-1 && w.ground(post)<y*Pitch,
           "AI failed to reserve for repairable damage in the next lateral stride");
    ai.credits=fee*2;
    expect(!planOrbitAI(g,1) && ai.credits==fee && w.ground(post)==y*Pitch && o.elapsed==held &&
           !orderOrbit(g,1,OrbitOrder::RepairLane).ok && ai.credits==fee,
           "AI road crew failed to repave the obstructed column exactly once");
    stepOrbit(g,SimulationStep);
    expect(!o.laneBlocked && o.elapsed>held && dot(xz(freight::current(g).center)-stopped,side)<0,
           "Serviced carriage did not move toward the centerline on the next tick");
}

bool allSeen(const Game& g, int player) {
    uint16_t bit = uint16_t(1u << g.players[player].team);
    const auto& fog = g.visionMask();
    return !fog.empty() && std::all_of(fog.begin(), fog.end(), [bit](uint16_t m){return (m & bit) != 0;});
}

void teamRecon(Game& g, std::ostream& out) {
    Encounter e(g, Mode::Teams, out);
    auto& o = g.orbit; auto& me = g.players[0]; auto& ally = g.players[1];
    const int team = me.team;
    float cost = satelliteCost(SatKind::Recon);
    me.credits = cost;
    expect(!orderOrbit(g, 0, OrbitOrder::BuildRecon).ok && me.credits == cost,
           "Funds alone commissioned an unclaimed spaceport");
    e.takePort();
    me.credits = cost-1; ally.credits = cost+15;
    expect(!orderOrbit(g, 0, OrbitOrder::BuildRecon).ok && me.credits == cost-1 && ally.credits == cost+15,
           "Commandeered an ally's wallet for an unaffordable satellite");
    me.credits = cost;
    expect(orderOrbit(g, 0, OrbitOrder::BuildRecon).ok && me.credits == 0 && ally.credits == cost+15,
           "The paying commander was not charged exactly once");
    float assemblyHP = o.health;
    damageOrbit(g, e.opponent, 500);
    expect(!cargoExposed(o) && o.health == assemblyHP, "Unfinished components became a selectable freight target");
    expect(!orderOrbit(g, 1, OrbitOrder::BuildRecon).ok && ally.credits == cost+15 &&
           !orderOrbit(g, 1, OrbitOrder::Dispatch).ok, "A second order bypassed the occupied assembly line");
    ally.credits = 0;
    e.ticks(10);
    float built = o.elapsed;
    e.stage(e.rival, Kind::Jammer, e.pad);
    e.ticks(12);
    expect(spaceportTeam(g) < 0 && o.phase == LaunchPhase::Fabricating && built == o.elapsed,
           "Contested ground advanced the fabrication clock");
    e.stage(e.rival, Kind::Jammer, e.rivalHome);
    e.ticks(110);
    expect(o.phase == LaunchPhase::Fabricating && o.elapsed > built+10 && !o.recon[team] && !allSeen(g,0),
           "Assembly failed to resume, completed prematurely, or granted early sight");
    e.phase(LaunchPhase::AwaitingTransfer, 450);
    e.ticks(15);
    float readyHP = o.health;
    damageOrbit(g, 1, 5);
    expect(o.health == readyHP, "An ally damaged the shipment on its parked low-loader");
    damageOrbit(g, e.opponent, 5);
    expect(o.phase == LaunchPhase::AwaitingTransfer && cargoExposed(o) && o.health == readyHP-5 && !o.recon[team] &&
           len(o.cargo-e.works) < .01f, "Completed freight was not vulnerable while it waited at the works");
    float balance = ally.credits;
    expect(orderOrbit(g, 1, OrbitOrder::Dispatch).ok && !orderOrbit(g, 0, OrbitOrder::Dispatch).ok &&
           ally.credits == balance, "Allied dispatch failed, charged twice, or restarted the carrier");

    V2 bay = e.pad+e.outward*freight::BayStandoff;
    V2 right{-e.outward.z,e.outward.x};
    V2 obstruction = (e.works+bay)*.5f + right*.625f; // misses the old center-wheel clearance
    int x = int(obstruction.x/Pitch), z = int(obstruction.z/Pitch), y = int(g.world.ground(obstruction)/Pitch);
    std::array<Mat,12> former{};
    for (int i = 0; i < int(former.size()); ++i) {
        former[i] = g.world.get(x,y+i,z); g.world.set(x,y+i,z,Mat::Steel);
    }
    expect(g.world.passable((e.works+bay)*.5f,true), "Shoulder post unexpectedly obstructed the lane center");
    e.until([&]{return o.laneBlocked;}, 180, "Freight passed through a solid service-lane barrier");
    V2 stopped = o.cargo; float work = o.elapsed;
    e.ticks(18);
    expect(o.phase == LaunchPhase::Transferring && cargoExposed(o) && work == o.elapsed &&
           len(stopped-o.cargo) < .001f && len(stopped-e.works) > 1 &&
           dot(stopped-obstruction,e.outward) > FreightDolly.front-.2f,
           "The loaded dolly failed to stop at its front corner or accrued time while blocked");
    balance=me.credits;
    expect(balance>=roadRepairCost() && !orderOrbit(g,0,OrbitOrder::RepairLane).ok && me.credits==balance &&
           g.world.get(x,y+4,z)==Mat::Steel,"Road service cut through a hard shoulder post or charged without clearing it");
    float hp = o.health; damageOrbit(g, 1, 35);
    expect(o.health == hp, "Allied fire destroyed shared freight");
    damageOrbit(g, e.opponent, 15);
    expect(o.health == hp-15, "Blocked freight was immune to hostile damage");
    for (int i = 0; i < int(former.size()); ++i) g.world.set(x,y+i,z,former[i]);
    e.tick();
    expect(!o.laneBlocked && len(o.previousCargo-stopped)<.001f && len(o.cargo-stopped)>0,
           "Clearing the route did not restart the actual stopped carrier");
    // Saved blast scar: torn road bed and a loose crown beside it. Service
    // must change the actual columns, not just forgive one failed movement.
    V2 scar=(e.works+bay)*.5f-e.outward*2.f;
    int cx=int(scar.x/Pitch),cz=int(scar.z/Pitch),grade=int(g.world.ground(scar)/Pitch);
    Mat coating=g.world.get(cx,grade-1,cz);
    for(int k=grade-1;k>=grade-6;--k)g.world.set(cx,k,cz,Mat::Air);
    g.world.set(cx+1,grade,cz,Mat::Aggregate);
    e.until([&]{return o.laneBlocked;},80,"A demolished section of hardstand did not stop freight");
    V2 held=o.cargo; float scarGrade=g.world.ground(scar);
    me.credits=roadRepairCost()-1;
    expect(!orderOrbit(g,0,OrbitOrder::RepairLane).ok && me.credits==roadRepairCost()-1 &&
           g.world.ground(scar)==scarGrade,"Insufficient funds changed the physical road");
    me.credits=roadRepairCost()*2;
    expect(orderOrbit(g,0,OrbitOrder::RepairLane).ok && me.credits==roadRepairCost() &&
           g.world.ground(scar)==grade*Pitch && g.world.get(cx,grade-1,cz)==coating &&
           g.world.get(cx+1,grade,cz)==Mat::Air,"Paid grading did not restore survey height, fresh paving and loose spoil");
    expect(!orderOrbit(g,0,OrbitOrder::RepairLane).ok && me.credits==roadRepairCost(),
           "A second click before the next tick billed the same road works twice");
    e.tick();
    expect(!o.laneBlocked && len(o.cargo-held)>0,"The repaved road did not carry the stalled freight forward");
    blockedBerth(e,bay,right);
    expect(len(o.cargo-bay)<.01f && cargoExposed(o) && !o.recon[team], "Did not stop and load at the offset bay");
    // A linked builder sees the bare destination while the carrier is still
    // at the bay. Use the same wire blueprint, site and crew after rollout.
    e.stage(e.rifle,Kind::Rifle,e.pad+e.outward*3.8f);
    Order barrier; barrier.action=Action::Build; barrier.build=Build::Wire; barrier.point=e.pad;
    barrier.yaw=std::atan2(e.outward.x,e.outward.z);
    me.credits+=spec(barrier.build).cost;
    e.until([&]{return g.canBuild(0,barrier.build,barrier.point,barrier.yaw);},13,
            "Builder could not see or reach the empty pad before rollout");
    e.phase(LaunchPhase::Rollout, 100); e.ticks(12);
    expect(len(o.cargo-bay)>.2f && len(o.cargo-e.pad)>.2f && cargoExposed(o), "Rollout skipped the ground journey to the pad");
    Order acrossDeck=barrier; acrossDeck.point=o.cargo;
    float movingBalance=me.credits;
    expect(g.world.canPlace(acrossDeck.build,acrossDeck.point,acrossDeck.yaw) &&
           !g.canBuild(0,acrossDeck.build,acrossDeck.point,acrossDeck.yaw) &&
           !g.issue(0,acrossDeck).ok && me.credits==movingBalance,
           "The player was allowed to stamp wire across the rolling chassis");
    e.phase(LaunchPhase::Countdown, 90);
    expect(len(o.cargo-e.pad)<.01f && cargoExposed(o) && o.health==hp-15, "Pad countdown lost its vulnerable, damaged payload");
    e.ticks(58); // the launcher is upright on the pad
    float beforeBuild=me.credits;
    expect(!g.canBuild(0,barrier.build,barrier.point,barrier.yaw) && !g.issue(0,barrier).ok && me.credits==beforeBuild,
           "Construction occupied the erected rocket or charged for a rejected site");
    e.phase(LaunchPhase::Ascent, 120);
    damageOrbit(g, e.opponent, 500);
    expect(!cargoExposed(o) && o.phase==LaunchPhase::Ascent && !o.recon[team] && !allSeen(g,0),
           "Liftoff was still ground freight or published coverage before orbit");
    e.phase(LaunchPhase::Idle, 70);
    e.until([&]{return allSeen(g,0);}, 7, "Deployed recon did not publish the whole team sight texture");
    expect(o.recon[team] && !o.comms[team] && allSeen(g,1) && !allSeen(g,e.opponent) &&
           g.visibleTo(1,g.map.starts[e.opponent]), "Recon coverage lost an ally or leaked to another team");
    ally.credits = cost;
    expect(!orderOrbit(g,1,OrbitOrder::BuildRecon).ok && ally.credits==cost,
           "An allied duplicate charged again after deployment");
    ally.credits = satelliteCost(SatKind::Comms);
    expect(orderOrbit(g,1,OrbitOrder::BuildComms).ok && ally.credits==0 && o.recon[team] && allSeen(g,0),
           "Reusing the shared line for communications disabled the deployed recon satellite");
    expect(g.issue(0,barrier).ok, "Vacating the launch pad did not release the same lawful construction site");
    stepOrbit(g,o.duration-o.elapsed);
    expect(orderOrbit(g,1,OrbitOrder::Dispatch).ok,"Next completed shipment failed to dispatch");
    blockedSlide(e,bay,right);
    e.until([&]{return o.laneBlocked;},360,"Loaded launcher crossed a player's occupied road");
    expect(o.phase==LaunchPhase::Rollout && len(o.cargo-e.pad)>1.f && !o.comms[team],
           "The second payload did not stop before the player-built obstruction");
    me.credits+=roadRepairCost();balance=me.credits;
    expect(!orderOrbit(g,0,OrbitOrder::RepairLane).ok && me.credits==balance && o.laneBlocked,
           "Road graders removed an intentional wire obstruction or charged for it");
    out << "  Recon active across " << g.visionMask().size()
        << " sight cells for the team, hostile shroud retained. Carrier held "
        << len(stopped-e.works) << " units from the works until the lane reopened.\n";
}

// A remote, walkable command post, chosen from this generated map rather than
// relying on a particular corner, map size, spawn ordering or radio distance.
V2 remotePost(const Game& g) {
    V2 best{}; float score = -1;
    for (int z = 3; z < g.world.size-2; z += 5) for (int x = 3; x < g.world.size-2; x += 5) {
        V2 p{x+.5f,z+.5f};
        if (!g.world.passable(p,false)) continue;
        float nearest = float(g.world.size)*2;
        for (const auto& b : g.buildings) if (b.kind == Build::HQ && b.owner == 0)
            nearest = std::min(nearest,len(b.pos-p));
        if (nearest > score) { score = nearest; best = p; }
    }
    expect(score>0,"No remote ground on generated map"); return best;
}

void rivalComms(Game& g, std::ostream& out) {
    Encounter e(g, Mode::FFA, out);
    auto& o = g.orbit; const int team = g.players[0].team, other = g.players[e.opponent].team;
    expect(team != other && !o.recon[team] && !allSeen(g,0), "Fresh FFA inherited the previous team's coverage");
    e.takePort(); g.players[0].credits = satelliteCost(SatKind::Comms);
    expect(orderOrbit(g,0,OrbitOrder::BuildComms).ok && !orderOrbit(g,e.opponent,OrbitOrder::Dispatch).ok,
           "Independent FFA rival shared launch authority");
    e.stage(e.guard, Kind::Tank, e.works);
    e.tick(); float paused = o.elapsed; e.ticks(3);
    expect(spaceportTeam(g)<0 && o.phase==LaunchPhase::Fabricating && o.elapsed==paused,
           "Empty spaceport continued working on a lingering flag color");
    // Restore the first commander's vehicle at home; the new flag holder is
    // unopposed and the old project has neither an escort nor a refund.
    e.stage(e.guard,Kind::Tank,e.guardHome);
    e.takePort(e.opponent);
    expect(o.phase==LaunchPhase::Idle && !o.comms[team] && g.players[0].credits<satelliteCost(SatKind::Comms),
           "Captured assembly line stayed locked, refunded spent funds or granted the abandoned asset");
    // Just below price, but enough to tempt ordinary construction/recruitment:
    // leave spending and the dispatch decision to the real AI planning turns.
    g.players[e.opponent].credits = satelliteCost(SatKind::Recon)-38.f;
    e.until([&]{return o.phase==LaunchPhase::Fabricating && o.owner==e.opponent;}, 150,
            "Computer failed to save flag income and buy an affordable satellite");
    // Advance only the paid fabrication work here. The full-clock timed build
    // is exercised above; this encounter isolates AI dispatch and interception.
    stepOrbit(g,o.duration-o.elapsed);
    expect(o.phase==LaunchPhase::AwaitingTransfer && !o.recon[other], "Paid AI payload failed to await an actual dispatch order");
    e.phase(LaunchPhase::Transferring,45);
    Order mark = unitOrder(Action::Attack,e.guard); mark.target=PayloadId;
    expect(!g.visibleTo(0,o.cargo) && !g.issue(0,mark).ok, "An unseen rival shipment accepted a remote attack order");
    e.stage(e.rival,Kind::Jammer,e.rivalHome);
    V2 post = e.works + norm(e.pad-e.works)*4.f;
    e.stage(e.guard,Kind::Jammer,post);
    // The abandoned carrier is still exposed at the works end of the lane.
    // Keep a sliver of health so the check measures one actual ordered hit,
    // not an incidental unit's sustained fire or a particular weapon balance.
    damageOrbit(g,0,o.health-.5f);
    e.until([&]{return g.visibleTo(0,o.cargo) && g.unit(e.guard)->linked;},12,"No sight of the exposed carrier");
    e.stage(e.guard,Kind::Tank,post);
    expect(g.issue(0,mark).ok,"Visible hostile freight could not be marked with an attack order");
    e.until([&]{return o.phase==LaunchPhase::Idle;}, 100, "A real hostile attack did not destroy the exposed freight");
    expect(!o.recon[other] && !g.issue(0,mark).ok,"Destroyed cargo granted coverage or remained selectable for attack");

    e.takePort(); g.players[0].credits = satelliteCost(SatKind::Comms);
    expect(orderOrbit(g,0,OrbitOrder::BuildComms).ok,"Unable to recommission a destroyed line");
    e.phase(LaunchPhase::AwaitingTransfer,520);
    expect(orderOrbit(g,0,OrbitOrder::Dispatch).ok,"Completed communications satellite could not dispatch");
    e.phase(LaunchPhase::Ascent,450);
    V2 remote = remotePost(g);
    e.stage(e.rifle,Kind::Rifle,remote);
    e.stage(e.guard,Kind::Tank,e.works); // empty port after liftoff cannot recall a launched asset
    e.ticks(3);
    Order move=unitOrder(Action::Move,e.rifle,remote+V2{1,0});
    expect(!o.comms[team] && !g.unit(e.rifle)->linked && !g.issue(0,move).ok && spaceportTeam(g)<0,
           "Remote ground squad accepted a command before orbital coverage");
    e.phase(LaunchPhase::Idle,60);
    e.until([&]{return g.unit(e.rifle)->linked;},7,"Successful launch never connected the remote squad");
    expect(o.comms[team] && !o.comms[other] && !o.recon[team] && !allSeen(g,0) && g.issue(0,move).ok,
           "Communications did not enable the remote order, or granted a rival/vision upgrade");
    out << "  FFA rival captured and dispatched; ordered interception denied its recon. Comms connected the remote squad at ("
        << remote.x << ", " << remote.z << ") after liftoff despite the empty pad.\n";
}

void autonomousLaunch(Game& g, std::ostream& out) {
    Encounter e(g,Mode::FFA,out,false); // No orders to the AI or orbital-clock shortcuts in this run.
    const int ai=e.opponent,team=g.players[ai].team;
    // Unlike the scripted jamming encounters, the home garrison here must
    // defend a real HQ once the opposing tank is relieved from the flag.
    expect(len(e.rivalHome-e.pad)>g.sectors.front().radius,"AI tank started on the flag");
    // Saved forward supply post: within construction reach, OUTSIDE the flag.
    // The single tank must actually remain there until newly built works take over.
    bool placed=false;
    V2 right{-e.outward.z,e.outward.x};
    for(auto& b:g.buildings) if(b.owner==ai && b.kind==Build::Barracks) {
        for(int j=0;j<32&&!placed;++j) {
            float a=2*Pi*j/32;
            V2 p=e.pad+(right*(-std::cos(a))+e.outward*std::sin(a))*6.4f;
            if(!g.world.canPlace(Build::Trench,p,0) || obstructsFreightLane(g,Build::Trench,p,0))continue;
            g.world.ruin(b.stamp); g.world.retire(b.stamp);
            b.kind=Build::Trench; b.pos=b.rally=p; b.yaw=0; b.stamp=g.world.stamp(b.kind,p,0,ai);
            placed=true;
        }
        break;
    }
    expect(placed,"Could not restore the AI's forward construction post");
    e.until([&]{return spaceportTeam(g)==team;},360,"AI tank never drove from its forward HQ to capture the port");
    const auto* holder=g.unit(e.rival);
    expect(holder && len(holder->pos-e.pad)<=g.sectors.front().radius,"AI secured the flag without its garrison");
    out << "  Autonomous guard drove from (" << e.rivalHome.x << ',' << e.rivalHome.z << ") to ("
        << holder->pos.x << ',' << holder->pos.z << "), flag secured at t=" << g.time << ".\n";
    g.players[ai].credits=1200;
    e.until([&]{return g.orbit.phase==LaunchPhase::Fabricating && g.orbit.owner==ai;},105,
            "Lone AI guard failed to capture the port and sponsor a payload");
    e.ticks(50);
    expect(spaceportTeam(g)==team && g.orbit.elapsed>=4.9f && g.unit(e.rival) &&
           len(g.unit(e.rival)->pos-e.pad)<=g.sectors.front().radius,
           "AI sent away its only holder on the purchasing turn");
    e.until([&]{return g.orbit.recon[team];},960,
            "Unaided AI failed to dispatch and launch through its own fortified spaceport");
    bool works=false;
    for(const auto& b:g.buildings)
        if(b.owner==ai && (b.kind==Build::Trench || b.kind==Build::Bunker) && b.progress>=1 && b.health>0 &&
           len(b.pos-e.pad)<=g.sectors.front().radius)works=true;
    expect(works && spaceportTeam(g)==team, "AI failed to establish a live fieldwork that held the flag beside its route");
    expect(!g.unit(e.rival) || len(g.unit(e.rival)->pos-e.pad)>g.sectors.front().radius,
           "AI kept its tank on garrison duty after the fieldwork took over");
    out << "  At game second " << g.time << " the AI had dispatched and deployed recon, retained the flag with fieldworks and released its tank. No player orders.\n";
}
} // namespace

bool orbital(std::ostream& out) {
    Game g;
    teamRecon(g,out);
    rivalComms(g,out);
    autonomousLaunch(g,out);
    return true;
}
} // namespace fgcheck
