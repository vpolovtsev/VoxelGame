"""Bake Fieldglass's original, relightable particle volume into a linear BC7 atlas.

Two different clouds, eight successive advected density fields each. The camera
looks down Z; no sun/view-specific RGB, sprite photograph, or playback runtime.
Run from the pinned offline material-import Python environment (see CREDITS.txt).
"""
import hashlib
import json
import sys

sys.dont_write_bytecode = True
from import_materials import OUT, SIZE, MIPS, WORK, bc, encode, half, np, unorm

TILE = SIZE // 4


def smooth(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def grain(grid, x, y, z):
    ix, iy, iz = (np.floor(v).astype(np.int32) for v in (x, y, z))
    fx, fy, fz = (smooth(v - i).astype(np.float32) for v, i in zip((x, y, z), (ix, iy, iz)))
    def plane(k):
        row = grid[(iz + k) & 31]
        a = row[iy & 31, ix & 31] * (1 - fx) + row[iy & 31, (ix + 1) & 31] * fx
        b = row[(iy + 1) & 31, ix & 31] * (1 - fx) + row[(iy + 1) & 31, (ix + 1) & 31] * fx
        return a * (1 - fy) + b * fy
    return plane(0) * (1 - fz) + plane(1) * fz


def project_cloud(grid, knots, frame):
    axis = (np.arange(TILE, dtype=np.float32) + .5) * (2 / TILE) - 1
    x, y = axis[None, :], axis[:, None]
    apron = smooth((.975 - np.maximum(abs(x), abs(y))) / .115)
    phase = frame / 7
    # Coherent rolling groups of vapor: the knots move relative to one another;
    # the smaller eddies follow the flow rather than dissolving four random keys.
    theta = knots[:, 0] + phase * knots[:, 4]
    centers = list(zip(np.cos(theta) * knots[:, 1], np.sin(theta) * knots[:, 1], knots[:, 2], knots[:, 3]))
    column = np.zeros((TILE, TILE), np.float32)
    moment = np.zeros_like(column)
    trans = np.ones_like(column)
    layers = 40
    for depth in range(layers):
        z = (1 - 2 * (depth + .5) / layers) * .85
        u = x + .083 * np.sin(3.7 * y + 2.3 * z - phase * 2.4)
        v = y + .082 * np.sin(3.2 * x - 3.0 * z + phase * 2.1)
        envelope = .50 - np.sqrt((u * 1.08) ** 2 + (v * .92) ** 2 + (z * 1.16) ** 2)
        for cx, cy, cz, radius in centers:
            envelope = np.maximum(envelope, radius - np.sqrt((u - cx) ** 2 + (v - cy) ** 2 + (z - cz) ** 2))
        flow = grain(grid, u * 3.8 + phase * .62, v * 3.8 - phase * .72, z * 3.8 + phase * .69)
        small = grain(grid, u * 10.9 + flow + .6 * phase, v * 10.9 - flow - .41 * phase, z * 10.9 + 7.3 + phase * .28)
        rho = smooth((envelope + .27 * flow + .105 * small + .05) * 5.9) * apron
        rho *= np.clip(.71 + .47 * flow + .35 * small, .08, 1)
        optical = rho * (3.9 / layers)
        absorbed = 1 - np.exp(-optical)
        moment += (z + 1) * trans * absorbed
        trans *= 1 - absorbed
        column += optical
    opacity = 1 - trans
    front = moment / np.maximum(opacity, 1e-5) - 1
    dy, dx = np.gradient(front, 2 / TILE)
    nz = 1 / np.sqrt(1 + dx * dx + dy * dy)
    # Nearby foreground folds intercept incident sky even on otherwise front-lit
    # lobes. Empty neighbors have no optical mass. All borders are clear apron.
    shadow = np.zeros_like(column)
    for stride in (8, 20):
        for dim in (0, 1):
            for offset in (-stride, stride):
                shadow += np.clip((np.roll(front, offset, dim) - front) * (TILE / (2 * stride)), 0, 1) * np.roll(opacity, offset, dim)
    return np.stack([.5 - .5 * dx * nz, .5 - .5 * dy * nz, 1 - shadow * .15, column * .5], axis=-1).clip(0, 1)


def bake():
    atlas = np.empty((SIZE, SIZE, 4), np.float32)
    for variant, seed in enumerate((3871, 19337)):
        rng = np.random.Generator(np.random.PCG64(seed))
        grid = rng.uniform(-1, 1, (32, 32, 32)).astype(np.float32)
        knots = rng.uniform([-.26, .28, -.23, .24, -.92], [.26, .55, .28, .43, .96], (8, 5))
        knots[:, 0] += np.arange(8) * (2 * np.pi / 8)
        for frame in range(8):
            tile = 8 * variant + frame
            row, col = divmod(tile, 4)
            atlas[row*TILE:(row+1)*TILE, col*TILE:(col+1)*TILE] = project_cloud(grid, knots, frame)
    # Keep lighting associated with optical mass through BC7 encoding AND
    # trilinear/temporal interpolation. Empty vapor then has one common zero
    # RGBA endpoint instead of competing bright normal/exposure endpoints.
    atlas[:, :, :3] *= atlas[:, :, 3:4]
    profile = bc.BC7EncSettings.from_profile('alpha_slow')
    stage = WORK / 'build' / 'plumes.dds'
    stage.parent.mkdir(parents=True, exist_ok=True)
    with stage.open('wb') as out:
        from import_materials import dds_header
        out.write(dds_header(98, 1))
        for mip in range(MIPS):
            pixels = unorm(atlas)
            if mip <= 4:  # Every LOD sampled by effects.hlsl, including trilinear transitions.
                # A 16x16 source footprint at LOD4 can straddle the fine
                # silhouette. Preserve a whole empty texel on each frame side
                # at THIS resolution, without recursively eroding smaller mips.
                tile = TILE >> mip
                frames = pixels.reshape(4, tile, 4, tile, 4)
                frames[:, (0, -1), :, :, :] = 0
                frames[:, :, :, (0, -1), :] = 0
            out.write(encode(pixels, profile))
            if mip + 1 < MIPS:
                atlas = half(atlas)
    return stage


if __name__ == '__main__':
    stage = bake()
    with stage.open('rb') as src:
        digest = hashlib.file_digest(src, 'sha256').hexdigest()
    record = json.loads((OUT / 'sources.json').read_text(encoding='utf-8'))['outputs'][stage.name]
    if digest != record['sha256'] or stage.stat().st_size != record['bytes']:
        raise ValueError(f'{stage.name}: changed optical volume; staged file {stage} has SHA-256 {digest}')
    print(f'{stage.name}: {stage.stat().st_size:,} bytes; SHA-256 {digest}', flush=True)
    stage.replace(OUT / stage.name)
