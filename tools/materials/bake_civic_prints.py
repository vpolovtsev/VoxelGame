"""Cook the four original Fieldglass printshop plates. No downloads or system fonts.

python -B tools/materials/bake_civic_prints.py --proof references/printshop/stock-proof.jpg
"""
import argparse
from functools import lru_cache
from hashlib import sha256
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

sys.dont_write_bytecode = True
from import_materials import (OUT, WORK, SIZE, MIPS, LAYERS, Image, bc, np, dds_header,
                              encode, encode_srgb, half, linear, unorm)
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont
import pymupdf

ART = Path(__file__).resolve().parent / 'printshop'
# Stock, physical print aspect, interior probes in the original face coordinates.
PLATES = (
    ('01-saturday-market', (3, 4), ((.22, .57), (.70, .41))),
    ('02-north-quay',      (3, 4), ((.75, .07), (.77, .37))),
    ('03-mill-lane',       (3, 2), ((.86, .175), (.94, .81))),
    ('04-ochre-cup',       (3, 1), ((.93, .667), (.13, .54))),
)
SVG = '{http://www.w3.org/2000/svg}'
ET.register_namespace('', SVG[1:-1])


@lru_cache
def face(filename):
    return TTFont(ART / 'type' / filename)


@lru_cache
def outline(filename, name):
    glyphs = face(filename).getGlyphSet()
    pen = SVGPathPen(glyphs)
    glyphs[name].draw(pen)
    return pen.getCommands()


def typeset(text):
    """Freeze the editable SVG labels to outlines from the bundled unmodified masters."""
    family = text.get('font-family').replace(' ', '')
    style = 'BoldItalic' if text.get('font-style') == 'italic' else 'Bold'
    filename = f'{family}-{style}.ttf'
    font = face(filename)
    cmap, advances = font.getBestCmap(), font['hmtx'].metrics
    kern = font['kern'].kernTables[0].kernTable
    size = float(text.get('font-size')) / font['head'].unitsPerEm
    track = float(text.get('letter-spacing', '0')) / size
    x, y = float(text.get('x')), float(text.get('y'))
    run = [cmap[ord(c)] for c in text.text]
    positions, cursor = [], 0.
    for i, name in enumerate(run):
        if i:
            cursor += track + kern.get((run[i-1], name), 0)
        positions.append(cursor)
        cursor += advances[name][0]
    width = float(text.get('textLength', cursor*size))
    anchor = text.get('text-anchor')
    x -= width * (.5 if anchor == 'middle' else 1 if anchor == 'end' else 0)
    paint = text.get('fill')
    text.clear()
    text.tag = SVG + 'g'
    text.set('transform', f'translate({x:.7f} {y:.7f}) scale({width/cursor:.10f} {-size:.10f})')
    if paint:
        text.set('fill', paint)
    for pos, name in zip(positions, run):
        shape = outline(filename, name)
        if shape:
            ET.SubElement(text, SVG+'path', {'transform': f'translate({pos:.5f} 0)', 'd': shape})


def plate(name):
    root = ET.parse(ART / f'{name}.svg').getroot()
    for text in list(root.iter(SVG+'text')):
        typeset(text)
    # No intermediate PDF/font fallback. Antialias square storage in *both*
    # axes even for the very wide fascia; the panel restores the art's aspect.
    with pymupdf.open(stream=ET.tostring(root, encoding='utf-8'), filetype='svg') as doc:
        page = doc[0]
        pix = page.get_pixmap(matrix=pymupdf.Matrix(2*SIZE/page.rect.width, 2*SIZE/page.rect.height), alpha=False)
        if (pix.width, pix.height, pix.n) != (2*SIZE, 2*SIZE, 3):
            raise ValueError('unexpected SVG raster dimensions')
        lut = linear(np.arange(256, dtype=np.float32)/255)
        return half(lut[np.frombuffer(pix.samples_mv, np.uint8).reshape(pix.height, pix.width, 3)])


