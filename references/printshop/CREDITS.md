# Fieldglass printshop

`stock-proof.jpg` shows **decoded BC7 stock, not gameplay**. The large impressions use mip 1; the small row uses mip 4. Both restore the aspect of the installed panel. The square DDS layers are not intended for square display.

## Plates and rights

The fictional names, copy, layouts and illustrations were drawn for Fieldglass. No existing poster, shop logo, photograph, traced illustration or generated image is embedded in the art. The four editable SVG masters are in `tools/materials/printshop/`:

| Stock / base slice | Plate | Physical format | Recognition cue |
|---|---|---|---|
| 1 / 19 | Saturday Market | 3:4 paper | Whole deep-red tomato and a cut half with seed pockets; green **MARKET** on straw |
| 2 / 20 | North Quay | 3:4 paper | Two-line pale destination, ochre setting sun and dark ferry bow cutting a cream wake |
| 3 / 21 | Mill Lane Cycle Service | 3:2 trade card | Upright roadster on a sloping vermilion field; small open spanner below the service name |
| 4 / 22 | Ochre Cup | 3:1 enamel fascia | Porcelain cup with an open handle, steam and saucer; cream italic name on plum |

The only third-party elements used in the designs are letterforms: unmodified **DejaVu Sans Bold, DejaVu Serif Bold and DejaVu Serif Bold Italic**, version 2.35, obtained locally from the Matplotlib 3.10.7 distribution. Upstream: <https://dejavu-fonts.github.io/>. The original masters and their full distribution terms are together in `tools/materials/printshop/type/`. Bitstream Vera © 2003 Bitstream, Inc.; Arev glyphs © 2006 Tavmjong Bah; DejaVu changes are public domain. The game does not load or distribute a font as part of a playable material. Text remains editable in the sources and is outlined offline using the supplied faces.

## Observational references only

- **Bundled:** `orpheum-4a23673.jpg`, *Orpheum Theatre, New Orleans, La.*, [1910?], Detroit Publishing Co., publisher. Library of Congress, Prints and Photographs Division, Detroit Publishing Company Collection, **LC-DIG-det-4a23673**, negative **LC-D4-71823**. [Catalogue and rights](https://www.loc.gov/pictures/item/2016815353/) · [persistent image record](https://hdl.loc.gov/loc.pnp/det.4a23673) · [exact JPEG](https://tile.loc.gov/storage-services/service/pnp/det/4a20000/4a23000/4a23600/4a23673r.jpg). LOC rights advisory: **“No known restrictions on publication.”** Unaltered 512 × 640 service JPEG, 66,006 bytes, SHA-256 `57d27a30b3a31106a5eb15d6348e5f553616870511a7d52061dce3c2e735c231`. The two sidewalk display cases remain legible as pale rectangular bills in darker metal surrounds even from an oblique angle; the fascia remains separate from their paper.
- **Consulted, not bundled:** Walker Evans, *Circus posters. Alabama*, December 1935. Library of Congress, FSA/OWI Collection, **LC-DIG-fsa-8c52078**. [Catalogue and rights](https://www.loc.gov/pictures/item/2017759344/) · [photograph](https://hdl.loc.gov/loc.pnp/fsa.8c52078). LOC: “No known restrictions on images made by the U.S. government; images copied from other sources may be restricted.” The pasted sheets keep broad clear fields; worn edges and exposed wall are localized rather than universal scratches. Neither the pictured advertisements nor their words or marks were copied. **Neither reference is a texture input.**

## Reproducing the stock

From the repository root, `python -B tools/materials/bake_civic_prints.py --proof references/printshop/stock-proof.jpg`. Omit `--proof` to make only `assets/materials/civic-prints.dds`. All authoring is CPU-only. The local tool versions for this bake: Python 3.14, numpy 2.2.6, Pillow 11.3.0, fontTools 4.60.1, PyMuPDF 1.28.2, ispc_texcomp 1.0.1. The cook uses the material importer's existing local compression package path; it never fetches a dependency or asset. The SVGs contain paths and real text, no embedded rasters. Open with the bundled fonts available for typesetting. The cook uses the supplied glyph outlines and metrics directly, not font lookup on the host.

A fixed per-stock seed controls subtle pigment transfer, fibre picks and enamel variation. RGB is reduced in **linear light**, including the last 2×2 and 1×1 mips. Each of the four slice payloads occupies 1,398,128 bytes after the 148-byte DDS headers. Opaque BC7 only; DXGI format 99, 11 mips per slice in D3D slice-major order; no new detail layer or sampler. Final DDS: **5,592,660 bytes**, SHA-256 `b9fa6ec775ab7cae4ea217ca6ac0e3360216cb5d0fafc191acc8d47e07626dd7`.

### Independent upload landmarks

Top-left origin; probe mip 0 at texel `floor(uv * 1024)`. The RGB values below are **linear source reflectances, before BC7** (not screenshot or display values). Modest rounding/BC7 differences are expected; point sampling or UVs at the exact texel center avoid mixing neighbours. `bake_civic_prints.py` prints these and companion landmarks. Mip 10 should represent the mean of the entire plate, not its centre texel.

| Base slice | Interior UV | Feature | Source RGB | Whole-plate mean RGB | Decoded 1×1 sRGB bytes |
|---|---|---|---|---|---|
| 19 | (.22,.57) | Whole tomato, red lobe | .62017, .09207, .04019 | .63842, .46910, .26532 | 209, 182, 141 |
| 20 | (.75,.07) | Clear blue evening sky | .03057, .09714, .14927 | .36597, .38113, .31774 | 163, 166, 153 |
| 21 | (.86,.175) | Vermilion above bicycle | .57589, .14660, .06643 | .53260, .37813, .27265 | 193, 165, 143 |
| 22 | (.93,.667) | Exposed plum beside wordmark | .08628, .03551, .04507 | .19903, .12891, .09939 | 123, 101, 89 |

The local proof row shows which cues survive at 64–144 pixels wide. Market and ferry are not distinguished by hue alone: round sliced produce versus a hull and wake. The bike's wheels and cup's oval silhouette remain visible after the small secondary copy falls below reading size. For the real installation use the city stop/shop in `street-study`: pan to the kerb, zoom in with the wheel, orbit with Ctrl + middle drag around the edge and rear, then pull out to street distance. On a cut panel the surviving **front** must retain the same part of the artwork; the exposed core must not acquire a smaller copy.
