"""Rebuild the offline DDS arrays from assets/materials/sources.json (see CREDITS.txt)."""
import argparse
from contextlib import ExitStack
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import struct
import sys
from urllib.request import Request, urlopen
from zipfile import ZipFile
from zlib import crc32

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'assets' / 'materials'
WORK = ROOT / '.cache' / 'material-import'
CACHE = WORK / 'cache'
sys.dont_write_bytecode = True
sys.path.insert(0, str(WORK / 'packages'))
import ispc_texcomp as bc
import numpy as np
from PIL import Image

SIZE, LAYERS, MIPS = 1024, 18, 11
FORMATS = (99, 98)  # DXGI_FORMAT_BC7_UNORM_SRGB, DXGI_FORMAT_BC7_UNORM
NAMES = ('albedo.dds', 'detail.dds', 'probes.bin')


def check_bytes(data, record, name):
    if len(data) != record['bytes'] or sha256(data).hexdigest() != record['sha256']:
        raise ValueError(f'{name}: not the pinned source file in sources.json')


def source_file(record, download):
    name = record.get('name') or record['url'].rsplit('/', 1)[1]
    path = CACHE / name
    if path.is_file():
        data = path.read_bytes()
    elif download:
        print('Fetching', name, flush=True)
        req = Request(record['url'], headers={'User-Agent': 'VoxelGameMaterialImporter/1.0'})
        with urlopen(req, timeout=60) as response:
            data = response.read(record['bytes'] + 1)
        check_bytes(data, record, name)
        path.write_bytes(data)
        return data
    else:
        raise FileNotFoundError(f'{path}: not cached (use --download to fetch pinned sources)')
    check_bytes(data, record, name)
    return data


def load_maps(asset, download):
    maps = {}
    with ExitStack() as stack:
        archive = None
        if 'archive' in asset:
            archive = stack.enter_context(ZipFile(BytesIO(source_file(asset['archive'], download))))
        for channel, record in asset['maps'].items():
            if archive:
                data = archive.read(record['member'])
                check_bytes(data, record, record['member'])
            else:
                data = source_file(record, download)
            with Image.open(BytesIO(data)) as image:
                if image.size != (SIZE, SIZE):
                    raise ValueError(f"{asset['id']}/{channel}: expected a full square 1K tile")
                # PIL does not color-manage raw PNG sample values. In particular, do not
                # apply a PNG display gamma to normals, roughness, or occlusion.
                values = np.asarray(image)
                if channel in ('albedo', 'normalDX'):
                    values = values[:, :, :3]
                elif values.ndim == 3:
                    values = values[:, :, 0]
                maps[channel] = values.astype(np.float32) / np.iinfo(values.dtype).max
    return maps


def linear(srgb):
    return np.where(srgb <= 0.04045, srgb / 12.92, ((srgb + 0.055) / 1.055) ** 2.4)


def encode_srgb(linear_rgb):
    return np.where(linear_rgb <= 0.0031308, 12.92 * linear_rgb,
                    1.055 * linear_rgb ** (1.0 / 2.4) - 0.055)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=2, keepdims=True), 1e-8)


def half(a):
    return (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2]) * 0.25


def unorm(v):
    return np.rint(np.clip(v, 0., 1.) * 255.).astype(np.uint8)


def dds_header(fmt, layers=LAYERS):
    # Slice-major DDS_HEADER + DDS_HEADER_DXT10, including the full 4x4 block
    # for each 2x2 and 1x1 level. Detail alpha is independent data, not opacity.
    dx10 = int.from_bytes(b'DX10', 'little')
    legacy = (124, 0xa1007, SIZE, SIZE, SIZE * SIZE, 0, MIPS, *(0,) * 11,
              32, 4, dx10, 0, 0, 0, 0, 0, 0x401008, 0, 0, 0, 0)
    return b'DDS ' + struct.pack('<31I', *legacy) + struct.pack('<5I', fmt, 3, 0, layers,
                                                               3 if fmt == FORMATS[0] else 4)


