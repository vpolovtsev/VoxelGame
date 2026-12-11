# Fieldglass aircraft exteriors

Eight different authored models cover the eight flying roster slots. All are **CC BY 4.0**; none was generated for the game. The aircraft are visual depictions, not manufacturer models, operational references or claims that a particular airframe served with the game's faction.

| Game slot | Actual artwork / artist | Distinguishing feature in play |
|---|---|---|
| NATO F-16 | [F-16 Fighter Jet](https://sketchfab.com/3d-models/f-16-fighter-jet-d84491f443384ee488593cc6f0f0839e), iedalton | Single fin, amber canopy; separately hinged flaps and tailplanes. |
| China J-10 | [JAS 39 Gripen](https://sketchfab.com/3d-models/jas-39-gripen-d0bd590a518643fd9780ac067737b7ab), Emanuelb | **Class proxy, not a Chengdu J-10**: single engine, forward canards and delta wing. The formerly untextured exterior has a fictional slate finish. |
| Russia Flanker | [Sukhoi Su-27 Flanker](https://sketchfab.com/3d-models/sukhoi-su-27-flanker-1ad34bf074b041ddb7416d011abc5aed), Abang Asyraaf (Astral in the GLB) | Twin nacelles, twin fins, long nose and blue-grey adaptation of the author's camouflage. Only the central, unbanked airframe from the artist's formation is used. |
| Iran F-4 | [Low-Poly F-4 Phantom FGR.2](https://sketchfab.com/3d-models/low-poly-f-4-phantom-fgr2-free-download-2d5150495ca2470f81a4d7b0256d276c), Harri Jones | **British FGR.2 family donor, not an Iranian F-4E.** Downturned stabilators, bent wingtips and a fictional sand-and-olive finish. |
| NATO AH-64 | [AH-64 Apache](https://sketchfab.com/3d-models/ah-64-apache-df0993ee21e74a759cd0519f6fc51cf8), Araon | Compact olive body, wheels and four-bladed main rotor. |
| China Z-10 | [Tiger Helicopter Low Poly](https://sketchfab.com/3d-models/tiger-helicopter-low-poly-55890e9ec4cd4c6d82ea0ef9b4a50d11), Dreyx | **Class proxy, not a Changhe Z-10**: a narrow tandem cabin, four main blades and the artist's hand-painted camouflage. |
| Russia Mi-24 | [Mi-24 Hind](https://sketchfab.com/3d-models/mi-24-hind-004d68143e1a4df88e136dbc0a05f181), Duane's Mind | Broad cabin, pale mottled finish and five main blades. The authored animated download is retained; no original clip is used by the game. |
| Iran AH-1 | [Bell AH1 Cobra](https://sketchfab.com/3d-models/bell-ah1-cobra-ee0cee657d8b4ba8a9cd32e48159f367), Shreyash | Narrow skid-equipped Cobra; **the artist's four-blade rendition, not a two-blade Iranian AH-1J**. |

The Chinese slots are intentionally labeled by their actual donors. Exact-subject candidates in the sources reviewed included explicit game/simulator extractions, AI-assisted work and listings without an accessible, verifiable reusable original. No such mesh or texture is used here.

## Rights and source chain

- [`sources.json`](sources.json) is the distribution credit data: title, artist, artist's specific work URL, CC license URL, changes, exact pinned download and original digest. [`rigs.json`](rigs.json) ties each depicted form and faction to one of these records. Keep the credits, including the changes, with distributions of the adapted models and their review imagery.
- For **each** donor, `originals/NAME.json` is its individual public Sketchfab API record, including the uploader and the `license` grant (Creative Commons Attribution, commercial use allowed). `originals/NAME.glb` is the original self-contained glTF rendition, **not** a screenshot-derived reconstruction. Its embedded `asset.extras` identifies the work, uploader, source and CC BY 4.0 independently. Records retrieved 2026-12-10.
- The individual publication licenses cover the downloadable artworks, including their bundled materials. No external photographs, maps, logos, animation clips or third-party texture packs were added. The package/embedded credits contain no separate restrictive texture or animation notice. For example, Dreyx describes hand painting the Tiger in Blender; Duane's Mind describes modeling the Hind in Maya and texturing it in ZBrush; Shreyash identifies 3ds Max and Substance Painter for the Cobra; Abang Asyraaf describes modeling and texturing the Flanker. The F-16 and Gripen donors contain no image textures.
- Public distribution of the original GLBs: [Allen Institute for AI, Objaverse 1.0](https://objaverse.allenai.org/objaverse-1.0/), Hugging Face revision `d77892b9b88fbd7967754d6f022fe8fe2bec15a9`. `retrieval` in each credit is the exact pinned URL. The database is [ODC-By 1.0](https://opendatacommons.org/licenses/by/1-0/); it does not replace the artist's license. To restore a missing original, download that single URL and compare its full SHA-256 with `original_sha256` before preparing the art. No preview scraping, API credentials or download protection bypass was used.
- [CC BY 4.0 legal code](CC-BY-4.0.txt) · [license summary](https://creativecommons.org/licenses/by/4.0/). Commercial redistribution and adaptations are allowed with attribution, notices, a license link and an indication of changes. No manufacturer/artist endorsement, trademark license, additional restrictions, or waiver of attribution is implied. No FlightGear/GPL art or code is included.

## Rebuild offline

From the repository root, with Python, NumPy, SciPy, Pillow, OpenCV and the standalone gltfpack 1.3 executable on the same drive. `--gltfpack` takes the path to that executable. No player dependencies change:

```text
python -B tools/roster/aviation.py --gltfpack F:/tools/gltfpack.exe
python -B tools/roster/cook.py --doctor aviation
python -B tools/roster/aviation_review.py
```

The first command uses the [gltfpack 1.3](https://github.com/zeux/meshoptimizer/releases/tag/v1.3) CLI only on the two dense assemblies, with named nodes retained, no quantization or runtime compression. All model positions, original UVs where present, normals and pivots come from the retained geometry. The Gripen's untextured out-of-range UVs are clamped; the Hind's slightly wrapped paint edge is preserved with a one-row wrap border and matching UV transform. Diffuse/specular and translucent glazing are adapted to opaque game materials. The developer-side fixed GLBs have about 3.2k–11.8k triangles each, in **+Y up, +Z forward** neutral coordinates. Uniform scaling preserves proportions; none of the lengths is an equipment measurement. The only new blade triangles subdivide existing surfaces at a painted tip boundary; they are neither overlays nor rotor disks.

`noseCue` and `wingCue` are visual attachment coordinates on the cooked stationary exterior, not equipment mount data. [`SHA256SUMS`](SHA256SUMS) fingerprints the original API records, unmodified GLBs, fitted GLBs, manifests and license. Only the downstream binary art pack and attribution belong in the player; these recipes, originals and inspection images are not runtime dependencies.

### Painted-skin sources

The Falcon and Gripen use many overlapping or collapsed constant-color UVs. The Phantom similarly reuses several UV regions. The four `finish-charts/*.npz` files contain only a mesh digest, original vertex references, face indices and fresh paint coordinates. They neither generate geometry nor change an animation pivot. The offline baker samples the previous PBR and the artist's maps with their original UVs **before** adding local pigment, panel joins, canopy gaskets and roughness; source tangent normals are converted into the new chart basis. The fitted source coordinates remain in `TEXCOORD_1`. The Flanker, Hind, Apache and Cobra do not receive this paint pass.

Paint strokes and palette choices are editable in `tools/roster/aviation_skin.py`. `aviation.py` consumes the retained charts without requiring an unwrap installation. For a comparison or a repaint, keep the earlier fitted stage in a temporary F-local folder:

```text
python -B tools/roster/aviation.py --only falcon gripen phantom tiger --before-dir .cache/roster/aviation-before
python -B tools/roster/aviation_skin_review.py .cache/roster/aviation-before references/asset-library/roster/aviation references/asset-library/roster/aviation/finish-review
```

To recreate an existing parameterization, use `aviation_skin.py NAME <before.glb> <mesh.npz> --chart-input`, followed by `aviation_charts.py <mesh.npz> <chart.npz>` with the open-source Python `xatlas` 0.0.11 binding. The original chart tool used Python 3.12 and NumPy 2.3.5. Curated stroke geometry uses only artistic local coordinates, not drawings or measurements of equipment.

## Review

[`source-review.jpg`](source-review.jpg) and [`source-motion.webp`](source-motion.webp) show **local renders of the fitted GLBs**, not the artist's thumbnails or in-game screenshots. The still compares the complete and fixed-only airframe; one can see the empty rotor shafts, the absence of stationary blade silhouettes and the separate jet control surfaces. The right columns use a 720-pixel-high orthographic viewport at spans 13.7 and 39 and the app's default yaw/elevation. The animation stages a bank and independent controls or a slowed rotation about both rotor hubs. These are geometry and paint checks; they do not test the game's lighting, terrain, temporal filtering, simulation or performance.

Four matched near-view comparisons show the exact same triangles before and after finishing: [Falcon](finish-review/falcon.jpg), [Gripen](finish-review/gripen.jpg), [Phantom](finish-review/phantom.jpg) and [Tiger](finish-review/tiger.jpg). Each names the artist and license. At 720p/span 6 the Falcon's previously uninterrupted grey wing has a restrained skin break and its solid amber patch now reads as glazing; the Gripen's canopy edge separates from its pale fuselage and the delta's plate lines follow the swept edge. The Phantom has a blended earth-tone field instead of large single-color panels. The Tiger retains Dreyx's painted markings; its side doors and tandem panes separate at the near view without drawing a frame across the rotor. The 720p/span 36 inset still relies on silhouette, not individual fasteners.

In the near column the four fighter planforms differ without team colors: single clipped wing and fin, canard delta, broad twin-tail planform, and the Phantom's bent outer wings. The Hind's body and five blades remain distinct from the narrow four-bladed tandem aircraft. At the map footprint, trust silhouette and speed of the blade-tip markings rather than individual tail blades or panel detail. In a native battle, select a flying unit, press Space to focus, wheel in from default span and order a turn. Pan around once with Q/E, then zoom back out. Check that the cabin and gear bank as a unit, the rotor hubs stay fixed to that cabin, and no second blade cross or horizontal tailplane is left behind as its moving counterpart turns.
