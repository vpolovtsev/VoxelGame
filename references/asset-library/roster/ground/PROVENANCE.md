# Ground exteriors

These are game-art adaptations, not scale reconstructions or verified representations of all the named variants. The existing NATO M1 remains separate and unchanged. The selection prioritizes the vehicle's readable exterior class, chassis and moving silhouette.

| Playable slot | What is actually depicted |
|---|---|
| China / Type 99A | Risama's **T98 Main Battle Tank**, a Chinese family stand-in; not a Type 99A scan. |
| Russia / T-90A | Yantung77's **T 90 tank**; T-90 family, A subvariant unverified. |
| Iran / Karrar | jorasketch's **T-72**; family proxy with an olive-sand finish over the original shaded maps. |
| NATO / M109 | Mathias's **Howitzer Artillery Tank**: Belgian Lys memorial photogrammetry. Tracked box-turret class proxy, not an authenticated M109 variant. |
| China / PLZ-05 | LM3D's **2S19 MSTA-S (LOW POLY)** in muted olive. A tracked class proxy, not a PLZ-05 model. |
| Russia / 2S19 | The same named **2S19** exterior in its original mottled finish. |
| Iran / Raad-2 | The Belgian memorial scan in muted ochre, a class proxy. Both scan adaptations replace fused/overgrown lower running gear with separate wheel and belt geometry adapted from **T 90 tank**. |
| NATO / Signal carrier | MadTrollStudio's **Low Poly Humvee FREE**, light truck. |
| China / Signal carrier | haykal12321's **Pindad Komodo 4x4 Command Varian**, an Indonesian command-vehicle class proxy. |
| Russia / Signal carrier | kuwalol93's **Ural-4320-31 Military truck**, long-nosed three-axle truck. |
| Iran / Signal carrier | Yo.Ri's **GAZ-66 Offroad Truck**, two-axle cab-over class proxy. |

All four carrier roof installations are fictional game adaptations of **Old Scifi satellite dish** by CGKnuenz. They are not claimed to be real signal-system installations.

The source plates below show the underlying donors. The playable editions also carry original Fieldglass coachwork over the credited art: weathered paint, luggage and trim, with wheel paint or glazing where appropriate. The two Lys adaptations use blue-grey hard panniers and ochre canvas bundles respectively; the two LM3D adaptations pair earth mottling with rolled canvas and jade green with ivory-striped cases. These are fictional styling choices, not claims about the real vehicles. See [`rigs.json`](rigs.json) for each playable depiction and [`sources.json`](sources.json) for the changes credited to each work.

## Rights and original files

[`sources.json`](sources.json) is the credit ledger. Each entry gives the individual creator, profile, work, public source URL, license, indication of changes, pinned download, and SHA-256 hashes of both the unmodified source GLB and the original platform record in [`originals/`](originals/). The model-specific Sketchfab API record for each included work declares **CC Attribution** (`by`); each source GLB's own `asset.extras` independently identifies its creator, source and **CC BY 4.0**. All used maps were embedded in those original GLBs. No outside texture library, animation pack, game rip or generated replacement was added. The animated poses are local adaptations of the credited rigid geometry, not imported animation clips.

The distribution mirror is [Objaverse 1.0](https://objaverse.allenai.org/objaverse-1.0/) at revision `d77892b9b88fbd7967754d6f022fe8fe2bec15a9`. The dataset/database terms do **not** replace the individual copyrights. Each work may be copied, adapted and redistributed commercially under [CC BY 4.0 International](https://creativecommons.org/licenses/by/4.0/); see [`CC-BY-4.0.txt`](CC-BY-4.0.txt). Keep the title, creator, source and license links, supplied notices and change indications with any distributed derivatives, including screenshots/plates. No endorsement or trademark license is implied. Only the cooked geometry, paint and credits need to travel with the game; these source files are offline production inputs.

## Rebuild and inspect

From the project root, with Python, NumPy, SciPy, Pillow and Node installed:

```text
python -B tools/roster/ground.py
python -B tools/roster/ground_review.py
python -B tools/roster/cook.py --doctor ground
```

The recipe checks the local source and API-record digests before cooking. `ground_fits.py` contains the selections and fitting operations for these **specific** pinned works. `ground.py` uses the project's vendored meshoptimizer; the rebuild does not fetch anything. The original maps and meshes remain available for editing; the GLBs in `rigs/` are compacted, rest-posed derivatives. Their manifest is [`rigs.json`](rigs.json).

- Axes are +Y up, +Z forward. The three tank hulls fit the existing M1's 1.94-game-unit visual length. Artillery hulls fit about 2.07. These are game proportions, not physical measurements. The four carrier axles and dish mounts are fitted to their own bodywork rather than a common invisible box.
- Wheel centers are axle pivots. Visible sides and hubs rotate together; stowed spares stay with the body. Each belt has **four mutually exclusive frames per side**. One frame per side and vehicle is drawn at a time, never four overlapping belts. The derived fractional travel shifts the belt surface around its own longitudinal/vertical loop, not through the hull.
- Turret, barrel and aerials are disjoint from the body and each other; the gun follows the turret. The howitzer scan has a sampled-paint deck closure under the moving shell. The chin and short tube of this memorial are intentional. Gun tips in the game are derived from the art; none of these source records specify weapons or simulation parameters.
- Base maps, UVs, normals and available PBR inputs remain material-specific. Integer-repeat source UVs are folded into a single tile with triangle splitting at crossings. Faction paint adjustments preserve the original tonal detail. Opaque glazing, the scan's hidden deck closure and low-contrast wheel paint are adaptations, not original construction claims.

[`source-orbit.webp`](source-orbit.webp) is an animated full orbit of all eleven assignments at the **same** scale (42 pixels/game unit, ~81 pixels per tank hull when broadside). Play one loop: wheels roll about their own axles, each belt selects one phase per side, barrels pitch with their turrets, dishes turn, and the last inspection pass hides the moving superstructures to expose the bare chassis.

[`source-turntable.jpg`](source-turntable.jpg) shows actual cooked GLBs from two quarters, bare chassis, staged turret/dish yaw and an approximately 80-pixel portrait. These are **source renders, not native game captures**. At small size, distinguish tracked artillery by its turret and tube, the T-72 proxy by its low rounded turret, and carriers by the dish and cab shape; the smaller wheel hardware and surface markings are not reliable identification cues. For native review, park a tank beside the M1 on level ground, rotate its turret, move forward and turn on a grade; repeat with a howitzer and each carrier. Check ground contacts, wheel centers, belt direction, roof mount contact and the absence of a second fixed turret or barrel at close and normal player zoom.
