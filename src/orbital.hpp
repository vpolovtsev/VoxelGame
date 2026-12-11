#pragma once
#include "core.hpp"

namespace vf {
struct Game;
struct Sector;
struct Reply;

enum class SatKind : uint8_t { Recon, Comms };
enum class LaunchPhase : uint8_t { Idle, Fabricating, AwaitingTransfer, Transferring, Loading, Rollout, Countdown, Ascent };
enum class OrbitOrder : uint8_t { BuildRecon, BuildComms, Dispatch, RepairLane };
constexpr Id PayloadId = 0xfffffff0u; // One physical carrier shared by the entire map.

// Gameplay envelopes in road coordinates, measured from the chassis center.
// The loaded vehicle's nose projects beyond its front axle.
struct FreightEnvelope { float halfWidth, rear, front, height; };
constexpr FreightEnvelope FreightDolly{.74f,1.32f,1.32f,1.9f}, FreightLauncher{.92f,1.93f,3.05f,2.7f};

struct Orbital {
    LaunchPhase phase = LaunchPhase::Idle;
    SatKind payload = SatKind::Recon;
    int owner = -1; // paying commander; deployed assets belong to their team
    float elapsed = 0, duration = 0, health = 0; // current phase seconds; freight hit points, out of 100
    V2 cargo{}, previousCargo{}; // chassis center, current and preceding simulation tick
    std::array<bool, 10> recon{}, comms{};
    bool laneBlocked = false;
};

Reply orderOrbit(Game&, int player, OrbitOrder);
void stepOrbit(Game&, float dt);
void resetOrbit(Game&);
void damageOrbit(Game&, int attacker, float gameDamage);
bool cargoExposed(const Orbital&);
const Sector* spaceportSector(const Game&);
bool obstructsFreightLane(const Game&, Build, V2 site, float yaw);
int spaceportTeam(const Game&);
float satelliteCost(SatKind);
float roadRepairCost();
float fabricationSeconds(SatKind);
const char* phaseName(LaunchPhase);
// Run from an AI planning turn. True reserves this commander's bank against discretionary purchases.
bool planOrbitAI(Game&, int player);
} // namespace vf

namespace fgcheck {
bool orbital(std::ostream&);
}
