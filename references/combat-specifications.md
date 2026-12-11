# Combat specification baseline

`src/equipment.cpp` is the canonical data table. It separates published engineering data from values that cannot be verified because they are classified, configuration-dependent, or not published. A decimal in that file is not a claim that the underlying figure is exact.

## Scale and model

| Quantity | Simulation conversion | Reason |
|---|---:|---|
| Horizontal map ranges | 1 world unit = 160 table metres | A gameplay scale, not a literal miniature. Squads get an additional 1.5× command-link allowance; terrain and interference still matter. |
| CEP and blast effects | 1 world unit = 25 m | Keeps local impact patterns and fragmentation footprints distinct instead of shrinking them by the operational map scale. |
| Ballistic altitude | 1 vertical unit = 2 m for direct fire; 100 m for ≥8 km unguided profiles | Keeps unit-height direct fire physical while compressing long-range artillery arcs inside the 32-unit world height. |
| Projectile time | 1 simulation second = 10 real flight seconds | Applies the same compression to muzzle velocity, gravity and drag. |

Unguided projectiles use the listed muzzle velocity, standard gravity ($9.80665\,m/s^2$), and linear drag calibrated so velocity at the listed effective range equals `velocityRetention`. The low physical firing solution is solved for the target range and height, then integrated exactly for linear drag each tick. Direct-fire profiles use the local two-metre vertical scale; unguided profiles rated to at least 8 km use a compressed 100-metre vertical scale so their real high arcs fit the finite voxel atmosphere. Guided weapons use their public or estimated flight speed and steer toward a fixed CEP error; weapons with a documented top-attack mode use a lofted terminal path.

Accuracy is sampled from a two-dimensional normal distribution. The radial error basis is the greater of the profile's minimum CEP and `range × dispersion`. The artillery figures follow GICHD's published generic 152/155 mm CEP progression: about 95 m at 15 km, 115 m at 20 km, 140 m at 25 km, and 275 m at 30 km. Small-arms dispersion is a squad/fire-control estimate because a single manufacturer group size is not representative of a moving fire team.

Direct armor resolution compares impact penetration with the struck plate:

- KE penetration scales with retained impact velocity.
- Chemical penetration does not receive a velocity bonus.
- Aspect selects front, side, rear, or roof protection; steep and designated top attacks use roof armor.
- A successful penetration produces a mission-kill-sized integrity loss. A failed penetration is limited to spall, shock and external blast effects.

Vehicle integrity, crew behavior, movement speed, acquisition, economy, and construction time remain simulation abstractions. They are not presented as real specifications.

## Ground equipment

`est.` marks a bounded open-source estimate rather than an official performance claim.

