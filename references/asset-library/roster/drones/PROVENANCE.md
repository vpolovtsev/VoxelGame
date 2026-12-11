# Drone exterior library

Five small, self-contained rigid GLBs cover twelve playable slots. These are licensed visual counterparts, not documentary renderings of a faction's equipment. There are no payloads, tactical data, real-world attachment recipes, or generated assets. Original downloads and evidence belong to the source library, not the player build.

| Faction | Recon | Loiter | FPV |
|---|---|---|---|
| NATO | `scout-twinboom`: IAI-inspired UAV art; class proxy | `loiter-delta`: Zephyr sport flying wing, **not** Switchblade 600 | `fpv-violet`: civilian racing quad, violet livery |
| China | `scout-vtail`: civilian wildfire-survey aircraft; class proxy | Same Zephyr, **not** CH-901 | `fpv-ember`: second authored racing quad, ember livery |
| Russia | Same wildfire-survey exterior as China | Same Zephyr, **not** Lancet-3 | Same violet racer as NATO |
| Iran | Same twin-boom exterior as NATO | Same Zephyr, **not** Meraj-521 | Same ember racer as China |

The racer liveries are the two separate aircraft as composed by the same artist, not four product or nationality claims. The Zephyr is shared deliberately. Its swept planform, rear propeller and contrasting top paint distinguish it from either straight-wing scout even when the actor is very small. Paint is the donor's, not an allegiance marker.

## Rights and editable sources

[`sources.json`](sources.json) contains author/title, publication, license, distribution URL, local original, original digest and modifications for each import. [`SHA256SUMS`](SHA256SUMS) covers both original art and rights records, license copies, interchange and manifests. `originals/` retains the actual art and original listing responses, not reference pictures standing in for assets.

