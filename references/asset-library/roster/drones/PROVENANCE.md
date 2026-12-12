# Drone exterior library

Five self-contained rigid GLBs supply twelve separately finished playable editions. These are licensed visual counterparts, not documentary renderings of a faction's equipment. Original downloads, editable artwork and inspection images belong to the source library, not the player build.

| Faction | Recon | Loiter | FPV |
|---|---|---|---|
| NATO | Slate `scout-twinboom` | Blue-grey `loiter-delta`, orange tracing | Slate `fpv-violet` |
| China | Sage `scout-vtail` | Green delta with pale outer panels | Sage `fpv-ember` |
| Russia | Blue-grey V tail | Dark delta with broken pale bands | Blue-grey `fpv-violet` |
| Iran | Sand twin-boom | Sand delta with rust-red chevrons | Ochre `fpv-ember` |

These are class stand-ins. `violet` and `ember` identify the original files in the artist's racing pair, not the current colors. The glider uses the retained wildfire survey model as the civilian reference: straight high wing, narrow boom and V tail. On the other fixed wings the twin booms and the swept outline remain the strongest cues. The new wear, covers and paint are fictional Fieldglass artwork, not allegiance marks or reproductions of service aircraft.

## Rights and editable sources

[`sources.json`](sources.json) contains author/title, publication, license, distribution URL, local original, original digest and modifications for each import. [`SHA256SUMS`](SHA256SUMS) covers both original art and rights records, license copies, interchange and manifests. `originals/` retains the actual art and original listing responses, not reference pictures standing in for assets.

