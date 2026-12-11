#include "game.hpp"

namespace vf {
namespace {
constexpr WeaponSpec weapon(const char* name, float range, float velocity, float reload, float dispersion,
                            float cep, float penetration, float mass, float explosive, float casualty,
                            float retention, int projectiles, Penetrator penetrator, bool guided = false,
                            bool topAttack = false, bool consumed = false) {
    return {name, range, velocity, reload, dispersion, cep, penetration, mass, explosive, casualty,
            retention, projectiles, penetrator, guided, topAttack, consumed};
}
constexpr ArmorSpec armor(float frontKe, float sideKe, float rearKe, float topKe,
                          float frontCe, float sideCe, float rearCe, float topCe) {
    return {frontKe, sideKe, rearKe, topKe, frontCe, sideCe, rearCe, topCe};
}
constexpr EquipmentSpec loadout(const WeaponSpec* general = nullptr, const WeaponSpec* antiArmor = nullptr,
                                const WeaponSpec* antiAir = nullptr, const WeaponSpec* upgradedGeneral = nullptr,
                                const WeaponSpec* upgradedAntiArmor = nullptr, ArmorSpec protection = {}) {
    return {general, antiArmor, antiAir, upgradedGeneral, upgradedAntiArmor, protection};
}

// Range, velocity, explosive fill and rate values are public figures. Classified penetration,
// protection and precision values are conservative open-source estimates; references/combat-specifications.md
// records each source and confidence boundary.
constexpr auto M4A1 = weapon("M4A1 5.56 mm volley", 500, 910, 4.0f, 1.6f, .2f, 8, .0040f, 0, 0, .62f, 5, Penetrator::Kinetic);
constexpr auto M249 = weapon("M249 5.56 mm burst", 800, 915, 1.5f, 2.0f, .2f, 8, .0040f, 0, 0, .55f, 8, Penetrator::Kinetic);
constexpr auto Qbz191 = weapon("QBZ-191 5.8 mm volley", 400, 910, 4.0f, 1.7f, .2f, 9, .0042f, 0, 0, .62f, 5, Penetrator::Kinetic);
constexpr auto Qjb201 = weapon("QJB-201 5.8 mm burst", 600, 930, 1.5f, 2.0f, .2f, 9, .0042f, 0, 0, .56f, 8, Penetrator::Kinetic);
constexpr auto Ak12 = weapon("AK-12 5.45 mm volley", 500, 900, 4.0f, 2.0f, .2f, 7, .0034f, 0, 0, .60f, 5, Penetrator::Kinetic);
constexpr auto Rpk16 = weapon("RPK-16 5.45 mm burst", 600, 900, 1.5f, 2.2f, .2f, 7, .0034f, 0, 0, .55f, 8, Penetrator::Kinetic);
constexpr auto Kh2002 = weapon("KH-2002 5.56 mm volley", 500, 910, 4.0f, 2.2f, .2f, 8, .0040f, 0, 0, .60f, 5, Penetrator::Kinetic);
constexpr auto Pkm = weapon("PKM 7.62 mm burst", 1000, 825, 1.5f, 2.5f, .25f, 11, .0096f, 0, 0, .52f, 6, Penetrator::Kinetic);

constexpr auto At4 = weapon("M136 AT4", 300, 290, 12, 2.0f, .6f, 420, 1.8f, .8f, 15, 1, 1, Penetrator::Chemical);
constexpr auto Javelin = weapon("FGM-148 Javelin", 2500, 140, 20, 0, 1, 750, 11.8f, 2.7f, 20, 1, 1, Penetrator::Chemical, true, true);
constexpr auto Pf98 = weapon("PF-98 HEAT", 800, 310, 12, 2.2f, .8f, 800, 6.3f, 2.0f, 15, 1, 1, Penetrator::Chemical);
constexpr auto Hj12 = weapon("HJ-12 TV", 4000, 200, 20, 0, 1, 1100, 17, 3.0f, 20, 1, 1, Penetrator::Chemical, true, true);
constexpr auto Rpg7 = weapon("RPG-7V2 PG-7VL", 500, 300, 10, 2.5f, .8f, 500, 2.6f, 1.03f, 15, 1, 1, Penetrator::Chemical);
constexpr auto Kornet = weapon("9M133-1 Kornet-E", 5500, 300, 15, 0, 1, 1100, 27, 4.6f, 20, 1, 1, Penetrator::Chemical, true);
constexpr auto Rpg29 = weapon("RPG-29 PG-29V", 500, 280, 10, 2.5f, .8f, 750, 6.1f, 1.4f, 15, 1, 1, Penetrator::Chemical);
constexpr auto Toophan5 = weapon("Toophan-5", 3750, 310, 18, 0, 1.5f, 900, 23, 3.6f, 20, 1, 1, Penetrator::Chemical, true);

constexpr auto M830a1 = weapon("M830A1 MPAT", 4000, 1410, 6, .35f, .3f, 600, 11.4f, 1.6f, 90, .68f, 1, Penetrator::Chemical);
constexpr auto M829a3 = weapon("M829A3 APFSDS-T", 4000, 1555, 6, .30f, .25f, 765, 10, 0, 0, .78f, 1, Penetrator::Kinetic);
constexpr auto Dtb125 = weapon("DTB12-125 HE", 5000, 850, 7.5f, .45f, .4f, 35, 23, 3.4f, 90, .52f, 1, Penetrator::Chemical);
constexpr auto Dtc10 = weapon("DTC10-125 APFSDS", 3000, 1760, 7.5f, .40f, .3f, 680, 7.8f, 0, 0, .80f, 1, Penetrator::Kinetic);
constexpr auto Of26 = weapon("3OF26 HE-FRAG", 5000, 850, 7.5f, .50f, .4f, 35, 23, 3.4f, 90, .50f, 1, Penetrator::Chemical);
constexpr auto Bm60 = weapon("3BM60 Svinets-2 APFSDS", 4000, 1660, 7.5f, .45f, .35f, 650, 8.1f, 0, 0, .78f, 1, Penetrator::Kinetic);
constexpr auto KarrarHe = weapon("3OF26 HE-FRAG", 9200, 850, 7.5f, .55f, .5f, 35, 23, 3.4f, 90, .48f, 1, Penetrator::Chemical);
constexpr auto Tondar = weapon("Tondar gun-launched ATGM", 4000, 300, 20, 0, 1.5f, 700, 17, 3.0f, 20, 1, 1, Penetrator::Chemical, true);
constexpr auto M2hb = weapon("M2HB 12.7 mm burst", 1830, 890, 1, 3.0f, .4f, 22, .046f, 0, 0, .62f, 8, Penetrator::Kinetic);
constexpr auto Qjc88 = weapon("QJC-88 12.7 mm burst", 1500, 825, 1, 3.2f, .4f, 20, .048f, 0, 0, .60f, 8, Penetrator::Kinetic);
constexpr auto Kord = weapon("Kord 12.7 mm burst", 2000, 860, 1, 3.0f, .4f, 22, .048f, 0, 0, .60f, 8, Penetrator::Kinetic);
constexpr auto Dshk = weapon("DShK 12.7 mm burst", 1500, 850, 1, 3.5f, .5f, 20, .048f, 0, 0, .58f, 8, Penetrator::Kinetic);

constexpr auto M795 = weapon("M795 155 mm HE", 22500, 830, 15, 5.6f, 10, 30, 46.7f, 10.8f, 125, .45f, 1, Penetrator::Chemical);
constexpr auto PlzHe = weapon("PLZ-05 155 mm HE-FRAG", 30000, 930, 7.5f, 9.2f, 10, 30, 45, 10.8f, 125, .45f, 1, Penetrator::Chemical);
constexpr auto Of45 = weapon("3OF45 152 mm HE-FRAG", 24700, 864, 7.5f, 5.6f, 10, 28, 43.56f, 7.65f, 125, .45f, 1, Penetrator::Chemical);
constexpr auto M107 = weapon("M107 155 mm HE", 18100, 827, 15, 5.8f, 10, 25, 43.2f, 6.98f, 125, .44f, 1, Penetrator::Chemical);

constexpr auto Switchblade = weapon("Switchblade 600", 40000, 45, 1, 0, 1, 750, 15, 2.5f, 25, 1, 1, Penetrator::Chemical, true, true, true);
constexpr auto Ch901 = weapon("CH-901", 15000, 42, 1, 0, 1.5f, 200, 9, 1.5f, 20, 1, 1, Penetrator::Chemical, true, true, true);
constexpr auto Lancet3 = weapon("Lancet-3", 40000, 30.5f, 1, 0, 1.5f, 200, 12, 1.8f, 20, 1, 1, Penetrator::Chemical, true, true, true);
constexpr auto Meraj521 = weapon("Meraj-521", 5000, 35, 1, 0, 1.5f, 200, 8, 1.0f, 15, 1, 1, Penetrator::Chemical, true, true, true);
constexpr auto FpvPg7 = weapon("FPV / PG-7VL", 10000, 35, 1, 0, 1.5f, 500, 5, 1.03f, 15, 1, 1, Penetrator::Chemical, true, true, true);

constexpr auto Maverick = weapon("AGM-65D Maverick", 24000, 300, 8, 0, 1.5f, 600, 218, 20, 30, 1, 1, Penetrator::Chemical, true, true);
constexpr auto Kd88 = weapon("KD-88", 200000, 280, 10, 0, 10, 300, 600, 70, 120, 1, 1, Penetrator::Chemical, true, true);
constexpr auto Kh29 = weapon("Kh-29T", 30000, 350, 10, 0, 3, 500, 660, 116, 150, 1, 1, Penetrator::Chemical, true, true);
constexpr auto MaverickA = weapon("AGM-65A Maverick", 22000, 300, 9, 0, 3, 600, 210, 20, 30, 1, 1, Penetrator::Chemical, true, true);
constexpr auto Amraam = weapon("AIM-120 AMRAAM", 32000, 1200, 6, 0, 3, 0, 151, 18, 20, 1, 1, Penetrator::None, true);
constexpr auto Pl12 = weapon("PL-12", 70000, 1200, 6, 0, 4, 0, 199, 24, 20, 1, 1, Penetrator::None, true);
constexpr auto R27er = weapon("R-27ER", 130000, 1500, 6, 0, 5, 0, 350, 39, 25, 1, 1, Penetrator::None, true);
constexpr auto Aim7e = weapon("AIM-7E Sparrow", 35000, 1200, 8, 0, 8, 0, 230, 40, 25, 1, 1, Penetrator::None, true);

constexpr auto M230 = weapon("M230 30 mm burst", 1500, 805, .6f, 3.0f, .5f, 30, .35f, .04f, 3, .60f, 5, Penetrator::Kinetic);
constexpr auto Hellfire = weapon("AGM-114K Hellfire", 8000, 425, 8, 0, 1, 1000, 45, 8, 20, 1, 1, Penetrator::Chemical, true, true);
constexpr auto Stinger = weapon("AIM-92 Stinger", 4800, 750, 8, 0, 3, 0, 10.1f, 3, 10, 1, 1, Penetrator::None, true);
constexpr auto Z10Gun = weapon("Z-10 23 mm cannon burst", 2000, 1000, .6f, 3.2f, .5f, 25, .19f, .03f, 3, .60f, 5, Penetrator::Kinetic);
constexpr auto Akd10 = weapon("AKD-10", 7000, 230, 8, 0, 1.5f, 1400, 45, 5, 20, 1, 1, Penetrator::Chemical, true, true);
constexpr auto Ty90 = weapon("TY-90", 6000, 680, 8, 0, 3, 0, 20, 3, 10, 1, 1, Penetrator::None, true);
constexpr auto YakB = weapon("Yak-B 12.7 mm burst", 1500, 810, .6f, 3.5f, .5f, 20, .048f, 0, 0, .58f, 8, Penetrator::Kinetic);
constexpr auto Ataka = weapon("9M120 Ataka", 6000, 550, 8, 0, 1.5f, 800, 49.5f, 5, 20, 1, 1, Penetrator::Chemical, true);
constexpr auto IglaV = weapon("9M39 Igla-V", 5200, 570, 8, 0, 3, 0, 10.8f, 1.17f, 8, 1, 1, Penetrator::None, true);
constexpr auto M197 = weapon("M197 20 mm burst", 1500, 1030, .6f, 3.2f, .5f, 22, .10f, .01f, 2, .62f, 5, Penetrator::Kinetic);
constexpr auto Tow2a = weapon("BGM-71E TOW-2A", 3750, 278, 10, 0, 1.5f, 900, 22.6f, 4, 20, 1, 1, Penetrator::Chemical, true);
constexpr auto Sidewinder = weapon("AIM-9P Sidewinder", 18000, 850, 8, 0, 4, 0, 85, 9.4f, 12, 1, 1, Penetrator::None, true);

constexpr ArmorSpec M1Armor = armor(850, 300, 80, 50, 1300, 500, 100, 100);
constexpr ArmorSpec Type99Armor = armor(750, 220, 80, 50, 1050, 500, 100, 100);
constexpr ArmorSpec T90Armor = armor(750, 220, 80, 50, 1200, 650, 100, 100);
constexpr ArmorSpec KarrarArmor = armor(850, 220, 80, 80, 1100, 650, 100, 250);
constexpr ArmorSpec M109Armor = armor(32, 20, 20, 20, 32, 20, 20, 20);
constexpr ArmorSpec PlzArmor = armor(25, 20, 20, 15, 25, 20, 20, 15);
constexpr ArmorSpec MstaArmor = armor(15, 15, 15, 15, 15, 15, 15, 15);
constexpr ArmorSpec RaadArmor = armor(20, 20, 20, 20, 20, 20, 20, 20);

constexpr EquipmentSpec inventory[4][10] = {
    {
        loadout(&M4A1, nullptr, nullptr, &M249), loadout(&At4, &At4, nullptr, &Javelin, &Javelin),
        loadout(&M830a1, &M829a3, &M2hb, nullptr, nullptr, M1Armor), loadout(&M795, nullptr, nullptr, nullptr, nullptr, M109Armor),
        loadout(), loadout(&Switchblade, &Switchblade), loadout(&FpvPg7, &FpvPg7),
        loadout(&Maverick, &Maverick, &Amraam), loadout(&M230, &Hellfire, &Stinger), loadout()
    },
    {
        loadout(&Qbz191, nullptr, nullptr, &Qjb201), loadout(&Pf98, &Pf98, nullptr, &Hj12, &Hj12),
        loadout(&Dtb125, &Dtc10, &Qjc88, nullptr, nullptr, Type99Armor), loadout(&PlzHe, nullptr, nullptr, nullptr, nullptr, PlzArmor),
        loadout(), loadout(&Ch901, &Ch901), loadout(&FpvPg7, &FpvPg7),
        loadout(&Kd88, &Kd88, &Pl12), loadout(&Z10Gun, &Akd10, &Ty90), loadout()
    },
    {
        loadout(&Ak12, nullptr, nullptr, &Rpk16), loadout(&Rpg7, &Rpg7, nullptr, &Kornet, &Kornet),
        loadout(&Of26, &Bm60, &Kord, nullptr, nullptr, T90Armor), loadout(&Of45, nullptr, nullptr, nullptr, nullptr, MstaArmor),
        loadout(), loadout(&Lancet3, &Lancet3), loadout(&FpvPg7, &FpvPg7),
        loadout(&Kh29, &Kh29, &R27er), loadout(&YakB, &Ataka, &IglaV), loadout()
    },
    {
        loadout(&Kh2002, nullptr, nullptr, &Pkm), loadout(&Rpg29, &Rpg29, nullptr, &Toophan5, &Toophan5),
        loadout(&KarrarHe, &Tondar, &Dshk, nullptr, nullptr, KarrarArmor), loadout(&M107, nullptr, nullptr, nullptr, nullptr, RaadArmor),
        loadout(), loadout(&Meraj521, &Meraj521), loadout(&FpvPg7, &FpvPg7),
        loadout(&MaverickA, &MaverickA, &Aim7e), loadout(&M197, &Tow2a, &Sidewinder), loadout()
    }
};
static_assert(sizeof(inventory) / sizeof(*inventory) == int(Faction::Count));

constexpr RadioSpec radios[] = {
    {"AN/PRC-152 / SINCGARS", "AN/VRC-90", "tactical EW benchmark", 7000, 10000, 40000, 100000, 30000, 100},
    {"PLA VHF tactical radio", "PLA vehicle VHF", "tactical EW benchmark", 5000, 10000, 40000, 100000, 30000, 100},
    {"R-168-5UNE-2", "R-168-100KAE", "R-330Zh Zhitel", 10000, 20000, 60000, 100000, 30000, 100},
    {"Iranian VHF tactical radio", "Iranian vehicle VHF", "tactical EW benchmark", 5000, 10000, 40000, 100000, 20000, 0}
};
static_assert(sizeof(radios) / sizeof(*radios) == int(Faction::Count));

constexpr auto M15 = weapon("M15-class anti-tank mine", 0, 0, 0, 0, 0, 120, 0, 10.3f, 30, 1, 1, Penetrator::Chemical, false, true);
}

const EquipmentSpec& equipment(Kind kind, Faction faction) { return inventory[int(faction)][int(kind)]; }
const RadioSpec& radioSpec(Faction faction) { return radios[int(faction)]; }
const WeaponSpec& mineWeaponSpec() { return M15; }

const WeaponSpec* groundWeaponSpec(Kind source, Faction faction, bool upgraded) {
    const auto& e = equipment(source, faction);
    if (upgraded && e.upgradedGeneral) return e.upgradedGeneral;
    return e.general;
}

const WeaponSpec* weaponSpec(Kind source, Faction faction, bool upgraded, Kind target) {
    const auto& e = equipment(source, faction);
    if (spec(target).airborne) {
        if (e.antiAir) return e.antiAir;
        if (source == Kind::Rifle && target != Kind::Plane)
            return upgraded && e.upgradedGeneral ? e.upgradedGeneral : e.general;
        return nullptr;
    }
    if (target == Kind::Tank || target == Kind::Artillery) {
        if (upgraded && e.upgradedAntiArmor) return e.upgradedAntiArmor;
        if (e.antiArmor) return e.antiArmor;
        const auto* general = groundWeaponSpec(source, faction, upgraded);
        return general && general->penetrationMmRha >= 15 ? general : nullptr;
    }
    return groundWeaponSpec(source, faction, upgraded);
}

float weaponRangeWorld(const WeaponSpec& weapon) { return weapon.effectiveRangeMeters / OperationalMetersPerUnit; }
float commandRangeWorld(Kind kind,Faction faction,bool radioUpgrade) {
    const auto& r=radioSpec(faction);
    // Let an infantry column work beyond its opening flag without granting theater-wide coverage.
    if(kind==Kind::Rifle || kind==Kind::AntiTank)
        return (radioUpgrade?r.upgradedRangeMeters:r.manpackRangeMeters)*(1.5f/OperationalMetersPerUnit);
    return (spec(kind).airborne?r.airborneRangeMeters:r.vehicleRangeMeters)/OperationalMetersPerUnit;
}
} // namespace vf