| Faction / platform | Munition | Effective or maximum range | Muzzle / flight speed | Penetration | Explosive / effect | Reload basis |
|---|---|---:|---:|---:|---:|---:|
| NATO rifle | M4A1, M249 | 500 m / 800 m | 910 / 915 m/s | 8 mm est. | squad volley / burst | controlled-fire cadence |
| China rifle | QBZ-191, QJB-201 | 400 m / 600 m | 910 / 930 m/s | 9 mm est. | squad volley / burst | controlled-fire cadence |
| Russia rifle | AK-12, RPK-16 | 500 m / 600 m | 900 m/s | 7 mm est. | squad volley / burst | controlled-fire cadence |
| Iran rifle | KH-2002, PKM | 500 m / 1,000 m | 910 / 825 m/s | 8 / 11 mm est. | squad volley / burst | controlled-fire cadence |
| NATO anti-armor | M136 AT4 / FGM-148 Javelin | 300 m / 2,500 m | 290 / 140 m/s est. | 420 / 750 mm est. | HEAT, Javelin top attack | 12 / 20 s crew cycle est. |
| China anti-armor | PF-98 / HJ-12 TV | 800 m / 4,000 m | 310 / 200 m/s est. | 800 / 1,100 mm | tandem HEAT, HJ-12 top attack | 12 / 20 s est. |
| Russia anti-armor | RPG-7V2 / Kornet-E | 500 m / 5,500 m | 300 m/s | 500 / 1,100 mm | HEAT / tandem HEAT | 10 / 15 s est. |
| Iran anti-armor | RPG-29 / Toophan-5 | 500 m / 3,750 m | 280 / 310 m/s est. | 750 / 900 mm est. | tandem HEAT | 10 / 18 s est. |
| M1A2 SEP | M830A1 / M829A3 | 4,000 m | 1,410 / 1,555 m/s | 600 CE / 765 KE mm est. | 1.6 kg fill; 90 m RED10 analog | 6 s loader cycle |
| Type 99A | 125 mm HE / DTC10-125 | 5,000 / 3,000 m | 850 / 1,760 m/s | 35 CE / 680 KE mm est. | 3.4 kg fill; 90 m RED10 analog | 7.5 s |
| T-90A | 3OF26 / 3BM60 | 5,000 / 4,000 m | 850 / 1,660 m/s | 35 CE / 650 KE mm est. | 3.4 kg fill; 90 m RED10 analog | 7.5 s |
| Karrar | 3OF26 / Tondar | 9,200 / 4,000 m | 850 / 300 m/s | 35 / 700 CE mm | 3.4 kg fill; 90 m RED10 analog | 7.5 / 20 s |
| M109A7 | M795 155 mm HE | 22,500 m | 830 m/s | 30 mm blast est. | 46.7 kg shell, 10.8 kg TNT/IMX; 125 m RED10 | 4 rpm maximum |
| PLZ-05 | 155 mm HE-FRAG | 30,000 m conventional | 930 m/s est. | 30 mm blast est. | about 45 kg shell, 10.8 kg fill est.; 125 m RED10 | 8 rpm burst |
| 2S19 Msta | 3OF45 152 mm HE-FRAG | 24,700 m | 864 m/s | 28 mm blast est. | 43.56 kg shell, 7.65 kg A-IX-2; 125 m RED10 | 8 rpm maximum |
| Raad-2 | M107 155 mm HE | 18,100 m | 827 m/s | 25 mm blast est. | 43.2 kg shell, 6.98 kg TNT; 125 m RED10 | 4 rpm |

### Directional armor

All figures below are representative RHAe estimates, not manufacturer or government acceptance data. Modern composite arrays, ERA generation, impact angle, projectile construction, strike location, and post-penetration effects make a single RHAe number incomplete. Public sources do not permit more precision.

| Vehicle | Front KE / CE | Side KE / CE | Rear KE / CE | Roof KE / CE | Confidence |
|---|---:|---:|---:|---:|---|
| M1A2 SEP | 850 / 1,300 mm | 300 / 500 | 80 / 100 | 50 / 100 | low; classified composite array |
| Type 99A | 750 / 1,050 mm | 220 / 500 | 80 / 100 | 50 / 100 | low; classified composite/ERA |
| T-90A | 750 / 1,200 mm | 220 / 650 | 80 / 100 | 50 / 100 | low; Kontakt-5 configuration estimate |
| Karrar | 850 / 1,100 mm | 220 / 650 | 80 / 100 | 80 / 250 | low; T-90-derived public estimate |
| M109A7 | 32 / 32 mm | 20 / 20 | 20 / 20 | 20 / 20 | medium; ballistic shell protection |
| PLZ-05 | 25 / 25 mm | 20 / 20 | 20 / 20 | 15 / 15 | low-medium |
| 2S19 | 15 mm all aspects | 15 | 15 | 15 | high for nominal plate thickness |
| Raad-2 | 20 mm all aspects | 20 | 20 | 20 | medium |

## Air and loitering equipment