- **[UAV Low Poly](https://sketchfab.com/3d-models/uav-low-poly-5ab5afa6881646c082aa0171353316e8)** — Shivansh Singh, credited in the original as DoobiDooba; **CC BY 4.0**. The publisher describes an IAI-inspired design, not an exact variant. The embedded paint, normal and material maps are part of the same downloadable work. No external bitmaps or animation clips are linked.
- **[Automated Wildfire Detecting Drone Model](https://sketchfab.com/3d-models/automated-wildfire-detecting-drone-model-0de76ed4ae1b4bc7a2e34cc9309c5c64)** — amadaraju; **CC BY 4.0**. The author identifies it as their model of the *external plane structure*. One constant original vertex color, no image resources or animation. The artist shows no exposed propeller: the game rig must not conjure one.
- **[Unlit racing Drones](https://sketchfab.com/3d-models/unlit-racing-drones-8dad3a7b70e14b8eac8db34e96006029)** — Pedro B. Goulart (Pebegou); **CC BY 4.0**. Published as “a free pair of FPV racing drones for your games.” The two body paints and common carbon weave form the basis of the new opaque materials. The camera housing stays visible without the separate translucent lens cover. No emission or source animation.
- **[Zephyr Delta Wing, version 3](https://app.gazebosim.org/OpenRobotics/fuel/models/Zephyr%20Delta%20Wing)** — Cole Biesemeyer and Nate Koenig (in `originals/zephyr/model.config`), published by Open Robotics; **CC0 1.0 Universal**. The actual Fuel object reports its individual license in `originals/zephyr/listing.json`. Both `wing.dae` and its `wing.png` are the versioned art files **from that same Fuel model**, not from a simulator-code repository with a different license. Only the exterior artwork and its rest transforms are used.

The three Sketchfab originals come through [Allen Institute for AI's Objaverse 1.0](https://objaverse.allenai.org/objaverse-1.0/), dataset revision `d77892b9b88fbd7967754d6f022fe8fe2bec15a9`. The dataset's [database license](https://huggingface.co/datasets/allenai/objaverse/blob/d77892b9b88fbd7967754d6f022fe8fe2bec15a9/README.md) is distinct from the individual art licenses. Each `listing.json` is the model-specific response from `https://api.sketchfab.com/v3/models/<uid>`; the retained original GLB's `asset.extras` independently names the title, identity, source URL and CC BY 4.0. No viewer extraction, purchase or login is part of the workflow. License texts: [CC BY 4.0](CC-BY-4.0.txt) and [CC0](CC0-1.0.txt). CC BY permits commercial adaptation and redistribution with attribution, retained notices, links and an indication of changes; retain this information in player credits. No endorsement, trademark permission, or service affiliation is implied.

## Offline conversion and motion

From the repository root:

```console
python -B tools/roster/drones_prepare.py
python -B tools/roster/cook.py
python -B tools/roster/drones_inspect.py
```

The fit uses the vendored meshoptimizer through Node, and Python with NumPy and Pillow. [`drones_prepare.py`](../../../../tools/roster/drones_prepare.py) reads the pinned originals. [`drones_finish.py`](../../../../tools/roster/drones_finish.py) holds the editable cover sections, UV layouts, color, relief, finish and deterministic weathering. Geometry is **+Y up, +Z forward**, with flat identity mesh nodes in common world-rest coordinates. `rigs.json` records part ownership and rest-space pivots/axes. A single uniform scale fits each airframe. No source transforms or unit metadata are needed at runtime.

These are the common donor cuts. [`air_finish.py`](../../../../tools/roster/air_finish.py) gives each playable edition its own cover, finish and fitted texture area during the final cook. Raised retaining bands follow each cover's own profile; the fixed-wing editions also have rolled side edges and weathered panels. The twelve rows in the inspection sheet show the finished editions, not the five intermediate GLBs.

- **Twin-boom scout:** the original banded finish and normal detail sit under broken paint edges and access seams. A low forward lid follows the curved upper shell. The original pusher turns between the fixed booms.
- **Wildfire scout:** the narrow wing meets the body at a flared saddle. The outer panels taper up into charcoal caps; the lighter underside carries separate paint. The V tail is centered on a slightly fuller boom so it reads as connected at player scale. The original aircraft is a rigid glider with no exposed propeller.
- **Zephyr:** the wing, two elevons and pusher remain disjoint. A raised center cover and khaki panel breaks replace the orange chevrons. The winglets stay fixed. Both `control` axes point toward +X and their `side` values are opposite. The small 04 and 27 markings on the survey and swept wings are fictional inventory numbers.
- **FPVs:** fixed cross frame with front camera and antenna, four tri-blade rotors with caps. Both covers have contrasting webbing and catches. The artist's two quads share one material sheet, with separate slate and sand islands. The hub is not the bounding-box center of its **asymmetric** blade sweep. The pivots use the round shafts. Diagonal pairs have equal axes, adjacent pairs opposite axes.

**Terminal/fallen contract:** all parts and paint are present in a neutral frame. The same mesh assembly can follow a falling body orientation, then show stopped blades and neutral controls on the ground. No runtime particle/transparent disc is needed to make a stopped aircraft appear solid. This library does not change collision, damage, targeting, or the aftermath rules.

## Player-scale review

[`camera-inspection.png`](camera-inspection.png) renders the **cooked, quantized** vertex ranges, atlas UVs and paint, with backface culling. It is a local source-library inspection, **not a native game capture**. Columns 1–2 compare two actual joint poses (the prop-less wildfire craft is turned for the second view); the third looks up at the stopped shell. The two right columns use the gameplay orthographic projection at 1080 pixels high, yaw `0.68`, elevation `0.87`, span 12 and 39, with no magnification of those crops. Lighting, background and pose sampling are inspection-only.

At span 12 the twin booms, straight survey wing and V tail, swept Zephyr, and four separate FPV arms are distinguishable. In the close pair the scout pusher turns between the two fixed booms, the Zephyr's tips stay fixed while the trailing control surfaces and prop change, and the four racer blade tips move independently of their motors and camera. From below the envelopes remain intact. At span 39 the fixed wings remain recognizable; the quad becomes a small cluster and neither its individual blades nor its paint is a reliable identification cue. Use the existing selection/ownership cues at that distance.

**Native review sequence:** in a match, select an airfield and queue Recon, Loiter and FPV. Center on the emerging aircraft, wheel in to a nearby view, and send them on a clear move past the camera. Orbit to the rear quarter of the twin-boom scout; compare the fixed wing/tail and moving pusher. Compare the four fixed motor centers with the turning blades of the FPV. Wheel back to ordinary strategic zoom and compare the three silhouettes. In an aftermath review scene, inspect a descending and settled drone from both sides: keep the whole silhouette with one set of rotors, no persistent spinning duplicates, and no floating second body. Native terrain contact and runtime pose timing are for the integrated game review.