def encode(pixels, profile):
    dim = pixels.shape[0]
    if dim < 4:
        pixels = np.tile(pixels, (4 // dim, 4 // dim, 1))
    blocks = bc.compress_blocks_bc7(bc.RGBASurface(pixels.tobytes(), len(pixels), len(pixels)), profile)
    if len(blocks) != max(1, dim // 4) ** 2 * 16:
        raise ValueError('BC7 encoder returned a truncated subresource')
    return blocks


def write_slice(asset, download, outputs, profiles):
    maps = load_maps(asset, download)
    rgb = linear(maps['albedo'])
    if 'albedo_gain_linear' in asset:
        rgb *= np.asarray(asset['albedo_gain_linear'], dtype=np.float32)
        np.minimum(rgb, 1., out=rgb)
    normals = unit(maps['normalDX'] * 2.0 - 1.0)
    rough2 = maps['roughness'] ** 2
    ao = maps['occlusion']
    del maps
    for level in range(MIPS):
        dim = SIZE >> level
        rgba = np.empty((dim, dim, 4), dtype=np.uint8)
        rgba[:, :, :3] = unorm(encode_srgb(rgb))
        rgba[:, :, 3] = 255
        color_blocks = encode(rgba, profiles[0])
        # Normalize only for encoding, not between reductions. Otherwise an already
        # cancelled group of source normals would receive excessive weight farther out.
        xy = unit(normals)[:, :, :2] * 0.5 + 0.5
        rgba[:, :, :2] = unorm(xy)
        rgba[:, :, 2] = unorm(np.sqrt(rough2))
        rgba[:, :, 3] = unorm(ao)
        detail_blocks = encode(rgba, profiles[1])
        outputs[0].write(color_blocks)
        outputs[1].write(detail_blocks)
        # Independent of BC7 compression: the headless D3D test samples these same
        # texels and checks all eight channels against the source-domain mean.
        t = (np.arange(8) * 2 + 1) * dim // 16
        probe = np.r_[unorm(rgb[t[:, None], t].mean((0, 1))), 255,
                      np.rint(rgba[t[:, None], t].mean((0, 1))).astype(np.uint8)]
        outputs[2].write(struct.pack('<II8B', crc32(color_blocks), crc32(detail_blocks), *probe))
        if dim > 1:
            rgb, normals, rough2, ao = half(rgb), half(normals), half(rough2), half(ao)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--download', action='store_true', help='allow missing pinned files to be fetched')
    download = parser.parse_args().download
    manifest = json.loads((OUT / 'sources.json').read_text(encoding='utf-8'))
    if (manifest['texture_size'], manifest['mip_count']) != (SIZE, MIPS) or [a['slice'] for a in manifest['assets']] != list(range(LAYERS)):
        raise ValueError('manifest dimensions or slice order do not match the runtime contract')
    CACHE.mkdir(parents=True, exist_ok=True)
    stage = WORK / 'build'
    stage.mkdir(exist_ok=True)
    profiles = [bc.BC7EncSettings.from_profile(p) for p in ('slow', 'alpha_slow')]
    with ExitStack() as stack:
        files = [stack.enter_context((stage / f).open('wb')) for f in NAMES]
        for file, fmt in zip(files, FORMATS):
            file.write(dds_header(fmt))
        files[2].write(struct.pack('<4sIII', b'MPR1', SIZE, LAYERS, MIPS))
        for a in manifest['assets']:
            print(f"{a['slice']:2d}  {a['material']:20s} {a['id']}", flush=True)
            write_slice(a, download, files, profiles)
    for name in NAMES:
        path = stage / name
        data = path.read_bytes()
        record = manifest['outputs'][name]
        if len(data) != record['bytes'] or sha256(data).hexdigest() != record['sha256']:
            raise ValueError(f'{name}: pack differs from published output; staged files left in {stage}')
        print(f"{name}: {len(data):,} bytes; SHA-256 {record['sha256']}")
    for name in NAMES:
        (stage / name).replace(OUT / name)


if __name__ == '__main__':
    main()
