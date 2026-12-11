# M1 Abrams — licensed exterior donor

**What it is:** Artem Goyko's authored model of the M1 Abrams family, published March 13, 2018. It depicts the real subject of the Western tank slot; it is **not** a museum scan, an official manufacturer/government model, a verified particular vehicle or subvariant, or a Meshy result. It has no photographic-input claim. Treat it as art for the exterior only. No network, service, or account is involved in import or display.

## Rights and origin

- **Creator:** [Artem Goyko](https://sketchfab.com/Artem.Goyko). **Work:** [M1 Abrams](https://sketchfab.com/3d-models/m1-abrams-2577a4eccbc74b2da6dba5bfd09b7511). The model and its embedded maps are offered together as one download.
- **Asset-specific rights:** [`sketchfab-model.json`](sketchfab-model.json) is the complete original platform [API record](https://api.sketchfab.com/v3/models/2577a4eccbc74b2da6dba5bfd09b7511), not the site's general terms. Retrieved 2026-12-10. Its `license` is Creative Commons Attribution; “Author must be credited. Commercial use is allowed.” The model GLB independently includes the same author, work, source and **CC BY 4.0** in `asset.extras`.
- **Redistribution and adaptation:** [CC BY 4.0 International](https://creativecommons.org/licenses/by/4.0/); [full legal text, saved locally](CC-BY-4.0.txt) from [Creative Commons](https://creativecommons.org/licenses/by/4.0/legalcode.txt). Commercial copying, modification and redistribution are permitted; preserve credit, source and license links, supplied notices and an indication of changes. No endorsement implied or additional restrictions/DRM on recipients' exercise of the licensed rights. The grant is for the artwork; it does not grant trademark rights. It is **not** CC0.
- **Distribution chain:** the GLB is the Sketchfab-generated rendition distributed by [Allen Institute for AI / Objaverse 1.0](https://objaverse.allenai.org/objaverse-1.0/), UID `2577a4eccbc74b2da6dba5bfd09b7511`. [Pinned GLB](https://huggingface.co/datasets/allenai/objaverse/resolve/d77892b9b88fbd7967754d6f022fe8fe2bec15a9/glbs/000-156/2577a4eccbc74b2da6dba5bfd09b7511.glb) · [pinned dataset license record](https://huggingface.co/datasets/allenai/objaverse/blob/d77892b9b88fbd7967754d6f022fe8fe2bec15a9/README.md) · [pinned metadata shard](https://huggingface.co/datasets/allenai/objaverse/resolve/d77892b9b88fbd7967754d6f022fe8fe2bec15a9/metadata/000-156.json.gz), where this UID is `license: by`. Objaverse's database is ODC-By 1.0; the individual object retains its creator's CC BY 4.0 license. The archived payload's author, title and UID match the live original. No viewer scraping or transient download URL is needed.

**Credit to ship with this donor, including for the inspection image:** “M1 Abrams” by Artem Goyko (https://sketchfab.com/3d-models/m1-abrams-2577a4eccbc74b2da6dba5bfd09b7511), licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). Model sourced via Objaverse 1.0. Adaptation: separated rigid exterior parts, adjusted scene axes and origins, and posed/lit for the inspection images. Add the actual production changes to the credit if applicable (e.g. optimized geometry, atlas resampling, material baking, recoloring, or omitted parts); those steps are **not** baked into `m1-abrams-rest.glb`.

## Local files

| File | Purpose | Bytes | SHA-256 |
|---|---|---:|---|
| `m1-abrams-source.glb` | Untouched, self-contained Sketchfab glTF 2.0 binary; editable UVs, mesh, six image resources. | 7,914,240 | `0de4c40c00852a3afd926fda7a32289832079c6498039ba2835a453be5f4d7b2` |
| `m1-abrams-rest.glb` | Local disjoint, rest-posed glTF 2.0 binary; artist-readable transforms and all maps embedded. | 7,697,576 | `4f3a9f754b547e89b5ad2a80b9695a789ed18257f6d7183c95d030c8c5ac9ad7` |
| `sketchfab-model.json` | Verbatim original listing record, including the per-asset license. | 4,865 | `3fd5f1afddfb53551c0df3c7a358340fbf0ca4ea1526f242871f24c3ad75a73c` |
| `CC-BY-4.0.txt` | Exact legal code. | 18,657 | `9ba9550ad48438d0836ddab3da480b3b69ffa0aac7b7878b5a0039e7ab429411` |

Rebuild from the repository root: `python -B tools/meshy/donor_abrams.py` (local Python + NumPy + Pillow, no download). The script checks the source digest, identifies connected surfaces without welding away UV seams, and assigns each triangle to **one** named mesh. It compacts vertices/indices and preserves original texture coordinates, shading normals and tangent frames while transforming to the new basis. No retopology, synthesized geometry, auto-unwrap, texture replacement, palette change, or dimensions taken from a vehicle manual.

## Import fit

The **raw** model faces −X, Y up. The derivative faces **+Z, +Y up**, X transverse, origin on the ground below the hull footprint. Values below are render-asset coordinates, not physical measures. There are 40,167 indexed triangles in the downloaded GLB (the platform listing reports 40,170). All 26 exported node meshes are disjoint. There is no skeleton, baked animation or coarse duplicate under the moving parts.

| Node | Attachment / pivot | Import choice |
|---|---|---|
| `Hull` | Root at `[0,0,0]`; 12,633 triangles | Nose, mudguards, side skirts, fixed suspension, lamps, engine-deck and rear details. No embedded tracks, wheels or turret. |
| `Turret` | Child of Hull, `[0.000190,0.156847,0.038266]`; 7,704 triangles | Independent wedge-shaped shell, roof hatches, underside seat and rear stowage basket. Y is the visual turn axis. Don't normalize the whole model's bounds to its aerial tips. |
| `Gun` | Child of Turret, **local** `[0.000575,0.043135,0.151262]`; Hull-relative `[0.000765,0.199982,0.189529]`; 1,556 triangles | Front tube and attached cradle/trim move together. X is the local art pitch axis. Use the same unit scale as Hull. |
| `AerialL`, `AerialR`, `AerialRear` | Turret children, pivot at respective visual base | Two slender tall aerials and one short rear aerial; these may be omitted at small LOD. They are not part of the turret shell bounding box. |
| `WheelL0`…`WheelL8`, `WheelR0`…`WheelR8` | Hull children at actual modeled centers; X is axle direction | Nine separate visible wheels per side, front to rear; end silhouettes differ from the seven central wheels. Fixed suspension details belong to Hull. L/R follow game −X/+X. |
| `TrackL`, `TrackR` | Independent Hull children; 1,828 triangles each | Keep the original UVs and alpha. Don't place a second generic belt over these. |

**Maps:** The complete asset has just two material sets, each with its own three embedded **1024×1024** images. On both GLBs, material `0` (`Material_001`, opaque) is all non-belt parts; material `1` (`Material_002`, double-sided BLEND) is the belts only. Both have a base-color image (sRGB), a tangent normal (linear), and one packed linear map (R=AO, G=roughness, B=metallic); glTF references the same packed map for occlusion and metallic/roughness. Non-belt image indices: 0/1/2 (base/ORM/normal). Belt images: 3/4/5 (base/ORM/normal). Original belt alpha ranges from 0 to 255. These are shared source images, not a fresh UV unwrap for each part; preserve material ID alongside UV when packing. No independent texture files need to be found or copied.

## Visual inspection

[`source-inspection.jpg`](source-inspection.jpg) is a **local render of the actual rest GLB**, not the artist's platform thumbnail and not a native game capture. It shows the full front quarter, a turret turned away from center with the chassis held still, the hull assembly alone from the rear, and an 88-pixel portrait. The seven central wheel shapes and notched belt edge, two-tone mottled paint, sloped turret sides, roof hatches and rear basket are readable in the larger portrait. In the small one, rely on the wedge, barrel, and track silhouette; the aerials and most paint wear become sub-pixel. The bare deck shows a dark painted/shaded patch under the turret, not a transparent hole. The original camouflage is not a reliable team-color cue.

**Review sequence:** In a local glTF viewer, open `m1-abrams-rest.glb`, orbit from front quarter to rear, rotate only the `Turret` node around Y, then hide the Turret subtree: the basket, tube and aerials should follow the turret; wheels, belts and rear grilles should remain. To review an eventual game integration, inspect a stationary Western tank at portrait and normal RTS zoom, turn it while the hull stays still, then drive past the camera to compare rolling vs fixed pieces. No runtime verification or release decision is claimed here.
