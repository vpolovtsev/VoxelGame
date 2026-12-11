#pragma once
#include "mesh.hpp"

namespace vf::art {
// Internal atlas keys. The four consecutive family meshes follow Faction order.
enum class Shape : uint16_t {
    Box, Plate, Stow, Pod, Bubble, Mast, Tube, Bell, Wheel, Hub, Track, Fender,
    HullA,HullB,HullC,HullD, TurretA,TurretB,TurretC,TurretD,
    HouseA,HouseB,HouseC,HouseD, JetA,JetB,JetC,JetD, WingA,WingB,WingC,WingD,
    HeliA,HeliB,HeliC,HeliD, Tailplane, Canard, Fin, Tailfin, Intake, Blade, Boom,
    Cab, Windscreen, Shelter, Dish, Body, Head, Helmet, Boot, Pack, Glider, Crank, Sprocket, Droop, TandemGlass,
    Basket, Grating, Hatch, Jacket, Nozzle, CanopyBow, Roundel, Carrier, SkirtPanel, Strake, Sleeve, Trouser, ArrayPanel,
    HelmetB, HelmetC, HelmetD, Jerkin, Knee, Glove, Visor, SleevePatch, TrackRail, Shroud, Nacelle, Spine, Cheek, Bedroll, Count
};
inline Shape family(Shape first,Faction f) { return Shape(uint16_t(first)+uint16_t(f)); }
} // namespace vf::art