| Platform | Ground weapon | Public/estimated range and speed | Air weapon | Public/estimated range and speed |
|---|---|---|---|---|
| Switchblade 600 | integral anti-armor warhead | 40 km threshold, 45 m/s; 750 mm est.; top attack | — | — |
| CH-901 | integral warhead | 15 km, 42 m/s est.; 200 mm est. | — | — |
| Lancet-3 | integral warhead | 40 km, 30.5 m/s; 1.8 kg explosive | — | — |
| Meraj-521 | integral warhead | 5 km, 35 m/s est. | — | — |
| FPV | PG-7VL payload | 10 km tactical radius est., 35 m/s; 500 mm | — | — |
| F-16 | AGM-65D | 24 km, 300 m/s est.; 56 kg-class warhead | AIM-120 | 32+ km, 1,200 m/s est. |
| J-10 | KD-88 | 200 km, 280 m/s est.; 70 kg TNT-equivalent est. | PL-12 | 70 km, 1,200 m/s est. |
| Flanker | Kh-29T | 30 km, 350 m/s; 116 kg explosive | R-27ER | 130 km, 1,500 m/s est. |
| F-4 | AGM-65A | 22 km, 300 m/s est. | AIM-7E | 35 km, 1,200 m/s est. |
| AH-64 | M230 / AGM-114K | 1.5 / 8 km; 805 / 425 m/s | AIM-92 | 4.8 km, 750 m/s est. |
| Z-10 | 23 mm / AKD-10 | 2 / 7 km; 1,000 / 230 m/s est. | TY-90 | 6 km, 680 m/s est. |
| Mi-24 | Yak-B / 9M120 Ataka | 1.5 / 6 km; 810 / 550 m/s | Igla-V | 5.2 km, 570 m/s |
| AH-1 | M197 / TOW-2A | 1.5 / 3.75 km; 1,030 / 278 m/s | AIM-9P | 18 km, 850 m/s est. |

The aircraft selection is representative of the modeled national platform, not a claim that every airframe, block, station, or service uses that exact loadout. Weapon release envelopes depend on altitude, speed, seeker, target aspect, and block; the table uses a public effective or maximum figure as an upper bound.

## Explosive effects

GICHD defines RED10 as the distance at which a person in the open has a 10% probability of incapacitation. Published generic values used here are 90 m for tank HE, 125 m for 152/155 mm HE, and 250 m for a 500 lb-class bomb. The simulation uses RED10 as the deterministic effect cutoff and an inverse-square-like falloff calibrated to 10% at that radius. This deliberately does **not** claim that a real detonation has a hard edge. Fragment size, casing, burst height, terrain, structures, posture, and protection dominate individual outcomes.

M795 uses the published 10.8 kg TNT/IMX fill. 3OF45 uses 7.65 kg A-IX-2 from the GICHD ordnance guide. M107 uses 6.98 kg TNT. The anti-tank mine profile is M15-class with 10.3 kg explosive and a 30 m local effect estimate; its direct underbody strike is resolved against roof/underbody-equivalent protection. Other missile casualty radii are TNT-mass-derived model bounds, not published lethal-radius claims.

Voxel crater power is derived from the cube root of explosive mass plus the fourth root of impact energy. It no longer depends on an arbitrary unit-class constant.

## Radios and electronic warfare

| Faction | Manpack | Basic / refit range | Vehicle range | Airborne line-of-sight | Frequency hopping | Jammer benchmark |
|---|---|---:|---:|---:|---:|---:|
| NATO | AN/PRC-152 / SINCGARS family | 7 / 10 km | 40 km | 100 km | 100 hops/s | 30 km |
| China | PLA tactical VHF proxy | 5 / 10 km | 40 km | 100 km | 100 hops/s proxy | 30 km |
| Russia | R-168-5UNE-2 | 10 / 20 km | 60 km, R-168-100KAE | 100 km | 100 hops/s | 30 km, R-330Zh benchmark |
| Iran | tactical VHF proxy | 5 / 10 km | 40 km | 100 km | not verified | 20 km benchmark |

The USMC training handout gives approximately 5–10 km for manpack sets and up to 40 km for vehicle VHF, with terrain, buildings, weather, antenna and power explicitly affecting performance. The R-168 manufacturer sheets state 10/20 km for R-168-5UNE-2 antenna configurations, 25–60 km mobile for R-168-100KAE, and 100 hops/s.

The link model is a relative free-space link budget: received link and jammer powers fall with inverse distance squared. Opaque terrain reduces usable reach to 55%. Friendly HQs and signal carriers are command sources. The refit adds a 6 dB modeled link-margin improvement; 100-hop/s sets receive a bounded processing-gain approximation. Those two gains are simulation translations, not disclosed ECCM specifications. Jammer powers and exact resistance are classified and must remain explicitly approximate.

