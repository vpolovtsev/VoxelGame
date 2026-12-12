#pragma once
#include "core.hpp"
namespace vf {
// Local mesh coordinates are normalized to the Part half extents; +Z forward, +Y up.
// Outward triangles are conventional right-handed CCW. Indices address the whole shared vertex array.
struct MeshVertex {
    V3 pos, normal;
    float u = 0, v = 0, ao = 1;
};
struct MeshRange {
    uint32_t first = 0, count = 0;
    uint16_t importTile = 0; // one-based slice into unitMeshMaterials; zero uses instance livery
    bool rosterPaint=false;  // packed charts with mip-3-safe gutters, unlike a full FGA2 slice
};
enum class Finish : uint16_t { Paint, Rubber, Metal, Glass, Cloth, Skin, Marking, Blade, Charred };
void unitMaterialTiles(uint32_t& edge,std::vector<uint8_t>& rgba);
// Matched by MeshRange::importTile rather than Part::tile. Shared RGBA8 pages
// hold sRGB paint with linear perceptual roughness in A; no tiled quadrants.
void unitMeshMaterials(uint32_t& edge,std::vector<uint8_t>& rgba);
// Paired linear UNORM sheet: glTF tangent-space normal XY, metalness, occlusion.
void unitMeshDetails(uint32_t& edge,std::vector<uint8_t>& rgba);
enum class StudioJoint : uint16_t { Hull, Turret, Gun, Wheel, Belt, Aerial };
struct StudioMount {
    uint16_t mesh=0;
    StudioJoint joint=StudioJoint::Hull;
    V3 center,size,pivot; // all centers/pivots in body-rest space; size = full Part dimensions
    float yaw=0,spinSign=1;
    int side=0;
    uint16_t frame=0,frames=1; // belt poses share one tread cycle; emit just the travel-selected frame
    float cycle=0;
};
struct StudioTankRig {
    V3 turretPivot,barrelTip,markPoint; // body-rest positions, +Y up, +Z front
    float markSize=0;
    std::vector<StudioMount> mounts;
};
// Cache-only; simulation and pose evaluation never open files. Null for
// pre-render simulation and original FGA1 assets. Published at atlas load.
const StudioTankRig* studioTankRig() noexcept;
enum class RosterJoint : uint16_t { Body,Turret,Gun,Wheel,Steer,Track,Aerial,Rotor,TailRotor,Prop,Dish,Control,
                                    Pelvis,Spine,Head,UpperArm,Forearm,Hand,Thigh,Shin,Foot,Gear,Bearing,Secondary,Count };
struct RosterSole {
    // Lower profile relative to the mesh centre, in fitted units. Run is
    // distance along the profile, registered to Z at the flat contact.
    struct Point {float y,z,run;};
    std::vector<Point> hull;
    float bottom=0;
};
struct RosterMount {
    uint16_t mesh=0;RosterJoint joint=RosterJoint::Body;
    V3 center,size,pivot,axis; // rest space; full Part dimensions and unit rotation axis
    int side=0;               // -X / unpaired / +X
    uint16_t frame=0,frames=1;
    float cycle=0,radius=0;   // track travel per cycle; shared rolling radius for one axle end
    bool turretChild=false;   // auxiliary piece riding the turret, in addition to its own joint
    const RosterSole* sole=nullptr; // foot mounts share immutable profiles in the roster library
};
struct RosterRig {
    V3 lo,hi,markPoint,turretPivot,barrelTip;
    V3 markNormal{0,1,0},markAcross{1,0,0}; // fitted exterior plane and cached tangent
    V3 noseCue,wingCue;       // visual-only aircraft sockets sampled on the fixed exterior
    V2 supportMin,supportMax; // X/Z wheel contacts and track support lines in body rest space
    bool tracked=false;
    float markSize=0;         // full decal diameter; figures wear a separate sleeve patch
    std::vector<RosterMount> mounts;
};
// Immutable shared assembly, independent of pose, unit and team. NATO Tank
// retains its higher-fidelity studio rig. Neither lookup performs any I/O.
const RosterRig* rosterRig(Kind kind,Faction faction) noexcept;
void bakeRestingRoster(std::vector<MeshVertex>& vertices,std::vector<uint32_t>& indices,std::vector<MeshRange>& ranges);
void unitMeshAtlas(std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices,
                   std::vector<MeshRange>& ranges);
} // namespace vf
