#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

namespace vf {
#include "../assets/shaders/camera_depth.hlsli"
constexpr float Pi = 3.14159265358979323846f;
using Id = uint32_t; // 0 = none; unit and structure ids share a namespace.
struct V2 {
    float x = 0, z = 0;
};
struct V3 {
    float x = 0, y = 0, z = 0;
};
inline V2 operator+(V2 a, V2 b) {
    return {a.x + b.x, a.z + b.z};
}
inline V2 operator-(V2 a, V2 b) {
    return {a.x - b.x, a.z - b.z};
}
inline V2 operator*(V2 a, float s) {
    return {a.x * s, a.z * s};
}
inline V3 operator+(V3 a, V3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline V3 operator-(V3 a, V3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline V3 operator*(V3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float dot(V2 a, V2 b) {
    return a.x * b.x + a.z * b.z;
}
inline float dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline float len(V2 a) {
    return std::sqrt(dot(a, a));
}
inline float len(V3 a) {
    return std::sqrt(dot(a, a));
}
inline V2 norm(V2 a) {
    float n = len(a);
    return n > 1.e-6f ? a * (1.f / n) : V2{};
}
inline V3 norm(V3 a) {
    float n = len(a);
    return n > 1.e-6f ? a * (1.f / n) : V3{};
}
inline V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline V2 xz(V3 a) {
    return {a.x, a.z};
}
inline float sat(float x) {
    return std::clamp(x, 0.f, 1.f);
}
struct Ray {
    V3 origin, dir;
};
struct Pixel {
    float x = 0, y = 0;
};
struct Camera {
    V3 center{40, 3, 40};
    float span = 43, yaw = .66f, elevation = .88f;
    V3 back() const {
        return {std::sin(yaw) * std::cos(elevation), std::sin(elevation),
                std::cos(yaw) * std::cos(elevation)};
    }
    V3 right() const { return {std::cos(yaw), 0, -std::sin(yaw)}; }
    V3 up() const { return cross(back(), right()); }
    Ray ray(float px, float py, int w, int h) const {
        const auto b=back(),u=up();
        const V3 plane=center+right()*((px-w*.5f)*span/h)+u*((h*.5f-py)*span/h);
        const float along=(CameraRayRoof-plane.y)/b.y;
        return {{plane.x+b.x*along,CameraRayRoof,plane.z+b.z*along},b*(-1.f)};
    }
    Pixel project(V3 p, int w, int h) const {
        auto d = p - center;
        return {w * .5f + dot(d, right()) * h / span, h * .5f - dot(d, up()) * h / span};
    }
};
enum class Faction : uint8_t { NATO, China, Russia, Iran, Count };
enum class Biome : uint8_t { City, Desert, Forest, Tundra, Village, Count };
enum class Weather : uint8_t { Clear, Rain, Snow };
enum class Climate : uint8_t { Local, Clear, Rain, Snow };
enum class Mode : uint8_t { Teams, FFA };
struct Config {
    Biome biome = Biome::Village;
    Faction faction = Faction::NATO;
    Mode mode = Mode::Teams;
    Climate climate = Climate::Local;
    int side = 1;
    uint32_t seed = 17091;
    float startHour = 14.f; // local hour at deployment
};
struct Atmos {
    Weather weather = Weather::Clear;
    V2 wind{1.1f, .4f};
    float temperature = 12, intensity = 0;
};
enum class Mat : uint8_t {
    Air,
    Bedrock,
    Rock,
    Soil,
    Grass,
    Sand,
    Clay,
    Asphalt,
    Brick,
    Concrete,
    Wood,
    Leaf,
    Steel,
    Glass,
    Water,
    Ice,
    Char,
    Rubble,
    Fabric,
    MarkBlue,
    MarkRed,
    MarkGold,
    MarkGreen,
    Succulent,
    Plaster,
    RoofSheet,
    TileRoof,
    Aggregate, // loose asphalt and crushed paving, never a painted traffic surface
    Count
};
enum class Build : uint8_t { HQ, Barracks, MotorPool, Airfield, Bunker, Trench, Mine, Wire, TankTrap, Count };
enum class Prop : uint8_t {
    Pine,
    Broadleaf,
    Apartment,
    Shop,
    House,
    Shed,
    Tower,
    Boulder,
    Wreck,
    Cactus,
    StreetLamp,
    ParkedCar,
    UtilityBox,
    Fence,
    HayBale,
    Stump,
    Scrub,
    PayloadHall,
    LaunchTower,
    BusStop,
    Refuse,
    Crates,
    Hedge,
    Heath,
    Saltbush,
    Count
};
enum class Kind : uint8_t {
    Rifle,
    AntiTank,
    Tank,
    Artillery,
    Recon,
    Loiter,
    FPV,
    Plane,
    Heli,
    Jammer,
    Count
};
enum class Upgrade : uint8_t { Weapon, Radio };
enum class FxKind : uint8_t {
    Chips, Dust, Splinters, Sparks, Blast, Smoke, Flame, Splash, Track, Flash, Tracer,
    // 11..16 are renderer-only canopy, fire and weather particles.
    Casing=17, Fuel, Pressure, Slipstream, RotorWash, Exhaust, Burst, RoofPulse
};
// CPU-only provenance for a cue still attached to the firing actor. Detached
// impacts and passing tracer segments intentionally have no source witness.
struct FxSource { Id actor=0; V2 release{}; bool witnessed=false; int8_t member=-1; };
struct Fx {
    FxKind kind = FxKind::Dust;
    Mat material = Mat::Soil;
    V3 pos{}, velocity{};
    float strength = 1;
    uint32_t seed = 1;
    FxSource source{};
};
enum class Cue : uint8_t {
    Select,
    Order,
    Build,
    Train,
    Rifle,
    Cannon,
    Artillery,
    Rotor,
    Jet,
    Drone,
    Explosion,
    Impact,
    Alert,
    Victory,
    Defeat,
    Count
};
struct Sound {
    Cue cue = Cue::Order;
    V2 pos{};
    float gain = 1;
};
inline const char* label(Faction f) {
    constexpr const char* n[] = {"NATO", "China", "Russia", "Iran"};
    return n[int(f)];
}
inline const char* label(Biome b) {
    constexpr const char* n[] = {"Cityscape", "Desert", "Forest", "Tundra", "Village"};
    return n[int(b)];
}
inline const char* label(Climate c) {
    constexpr const char* n[] = {"Regional", "Clear", "Rain", "Snow"};
    return n[int(c)];
}
inline const char* label(Weather c) {
    constexpr const char* n[] = {"Clear", "Rain", "Snow"};
    return n[int(c)];
}
} // namespace vf
