#include "game.hpp"
#include "orbital.hpp"

namespace vf {
namespace {
constexpr float bayStandoff = 4.8f;
constexpr float carrierSpeed = 1.45f;

V2 loadingBay(const MapInfo& m) {
    return m.launchPad + norm(m.satelliteWorks - m.launchPad) * bayStandoff;
}

struct RoadBox { V2 center, along, across, half; };

RoadBox sweptDeck(V2 from, V2 to, V2 along, FreightEnvelope body) {
    return {(from+to)*.5f + along*((body.front-body.rear)*.5f), along, {along.z,-along.x},
            {body.halfWidth,(dot(to-from,along)+body.front+body.rear)*.5f}};
}

float projection(const RoadBox& b, V2 axis) {
    return b.half.x*std::abs(dot(axis,b.across))+b.half.z*std::abs(dot(axis,b.along));
}

bool touches(const RoadBox& a, const RoadBox& b) {
    V2 d = a.center-b.center;
    for (V2 axis : {a.across,a.along,b.across,b.along})
        if (std::abs(dot(d,axis)) > projection(a,axis)+projection(b,axis)) return false;
    return true;
}

// Scan the voxel columns touched by the entire swept rectangle, not just
// wheel centers. This also catches a thin post between the old and new nose.
template<class Visit> bool roadColumns(const World& w, const RoadBox& box, Visit visit) {
    float ex=projection(box,{1,0}), ez=projection(box,{0,1});
    int x0=int(std::floor((box.center.x-ex)*BrickEdge)), x1=int(std::ceil((box.center.x+ex)*BrickEdge));
    int z0=int(std::floor((box.center.z-ez)*BrickEdge)), z1=int(std::ceil((box.center.z+ez)*BrickEdge));
    if(x0<0 || z0<0 || x1>w.size*BrickEdge || z1>w.size*BrickEdge) return false;
    float cellReach=.5f*Pitch*(std::abs(box.along.x)+std::abs(box.along.z));
    // The AABB and these two road axes are the complete cell/road SAT.
    for(int z=z0;z<z1;++z) for(int x=x0;x<x1;++x) {
        V2 p{(x+.5f)*Pitch,(z+.5f)*Pitch}, d=p-box.center;
        if(std::abs(dot(d,box.along))>=box.half.z+cellReach ||
           std::abs(dot(d,box.across))>=box.half.x+cellReach) continue;
        if(!visit(x,z,p))return false;
    }
    return true;
}

struct Patch { int grade=0; Mat coat=Mat::Air; };

bool looseRoadMaterial(Mat m) {
    return m==Mat::Air || m==Mat::Aggregate || m==Mat::Rubble || m==Mat::Soil || m==Mat::Clay || m==Mat::Sand;
}

Patch gradePatch(const Game& g,int x,int z,int floor,int top) {
    const World& w=g.world;
    if(w.surveySkin.empty())return {};
    uint32_t skin=w.surveySkin[x+size_t(w.size*BrickEdge)*z];
    Mat coat=skinMaterial(skin);
    if(coat!=Mat::Asphalt && coat!=Mat::Concrete)return {};
    int grade=int(std::lround(float(skin&0xffffu)*BrickEdge/1024.f));
    if(!grade || (floor==grade && top==grade))return {};
    // Don't backfill a trench, bury a trap, or "repair" an occupied footprint.
    for(const auto& b:g.buildings) {
        const Stamp& s=b.stamp;
        if(x>=s.x0 && x<s.x1 && z>=s.z0 && z<s.z1)return {};
    }
    for(int y=std::min(floor,grade);y<top;++y) {
        Mat m=w.get(x,y,z);
        if(!looseRoadMaterial(m))return {};
        if(m==Mat::Air || y<grade)continue;
        uint32_t tile=w.surveyDirectory[(x/8)+w.size*((z/8)+w.size*(y/8))];
        Mat original=tile&Mixed ? Mat(w.bricks[tile&~Mixed].v[(x&7)+8*((z&7)+8*(y&7))]) : Mat(tile);
        if(original!=Mat::Air)return {}; // original above-ground fabric is never scraped away
    }
    if(floor>=grade) {
        Mat bed=w.get(x,grade-1,z);
        if(bed!=coat && !looseRoadMaterial(bed))return {};
    }
    return {grade,coat};
}

// A dry run can inspect the exact support that a legal grading pass would
// create. Do not charge for a partly patched road with a wall still in the way.
bool clearDeck(const World& w,const RoadBox& box,float bodyHeight,const Game* afterRepair=nullptr) {
    int low=WorldHeight*BrickEdge,high=0,tall=int(std::ceil(bodyHeight*BrickEdge));
    return roadColumns(w,box,[&](int x,int z,V2 p) {
        int y=int(w.ground(p)*BrickEdge), top=int(w.height(p)*BrickEdge);
        Patch patch;
        if(afterRepair)patch=gradePatch(*afterRepair,x,z,y,top);
        if(patch.grade) y=top=patch.grade;
        else if(!y || w.get(x,y-1,z)==Mat::Water)return false;
        low=std::min(low,y);high=std::max(high,y);
        if(high-low>4)return false;
        top=std::min(top,y+tall);
        for(;y<top;++y) {
            Mat m=w.get(x,y,z);
            if(m!=Mat::Air && m!=Mat::Leaf && m!=Mat::Fabric)return false;
        }
        return true;
    });
}

struct RepairArea { RoadBox next, work; float height; };
RepairArea stalledRoad(const Game& g) {
    const auto& o=g.orbit;
    bool rollout=o.phase==LaunchPhase::Rollout;
    auto body=rollout?FreightLauncher:FreightDolly;
    V2 axis=norm(g.map.launchPad-g.map.satelliteWorks);
    float remaining=std::max(0.f,dot((rollout?g.map.launchPad:loadingBay(g.map))-o.cargo,axis));
    auto sweep=[&](float distance){return sweptDeck(o.cargo,o.cargo+axis*std::min(distance,remaining),axis,body);};
    return {sweep((rollout?bayStandoff/o.duration:carrierSpeed)*SimulationStep),
            sweep(body.rear+body.front),body.height};
}
bool repairUseful(const Game& g,const RepairArea& area) {
    return !clearDeck(g.world,area.next,area.height) && clearDeck(g.world,area.next,area.height,&g);
}
void gradeRoad(Game& g,const RoadBox& area) {
    World& w=g.world;
    roadColumns(w,area,[&](int x,int z,V2 p) {
        int floor=int(w.ground(p)*BrickEdge),top=int(w.height(p)*BrickEdge);
        auto patch=gradePatch(g,x,z,floor,top);
        if(patch.grade) {
            for(int y=top-1;y>=patch.grade;--y)w.set(x,y,z,Mat::Air);
            for(int y=floor;y<patch.grade-1;++y)w.set(x,y,z,Mat::Aggregate);
            w.set(x,patch.grade-1,z,patch.coat);
        }
        return true;
    });
}

void enter(Orbital& o, LaunchPhase phase, float duration) {
    o.phase = phase;
    o.elapsed = 0;
    o.duration = duration;
    o.laneBlocked = false;
}

// Releasing the physical line never touches an already deployed team asset.
void clearLine(Game& g) {
    auto& o = g.orbit;
    enter(o, LaunchPhase::Idle, 0);
    o.owner = -1;
    o.health = 0;
    o.previousCargo = o.cargo = g.map.satelliteWorks;
}

void teamCue(Game& g, Cue cue, V2 where) {
    if (g.players[g.orbit.owner].team == g.players.front().team)
        g.sounds.push_back({cue, where, .8f});
}

// The road is surveyed between the two anchors, not a general-purpose path.
// Check the swept freight footprint against the *current* voxels. Do not count
// blocked time toward arrival, including when a long step reaches a barricade.
void driveFreight(Game& g, V2 from, V2 to, float until) {
    auto& o = g.orbit;
    V2 leg = to - from;
    float distance=len(leg);
    V2 axis=leg*(1.f/distance);
    const auto body=o.phase==LaunchPhase::Rollout ? FreightLauncher : FreightDolly;
    float start = o.elapsed;
    int samples = std::max(1, int(std::ceil((until-start) / o.duration * distance / (2*Pitch))));
    for (int i = 1; i <= samples; ++i) {
        float t = i == samples ? until : start + (until-start) * (float(i)/samples);
        V2 next = t == o.duration ? to : from + leg * (t/o.duration);
        if (!clearDeck(g.world, sweptDeck(o.cargo,next,axis,body), body.height)) {
            o.laneBlocked = true;
            return;
        }
        o.cargo = next;
        o.elapsed = t;
    }
    if (int(o.elapsed * 2) != int(start * 2))
        g.world.track(o.cargo, std::atan2(leg.x, leg.z), true);
}
}

float satelliteCost(SatKind kind) { return kind == SatKind::Recon ? 420.f : 510.f; }
float roadRepairCost() { return 45.f; }
float fabricationSeconds(SatKind kind) { return kind == SatKind::Recon ? 38.f : 46.f; }

const char* phaseName(LaunchPhase phase) {
    switch (phase) {
    case LaunchPhase::Idle: return "Line available";
    case LaunchPhase::Fabricating: return "Fabricating";
    case LaunchPhase::AwaitingTransfer: return "Awaiting dispatch";
    case LaunchPhase::Transferring: return "Freight in transit";
    case LaunchPhase::Loading: return "Loading rocket";
    case LaunchPhase::Rollout: return "Pad rollout";
    case LaunchPhase::Countdown: return "Countdown";
    case LaunchPhase::Ascent: return "Ascent";
    }
    return "Unknown phase";
}

bool cargoExposed(const Orbital& o) {
    return o.phase == LaunchPhase::AwaitingTransfer || o.phase == LaunchPhase::Transferring || o.phase == LaunchPhase::Loading ||
           o.phase == LaunchPhase::Rollout || o.phase == LaunchPhase::Countdown;
}

const Sector* spaceportSector(const Game& g) {
    for (const Sector& s : g.sectors) {
        V2 d = s.pos - g.map.launchPad;
        if (dot(d,d) <= s.radius*s.radius) return &s;
    }
    return nullptr;
}

int spaceportTeam(const Game& g) {
    const Sector* s=spaceportSector(g);
    return s && s->present==s->team ? s->team : -1;
}

bool obstructsFreightLane(const Game& g, Build kind, V2 site, float yaw) {
    V2 works=g.map.satelliteWorks, pad=g.map.launchPad, delta=pad-works;
    V2 half=spec(kind).half;
    // Nearly all AI construction is around distant bases, not at either apron.
    float reach=half.x+half.z+FreightLauncher.front+FreightLauncher.halfWidth+1.97f+4*Pitch;
    if(site.x<std::min(works.x,pad.x)-reach || site.x>std::max(works.x,pad.x)+reach ||
       site.z<std::min(works.z,pad.z)-reach || site.z>std::max(works.z,pad.z)+reach)return false;
    V2 axis=norm(delta);
    if(dot(axis,axis)<.5f) return false; // no operational road in a facility-free scenario
    V2 bay=pad-axis*bayStandoff, forward{std::sin(yaw),std::cos(yaw)};
    const V2 gap{2*Pitch,2*Pitch};
    RoadBox plot{site,forward,{forward.z,-forward.x},half+gap};
    if(touches(plot,sweptDeck(works,bay,axis,FreightDolly)) ||
       touches(plot,sweptDeck(bay,pad,axis,FreightLauncher))) return true;
    // The loading carriage docks from the side before joining the pad road.
    RoadBox pocket=sweptDeck(bay,bay,axis,FreightLauncher);
    constexpr float siding=1.97f;
    pocket.center=pocket.center+pocket.across*(siding*.5f);
    pocket.half.x+=siding*.5f;
    return touches(plot,pocket);
}

void resetOrbit(Game& g) {
    g.orbit = {};
    g.orbit.cargo = g.orbit.previousCargo = g.map.satelliteWorks;
}

Reply orderOrbit(Game& g, int player, OrbitOrder order) {
    if (g.status != Status::Running) return {false, "The operation has ended"};
    if (player < 0 || player >= int(g.players.size()) || !g.players[player].alive)
        return {false, "No active command authority"};
    auto& commander = g.players[player];
    if (spaceportTeam(g) != commander.team)
        return {false, "Secure and hold the uncontested spaceport flag"};

    auto& o = g.orbit;
    if(order==OrbitOrder::RepairLane) {
        if(!o.laneBlocked || o.owner<0 || g.players[o.owner].team!=commander.team)
            return {false,"No stalled allied freight to service"};
        if(commander.credits<roadRepairCost())return {false,"Insufficient private credits"};
        auto area=stalledRoad(g);
        if(!repairUseful(g,area))return {false,"No usable road repair here; no charge"};
        gradeRoad(g,area.work);
        commander.credits-=roadRepairCost();
        teamCue(g,Cue::Build,o.cargo);
        return {true,"Freight road graded and repaved"};
    }
    if (order == OrbitOrder::Dispatch) {
        if (o.phase != LaunchPhase::AwaitingTransfer || g.players[o.owner].team != commander.team)
            return {false, "No completed allied satellite awaiting dispatch"};
        enter(o, LaunchPhase::Transferring, len(loadingBay(g.map)-o.cargo) / carrierSpeed);
        teamCue(g, Cue::Order, o.cargo);
        return {true, "Freight dispatched to rocket loading bay"};
    }
    if (order != OrbitOrder::BuildRecon && order != OrbitOrder::BuildComms)
        return {false, "Unknown spaceport order"};
    SatKind kind = order == OrbitOrder::BuildRecon ? SatKind::Recon : SatKind::Comms;
    if ((kind == SatKind::Recon ? o.recon : o.comms)[commander.team])
        return {false, "Your team already has that satellite in orbit"};
    if (o.phase != LaunchPhase::Idle) return {false, "Satellite line already occupied"};
    float price = satelliteCost(kind);
    if (commander.credits < price) return {false, "Insufficient private credits"};

    commander.credits -= price;
    o.owner = player;
    o.payload = kind;
    o.health = 100.f;
    o.previousCargo = o.cargo = g.map.satelliteWorks;
    enter(o, LaunchPhase::Fabricating, fabricationSeconds(kind));
    teamCue(g, Cue::Build, o.cargo);
    return {true, "Satellite commissioned at the works"};
}

void damageOrbit(Game& g, int attacker, float gameDamage) {
    auto& o = g.orbit;
    if (!cargoExposed(o) || attacker < 0 || attacker >= int(g.players.size()) ||
        g.players[attacker].team == g.players[o.owner].team || !(gameDamage > 0)) return;
    o.health = std::max(0.f, o.health-gameDamage);
    if (o.health == 0) {
        teamCue(g, Cue::Alert, o.cargo);
        clearLine(g);
    }
}

void stepOrbit(Game& g, float dt) {
    auto& o = g.orbit;
    if (g.status != Status::Running || !(dt > 0) || o.phase == LaunchPhase::Idle) return;
    o.previousCargo = o.cargo;
    o.laneBlocked = false;
    int team = g.players[o.owner].team;
    if (o.phase != LaunchPhase::Ascent) {
        int holder = spaceportTeam(g);
        if (holder != team) {
            // Absence or contest stops the clock. A completed enemy capture
            // scraps abandoned ground freight, without refund or stolen upgrade.
            if (holder >= 0) {
                teamCue(g, Cue::Alert, o.cargo);
                clearLine(g);
            }
            return;
        }
    }
    while (dt > 0) {
        if (o.phase == LaunchPhase::AwaitingTransfer) return;
        float remaining = o.duration-o.elapsed;
        float until = dt >= remaining ? o.duration : o.elapsed+dt;
        if (o.phase == LaunchPhase::Transferring)
            driveFreight(g, g.map.satelliteWorks, loadingBay(g.map), until);
        else if (o.phase == LaunchPhase::Rollout)
            driveFreight(g, loadingBay(g.map), g.map.launchPad, until);
        else
            o.elapsed = until;
        if (o.laneBlocked || o.elapsed < o.duration) return;
        dt -= remaining;
        switch (o.phase) {
        case LaunchPhase::Fabricating:
            enter(o, LaunchPhase::AwaitingTransfer, 0);
            teamCue(g, Cue::Train, o.cargo);
            return;
        case LaunchPhase::Transferring: enter(o, LaunchPhase::Loading, 7.5f); break;
        case LaunchPhase::Loading: enter(o, LaunchPhase::Rollout, 5.5f); break;
        case LaunchPhase::Rollout: enter(o, LaunchPhase::Countdown, 9.f); break;
        case LaunchPhase::Countdown: enter(o, LaunchPhase::Ascent, 5.f); break;
        case LaunchPhase::Ascent:
            (o.payload == SatKind::Recon ? o.recon : o.comms)[team] = true;
            teamCue(g, Cue::Train, g.map.launchPad);
            clearLine(g);
            return;
        default: return; // Idle and AwaitingTransfer do not run a clock.
        }
    }
}

bool planOrbitAI(Game& g, int player) {
    auto& p = g.players[player];
    if (!p.alive || spaceportTeam(g) != p.team) return false;
    const auto& o = g.orbit;
    if (o.phase != LaunchPhase::Idle) {
        // Never steal the dispatch decision from a live human sponsor.
        if(g.players[o.owner].team==p.team && (o.owner==player || !g.players[o.owner].alive)) {
            if(o.phase==LaunchPhase::AwaitingTransfer)orderOrbit(g,player,OrbitOrder::Dispatch);
            else if(o.laneBlocked) {
                if(p.credits>=roadRepairCost())orderOrbit(g,player,OrbitOrder::RepairLane);
                else return p.income>0 && repairUseful(g,stalledRoad(g));
            }
        }
        return false;
    }
    if (o.recon[p.team] && o.comms[p.team]) return false;
    // One solvent sponsor per team, not every allied base hoarding its income.
    for (int i = 1; i < int(g.players.size()); ++i) {
        const auto& ally = g.players[i];
        if (ally.alive && ally.team == p.team &&
            (ally.credits > p.credits || (ally.credits == p.credits && i < player))) return false;
    }
    SatKind kind = o.recon[p.team] ? SatKind::Comms : SatKind::Recon;
    if (p.credits < satelliteCost(kind)) return p.income > 0;
    orderOrbit(g, player, kind == SatKind::Recon ? OrbitOrder::BuildRecon : OrbitOrder::BuildComms);
    return false;
}
} // namespace vf