## Public sources

Primary or manufacturer sources are preferred. Secondary sources are used only where primary public data does not exist and are marked as estimates above.

- U.S. Army, [Weapon Systems Handbook 2020–2021](https://www.army.mil/e2/downloads/rv7/2020-2021_Weapon_Systems_Handbook.pdf) — Javelin, artillery, ammunition and tactical systems.
- U.S. DOT&E, [Javelin FY2016 report](https://www.dote.osd.mil/Portals/97/pub/reports/FY2016/army/2016javelin.pdf) — 2,500 m effective range and attack modes.
- General Dynamics Ordnance and Tactical Systems, [155 mm M795 HE projectile](https://www.gdots.com/wp-content/uploads/2024/06/155mm-M795-HE-ArtilleryProjectile-V05-202405.pdf) — mass, fill and 22.5 km range.
- GICHD, [Explosive Weapon Effects](https://www.gichd.org/fileadmin/uploads/gichd/Publications/Explosive_weapon_effects_web.pdf) — CEP, RED10 and fragmentation methodology.
- GICHD, [Explosive Ordnance Guide for Ukraine, third edition](https://www.gichd.org/fileadmin/user_upload/Explosive_Ordnance_Guide_for_Ukraine__GICHD_-_Third_edition__v06_WEB.pdf) — 3OF45, PG-7VL and Lancet-3 masses/fills.
- Federation of American Scientists, [2S19 152 mm self-propelled howitzer](https://man.fas.org/dod-101/sys/land/row/2s19.htm) — rate, 3OF45 velocity/range and nominal armor.
- Australian Army, [PLZ-05](https://date.army.gov.au/equipment/plz-05) and [QBZ-191](https://date.army.gov.au/equipment/qbz-191) — conventional/special projectile range and rifle performance.
- Forecast International, [Raad self-propelled artillery](https://www.forecastinternational.com/archive/disp_pdf.cfm?DACH_RECNO=1607) — Raad-2 plate thickness, gun, range and rate.
- U.S. Marine Corps, [Communication Equipment training handout](https://www.trngcmd.marines.mil/Portals/207/Docs/TBS/B191716%20Communication%20Equipment.pdf) — manpack/vehicle VHF range and SINCGARS hopping.
- Elektrosignal, [R-168-5UNE-2](http://elektrosignal.ru/wp-content/uploads/2018/06/R-168-5UNE-2.pdf) and [R-168-100KAE](http://elektrosignal.ru/wp-content/uploads/2018/06/R-168-100KAE.pdf) — Russian radio range and hopping.
- U.S. Navy, [AGM-114 Hellfire](https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2168351/agm-114bkmn-hellfire-missile/) — mass, subsonic speed class, warheads and platforms.
- U.S. Air Force, [AGM-65 Maverick](https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104577/agm-65-maverick/) and [AIM-120 AMRAAM](https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104576/aim-120-amraam/) — public range bounds, warheads and speed class.
- AeroVironment, [Switchblade 600](https://www.avinc.com/solution/switchblade-600/) — mass, threshold range, cruise/dash speed and anti-armor role.
- Tank Encyclopedia, [Karrar main battle tank](https://tanks-encyclopedia.com/karrar-main-battle-tank/) — public Tondar range/penetration and explicit armor uncertainty.
- [2A46 public technical compilation](http://ciar.org/ttk/mbt/armor.vif2.ru/Tanks/ARM/2a46.html) — 125 mm rates, ammunition ranges and velocities.
- Army Recognition, [HJ-12](https://www.armyrecognition.com/archives/archives-land-defense/land-defense-2014/hj-12-chinese-red-arrow-12-fire-and-forget-anti-tank-missile-system-unveiled-at-eurosatory-2014) and [9M133 Kornet-E](https://www.armyrecognition.com/military-products/army/anti-tank-systems-and-vehicles/anti-tank-guided-missile-systems/9m133-kornet-e-russia-uk) — export/public marketing range and penetration.
- [Public armor/munition estimate compilation](https://www.theworldwars.net/resources/files/protect.htm) — used only to bound classified modern tank RHAe and APFSDS values; low confidence by definition.
