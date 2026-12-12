#pragma once
#include "world.hpp"
#include "orbital.hpp"
#include "squad_state.hpp"
#include "surface_marks.hpp"
#include "aftermath_state.hpp"
#include <deque>
namespace vf {
inline constexpr double SimulationPeriod=.1;
inline constexpr float SimulationStep=float(SimulationPeriod);
// Horizontal scene scale only. Terrain voxels, actor footprints and local effects retain their pitch.
constexpr float OperationalMetersPerUnit = 160.f;
constexpr float EffectMetersPerUnit = 25.f;
constexpr float BallisticVerticalMetersPerUnit = 100.f;
constexpr float ProjectileTimeScale = 10.f;
enum class Penetrator : uint8_t { None, Kinetic, Chemical };
struct WeaponSpec {
    const char* name = nullptr;
    float effectiveRangeMeters = 0, muzzleVelocityMps = 0, reloadSeconds = 0;
    float dispersionMrad = 0, cepMeters = 0, penetrationMmRha = 0;
    float projectileMassKg = 0, explosiveKgTnt = 0, casualtyRadiusMeters = 0;
    float velocityRetention = 1;
    int projectiles = 1;
    Penetrator penetrator = Penetrator::None;
    bool guided = false, topAttack = false, consumed = false;
};
struct ArmorSpec {
    float frontKe = 0, sideKe = 0, rearKe = 0, topKe = 0;
    float frontCe = 0, sideCe = 0, rearCe = 0, topCe = 0;
};
struct RadioSpec {
    const char* manpack = nullptr;
    const char* vehicle = nullptr;
    const char* jammer = nullptr;
    float manpackRangeMeters = 0, upgradedRangeMeters = 0, vehicleRangeMeters = 0;
    float airborneRangeMeters = 0, jammerRangeMeters = 0, hopsPerSecond = 0;
};
struct EquipmentSpec {
    const WeaponSpec* general = nullptr;
    const WeaponSpec* antiArmor = nullptr;
    const WeaponSpec* antiAir = nullptr;
    const WeaponSpec* upgradedGeneral = nullptr;
    const WeaponSpec* upgradedAntiArmor = nullptr;
    ArmorSpec armor{};
};
struct UnitSpec {
    float cost, seconds, hp, speed, sight, radius;
    Build producer;
    bool airborne, tracked;
};
struct BuildSpec {
    const char* name;
    float cost, seconds;
    V2 half;
};
const UnitSpec& spec(Kind);
const BuildSpec& spec(Build);
const char* unitName(Kind, Faction);
const EquipmentSpec& equipment(Kind, Faction);
const RadioSpec& radioSpec(Faction);
const WeaponSpec& mineWeaponSpec();
const WeaponSpec* groundWeaponSpec(Kind source, Faction, bool upgraded);
const WeaponSpec* weaponSpec(Kind source, Faction, bool upgraded, Kind target);
float weaponRangeWorld(const WeaponSpec&);
float commandRangeWorld(Kind, Faction, bool radioUpgrade);
float figureSupportHeight(const World&,V2);
// Presentation only. Local load transfer across, up and along the vehicle,
// and its derivative in fixed-tick units. Kept with the pose, not the camera.
struct VehicleFlex {
    V3 load{},rate{};
    // A body can turn without its course turning, or reverse course at
    // unchanged speed. Follow accepted velocity in world XZ, in units of
    // one full stride, and keep its derivative across the tick boundary.
    V2 velocity{},acceleration{};
    float heave=0,heaveRate=0; // station-keeping trim, not world altitude
};
struct Pose {
    V2 pos{};
    float y=0, yaw=0, turret=0;
    float travelPhase=0, cover=0;
    float driveBlend=0, turnBlend=0;
    float secondaryYaw=0,secondaryPitch=0; // world bearing and elevation above horizontal
    V2 treadBias{},discDrive{}; // left/right correction to travelPhase; accepted helicopter translation in world axes
    VehicleFlex flex{};
    V2 steerBias{}; // signed front tire travel relative to the chassis odometer
};
// One accepted ground stride. Integrate the two front tire speeds only
// once; every interior pose samples the same signed distance curves.
struct GroundStride {
    float rise=0;
    V2 linear{},quadratic{},cubic{};
};
struct Unit {
    Id id = 0;
    Kind kind = Kind::Rifle;
    int owner = 0;
    V2 pos{}, goal{};
    float y = 0, yaw = 0, turret = 0, hp = 1, mud = 0, bog = 0, motion = 0;
    int members = 1, weapon = 0, radio = 0;
    bool linked = true, moving = false;
    Pose previous{}; // fixed interval start: interpolation and release-time socket/lane
    float firedAt=-100.f, reloadAt=-100.f, throwAt=-100.f, cover=0, travelPhase=0;
    SquadState squadState{};
    float driveBlend=0, turnBlend=0; // presentation envelopes, normalized translation and signed yaw rate
    float secondaryYaw=0, secondaryFiredAt=-100.f, secondaryPitch=0;
    V2 treadBias{},discDrive{};
    GroundStride groundStride{};
    bool changedFootprint()const{return pos.x!=previous.pos.x||pos.z!=previous.pos.z||yaw!=previous.yaw;}
    V2 steerBias(float t)const{
        if(kind!=Kind::Jammer)return {};
        const auto& s=groundStride;
        return changedFootprint()?previous.steerBias+(s.linear+(s.quadratic+s.cubic*t)*t)*t:previous.steerBias;
    }
}; // y = absolute bottom, yaw=0 points +Z; bog in seconds, motion 0..1
GroundStride sampleGroundStride(const World&,const Unit&,Faction,float distance);
struct Job {
    Kind kind = Kind::Rifle;
    float elapsed = 0, total = 1;
};
struct Building {
    Id id = 0;
    Build kind = Build::HQ;
    int owner = 0;
    V2 pos{}, rally{};
    float yaw = 0, health = 1, progress = 1;
    Stamp stamp{};
    std::deque<Job> queue;
}; // health, progress normalized
struct Player {
    Faction faction = Faction::NATO;
    int team = 0;
    float credits = 0, income = 0;
    bool alive = true;
};
struct Sector {
    V2 pos{};
    float radius = 0;
    int team = -1, claim = -1;
    float progress = 0;
    int present=-1; // -1 vacant, -2 contested, otherwise occupying team (not necessarily the owner)
};
struct Shot {
    V3 pos{}, prev{};
    int owner = 0;
    Kind source = Kind::Rifle;
    bool roof=false; // primary AA flight: same tank owner/source, light tracer
};
inline float shotStrength(const Shot& s){return s.roof||s.source==Kind::Rifle?.7f:s.source==Kind::Artillery?1.65f:1.18f;}
enum class Status : uint8_t { Running, Victory, Defeat };
enum class Action : uint8_t {
    None,
    Move,
    AttackMove,
    Attack,
    Stop,
    Build,
    Train,
    Upgrade,
    DeployMines,
    FireGround,
    Rally
};
struct Order {
    Action action = Action::None;
    std::vector<Id> units;
    Id building = 0, target = 0;
    V2 point{};
    Kind kind = Kind::Rifle;
    Build build = Build::Barracks;
    Upgrade upgrade = Upgrade::Weapon;
    float yaw = 0;
};
struct Reply {
    bool ok;
    std::string message;
};
struct Game {
    Config config{};
    World world;
    SurfaceMarks surfaceMarks;
    MapInfo map;
    Atmos air;
    float time = 0;
    uint64_t visionRevision = 0;
    Status status = Status::Running;
    std::vector<Player> players;
    std::vector<Unit> units;
    std::vector<Building> buildings;
    std::vector<Sector> sectors;
    std::vector<Shot> shots;
    std::vector<Sound> sounds;
    Orbital orbit{};
    std::vector<GameGrenade> grenades;
    std::deque<Casualty> casualties;
    Game();
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    void start(const Config&);
    // Deploy the ordinary match onto an already prepared, surveyed world.
    void deploy(const Config&,MapInfo);
    // Change only force, weather and light on the prepared, unplayed briefing.
    void applyBriefing(const Config&);
    void step(float dt);
    Reply issue(int player, const Order&);
    void setClimate(Climate);
    bool visibleTo(int player, V2 point) const;
    bool presentVisible(int viewer, const Unit&, const Pose&) const;
    bool canBuild(int player, Build, V2 point, float yaw) const;
    Pose pose(const Unit&) const;
    MemberPose memberPose(const Unit&,int index) const;
    // Apply the unit's presentVisible gate first, then test each individual.
    bool presentMemberVisible(int viewer,const Unit&,int index,const MemberPose&) const;
    float presentationTime() const;
    const std::vector<uint16_t>& visionMask() const;
    const Unit* unit(Id) const;
    const Building* building(Id) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
bool testGame(std::ostream& out);
} // namespace vf
