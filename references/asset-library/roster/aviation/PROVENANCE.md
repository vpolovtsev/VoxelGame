# Fieldglass aircraft exteriors

Eight artist models cover the eight flying roster slots. Seven are **CC BY 4.0** and the China Plane is **CC0 1.0**. These are game depictions, not manufacturer models, operational references or claims that a particular airframe served with the game's faction.

| Game slot | Actual artwork / artist | Distinguishing feature in play |
|---|---|---|
| NATO F-16 | [F-16 Fighter Jet](https://sketchfab.com/3d-models/f-16-fighter-jet-d84491f443384ee488593cc6f0f0839e), iedalton | Single fin, amber canopy; separately hinged flaps and tailplanes. |
| China J-10 | [Chengdu J-10 — 65357](https://sketchfab.com/3d-models/chengdu-j-10-65357-6060d4d53f2c4e80abdf4059b912db3a), mgg8 · [Aviation Gazetteer](https://airmuseums.co.uk/hangar/chengdu-j-10) | J-10 family artwork with separate moving foreplanes, dark-framed glass, slate tips and a fictional pearl-grey finish. **Not a verified subvariant, serial or livery.** |
| Russia Flanker | [Sukhoi Su-27 Flanker](https://sketchfab.com/3d-models/sukhoi-su-27-flanker-1ad34bf074b041ddb7416d011abc5aed), Abang Asyraaf (Astral in the GLB) | Twin nacelles, twin fins, long nose and blue-grey adaptation of the author's camouflage. Only the central, unbanked airframe from the artist's formation is used. |
| Iran F-4 | [Low-Poly F-4 Phantom FGR.2](https://sketchfab.com/3d-models/low-poly-f-4-phantom-fgr2-free-download-2d5150495ca2470f81a4d7b0256d276c), Harri Jones | **British FGR.2 family donor, not an Iranian F-4E.** Downturned stabilators, bent wingtips and a fictional sand-and-olive finish. |
| NATO AH-64 | [AH-64 Apache](https://sketchfab.com/3d-models/ah-64-apache-df0993ee21e74a759cd0519f6fc51cf8), Araon | Compact olive body, wheels and four-bladed main rotor. |
| China Z-10 | [Tiger Helicopter Low Poly](https://sketchfab.com/3d-models/tiger-helicopter-low-poly-55890e9ec4cd4c6d82ea0ef9b4a50d11), Dreyx | **Class proxy, not a Changhe Z-10**: a narrow tandem cabin, four main blades and the artist's hand-painted camouflage. |
| Russia Mi-24 | [Mi-24 Hind](https://sketchfab.com/3d-models/mi-24-hind-004d68143e1a4df88e136dbc0a05f181), Duane's Mind | Broad cabin, pale mottled finish and five main blades. The authored animated download is retained; no original clip is used by the game. |
| Iran AH-1 | [Bell AH1 Cobra](https://sketchfab.com/3d-models/bell-ah1-cobra-ee0cee657d8b4ba8a9cd32e48159f367), Shreyash | Narrow skid-equipped Cobra; **the artist's four-blade rendition, not a two-blade Iranian AH-1J**. |

The China Plane is adapted from a publication titled for the same family, not from another game's assets. Its artist describes it as a procedural Blender model **created with AI assistance**. No generation service is part of the Fieldglass workflow. The China helicopter remains a class substitute.

## Rights and source chain

- [`sources.json`](sources.json) is the distribution credit data: title, artist, work URL, license URL, changes, download URL and original digest. [`rigs.json`](rigs.json) ties each depiction and faction to one of these records. Keep the credits, including the changes, with distributions of the adapted models and their review imagery.
- `originals/NAME.json` retains the individual public Sketchfab API listing and license grant. `originals/NAME.glb` is the artist's unmodified glTF distribution, not a screenshot-derived reconstruction. The seven CC BY listings were retrieved 2026-12-10; their GLB `asset.extras` also record the work, uploader, source and license.
- For the **CC0** model, [mgg8's listing](originals/chengdu.json) links directly to the Aviation Gazetteer plate. Its public [download .glb](https://airmuseums.co.uk/models/aircraft/chengdu-j-10.glb) supplied [the retained file](originals/chengdu.glb) on 2026-12-11. The publication, title, linked plate and triangle count agree; the compressed gallery GLB has no embedded license or author. The CC0 grant and AI disclosure come from the listing, not the file header. See the [CC0 1.0 text](CC0-1.0.txt) and [summary](https://creativecommons.org/publicdomain/zero/1.0/). Check the original digest before using a later gallery download; the URL is not versioned.
- The publication licenses cover the individual downloadable artworks, including their bundled materials. No external photographs, logos, animation clips or third-party texture packs were added. The Falcon donor contains no image textures.
- Distribution of the seven CC BY GLBs: [Allen Institute for AI, Objaverse 1.0](https://objaverse.allenai.org/objaverse-1.0/), Hugging Face revision `d77892b9b88fbd7967754d6f022fe8fe2bec15a9`. `retrieval` in each credit is the exact URL. The database is [ODC-By 1.0](https://opendatacommons.org/licenses/by/1-0/); it does not replace the artist's license. To restore a missing original, download that single URL and compare its full SHA-256 with `original_sha256` before preparing the art. No preview scraping, API credentials or download protection bypass was used.
- [CC BY 4.0 legal code](CC-BY-4.0.txt) · [license summary](https://creativecommons.org/licenses/by/4.0/). Commercial redistribution and adaptations are allowed with attribution, notices, a license link and an indication of changes. No manufacturer/artist endorsement, trademark license, additional restrictions, or waiver of attribution is implied. No FlightGear/GPL art or code is included.

## Rebuild offline

From the repository root, with Python, NumPy, SciPy, Pillow, OpenCV and the standalone gltfpack 1.3 executable on the same drive. `--gltfpack` takes the path to that executable. No player dependencies change:

```text
python -B tools/roster/aviation.py --gltfpack F:/tools/gltfpack.exe
python -B tools/roster/cook.py --doctor aviation
python -B tools/roster/aviation_review.py
python -B tools/roster/aviation_review.py --camera
```

The first command uses the [gltfpack 1.3](https://github.com/zeux/meshoptimizer/releases/tag/v1.3) CLI only on the two dense Objaverse assemblies, with named nodes retained, no quantization or runtime compression. Model positions, original UVs where present, normals and pivots come from the retained geometry. The Hind's slightly wrapped paint edge is preserved with a one-row wrap border and matching UV transform. Diffuse/specular and translucent glazing are adapted to opaque game materials. The fitted GLBs use **+Y up, +Z forward** neutral coordinates. Uniform scaling preserves proportions; none of the lengths is an equipment measurement. The only new blade triangles subdivide existing surfaces at a painted tip boundary; they are neither overlays nor rotor disks.

`noseCue` and `wingCue` are visual attachment coordinates on the cooked stationary exterior, not equipment mount data. [`SHA256SUMS`](SHA256SUMS) fingerprints the original API records, unmodified GLBs, fitted GLBs, charts, manifests and licenses. Only the downstream binary art pack and attribution belong in the player; these recipes, originals and inspection images are not runtime dependencies.

### China Plane: edit the game cut

[`finish-charts/chengdu.glb`](finish-charts/chengdu.glb) is the editable, trimmed scene, before the fictional finish. `Body` retains the artist's painted outer shell, opaque glazing, frame and trim. `CanardL` and `CanardR` each contain both faces of one moving patch, removed from the fixed body. Their paired animation pivots come from the inboard edges; no source animations are imported. Static display accessories, interior and lettering are omitted. The artist’s three paint projections are reduced together, closing quantization splits without joining unrelated UVs. The same rig and game-space footprint are used for both stages.

To repaint, change the `chengdu` strokes in `tools/roster/aviation_skin.py` and run:

```text
python -B tools/roster/aviation.py --only chengdu
python -B tools/roster/aviation_skin_review.py references/asset-library/roster/aviation/finish-charts references/asset-library/roster/aviation references/asset-library/roster/aviation/finish-review --only chengdu
python -B tools/roster/aviation_review.py
python -B tools/roster/cook.py
```

Only to **re-cut** the original, use `python -B tools/roster/aviation_chengdu.py PATH/meshopt_decoder.mjs` before those commands. Use the unmodified `package/meshopt_decoder.mjs` from [meshoptimizer 1.3.0](https://registry.npmjs.org/meshoptimizer/-/meshoptimizer-1.3.0.tgz) (MIT; the script checks its SHA-256), local Node, Pillow with WebP, NumPy and SciPy. The simplifier is the repository’s vendored meshoptimizer. Neither the decoder nor the compressed scene is read by the game. If editing geometry, regenerate `finish-charts/chengdu.npz` from the changed cut with the chart commands below before repainting.

### Painted-skin sources

The Falcon uses overlapping or collapsed constant-color UVs. The Phantom similarly reuses several UV regions; the China Plane mixes projected images with palette strips. The four `finish-charts/*.npz` files contain only a mesh digest, original vertex references, face indices and fresh paint coordinates. They neither generate geometry nor change an animation pivot. The offline baker samples the previous PBR and the artist's maps with their original UVs **before** adding local pigment, panel joins, canopy gaskets and roughness; source tangent normals are converted into the new chart basis. The fitted source coordinates remain in `TEXCOORD_1`. The Flanker, Hind, Apache and Cobra do not receive this paint pass.

Paint strokes and palette choices are editable in `tools/roster/aviation_skin.py`. `aviation.py` consumes the retained charts without requiring an unwrap installation. For a comparison or a repaint, keep the earlier fitted stage in a temporary F-local folder:

```text
python -B tools/roster/aviation.py --only falcon chengdu phantom tiger --before-dir .cache/roster/aviation-before
python -B tools/roster/aviation_skin_review.py .cache/roster/aviation-before references/asset-library/roster/aviation references/asset-library/roster/aviation/finish-review
```

To recreate an existing parameterization, use `aviation_skin.py NAME <before.glb> <mesh.npz> --chart-input`, followed by `aviation_charts.py <mesh.npz> <chart.npz>` with the open-source Python `xatlas` 0.0.11 binding. The original chart tool used Python 3.12 and NumPy 2.3.5. Curated stroke geometry uses only artistic local coordinates, not drawings or measurements of equipment.

## Review

[`camera-plane.jpg`](camera-plane.jpg) and [`camera-heli.jpg`](camera-heli.jpg) show the **final fitted editions** from an aviation-only in-memory cook, including the olive workshop helicopter. The second column omits moving parts for a close look at the cabin. The third poses the original moving surfaces independently; the last is at the 1080p/span 14 footprint. These are local paint and geometry renders, not game captures or previews of native reflections.

[`air_finish.py`](../../../../tools/roster/air_finish.py) paints the eight editions after texture fitting. Seat and visor silhouettes are painted behind the reflections on opaque glass, not new characters or interior models. The amber insert has a rounded crown on its original islands. The blue twin-fin miniature uses separate top, bottom and profile projections for its previously overlapping paint, sampled from the original pattern. Molded window trim, boarding rails and wheel edging remain part of the stationary cabin. The moving paint belongs to the original moving surfaces. The fitted editions use the same joints and texture pages as the intermediates.

[`source-review.jpg`](source-review.jpg) and [`source-motion.webp`](source-motion.webp) show **local renders of the fitted GLBs**, not the artist's thumbnails or in-game screenshots. The still compares the complete and fixed-only airframe; one can see the empty rotor shafts, the absence of stationary blade silhouettes and the separate jet control surfaces. The right columns use a 720-pixel-high orthographic viewport at spans 13.7 and 39 and the app's default yaw/elevation. The animation stages a bank and independent controls or a slowed rotation about both rotor hubs. These are geometry and paint checks; they do not test the game's lighting, terrain, temporal filtering, simulation or performance.

Four matched near-view comparisons show the same triangles before and after finishing: [Falcon](finish-review/falcon.jpg), [Chengdu J-10](finish-review/chengdu.jpg), [Phantom](finish-review/phantom.jpg) and [Tiger](finish-review/tiger.jpg). Each names the artist and license. These compare **paint**, not the former China slot proxy to the replacement. At 720p/span 6 the Falcon's previously uninterrupted grey wing has a restrained skin break and its solid amber patch now reads as glazing. The J-10’s dark canopy separates from the pale skin and the clipped wing tips pick up the slate-and-straw accent on the fin. The Phantom has a blended earth-tone field instead of large single-color panels. The Tiger retains Dreyx's painted markings; its side doors and tandem panes separate at the near view without drawing a frame across the rotor. The 720p/span 36 inset still relies on silhouette, not individual fasteners.

In the near column the four fighter planforms differ without team colors: single clipped wing and fin, canard delta, broad twin-tail planform, and the Phantom's bent outer wings. The Hind's body and five blades remain distinct from the narrow four-bladed tandem aircraft. At the map footprint, trust silhouette and speed of the blade-tip markings rather than individual tail blades or panel detail. In a native battle, select a flying unit, press Space to focus, wheel in from default span and order a turn. Pan around once with Q/E, then zoom back out. Check that the cabin and gear bank as a unit, the rotor hubs stay fixed to that cabin, and no second blade cross or horizontal tailplane is left behind as its moving counterpart turns.
