"""Rebuild the wreck's sole BC7 colour slice offline. See assets/materials/CREDITS.txt.

All colour and texture comes from clean panel interiors in Nick Pitsas / CSIRO's
Kinglake photograph (CC BY 3.0). The quadrilaterals below are in original JPEG
pixels, clockwise from top left. No other roadside reference enters this bake.
"""
import argparse
from hashlib import sha256
from io import BytesIO
import sys

sys.dont_write_bytecode = True
from import_materials import (ROOT, OUT, WORK, SIZE, MIPS, Image, bc, np, dds_header,
                              encode, encode_srgb, half, linear, unorm)

SRC = ROOT / 'references/field-realism/wrecks/kinglake-10659.jpg'
SOURCE_SHA256 = 'e0431a652c1c3e275e89a281661760903b431b29c0a3caac2faf23b798ffc4a7'
# Camera-space corners, approximately metric proportions after rectification,
# exposure to material reflectance. The bonnet is in considerably brighter light.
PANELS = (
    (((90, 973), (775, 730), (920, 822), (180, 1136)), (750, 300), .43),       # bonnet oxide
    (((578, 1104), (1502, 745), (1495, 953), (614, 1315)), (815, 282), .55),  # flaking wing
    (((650, 1190), (979, 1067), (963, 1220), (677, 1374)), (360, 240), .55),   # exposed steel
    (((1811, 603), (2144, 521), (2152, 758), (1820, 902)), (525, 326), .45),   # door, inside the trim
    (((691, 1026), (1482, 708), (1463, 825), (704, 1174)), (720, 225), .55),   # wing: zinc to rust
    (((1365, 839), (1692, 766), (1678, 915), (1400, 971)), (415, 240), .55),   # pale island behind wing
)
LUMA = np.array([.2126, .7152, .0722], np.float32)


def rectify(photo, corners, size, exposure):
    w, h = size
    # Planar inverse homography. Decode BEFORE bilinear reconstruction, without
    # resampling the JPEG into an intermediate 8-bit perspective-corrected image.
    eq, b = [], []
    for (x, y), (u, v) in zip(((0, 0), (w, 0), (w, h), (0, h)), corners):
        eq.extend(((x, y, 1, 0, 0, 0, -u*x, -u*y), (0, 0, 0, x, y, 1, -v*x, -v*y)))
        b.extend((u, v))
    a = np.append(np.linalg.solve(eq, b), 1).reshape(3, 3)
    x = np.arange(w)[None, :] + .5
    y = np.arange(h)[:, None] + .5
    den = a[2, 0]*x + a[2, 1]*y + 1
    u = (a[0, 0]*x + a[0, 1]*y + a[0, 2])/den - .5
    v = (a[1, 0]*x + a[1, 1]*y + a[1, 2])/den - .5
    ix, iy = u.astype(int), v.astype(int)
    fx, fy = (u-ix).astype(np.float32)[..., None], (v-iy).astype(np.float32)[..., None]
    lut = linear(np.arange(256, dtype=np.float32)/255)
    c = ((1-fy)*((1-fx)*lut[photo[iy, ix]] + fx*lut[photo[iy, ix+1]]) +
         fy*((1-fx)*lut[photo[iy+1, ix]] + fx*lut[photo[iy+1, ix+1]]))
    # Achromatic illumination is multiplicative. Remove a robust broad log-
    # luminance plane, not a local Retinex halo around each genuine paint flake.
    # Restrict to midtones so neither hot chalk nor casts from raised scale steer it.
    c *= np.array([.84, 1, 1.12], np.float32)  # neutral steel under the warm sky
    l = np.log(c @ LUMA + 1e-4)
    xx, yy = np.broadcast_arrays(x/w-.5, y/h-.5)
    sample = l[::4, ::4]
    lo, hi = np.quantile(sample, [.15, .85]); keep = (sample > lo) & (sample < hi)
    A = np.column_stack((xx[::4, ::4][keep], yy[::4, ::4][keep], np.ones(keep.sum())))
    k = np.linalg.lstsq(A, sample[keep], rcond=None)[0]
    c *= (exposure * np.exp(-np.clip(k[0]*xx+k[1]*yy, -.22, .22)))[..., None]
    # Retain light/dark mineral contrast and fine scale; the brightest exposed
    # coating is diffuse ash, never a clipped white reflection.
    c *= (((c @ LUMA)/.16)**.15)[..., None]
    return c


def place(panel, cx, cy, angle, scale):
    """Rotate a whole patch onto the torus. Every used texel is INSIDE its donor."""
    h, w = panel.shape[:2]
    c, s = np.cos(angle), np.sin(angle)
    rx, ry = np.ceil([.5*scale*(abs(c)*w+abs(s)*h), .5*scale*(abs(s)*w+abs(c)*h)]).astype(int)
    dx, dy = np.arange(-rx, rx+1)[None, :], np.arange(-ry, ry+1)[:, None]
    u = (c*dx+s*dy)/scale + w/2-.5
    v = (-s*dx+c*dy)/scale + h/2-.5
    y, x = np.nonzero((u >= 0) & (u < w-1) & (v >= 0) & (v < h-1))
    u, v = u[y, x], v[y, x]
    ix, iy = u.astype(int), v.astype(int)
    fx, fy = (u-ix).astype(np.float32)[:, None], (v-iy).astype(np.float32)[:, None]
    color = ((1-fy)*((1-fx)*panel[iy, ix] + fx*panel[iy, ix+1]) +
             fy*((1-fx)*panel[iy+1, ix] + fx*panel[iy+1, ix+1]))
    envelope = np.sin(np.pi*u/w)*np.sin(np.pi*v/h)
    return ((int(cy)-ry+y) % SIZE, (int(cx)-rx+x) % SIZE), color, envelope


