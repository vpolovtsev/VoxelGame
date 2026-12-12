# FIELDGLASS

A native Windows skirmish RTS with deformable ground and destructible buildings. Command one force alongside or against computer commanders; choose teams from 1v1 through 5v5, or a 2-, 4-, 6-, 8- or 10-way free-for-all. No server or account is required.

## Launch

On **64-bit Windows 10 or 11**, install the Visual Studio **Desktop development with C++** tools (MSVC x64 and a Windows SDK that includes the x64 shader compiler `fxc.exe`). The build also needs **CMake 3.22 or newer** and **Ninja** on the build prompt’s `PATH`; the Visual Studio CMake tools can supply both.

From the cloned folder, double-click **Play.cmd** to build and launch. Use **Build.cmd** to rebuild after editing. If the tools are not found, run `Build.cmd` from an x64 Visual Studio developer prompt in the project root. The build uses the included assets and downloads nothing. Intermediates and temporary build files stay under `build\`; to run the built game directly, keep `build\bin\Fieldglass.exe` beside its `assets` folder.

For a quick simulation or asset check, run **`Build.cmd check`**. This reuses the same C++ objects and skips the world shader build. A second argument filters names, for example `Build.cmd check gait-study`. Use the normal **`Build.cmd`** before playing, capturing or running graphics checks. It rebuilds changed shaders at full quality.

Native checks and shaders compile concurrently on a normal build. A full terrain shader rebuild can take several minutes even on a fast machine: the two optimized FXC jobs each use one CPU core. `Build.cmd check` runs up to eight cases at once; set `CTEST_PARALLEL_LEVEL` to a value from 1 to 8 to limit concurrency.

**Version control:** Make a Git commit for each verified change and push it to the [project repository](https://github.com/vpolovtsev/VoxelGame). Keep the implementation, required offline assets, credits and relevant checks together; do not commit local builds, tool caches or raw capture folders.

## Preview

![Fieldglass game window: the command house is selected in Alderbrook Parish, with the field chart and construction orders visible.](preview/headquarters.png)

- **Native play:** [4K battle](preview/native-4k.jpg) and [graphics options](preview/graphics.jpg). Press **F5** in the briefing, in play or while paused.
- **Command display:** [Briefing, battle and compact HUD](preview/field-display.jpg). The heading tape follows the camera, not a selected vehicle. The field chart stays north-up while its view marker turns.
- **Architecture and characters:** [Before and after](preview/atelier.jpg) compares the same streets, construction site and moving squad. [Inspect the roster](preview/roster-detail.jpg) for close views of all four uniforms, cabin glass, bodywork and aircraft finishes. Some vehicles share an artist’s donor body rather than matching an exact real-world variant.
- **Model detail:** [Same-camera crops at native resolution](preview/model-pairs.jpg) show how cloth, packs, painted panels and glazing catch the light. The previous build is on the left.
- **Terrain:** [Matched field and verge views](preview/terrain-pairs.jpg) show the transition from grass to worked earth, graded tracks and stone. The [photographic palette](references/field-realism/terrain-plates.jpg) shows the seven wide-area scans behind the fine grass, gravel, asphalt and field surfaces. [Sources and licenses](assets/materials/CREDITS.txt).
- **In play:** [Squad on the street (MP4)](preview/squad-on-the-street.mp4) follows a selected squad after a Move order in a fresh 1v1. The player camera orbits as the formation walks.
- **Animation study:** [Six-second gait comparison (split-screen MP4)](preview/gait-side-by-side.mp4) shows the same order and tracking camera on a controlled street, previous build on the left and current build on the right. Both recordings use the default 0.5× match speed.
- **Street detail:** [Native 4K city frontage](preview/printworks-4k.jpg) shows an installed advertisement inside allied vision. Saturday Market, North Quay Ferry, Mill Lane Cycle Service and the Ochre Cup are [original designs](references/printshop/CREDITS.md), printed on destructible stock rather than overlaid on the camera.
- **Wet surfaces:** [A wet street at native 4K](preview/wet-street-4k.jpg), from the controlled neighborhood after 18 seconds of rain. Compare the pooled road, rough shoulder and shelter glazing against the [real thaw-road reference](references/field-realism/optics/SOURCES.md).
- **Vehicles in motion:** [Tank and helicopter, eight seconds at the default half speed](preview/running-gear.mp4). A controlled yard makes the two successive Move orders, turn and stop visible; the final frames of each shot are paused.

## Play

Choose a region, seed, force, match size, weather and deployment light at the briefing, then deploy. Team and free-for-all fields use **800, 920, 1,040, 1,160 and 1,280 units per side**, respectively, for two through ten players. That is five times the former distance across and 25 times the playable area. Units, streets, buildings and capture circles have not been scaled up. Hold territory for streaming income. Train reinforcements, construct production sites and fieldworks, and eliminate hostile headquarters.

Scroll all the way out for a centered overview of the playable field. It stays fitted while you rotate or resize the window. Click the field chart to jump to a district, or drag across it to pan. **H** restores the headquarters view and tactical zoom. The briefing previews the starting yard and includes display settings. Changing faction, weather or deployment time does not rebuild the terrain.

| Input | Action |
|---|---|
| Left click / drag | Select a unit or building / box-select troops |
| Shift + select; double-click a unit | Add to selection; select visible units of its class |
| Right click | Move, attack a visible hostile, or set a selected producer’s rally point |
| A / F, then click; X | Attack-move / fire at ground; stop |
| R during placement | Rotate the blueprint; Shift + place repeats construction |
| Arrow keys / middle drag; Q / E; Ctrl + middle drag; wheel | Pan; rotate; orbit and tilt around the camera target; zoom |
| Page Up / Page Down; F3 | Tilt between aerial and low oblique views; hide/show the battle HUD |
| F5 | Open or close Graphics. Opening it during play holds the match. |
| F4; F6; F11 | Cycle world sampling; toggle VSync; toggle borderless fullscreen. |
| T / B, then click | Dig a trench / construct a bunker. Either can hold a sector after construction. |
| L | Center on the spaceport and open its operations desk. |
| Ctrl + 1–9 / 1–9 | Store / recall a control group |
| Space; H | Tap to frame the selection, hold to follow a moving group; select and center headquarters |
| Esc; P; F1; F2 | Cancel targeting or pause; pause/resume; open the field manual (pauses play); switch audio bank |

Use the command panel to train squads, upgrade weapons and radios, place structures and obstacles, or dispatch a mine drop from an eligible platform. Order a reconnaissance drone ahead to extend local vision. A disrupted formation has to act locally until it regains a link. Fire, wind, precipitation and the condition of the surface affect subsequent engagements. To inspect a model, select it, press **Space**, scroll the wheel in, and orbit with **Ctrl + middle drag**. Scroll back out for the tactical view.

Skirmishes start at **0.5×**. Click the speed chip to cycle, or choose **0.5×, 0.8×, 1×, 2× or 4×** in the pause menu. Pan and orbit speed do not change. The field chart shows **local time**; the top bar shows elapsed match time. A full day takes eight simulation minutes (sixteen real minutes at the default pace). Choose **Dawn**, **Day**, **Dusk** or **Night** on the deployment plate. The sun moves, the moon takes over after sunset, and the world view automatically switches to an image intensifier in deep night. The command interface retains its colors. Pausing holds the light and the units.

The gold line on the field chart connects the payload works to the central launch pad. Hold the pad with ground units or completed fieldworks to commission a reconnaissance satellite (420 credits) or a communications relay (510). Once fabrication finishes, **Dispatch** the carrier yourself. An obstruction stalls the convoy; an opponent can destroy the payload before liftoff. If a crater stops your shipment, **Repair freight lane** restores damaged road near the carrier for 45 credits. A standing barrier still blocks it. A contested pad suspends ground operations. Capturing the pad from another team scraps its unfinished shipment. A successful launch gives the whole team full-map vision or radio coverage for the rest of that match. Recon does not let a direct shot pass through cover.

Weapons, directional armor and tactical radios use public real-world specifications where available. Classified or unpublished protection, penetration, precision and electronic-warfare figures are explicitly bounded open-source estimates rather than invented precision; the data, scale conversions and source trail are in [Combat specifications](references/combat-specifications.md). Generated audio and bundled recorded audio are separate choices; the [recording credits](assets/audio/CREDITS.txt) give the sources, changes and licenses.

Buildings and props retain an editable material volume. Their original planes and curves are clipped to the surviving wall, roof or bodywork; no intact exterior mesh hides a breach. Soft ground has a separate, continuous height. Shells cut bowls and deposit raised lips; a tank can cross the rim and press two wheelpaths into it. At inspection zoom you can see an individual soldier’s left and right prints on receptive ground. Under fog you still see the pre-deployment civilian survey, not fresh marks from an unseen unit. The game includes locally packaged [surface materials](assets/materials/CREDITS.txt) and [sky imagery](assets/sky/CREDITS.txt); each credits file identifies its sources and terms.

Look along the streets rather than the center of each lot: transit shelters face the curb, refuse collects near service entrances, and abandoned hatchbacks, estates and delivery vans share the roadside with stripped, burned-out cars. Farm hedges give way to low heath and desert scrub in other regions. Loose newspapers can tumble down a dry street, stop against a wall, soak flat in rain or burn; the bench, shelter panels and vehicle bodywork can be broken independently. The developer’s street-level gallery (`captures\habitat\index.html`) shows generated maps, matched terrain views and motion clips.

| Infantry at command distance | Burned car at inspection zoom |
|---|---|
| ![A section at the grassy edge of a street lined with vehicles.](preview/section-at-play-distance-after.jpg) | ![A burned-out car beside the curb, with its interior visible through the missing windows.](preview/wreck-711-after.jpg) |

The full field photography study (`captures\field-realism\index.html` on the developer checkout) pairs native before/after views with [infantry photographs](references/field-realism/infantry/CREDITS.md) and [wreck references](references/field-realism/wrecks/SOURCES.md). The two stills above come from the controlled block, not the fresh skirmish.

Construction is physical: the foundation is placed first, machinery and scaffolding work as the structure rises, and only completed fabric can stop a shot. Excavated trenches deepen in stages. Destroying an unfinished site stops construction; surviving material stays in the field. Vehicle losses leave darkened hulls, and infantry losses leave non-graphic uniformed bodies. Recent remains persist independently of selection and targeting.

Playable vehicles, aircraft, drones and infantry draw on licensed artist models. Some depict a class rather than an exact variant. The Chinese fighter now uses a J-10 exterior from Aviation Gazetteer (a CC0 Blender work made with AI assistance), instead of a Gripen. The five [small-aircraft exteriors](references/asset-library/roster/drones/PROVENANCE.md) are adaptations of survey, glider and racing designs. The [roster credits](assets/models/roster.CREDITS.txt) identify each depiction, artist, changes and license, including [Artem Goyko’s M1 Abrams](https://sketchfab.com/3d-models/m1-abrams-2577a4eccbc74b2da6dba5bfd09b7511) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Geometry and textures for the 19 text-generated baseline parts were created with Meshy; the [atlas credits](assets/models/atlas.CREDITS.txt) give their attribution and terms. Asset terms apply to the identified works, not to the repository as a whole. No account or network connection is needed to play or build.
The [exterior workshop](references/asset-library/roster/WORKSHOP.md) includes the editable Blender scenes and GLBs for the finished Russian tank and NATO helicopter, the artist licenses, and instructions to re-export either model without Meshy.

Select any visible member to command its squad. People have their own paths, strides and footing; they gather beside surviving cover, file around obstructions and rejoin an order in the open. At inspection zoom the selection rings follow the individual people. Hold **Space** to follow the group's visible members rather than its command point. The camera can lift over a blocking roof without changing bearing. Release Space or pan to leave tracking.

Watch a squad start, turn and stop at the default half speed. Walkers shift weight onto the planted boot, swing a free arm from the shoulder and gather the trailing foot when interrupted. Packs settle after the hips. At rest, people breathe, look around and shift stance at different times. Wheels and tracks follow uneven ground on each side while the body settles after braking. A helicopter’s rotor disc can lean ahead of the cabin. The [loaded-walk study](references/gait-study/CREDITS.txt) and [vehicle footage](references/motion/CREDITS.md) are observational references, not motion capture.

Tanks have a separate machine-gun mount for visible enemy infantry. It can turn and fire a short burst while the main turret stays on another target. A wall blocks it; losing sight of a squad does not grant a shot through cover.

The archived `captures\model-audition\tank-comparison.jpg` sheet compares a text-only model, a reconstruction from three museum photos, and the shipped artist model, all drawn from the same game cameras. The museum subject was the early XM1 *Thunderbolt*; its [source-photo record](references/photo-pilot/manifest.json) is included. The pilot GLB, pilot renders and audition captures are not included in the clone or needed to build. See the [motion reference credits](references/motion/CREDITS.md) for the separate movement studies.

The developer’s roster gallery (`captures\roster\index.html`) shows before-and-after game captures, donor credits, regional map comparisons and a squad movement film. `python -B tools\review_roster.py film` records a new film. To assemble the full gallery with `python -B tools\review_roster.py gallery`, also supply the `art` output in `captures\roster\art`, the archived `captures\realism\art` baseline, and the aerial comparisons made with `tools\Compare-Aerial.ps1 -CaptureRoot captures\roster -BaselineRoot captures\realism`.

Press **F2** during a match, or use **Sound bank** in setup or pause, to switch between Generated and Library. A group of tanks no longer drowns out a nearby squad. Orders and nearby shots briefly lower the engines; a distant shot does not. To hear the same scene in both banks without normalization, run `build\bin\FieldglassCheck.exe soundfield captures\roster` and open the two `native-*.wav` files in `captures\roster\mix`. Only the game’s output is captured, not the microphone or other apps. On a checkout with the roster gallery, the same recordings are in its **Battlefield sound mix** section.

The five battlefield regions are original layouts, not replicas. Run `build\bin\FieldglassCheck.exe art`, then `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\Compare-Aerial.ps1`. In `captures\art\comparison`, open `surface-study.jpg` for the same house before and after damage, `matched-footprints.jpg` for scale-matched aerial comparisons, or `all-regions.jpg` for all five player views beside their real-place references. `references\aerial` includes the original civilian imagery, survey extents, source records and licenses.

Contains data from Asiaq, Greenland Survey — Byortofotos, obtained 2026-12-10. © Asiaq. The cropped Qeqertarsuaq orthophoto is a comparison reference only, not game terrain. See the [aerial imagery credits and terms](references/aerial/CREDITS.txt).

## Graphics

**Native** draws the world, units, effects and controls at the client’s actual pixel dimensions. Each frame traces every terrain pixel, including while panning. There is no lower-resolution field, checkerboard, history fill or automatic resolution change. Use **F11** for your monitor’s full resolution.

Start with **Native** and **High**. For a slower GPU, try **Fast** without changing resolution. It takes fewer material samples, simplifies reflections and lights exposed cuts at physical voxel depth. Direct shadows remain available. **Cinematic** uses the full optical tracer for indirect light, reflections and fine shadow intersections. The cheaper options approximate those effects; they are not visually identical.

The grass and precipitation levels change visible density, not terrain, weather or movement. Contact shading darkens close overlaps independently of the long sun shadows. Use the frame limit or VSync to pace play. Graphics preferences are local to this installation in `build\bin\Fieldglass.graphics`.

**Other sampling choices are optional.** Performance, Balanced and Quality reconstruct the terrain. Units and the HUD stay at display resolution. The 1.5× and 2× settings supersample the world instead. Leave sampling on Native for one-to-one rendering.

## Local checks

Run the commands below from the project root after building. The raw `captures\` trees and local HTML galleries are not part of a clone. To get new stills at both street and command distance, run `build\bin\FieldglassCheck.exe field-photos captures\current`. To record the two current movement sequences, run `python -B tools\review_habitat.py films captures\current --clip fieldwalk --clip field-photos`. The optional Python review tools use Python 3.11+ and Pillow 10.1+; put FFmpeg on `PATH` for video. None are needed to build or play.

The film recorder can capture independent scenes at the same time, with a separate renderer per scene. It runs up to three by default. Pass `--jobs 1` on a smaller GPU or `--jobs 5` to record all five together. Don’t run other captures alongside a performance measurement.

New captures show **this build**. The split-screen and historical galleries also require archived frames or films from the earlier builds; running a check twice today does not reproduce those baselines. For example, `python -B tools\field_photos.py` assembles the field photography gallery from `captures\field-realism\before` and `after` plus the older matched views in `captures\relief`.

Open `captures\parallax\index.html` for the local comparison. **3D models** shows each faction’s ten roles from both sides. To rebuild the gallery, capture `journey`, `art`, `siteworks`, `street-study`, `specular-study`, the native desktop controls, the 4K and smaller measurements and the five films under `captures\parallax\after`. For inspection cameras, `FIELDGLASS_ART_LIGHTING=high` selects native High instead of the photographic profile. With the previous captures in place, run `python -B tools\printworks.py --output captures\parallax --baseline captures\native-flight\after --baseline-film captures\native-flight\after`.

For player-resolution timings, set `FIELDGLASS_PERF_CASE` to `4k-realtime`, `4k-fast`, `1440p-realtime` or `1080p-realtime`, then run `build\bin\FieldglassCheck.exe displayperf captures\current`. `4k-native` retains the full-trace comparison. Keep the benchmark window exposed and focused. The serial timings wait for completion per frame; the continuous rate overlaps work and drains the last frame. Neither measures monitor scanout.

For the architecture and character comparison, record `art`, `siteworks`, `street-study` and `field-photos` on both builds under `captures\atelier\before` and `captures\atelier\after`. Include the previous gait film in `before` and the street study's films, `specular-study` and 4K readings in `after`. Run `python -B tools\printworks.py --output captures\atelier --baseline-film captures\atelier\before`. Open `captures\atelier\index.html` for full-resolution views. The close roster views are staged in the renderer, not pictures of a match.

`build\bin\FieldglassDisplay.exe` reports each monitor’s active resolution and refresh rate, plus the adapter’s D3D12 ray-tracing capabilities. The game itself uses D3D11. Smooth water, pooled road film, glass and polished parts can reflect nearby, even offscreen, geometry in the editable field. Standing water can also reflect visible moving units; a nearer wall blocks the reflection. Rough or snowy surfaces scatter the light instead of becoming mirrors. These are bounded one-bounce shader rays plus a posed-mesh reflection view, not hardware DXR or full path tracing. The same world supplies the sun shadows and local diffuse bounce. Move the game to the desired monitor before pressing F11.

`build\bin\FieldglassCheck.exe` accepts `world`, `maps`, `game`, `models`, `materials`, `audio`, `scenarios`, `animation` or `orbital`. In a Windows desktop session:
- `map-extents` checks the exact playable footprint, placement and starting access in all five sizes of both Teams and FFA. `maps` additionally generates playable theaters and traverses their freight lanes.
- `terrain-relief`, `surface-marks` and `relief-study captures\relief` exercise excavation, deposition, individual footprints, turning vehicles and the visible clay headland. `street-study captures\relief` records the inhabited streets. With the earlier `captures\habitat\street-study` views and model workshop comparisons in `captures\relief\models`, `python -B tools\review_relief.py` assembles the terrain and street gallery at `captures\relief\index.html`.

- `journey` drives selection, construction, production, camera and pause through the native controls.
- `engagement` traces a player-fired shot into the voxel map in rain and compares the impacted cells.
- `expansion` drives fieldworks and an orbital operation through the player controls; `orbitart` captures the freight and launch stages. `displayperf` measures a foreground game window at 4K, 1440p and 1080p. It uses the primary display by default; set `FIELDGLASS_PERF_DISPLAY` to a device name from `FieldglassDisplay.exe` to test another monitor.
- `resolution` follows a computer opponent from deployment through the after-action screen and a fresh match.
- `atlas` deploys to all five biomes. `art` captures north-up maps, oblique terrain and vehicle studies with the shipping renderer.
- `view` checks whether fog actually conceals edits in the framebuffer. `bench` compares the same 5v5 city camera with sun rays on and off.
- `specular-study` changes an off-camera sender and an actual unit while holding the receiver, view and light fixed. `view` also photographs a printed panel before and after shaving its front off. `gait-study` checks the loaded walk from rest. For the neighborhood photographs use `street-study captures\current`; `city-printed-frontage-4k.bmp` is a 3840×2160 battle frame, not an artist render.
- `meshimport`, `kinetic` and `aftermath` check the shipped art, idle and travel animation, discharge signatures, wrecks and bodies. `siteworks` compares active, finished and interrupted construction.
- `squadwalk` exercises a narrow gate, a newly blocked passage, edited cover, regrouping and footing. `roster-pose` checks fitted joints and ground contact. `fieldwalk` drives a fresh half-speed skirmish using only player controls; `python -B tools/review_roster.py film` also saves it as a video in `captures/roster`.
- `facade-life`, `street-life` and `paper-weather` check exterior damage, placement, wind, rain and cover. `tank-secondary` checks the independent mount. `street-study` captures generated streets and a controlled weather comparison; `field-contact` records a playable contact. After `art captures\habitat`, run `python -B tools\review_habitat.py films` to record the current scenes. With the earlier `captures\roster\art` baseline, `python -B tools\review_habitat.py gallery` assembles the street-level gallery.
- `scalepace` exercises command reach and player speed controls. `solar`, `lightspill` and `deploymentlight` check moving shadows, offscreen color bounce, flash light blocked by a wall and transmitted through its breach, and a played sunset-to-night transition.
- `load` times a 5v5 forest in rain with 120 staged visible formations and eight impacted sites. It isolates rendering; it is not an AI match or a minimum-hardware claim.
- `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\Smoke-Desktop.ps1` launches `Fieldglass.exe`, drives deployment, headquarters selection, pause and the field manual, and saves the game window's actual client pixels under `captures\desktop`. It uses Windows Graphics Capture and installed offline Windows OCR; it does not capture the monitor.

The desktop journeys save frame captures to `captures\` in the project by default; an optional second argument selects the output directory.
