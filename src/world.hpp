#pragma once
#include "core.hpp"
#include <cstring>
#include <optional>
namespace vf {
// World axes: Y up; map X,Z positive. 8 fine voxels per world unit/brick.
constexpr int BrickEdge = 8, WorldHeight = 32;
constexpr float Pitch = 1.f / BrickEdge;
constexpr uint32_t Mixed = 0x80000000u;
constexpr bool blocksOnUnits(Build k){
    return k==Build::Barracks||k==Build::MotorPool||k==Build::Airfield||k==Build::Bunker||k==Build::TankTrap;
}
constexpr float worksiteClearance(bool heavy){return (heavy?.43f:.16f)+.707107f*Pitch;}
struct Brick {
    std::array<uint8_t, 512> v;
}; // local index = x+8*(z+8*y)
struct Tile {
    float height = 3;
    Mat material = Mat::Grass;
};
struct GroveTree {int x,z;bool conifer;uint32_t seed;}; // rooted at tile center; regional generation only
struct Surface {
    float wet = 0, snow = 0, heat = 0, fire = 0, track = 0, trackX = 0, trackZ = 0, scuff = 0;
}; // size*size, x+z*size; heat in Celsius, others 0..1, track direction normalized
struct Stamp {
    int x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    int solids = 0;
    uint64_t token = 0; // identity survives demolition and rebuilding at the same location
}; // half-open fine voxel bounds; reference count of own construction fabric
struct Hit {
    bool hit = false;
    V3 point{}, normal{};
    Mat material = Mat::Air;
    float distance = 0;
    V3 cellCenter{}; // exact contact cell from the voxel walk, even at grazing corner hits
};
enum class Blow : uint8_t { Kinetic, Blast, Incendiary };
// Bound paint rectangle on a surveyed road. Coordinates and local half extents are in map units.
struct RoadMark {
    V2 center,along,half;
    float ochre=0,age=0;
};
// Loose, unowned sheets. The bottom of the folded leaf is its pose anchor;
// all lengths, including the two half extents, are in map units.
struct PaperPose {V3 pos{}; V2 slope{}; float yaw=0,roll=0,wetness=0,burn=0,snow=0;};
struct PaperSheet : PaperPose {
    V3 previous{},velocity{};V2 half{};
    PaperPose prior{};
    float spin=0,cooldown=0,phase=0;uint32_t seed=0;
    bool burning=false;
};
// Original parametric surface in world coordinates. Individual windows are openings
// between shapes, not painted on a building box. Collision and damage remain volumetric.
enum class CivicInk : uint8_t { None, Transit, Bus, Timetable, Oxidized, Wheel, Enamel, Lens };
// Paper/enamel stock on an otherwise uncoated panel; zero means no print.
enum class StreetPrint : uint8_t { None, Market, Ferry, Cycles, Coffee };
struct ShellShape {
    std::array<float,4> centerKind,axisXMat,axisYSurvey,axisZ;
    CivicInk ink() const { return CivicInk(int((axisXMat[3]-int(axisXMat[3]))*8.f)); }
    StreetPrint streetPrint() const {
        const int stock=int((axisXMat[3]-int(axisXMat[3]))*4096.f);
        return stock<=int(StreetPrint::Coffee)?StreetPrint(stock):StreetPrint::None;
    }
    // A pressed sheet can be much thinner than a control voxel. The vectors
    // delimit the editable backing. Store its three visible half-extent ratios
    // in the fractional part of kind 5 (exact in binary32).
    static float backedBox(V3 ratio){
        auto nib=[](float r){return std::clamp(int(std::lround(r*16)),1,16)-1;};
        return 5.f+float(nib(ratio.x)|(nib(ratio.y)<<4)|(nib(ratio.z)<<8))/4096.f;
    }
    V3 boxExtent() const {
        const int bits=int((centerKind[3]-5.f)*4096.f);
        return {float((bits&15)+1)/16,float(((bits>>4)&15)+1)/16,float(((bits>>8)&15)+1)/16};
    }
}; // 0 box, 1 ellipsoid, 2 capsule, 3 triangular prism, 4 flat-ended cylinder (local X), 5 inset box
struct WorldFx : Fx {
    float born = -1; // Unstamped effects from outside a simulation tick start at presentation.
    std::optional<float> liveAge(float presentationTime, float lifetime) const {
        const float age = born < 0 ? 0.f : presentationTime-born;
        if (age >= lifetime) return std::nullopt;
        return age;
    }
};
// The authored right-of-way survives a changed cap, just like the local yaw.
// It is not a material: a cart rut, its grassy median and a ford share it.
static_assert(int(Mat::Count)<128,"bit 23 of a fine land texel is reserved for traffic");
inline constexpr uint32_t LandTrafficBit=1u<<23;
inline constexpr Mat skinMaterial(uint32_t texel){return Mat((texel>>16)&0x7fu);}
struct World {
    int size = 0;
    uint64_t generation = 0, surfaceVersion = 0;
    std::vector<uint32_t> directory; // x+size*(z+size*y); uniform Mat or Mixed|brick payload index
    std::vector<uint32_t> surveyDirectory; // immutable pre-deployment scene; payloads share copy-on-write bricks
    std::vector<float> surveySnow; // pre-deployment deposit per surface tile; empty means no initial snow
    std::vector<uint32_t> landSkin,surveySkin; // fine X+Z*(size*8): height/1024 in bits 0..15, Mat in 16..22, traffic in 23, yaw in 24..31
    std::vector<uint32_t> dirtySkinTiles; // tile indices of changed 8x8 column rectangles
    std::vector<uint32_t> dirtySurface; // coarse Surface tile IDs since acknowledge()
    struct SurfaceSpan {uint32_t begin=0,end=0;}; // half-open indices; zero end = clean
    std::array<SurfaceSpan,8> weatherBands{}; // dense weather changes, at most eight bounded transfers
    std::vector<RoadMark> roadMarks;
    std::vector<uint32_t> roadBins,roadRefs; // immutable spatial index of paint, valid at freezeSurvey
    std::vector<ShellShape> shellShapes;
    std::vector<uint32_t> shellHeads,dirtyShellHeads; // head per 3D brick; zero is empty
    std::vector<std::array<uint32_t,2>> shellLinks; // {shape, next 1-based link}
    std::vector<uint32_t> dirtyShellShapes,dirtyShellLinks;
    std::vector<uint32_t> shellLossHeads,surveyLossHeads,dirtyLossHeads,dirtyLoss;
    std::vector<std::array<uint32_t,512>> shellLoss; // last original surface epoch lost at each changed control
    std::vector<Brick> bricks;
    std::vector<Surface> surface;
    std::vector<uint32_t> dirtyDir,
        dirtyBrick;          // deduplicated indices since acknowledge(); full sync on generation change
    std::vector<uint32_t> dirtyGeometry; // spatial brick IDs with changed material or supported analytic surfaces
    std::vector<WorldFx> effects; // world + gameplay events, consumed once per rendered frame by host
    World();
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    void reset(int mapSize);
    void fillTerrain(const std::vector<Tile>& tiles);
    void terrainColumn(int vx,int vz,float top,Mat coat,int wetLayers=0); // surface authoring before props and survey
    void freezeSurvey();
    Hit castSurvey(Ray,float maxDistance) const;
    void setColumnFrame(int vx,int vz,uint8_t yawCode);
    void addShellShape(const ShellShape&);
    static uint32_t shellBirth(const ShellShape& shape) {
        uint32_t epoch;std::memcpy(&epoch,&shape.axisZ[3],sizeof(epoch));return epoch;
    }
    uint32_t shellCutoff(int vx,int vy,int vz,bool surveyed=false) const;
    Hit castView(Ray,float maxDistance,bool surveyed,const Atmos&,Biome,float time,
                 const uint16_t* vision=nullptr,uint16_t viewerBit=0) const;
    float surveyedGround(V2) const;
    Mat get(int vx, int vy, int vz) const;
    void set(int vx, int vy, int vz, Mat m);
    float height(V2 p) const; // top of any non-air voxel
    float ground(V2 p) const; // quantized uppermost land cell, excluding props; used by voxel authoring
    float terrainSupport(V2 p) const; // live sub-pitch land surface; never follows an overhead deck
    Surface conditions(V2 p) const;
    uint64_t surfaceFullRevision() const; // bulk or external surface writes not represented by dirtySurface
    const std::vector<uint32_t>& activeFlames() const;
    Hit cast(Ray r,
             float maxDistance) const; // nearest occupied cell, skip air, including between source and target
    Hit castRelief(Ray,float maxDistance) const; // projectile segment: exposed continuous geology, other solids remain voxels
    bool passable(V2 p, bool heavy, bool crushWire=false) const; // tracked proposals may ignore wire they can crush
    float walkOverlap(V2 p,bool formation=false) const; // zero is clear; only the abstract foot anchor may pass through owned trap beams
    bool clearWalkBox(V2 a,V2 b) const; // conservative proof for a short swept footprint on open ground
    float stepHeight(V2 p) const; // reachable upper face of loose material, or terrain grade
    uint64_t walkRevision(V2 p) const; // edits and unfinished reservations near a local pedestrian search
    uint64_t walkEpoch() const; // global geometry key for the shared coarse graph
    bool wireContact(V2 from,V2 to,float radius,bool crush); // only surviving owned strands; crush only on an accepted sweep
    bool canPlace(Build kind, V2 p, float yaw) const;
    void prop(Prop kind, V2 center, float yaw, uint32_t seed);
    // Stamp the canonical half-open controls and register their thinner analytic skin together.
    void stampBackedPanel(const ShellShape&,uint8_t columnFrame=0);
    void plantGroves(const std::vector<GroveTree>&); // plant shared editable trees before the survey
    void addPaper(V2 position,uint32_t seed);
    const std::vector<PaperSheet>& papers(bool preview=false) const;
    static PaperPose paperPose(const PaperSheet&,float alpha);
    // Omit the entire leaf (including its caster) when a swept footprint
    // straddles unknown intel. No live sheet is part of the surveyed world.
    bool paperVisible(const PaperSheet&,const uint16_t* vision,uint16_t viewerBit) const;
    void stepPaperPreview(float dt,const Atmos&); // isolated briefing copy; never advances the match
    float paperPreviewAlpha() const;
    Stamp stamp(Build kind, V2 center, float yaw, int owner, bool ready=true);
    bool buildTo(Stamp&, float progress); // install only previously unreleased sections
    float integrity(const Stamp&) const;
    void ruin(const Stamp&);
    void retire(const Stamp&); // release site reservation, retaining the actual solids
    bool belongs(const Stamp&, V3 inside) const;
    void impact(V3 p, V3 direction, float power, Blow kind, uint32_t seed); // dimensionless artistic impulse
    void ignite(V2 p, float amount);
    void track(V2 pos, float yaw, bool heavy);
    void pressContact(V2 pos,float yaw,float halfWidth,float halfLength,bool vehicle); // one grounded tire, tread or boot
    uint32_t witnessSubstrate(); // no identity storage for undisturbed or pre-deployment land
    bool substrateIntact(uint32_t witness,V2 center,float yaw,float halfWidth,float halfLength) const;
    void step(float dt, const Atmos& air);
    void acknowledge();

  private:
    void writeVoxel(int x,int y,int z,Mat,bool replaceSurface);
    struct Impl;
    std::unique_ptr<Impl> impl;
};
// Stamp just this tick's appends, even if combat ends the match during the tick.
class WorldEffectTick {
  public:
    WorldEffectTick(World& w, float start) : events(w.effects), first(events.size()), born(start) {}
    WorldEffectTick(const WorldEffectTick&) = delete;
    ~WorldEffectTick() {
        for (size_t i=first; i<events.size(); ++i) if(events[i].born<0)events[i].born=born;
    }
  private:
    std::vector<WorldFx>& events;
    size_t first;
    float born;
};
struct MapInfo {
    std::string title;
    std::vector<V2> starts, nodes;
    V2 launchPad{}, satelliteWorks{}; // public map landmarks; the central sector controls orbital operations
}; // team starts contiguous by team; FFA independent slots
MapInfo describeMap(const Config& cfg, int& size);
MapInfo generate(World& world, const Config& cfg);
bool testWorld(std::ostream& out);
bool testMaps(std::ostream& out);
} // namespace vf