def impression(rgb, stock, aspect):
    """Paper tooth, faint fibre picks and broad transfer pressure. No repeating decals."""
    rng = np.random.Generator(np.random.PCG64(64580 + stock))
    a, b = aspect

    def field(width, height):
        seeds = rng.uniform(-1, 1, (height, width)).astype(np.float32)
        return np.asarray(Image.fromarray(seeds).resize((SIZE, SIZE), Image.Resampling.BICUBIC))

    # Vary the paper formation and pigment laydown in their physical proportions.
    cloud = field(7*a, 7*b)
    fine = rng.uniform(-1., 1., (SIZE, SIZE)).astype(np.float32)
    if stock == 4:  # fired enamel, no paper inclusions; fine orange peel only
        rgb *= (1 + .012*cloud + .009*fine)[..., None]
    else:
        fibre = field(48*a, 125*b)
        pigment = np.clip(1 - rgb.max(axis=2)/.86, 0, 1)
        rgb *= (1 + .026*cloud + .020*fine + .019*fibre)[..., None]
        # Small uninked interstices follow the same fibre, never random white
        # scratches crossing a whole page. The pale paper base stays intact.
        pick = np.maximum(0, fibre + .45*fine - .62) * pigment * .088
        rgb += pick[..., None] * np.array([.76, .67, .49], np.float32)
    return rgb


def proof(images, path):
    from PIL import ImageDraw, ImageFont
    # Above: BC7 mip 1 at display aspect. Below: mip 4 at shopfront scale.
    canvas = Image.new('RGB', (1140, 636), '#353633')
    pen = ImageDraw.Draw(canvas)
    title = ImageFont.truetype(str(ART/'type/DejaVuSans-Bold.ttf'), 16)
    caption = ImageFont.truetype(str(ART/'type/DejaVuSans-Bold.ttf'), 12)
    pen.text((22, 14), 'FIELDGLASS   /   PRINTSHOP', font=title, fill='#e9e5d9')
    pen.text((1118, 18), 'BC7 STOCK PROOF     /     PHYSICAL ASPECTS', anchor='ra', font=caption, fill='#c9c8bd')
    slots = ((22, 50, 318, 424), (356, 50, 318, 424), (692, 50, 426, 284), (692, 349, 426, 142))
    for i, ((name, aspect, probes), (hi, lo)) in enumerate(zip(PLATES, images)):
        x, y, w, h = slots[i]
        canvas.paste(hi.resize((w, h), Image.Resampling.LANCZOS), (x,y))
        thumb_size = (64, 85) if i < 2 else (96, 64) if i == 2 else (144, 48)
        tx = (22, 302, 582, 869)[i]
        canvas.paste(lo.resize(thumb_size, Image.Resampling.BILINEAR), (tx, 536))
        pen.text((tx, 507), name.upper().replace('-', '  '), font=caption, fill='#d2d0c3')
    path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(path, quality=95, subsampling=0)


def cook(proof_path):
    # Only opaque RGB modes. Preserve alpha exactly even at sub-block mip sizes.
    profile = bc.BC7EncSettings([True, True, False, False], [4]*7+[0], False, 64, 64, 0, 0, 4, 3)
    stage = WORK/'build'/'civic-prints.dds'
    stage.parent.mkdir(parents=True, exist_ok=True)
    images = []
    with stage.open('wb') as out:
        out.write(dds_header(99, len(PLATES)))
        for stock, (name, aspect, probes) in enumerate(PLATES, start=1):
            rgb = impression(plate(name), stock, aspect)
            def fmt(c):
                return '/'.join(f'{v:.5f}' for v in c)
            print(f'{LAYERS+stock} {name}, source linear-light probes: ' + ', '.join(
                f'{uv}: {fmt(rgb[int(uv[1]*SIZE), int(uv[0]*SIZE)])}' for uv in probes))
            thumbs = []
            for mip in range(MIPS):
                dim = SIZE >> mip
                if dim == 1:
                    print(f'  whole plate mean linear RGB: {fmt(rgb[0,0])}')
                pixels = np.empty((dim, dim, 4), np.uint8)
                pixels[...,:3] = unorm(encode_srgb(rgb)); pixels[...,3] = 255
                blocks = encode(pixels, profile)
                out.write(blocks)
                if proof_path and mip in (1,4):
                    thumbs.append(Image.frombytes('RGBA', (dim, dim), blocks, 'bcn', (7, 'BC7')).convert('RGB'))
                if dim > 1:
                    rgb = half(rgb)
            images.append(thumbs)
    if proof_path:
        proof(images, proof_path)
    print(f'{stage.name}: {stage.stat().st_size:,} bytes; SHA-256 {sha256(stage.read_bytes()).hexdigest()}')
    stage.replace(OUT / stage.name)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--proof', type=Path, help='save a contact sheet decoded from the cooked BC7 blocks')
    cook(parser.parse_args().proof)