- **[UAV Low Poly](https://sketchfab.com/3d-models/uav-low-poly-5ab5afa6881646c082aa0171353316e8)** — Shivansh Singh, credited in the original as DoobiDooba; **CC BY 4.0**. The publisher describes an IAI-inspired design, not an exact variant. The embedded paint, normal and material maps are part of the same downloadable work. No external bitmaps or animation clips are linked.
- **[Automated Wildfire Detecting Drone Model](https://sketchfab.com/3d-models/automated-wildfire-detecting-drone-model-0de76ed4ae1b4bc7a2e34cc9309c5c64)** — amadaraju; **CC BY 4.0**. The author identifies it as their model of the *external plane structure*. One constant original vertex color, no image resources or animation. The artist shows no exposed propeller: the game rig must not conjure one.
- **[Unlit racing Drones](https://sketchfab.com/3d-models/unlit-racing-drones-8dad3a7b70e14b8eac8db34e96006029)** — Pedro B. Goulart (Pebegou); **CC BY 4.0**. Published as “a free pair of FPV racing drones for your games.” Its small aligned paint, weave and light maps are embedded; no borrowed game assets or animation source identified. The opaque adaptation uses the original body/arm paint, omits the separate translucent lens cover, and does not use emission. The camera housing remains visible.
- **[Zephyr Delta Wing, version 3](https://app.gazebosim.org/OpenRobotics/fuel/models/Zephyr%20Delta%20Wing)** — Cole Biesemeyer and Nate Koenig (in `originals/zephyr/model.config`), published by Open Robotics; **CC0 1.0 Universal**. The actual Fuel object reports its individual license in `originals/zephyr/listing.json`. Both `wing.dae` and its `wing.png` are the versioned art files **from that same Fuel model**, not from a simulator-code repository with a different license. Only the exterior artwork and its rest transforms are used.

The three Sketchfab originals come through [Allen Institute for AI's Objaverse 1.0](https://objaverse.allenai.org/objaverse-1.0/), dataset revision `d77892b9b88fbd7967754d6f022fe8fe2bec15a9`. The dataset's [database license](https://huggingface.co/datasets/allenai/objaverse/blob/d77892b9b88fbd7967754d6f022fe8fe2bec15a9/README.md) is distinct from the individual art licenses. Each `listing.json` is the model-specific response from `https://api.sketchfab.com/v3/models/<uid>`; the retained original GLB's `asset.extras` independently names the title, identity, source URL and CC BY 4.0. No viewer extraction, purchase or login is part of the workflow. License texts: [CC BY 4.0](CC-BY-4.0.txt) and [CC0](CC0-1.0.txt). CC BY permits commercial adaptation and redistribution with attribution, retained notices, links and an indication of changes; retain this information in player credits. No endorsement, trademark permission, or service affiliation is implied.

## Offline conversion and motion

From the repository root:

```console
python -B tools/roster/drones_prepare.py
python -B tools/roster/cook.py --doctor drones
python -B tools/roster/drones_inspect.py
```

The fit uses the vendored meshoptimizer through Node, and Python with NumPy and Pillow. Geometry is **+Y up, +Z forward**, with flat identity mesh nodes in common world-rest coordinates. `rigs.json` gives exact node names, part ownership, and rest-space pivots/axes. The close silhouette is sized using a single uniform scale per airframe, not separate bounding boxes stretched onto individual parts. No source transforms or unit metadata are needed at runtime.

- **Twin-boom scout:** fuselage, wings, booms and tail stay fixed together; the original rear propeller and hub are a disjoint mesh spinning about Z. Grey paint, black bands, and underlying normals retained. View from behind to see the pusher between the tail booms.
- **Wildfire scout:** straight high wing, long narrow tail, V empennage. This one is intentionally a rigid glider shell. Its attitude can still follow the flight presentation; there is no baked loop or pseudo-prop in the body.
- **Zephyr:** original wing, two elevons and pusher are four disjoint meshes. The winglet silhouettes and orange/silver chevrons survive normal camera distances. The two `control` axes along the artist's swept hinge lines both point toward +X; their opposite `side` values give differential roll. Pusher is about Z. The conversion uses polygon corner attributes rather than merging UV seams, wraps the repeated UV island back onto the same paint, and discards the author's non-renderable helper splines.
- **FPVs:** fixed cross frame with front camera and antenna, four tri-blade rotors with their caps. The hub is not the bounding-box center of its **asymmetric** blade sweep: the four pivots are centered on the round motor shafts. Stripped the artist's staging transforms separately, not by tilting both aircraft together. Diagonal pairs have equal axes, adjacent pairs opposite axes. Use the supplied ±Y axis once, not a second sign multiplier. The body has no second layer of static blades or transparency billboards.

**Terminal/fallen contract:** all parts and paint are present in a neutral frame. The same mesh assembly can follow a falling body orientation, then show stopped blades and neutral controls on the ground. No runtime particle/transparent disc is needed to make a stopped aircraft appear solid. This library does not change collision, damage, targeting, or the aftermath rules.

## Player-scale review

[`camera-inspection.png`](camera-inspection.png) renders the **cooked, quantized** vertex ranges, atlas UVs and paint, with backface culling. It is a local source-library inspection, **not a native game capture**. Columns 1–2 compare two actual joint poses (the prop-less wildfire craft is turned for the second view); the third looks up at the stopped shell. The two right columns use the gameplay orthographic projection at 1080 pixels high, yaw `0.68`, elevation `0.87`, span 12 and 39, with no magnification of those crops. Lighting, background and pose sampling are inspection-only.

At span 12 the twin booms, straight survey wing and V tail, swept Zephyr, and four separate FPV arms are distinguishable. In the close pair the scout pusher turns between the two fixed booms, the Zephyr's tips stay fixed while the trailing control surfaces and prop change, and the four racer blade tips move independently of their motors and camera. From below the envelopes remain intact. At span 39 the fixed wings remain recognizable; the quad becomes a small cluster and neither its individual blades nor its paint is a reliable identification cue. Use the existing selection/ownership cues at that distance.

**Native review sequence:** in a match, select an airfield and queue Recon, Loiter and FPV. Center on the emerging aircraft, wheel in to a nearby view, and send them on a clear move past the camera. Orbit to the rear quarter of the twin-boom scout; compare the fixed wing/tail and moving pusher. Compare the four fixed motor centers with the turning blades of the FPV. Wheel back to ordinary strategic zoom and compare the three silhouettes. In an aftermath review scene, inspect a descending and settled drone from both sides: keep the whole silhouette with one set of rotors, no persistent spinning duplicates, and no floating second body. Native terrain contact and runtime pose timing are for the integrated game review.
