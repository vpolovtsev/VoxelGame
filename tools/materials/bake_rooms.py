"""Offline window dressing. Sixteen views, four texels of border at mip 2.

python -B tools/materials/bake_rooms.py
"""
from hashlib import sha256
from math import cos, sin
from PIL import ImageDraw, ImageFilter
from import_materials import OUT, WORK, SIZE, MIPS, Image, bc, np, dds_header, encode, encode_srgb, half, linear, unorm


def room(index):
    # Work in a double resolution, 8-bit artist palette. Each quadrant is
    # cropped *inside* the reveal; perimeter colours wrap into the guard.
    rng = np.random.default_rng(22541 + index)
    im = Image.new('RGB', (448, 448), '#283136')
    pen = ImageDraw.Draw(im)
    x, y = np.meshgrid(np.arange(448) / 448, np.arange(448) / 448)
    wall = ('#534638', '#49382d', '#596665', '#5b503e', '#334143')[index % 5]
    pen.rectangle((46, 0, 396, 345), fill=wall)
    pen.rectangle((52, 12, 386, 72), fill='#1d1d1c')
    pen.polygon(((0, 6), (448, 6), (396, 65), (42, 65)), fill='#393730')
    if index in (0, 2, 5, 8, 9, 14):
        # A shelf behind the curtain; grouped books and a few empty spaces.
        pen.rectangle((28, 82, 230, 392), fill='#211f1b')
        for shelf in (175, 273, 371):
            pen.rectangle((21, shelf, 238, shelf + 9), fill='#634c34')
            left = 32
            for book in range(rng.integers(4, 11)):
                width, height = rng.integers(9, 19), rng.integers(53, 83)
                spine = rng.choice(('#77382a', '#9d8159', '#46422a', '#3e534d', '#9d9074'))
                pen.rectangle((left, shelf-height, left+width-2, shelf-1), fill=spine)
                pen.line((left+1, shelf-height+9, left+width-3, shelf-height+9), fill='#a89666', width=2)
                left += width
    if index in (0, 1, 3, 4, 6, 14):
        cx, cy = rng.integers(226, 317), rng.integers(101, 178)
        pen.line((cx, 0, cx, cy), fill='#1e1d1a', width=5)
        pen.ellipse((cx-17, cy+50, cx+17, cy+78), fill='#f5d19a')
        pen.polygon(((cx-25, cy-7), (cx+25, cy-7), (cx+71, cy+60), (cx-71, cy+60)), fill='#b98555')
        pen.ellipse((cx-71, cy+54, cx+71, cy+66), fill='#e4c28e')
    pen.rectangle((52, 343, 397, 369), fill='#242521')
    rgb = np.asarray(im.filter(ImageFilter.GaussianBlur(3.8)), dtype=float)
    rgb *= (.65 + .23*y + .22*x)[..., None]
    # Roman roller shades, Venetian slats, and scalloped lace are hung at
    # different heights. Leave several interiors unshaded.
    if index in (1, 3, 4, 6, 7, 10, 11, 13, 15):
        drop = {1: .35, 3: .83, 4: .18, 6: .44, 7: .96, 10: .69, 11: .29, 13: .52, 15: .26}[index]
        tint = np.array((171, 161, 137) if index < 5 else (133, 141, 135))
        if index in (4, 6, 11):
            profile = .83 + .13*y - .48*np.exp(-((y-drop+.015)/.008)**2)
            mask = y < drop
        else:
            t = (y-drop) * 17
            profile = .95-.41*(t % 1)**2
            profile *= np.where(np.minimum(abs(x-.16), abs(x-.84)) < .004, .66, 1)
            mask = (y < drop) & (t % 1 < .94)
        rgb[mask] = (profile[..., None] * tint)[mask]
    if index not in (4, 7, 10, 11, 14):
        linen = np.array(((196, 166, 117), (151, 162, 158), (203, 189, 164), (118, 103, 92))[index % 4])
        for u in (x, 1-x):
            width = rng.uniform(.09, .32) if index != 12 else .48
            hem = u/(1-.29*np.exp(-((y-.67)/.21)**2)) if index in (0, 5, 8, 9) else u
            t = hem * rng.uniform(49, 83) + y*.53 + .19*np.cos(y*9+7*hem)
            wave = .70+.17*np.sin(t)+.10*np.cos(t*2.1)+.036*np.sin(t*4)
            wave *= .87+.13*y
            wave *= np.where(abs(hem-width+.019)<.004, .68, 1)
            cloth = wave[..., None]*linen
            rgb[hem < width] = cloth[hem < width]
    if index in (2, 5, 6, 8, 11, 14):
        lace = y > (.7 + .022*np.sin(x*59))
        stitch = .32+.22*np.cos(x*115)+.11*np.sin(259*y)*np.sin(176*x)
        rgb[lace] += (np.array([191, 187, 169])-rgb[lace])*stitch[lace, None]
    if index in (0, 3, 5, 8, 13, 14):
        im = Image.fromarray(rgb.astype(np.uint8))
        pen = ImageDraw.Draw(im)
        cx = rng.integers(132, 297)
        for k in range(21):
            a, h = rng.uniform(-1, 1), rng.uniform(47, 159)
            tx, ty = cx+sin(a)*h, 397-cos(a)*h
            pen.line((cx, 398, tx, ty), fill='#293320', width=3)
            for side in (1, -1):
                pen.polygon(((tx, ty), (tx+side*19, ty), (tx+side*35, ty-21), (tx+side*10, ty-17)),
                            fill=rng.choice(('#36422a', '#41472e', '#223223', '#475232')))
        pen.polygon(((cx-53, 387), (cx+53, 387), (cx+40, 448), (cx-41, 448)), fill='#804934')
        pen.rectangle((cx-58, 379, cx+58, 396), fill='#a26548')
        rgb = np.asarray(im.filter(ImageFilter.GaussianBlur(1.3)), dtype=float)
    # Window reveal shadow and subtle cloth grain, not a black outline.
    rgb *= (.72 + .28*np.clip(12*np.minimum(np.minimum(x, 1-x), y), 0, 1))[..., None]
    rgb *= rng.normal(1, .016, (448, 448, 1))
    return np.pad(half(linear(np.clip(rgb.astype(np.float32)/255, 0, 1))), ((16, 16), (16, 16), (0, 0)), mode='edge')


def bake():
    rgb = np.vstack([np.hstack([room(4*y+x) for x in range(4)]) for y in range(4)])
    blocks = bc.BC7EncSettings([True, True, False, False], [4]*7+[0], False, 64, 64, 0, 0, 4, 3)
    stage = WORK/'build'/'window-rooms.dds'
    stage.parent.mkdir(parents=True, exist_ok=True)
    with stage.open('wb') as out:
        out.write(dds_header(99, 1))
        for mip in range(MIPS):
            pixels = np.empty((SIZE >> mip, SIZE >> mip, 4), np.uint8)
            pixels[..., :3] = unorm(encode_srgb(rgb))
            pixels[..., 3] = 255
            out.write(encode(pixels, blocks))
            if mip == 0:
                Image.fromarray(pixels).save(stage.with_suffix('.png'))
            if mip < MIPS-1:
                rgb = half(rgb)
    print(f'{stage.name}: mean {rgb[0,0]}, sha256 {sha256(stage.read_bytes()).hexdigest()}')
    stage.replace(OUT/stage.name)


if __name__ == '__main__':
    bake()
