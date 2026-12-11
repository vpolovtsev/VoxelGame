# Rigid exterior workshop

These are playable derivatives of two credited artist models, not reconstructions of verified military subvariants. The fictional finishes follow Fieldglass' existing faction palettes. No new source model, generation service or stock texture was purchased or downloaded.

| Slot | Attributed original | Editable scene and interchangeable mesh |
| --- | --- | --- |
| Russia / Tank | [T 90 tank](https://sketchfab.com/3d-models/t-90-tank-d44b337c669145a0b9df9067fbc6349e) by Yantung77, [CC BY 4.0](ground/CC-BY-4.0.txt) | [Blender](ground/rigs/workshop/t90.blend) · [GLB](ground/rigs/workshop/t90.glb) · [source hashes](ground/rigs/workshop/t90.receipt.json) |
| NATO / Heli | [AH-64 Apache](https://sketchfab.com/3d-models/ah-64-apache-df0993ee21e74a759cd0519f6fc51cf8) by Araon, [CC BY 4.0](aviation/CC-BY-4.0.txt) | [Blender](aviation/workshop/apache.blend) · [GLB](aviation/workshop/apache.glb) · [source hashes](aviation/workshop/apache.receipt.json) |

The source-specific rights snapshots, unmodified original GLBs and preparation recipes are in [ground](ground/PROVENANCE.md) and [aviation](aviation/PROVENANCE.md). Retain creator, title, link, license and indication of changes with further derivatives. See the full credits inside each scene and in `assets/models/roster.CREDITS.txt`.

- **Tank:** retained the donor's camouflage layout, hood, independent turret, roof station, cannon, rear drums, road wheels and four travel phases per belt. The grade lifts the lower paint values without turning the black wells or insignia grey. The turret shelf carries a modeled soft roll with pinched straps, buckles and exposed end hems. Curved lids and folded grille vanes sit on the existing deck; inset pressings and axle caps turn with the wheels. Their shared radial color and tangent-normal charts are local artwork. Unlike a modeled hole, a stamped recess does not open through the wheel or its shadow.
- **Helicopter:** retained the original fuselage, normal and occlusion maps, four moving main blades, tail rotor and the preceding adaptation's tip bands. The new olive finish keeps the painted panel pattern. Separate muted panes now have raised compression seals following the actual pane borders, not the triangle diagonals. Body-mounted vent banks and step rails stay below the rotor. Glazing is intentionally opaque in the rigid game material.
- **Reference only:** the retained [XM1 museum pilot](../../meshy/pilots/abrams/receipt.json) and [photo record](../../photo-pilot/manifest.json) were consulted as an example of value separation on an exterior shell. The pilot depicts a different vehicle and has fused components. No pilot pixels, geometry, identifiers or markings were transplanted into these artists' models. The NATO Abrams slot remains the separate Goyko edition.

## Edit and publish offline

From the project root, `python -B tools/roster/blender_finish.py` recreates both editions from the retained, fitted GLBs. It uses the F:-local portable Blender 4.5.17 LTS in `.cache/dcc`; temp, profile, resources and generated map intermediates are rooted under `.cache/roster/blender-finish` or Blender's portable directory. The launcher uses Python, NumPy, Pillow and the existing roster tooling. Blender runs offline and is not a game dependency.

The `.blend` files pack their maps. Finish objects remain individually editable underneath their rigid parent. Select a finish part rather than the parent to edit its mesh or material. Non-neutral belt poses are hidden in the workshop rest view, not deleted. After hand-editing a saved scene, use `python -B tools/roster/blender_finish.py --from-blend t90` (or `apache`) **instead** of recreating it. The export joins details to their existing parent only in memory. `python -B tools/roster/cook.py` publishes the whole native roster and its credits from the verified GLBs.

The shared roster packer also checks face winding against the lighting normal **after** each part has been scaled back to game proportions. A narrow bevel can face correctly in a normalized cube but backwards on a thin rotor. Only disagreeing faces get their own crease normals; their neighbors keep the artist's smooth shading. This uses the existing vertex format and no extra draw calls.

## Reading the comparison

[Russian tank](../../../captures/relief/models/t90-comparison.png) · [NATO helicopter](../../../captures/relief/models/apache-comparison.png) · [camera, material and rig measurements](../../../captures/relief/models/measurements.json).

The pairs use the actual old and new FGR2 vertex/index/paint streams. Front and rear views and the deployment inset use a common light, rest phase, orthographic camera, texel sampling, exposure and crop within each pair. They are **not** D3D screenshots or demonstrations of runtime shadowing. Regenerate with `python -B tools/roster/workshop_review.py .cache/roster/blender-finish/prior-roster.fga` (or supply the archived pre-workshop FGR2 package by path). The inset is 20 pixels per game unit: the two vehicle classes remain legible, but individual fasteners are inspection details, not tactical indicators.

For native review, deploy a Russian unit in daylight, select its tank, press **Space**, scroll in and orbit with **Ctrl + middle drag**. Orbit to the rear quarter and above the deck, then unpause, right-click to move across a slope, and rotate the turret in an engagement. The roll should rotate with the turret, not with the fender lids; the axle caps should rotate inside the tires. In a NATO skirmish produce a helicopter and repeat the close selection/orbit, then give it a move order and zoom back to deployment scale. The canopy outline and crew steps should stay fixed while the two rotors and their shadows turn. Check the faction marking, a click on visible bodywork, and the absence of a second fixed rotating silhouette in both cases.