def quilt(donors):
    # Broad uninterrupted patches, not square cells with changes of material
    # at their edges. Stagger the elongated fender samples in both directions.
    # Overlap in linear light; retain one source's high-frequency flake edges
    # in the overlap by favouring measured bright scale over buried dark steel.
    rng = np.random.Generator(np.random.PCG64(10659))
    base = np.zeros((SIZE, SIZE, 3), np.float32)
    mass = np.zeros((SIZE, SIZE), np.float32)
    for row in range(7):
        for col in range(3):
            panel = donors[1 if (col+2*row) % 5 < 3 else 4]
            width = rng.integers(510, panel.shape[1])
            left = rng.integers(panel.shape[1]-width+1)
            cx = col*SIZE/3 + (row % 2)*159 + rng.integers(-26, 27)
            cy = row*SIZE/7 + rng.integers(-11, 12)
            angle = np.pi*(rng.uniform(-.074, .074)+rng.integers(2))
            at, color, edge = place(panel[:, left:left+width], cx, cy, angle, rng.uniform(1, 1.1))
            weight = (edge**6 * np.clip((color @ LUMA)/.2, .4, 2.8)**3.8).astype(np.float32)
            base[at] += weight[:, None]*color
            mass[at] += weight
    if mass.min() <= 0:
        raise ValueError('uncovered steel in the substrate layout')
    base /= mass[..., None]

    # Actual oxidized bonnet, darker door, pale bare metal and scab edges.
    # Plate placement sets the reach of each heat pocket; BOTH exposure masks
    # follow the photographed pigment. Bright scale tends to survive over
    # dull oxides; it is never fabricated by drawing a white contour.
    pockets = ((0,20,260,-.41,.91), (3,655,835,.82,1.21), (0,593,963,1.07,.98),
               (3,290,276,2.56,1.03), (3,493,542,-.83,1.03), (0,754,99,.36,.88),
               (2,201,639,.97,1.02), (5,810,463,-.73,1.14), (4,116,781,2.4,.99))
    for panel, cx, cy, angle, scale in pockets:
        at, color, edge = place(donors[panel], cx, cy, angle, scale)
        under = base[at]
        exposure = 2.9*(.204-under @ LUMA) + 1.6*(color @ LUMA-.20)
        a = np.clip((edge**.78*(.95+exposure)-.08)/.65, 0, 1).astype(np.float32)
        base[at] = under + (a*a*(3-2*a))[:, None]*(color-under)
    return base


def bake(preview):
    data = SRC.read_bytes()
    if sha256(data).hexdigest() != SOURCE_SHA256:
        raise ValueError('Kinglake source does not match the credited original')
    photo = np.asarray(Image.open(BytesIO(data)).convert('RGB'))
    rgb = quilt([rectify(photo, *panel) for panel in PANELS])
    stage = WORK/'build'/'wreck-metal.dds'; stage.parent.mkdir(parents=True, exist_ok=True)
    # Slow RGB search in BC7's opaque modes 0–3. Mode 6 shares endpoint
    # precision with alpha; even on a solid 255 plane it can decode to 254.
    profile = bc.BC7EncSettings([True, True, False, False], [4]*7+[0], False, 64, 64, 0, 0, 4, 3)
    with stage.open('wb') as out:
        out.write(dds_header(99, 1))
        for mip in range(MIPS):
            dim = SIZE >> mip
            rgba = np.empty((dim, dim, 4), np.uint8)
            rgba[..., :3] = unorm(encode_srgb(rgb)); rgba[..., 3] = 255
            blocks = encode(rgba, profile); out.write(blocks)
            if preview and mip in (0, 1, 3):
                # The actual COOKED mip, not a resized pre-BC7 raster. Pillow's
                # native BC7 decoder accepts one padded block at 1x1 or 2x2 too.
                preview.mkdir(parents=True, exist_ok=True)
                image = Image.frombytes('RGBA', (dim, dim), blocks, 'bcn', (7, 'BC7')).convert('RGB')
                image.save(preview / f'wreck-metal-mip{mip}.png')
            if dim > 1:
                rgb = half(rgb)
    print(f'{stage.name}: {stage.stat().st_size:,} bytes; SHA-256 {sha256(stage.read_bytes()).hexdigest()}')
    stage.replace(OUT/stage.name)


if __name__ == '__main__':
    from pathlib import Path
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--preview', type=Path, help='also decode the cooked full, half, and 1:8 mips here')
    bake(parser.parse_args().preview)
