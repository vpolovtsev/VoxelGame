"""Fieldglass survey liveries and molded outer skins in the donor's game rest pose.

One opaque chart per fixed wing. Both quads use opposite UV islands of one
shared chart. Artwork coordinates are texels in the cook's 240px interior;
paint at double resolution before the cook filters each material channel.
"""
from io import BytesIO

import numpy as np
from PIL import Image


EDGE = 240
SS = 2
INK = (49, 54, 52)
TAPE = (190, 179, 145)


def _unit(a):
    return a / np.linalg.norm(a, axis=-1, keepdims=True).clip(1e-12)


class _Chart:
    def __init__(self, base):
        self.y, self.x = (np.indices((EDGE*SS, EDGE*SS), dtype='f4') + .5) / SS
        self.rgb = np.empty((*self.x.shape, 3), 'f4')
        self.orm = np.empty_like(self.rgb)
        self.normal = np.empty_like(self.rgb)
        self.depth = np.zeros_like(self.x)
        self.rgb[:] = base
        self.orm[:] = (250, 186, 5)
        self.normal[:] = (128, 128, 255)

    def coat(self, mask, color, height=0, rough=184, metal=5, ao=250):
        self.rgb[mask] = color
        self.orm[mask] = (ao, rough, metal)
        self.depth[mask] = height

    def seam(self, mask):
        self.coat(mask, INK, -.65, 209, ao=183)

    def number(self, x, y, w, h, digits, color):
        # Small fictional survey stencil. Local letterforms keep the paint
        # independent of installed system fonts.
        glyphs = {'0': (7, 5, 5, 5, 7), '2': (7, 1, 7, 4, 7),
                  '4': (5, 5, 7, 1, 1), '7': (7, 1, 1, 1, 1)}
        for digit in digits:
            for row, bits in enumerate(glyphs[digit]):
                for col in range(3):
                    if bits & (4 >> col):
                        i = round(SS*(x+w*col))
                        j = round(SS*(y+h*row))
                        box = np.s_[j:round(SS*(y+h*(row+1))), i:round(SS*(x+w*(col+1)))]
                        self.coat(box, color, .14, 195)
            x += 4*w

    def tile(self, rect, image, channel):
        x, y, w, h = (k*SS for k in rect)
        channel[y:y+h, x:x+w] = np.asarray(image.convert('RGB').resize((w, h), Image.Resampling.LANCZOS))
        return channel[y:y+h, x:x+w]

    def finish(self, seed):
        # Pigment bleaching, lengthwise wipe marks and accumulated grime. Chips
        # break up actual coating edges; no baked camera or light direction.
        rng = np.random.default_rng(seed)
        def grain(w, h):
            im = Image.fromarray(rng.standard_normal((h, w), dtype='f4'))
            return np.asarray(im.resize(self.x.shape, Image.Resampling.BICUBIC))
        broad = grain(17, 19)
        scratches = grain(175, 23)
        fine = rng.standard_normal(self.x.shape, dtype='f4')
        dy, dx = np.gradient(self.depth)
        edge = np.hypot(dx, dy)
        dust = np.clip(.32*broad + .18*scratches, 0, 1)
        wear = (edge > .09) & (scratches + fine > 1.45)
        self.rgb += (5*broad + 3*scratches + 5*fine - 15*edge)[..., None]
        self.rgb += dust[..., None] * [12, 5, -3]
        self.rgb[wear] = (172, 166, 146)
        self.orm[..., 1] += 7*fine + 14*dust
        self.orm[wear] = (240, 143, 55)
        n = self.normal / 127.5 - 1
        n[..., 0] -= .55*dx + .014*fine
        n[..., 1] -= .55*dy + .012*scratches
        def png(a):
            data = BytesIO()
            Image.fromarray(np.rint(a).clip(0, 255).astype('u1')).save(data, 'PNG')
            return data.getvalue()
        return tuple(png(a) for a in (self.rgb, self.orm, 127.5*(_unit(n)+1)))


def _uv(rect, coords):
    return (np.asarray(rect[:2]) + coords * rect[2:]) / EDGE


def _project(surface, uv, underside=None):
    """Split the chart at the actual top/bottom border, never across a face."""
    p, n, _, f = surface
    if underside is None:
        return p, n, uv, f
    lower = n[f, 1].sum(1) < 0
    ids, triangles = np.unique(f + len(p)*lower[:, None], return_inverse=True)
    vertices = ids % len(p)
    return p[vertices], n[vertices], np.where((ids >= len(p))[:, None], underside[vertices], uv[vertices]), triangles.reshape(-1, 3)


def _lid(chart, rect, stations, pigment, *, straps=False):
    """A fitted raised cover, rolled shoulders, perimeter seal and closed end caps.

    Each transverse section is drawn over the actual donor skin. Wrap the UV
    around the bevels so the seals keep their width as the outline narrows.
    """
    z, width, foot, crown = np.array(stations, dtype=float).T[:, :, None]
    profile = np.array([[-1, 0], [-1, .27], [-.94, .40], [-.88, .71], [-.69, .95], [-.52, 1],
                        [.52, 1], [.69, .95], [.88, .71], [.94, .40], [1, .27], [1, 0]])
    x = width * profile[:, 0]
    y = foot + (crown-foot)*profile[:, 1]
    p = np.stack((x, y, np.broadcast_to(z, x.shape)), axis=2)
    n = _unit(np.cross(np.gradient(p, axis=0), np.gradient(p, axis=1)))
    u = np.array([0, .06, .10, .15, .21, .27, .73, .79, .85, .90, .94, 1])
    v = (z[-1]-z) / np.ptp(z)
    uv = _uv(rect, np.stack(np.broadcast_arrays(u, v), axis=2))
    count, stride = x.shape
    start = np.arange(x.size).reshape(x.shape)[:-1, :-1].ravel()
    faces = start[:, None] + [0, stride, stride+1, 0, stride+1, 1]
    # The cross-section is clockwise looking from +Z. Duplicate only the
    # caps and bottom at the hard crease; the upper mold stays continuous.
    ps = [p.reshape(-1, 3)]
    ns = [n.reshape(-1, 3)]
    tex = [uv.reshape(-1, 2)]
    tris = [faces.reshape(-1, 3)]
    def close(points, normal, corners):
        tris.append(corners + sum(map(len, ps)))
        ps.append(points)
        ns.append(np.broadcast_to(normal, points.shape))
        tex.append(np.broadcast_to(uv[0, 0], (len(points), 2)))
    fan = np.array([(0, k, k+1) for k in range(1, stride-1)])
    close(p[0], (0, 0, -1), fan)
    close(p[-1], (0, 0, 1), fan[:, ::-1])
    floor = np.arange(count-1)[:, None]*2 + [0, 1, 3, 0, 3, 2]
    close(p[:, [0, -1]].reshape(-1, 3), (0, -1, 0), floor.reshape(-1, 3))

    left, top, w, h = rect
    a = abs((chart.x-left)/w - .5)
    b = (chart.y-top)/h
    region = (a < .5+3/w) & (b > -3/h) & (b < 1+3/h)
    chart.coat(region, pigment, .22)
    chart.coat(region & (a > .30), np.multiply(pigment, .82))
    chart.seam(region & ((a > .41) | (abs(a-.31) < .015) | (b < .04) | (b > .96)))
    for row in (.19, .81):
        band = abs(b-row)
        if straps:
            chart.coat(region & (band < .057), INK, .52, 222)
            chart.coat(region & (abs(band-.04) < .006), (132, 127, 106), .56, 211)
        else:
            chart.seam(region & (band < .012) & (a < .31))
        catch = region & (abs(a-.257) < .043) & (band < .046)
        chart.coat(catch, (35, 38, 36), -.5, 210, ao=185)
        chart.coat(catch & (abs(a-.257) < .025) & (band < .031), TAPE, .4, 130, 96)
    return tuple(np.concatenate(items) for items in (ps, ns, tex, tris))


def survey(shell):
    c = _Chart((133, 141, 129))
    x, y = c.x, c.y
    a = abs(x-120)
    # The high wing has a long narrow chord. Give each side its own paint,
    # allowing the pale underside and the upper seam shadows to meet at the lip.
    body, wing, left, right = shell
    p = wing[0]
    xy = np.column_stack((p[:, 0]/1.1+.5, (.290-p[:, 2])/.100))
    shell[1] = _project(wing, _uv((4, 4, 232, 34), xy), _uv((4, 46, 232, 34), xy))
    for top, field in ((4, (140, 149, 136)), (46, (162, 161, 146))):
        b = y-top
        inside = (b >= -4) & (b < 38)
        c.coat(inside, field)
        c.coat(inside & (a > 12) & (a < 28), np.multiply(field, .83))
        c.coat(inside & (b > 25), np.multiply(field, .84))
        c.coat(inside & (a > 96), (63, 71, 69), .18)
        c.coat(inside & (abs(a-92) < 2.2), TAPE, .3)
        c.coat(inside & (abs(a-100) < 1.1), (161, 112, 68), .3)
        # Curved leading edge tape, panel breaks and a pair of inspection lids.
        edge = b - 8.3*(a/116)**4
        c.coat(inside & (edge < 3.3), (87, 98, 91), .15)
        c.seam(inside & ((abs(edge-3.3) < .48) | (abs(b-25) < .66) |
                         (abs(a-12) < .85) | (abs(a-28) < .67) | (abs(a-66) < .48)))
        cap = np.hypot(a-39, b-13)
        c.seam(inside & (abs(cap-3.4) < .6))
        c.coat(inside & (cap < 1), TAPE, .18)
        c.coat(inside & (abs(a-59) < 1.6) & (abs(b-25) < 1.6), (176, 174, 150), .34)
    c.number(167, 13, 1.8, 2.3, '04', (63, 71, 68))
    # Continuous lengthwise projection on the body keeps the ferrules aligned
    # on both sides even where the boom transitions into the larger shell.
    p = body[0]
    uv = np.column_stack((p[:, 2]/.826+.5, p[:, 0]/.062+.5))
    shell[0] = _project(body, _uv((4, 88, 232, 21), uv), _uv((4, 117, 232, 21), uv))
    body_area = (y >= 84) & (y < 142)
    c.coat(body_area, (117, 126, 113))
    c.coat(body_area & (x < 94), (142, 144, 126))
    c.coat(body_area & ((x < 26) | (abs(x-83) < 4)), (64, 72, 68))
    c.coat(body_area & (x > 222), (53, 62, 61))
    c.coat(body_area & ((abs(x-38) < 3) | (abs(x-89) < 3)), (154, 150, 125), .3)
    for joint in (37, 92, 122, 160, 206, 222):
        c.seam(body_area & (abs(x-joint) < .82))
    for k, tail in enumerate((left, right), 2):
        p = tail[0]
        uv = np.column_stack((abs(p[:, 0])/.094, (-p[:, 2]-.307)/.101))
        shell[k] = _project(tail, _uv((5, 149, 42, 40), uv))
    tail_area = (x < 52) & (y > 143)
    c.coat(tail_area & (x > 34), (62, 71, 68), .16)
    c.coat(tail_area & (abs(x-31) < 1.4), TAPE, .22)
    c.seam(tail_area & (abs(y-178) < .7))
    # The original straight-wing survey mesh meets the cabin along a hairline.
    # Flare the saddle across this junction and wrap the long rear hatch.
    shell.append(_lid(c, (61, 151, 62, 82), [
        (-.022, .011, .083, .098), (.025, .025, .078, .108),
        (.073, .030, .075, .113), (.153, .031, .077, .115),
        (.202, .044, .087, .119), (.259, .047, .094, .121),
        (.285, .035, .088, .114), (.312, .024, .079, .105),
        (.356, .014, .081, .097)], (92, 103, 94)))
    return c.finish(832)


def twin(shell, prop, maps):
    c = _Chart((104, 116, 114))
    art = (0, 0, 190, 190)
    for surface in (shell[0], prop[0]):
        surface[2][:] = _uv(art, surface[2])
    for channel, im in zip((c.rgb, c.orm, c.normal), maps):
        c.tile(art, im, channel)
    # Work in the original artist's chart. The two upper halves occupy rotated
    # islands. Keep the twin black bars, paint cracks and underlying vents.
    u, v = c.x*(512/190), c.y*(512/190)
    for a, b in ((u, v), (v, u-247)):
        wing = (a > 2) & (a < 245) & (b > 3) & (b < 85)
        c.rgb[wing & (b < 21)] *= .78
        c.rgb[wing & (a < 74)] *= [.79, .83, .82]
        c.seam(wing & ((abs(b-21) < 1.6) | (abs(a-74) < 1.8) | (abs(a-149) < 1.45)))
        c.coat(wing & (abs(a-184) < 3.5), (176, 157, 109), .27)
        cover = np.maximum(abs(a-92)-8, abs(b-52)-12)
        c.seam(wing & (abs(cover) < 1.5))
    shell.append(_lid(c, (196, 8, 39, 106), [
        (.204, .028, .131, .144), (.226, .045, .130, .156),
        (.272, .046, .131, .161), (.307, .044, .127, .157),
        (.359, .035, .112, .141), (.396, .024, .103, .122),
        (.421, .011, .091, .104)], (81, 93, 94)))
    return c.finish(927)


def delta(mesh):
    c = _Chart((123, 124, 104))
    x, y = c.x, c.y
    a = abs(x-120)
    for name, parts in mesh.items():
        p, n, uv, f = parts[0]
        if name == 'Pusher propeller':
            uv[:] = _uv((8, 212, 72, 18), np.column_stack(((p[:, 1]-.035)/.190, p[:, 0]/.018+.5)))
            continue
        plate = (abs(p[f, 0]) > .486).all(1)
        wing = np.column_stack((p[:, 0]/.98+.5, (.258-p[:, 2])/.516))
        parts[0] = _project((p, n, uv, f[~plate]), _uv((4, 4, 232, 94), wing), _uv((4, 106, 232, 90), wing))
        if plate.any():
            fin = np.column_stack(((-p[:, 2]-.036)/.223, (p[:, 1]-.081)/.088))
            parts.append((p, n, _uv((92, 210, 62, 22), fin.clip(0, 1)), f[plate]))
    for top, h, field in ((4, 94, (131, 128, 103)), (106, 90, (151, 149, 128))):
        inside = (y > top-4) & (y <= top+h+4)
        # The root and the outer shoulders have different sweep in the donor.
        # Keep large value changes alongside the leading edge and actual hinge.
        b = (y-top)*94/h
        lip = b - .462*a
        flap = b - .255*a
        c.coat(inside, field)
        c.coat(inside & ((a < 29) | ((lip > 14) & (a > 71))), np.multiply(field, .81))
        c.coat(inside & (flap > 53), (86, 86, 73), -.1)
        c.coat(inside & (lip < 5.0), (70, 75, 67), .23)
        c.coat(inside & (a > 102), (68, 74, 68), .13)
        c.coat(inside & (abs(a-99) < 1.65), (185, 163, 117), .28)
        c.seam(inside & ((abs(a-29) < .69) | (abs(a-71) < .53) | (abs(a-102) < .63) |
                         (abs(lip-5) < .6) | (abs(flap-53) < .76) | (abs(flap-46) < .45)))
        panel = np.maximum(abs(a-51)-8.6, abs(flap-34)-6)
        c.seam(inside & (abs(panel) < .6))
        c.coat(inside & (abs(abs(a-51)-7) < .67) & (abs(abs(flap-34)-4) < .7), TAPE, .26)
        for at in (34, 65, 88):
            c.coat(inside & (abs(a-at) < 2.6) & (abs(flap-53) < 1.7), (159, 148, 117), .35)
    c.number(198, 56, 1.7, 1.8, '27', (184, 177, 144))
    c.coat(y > 201, (48, 53, 50))
    c.coat((y > 201) & ((abs(x-15) < 3) | (abs(x-73) < 3) | (abs(x-128) < 3)), TAPE, .3)
    # Loft along the curved center section. The moving donor panels and prop
    # are separate; nothing is painted across their gaps or attached to them.
    mesh['Delta shell'].append(_lid(c, (164, 205, 70, 30), [
        (.013, .018, .125, .143), (.053, .048, .126, .166),
        (.100, .067, .134, .183), (.157, .070, .136, .184),
        (.201, .055, .136, .178), (.226, .031, .134, .161),
        (.242, .013, .134, .148)], (82, 89, 78)))
    return c.finish(106)


def quad_maps(paints, carbon):
    c = _Chart((67, 70, 63))
    for second, (im, pigment) in enumerate(zip(paints, ((105, 124, 121), (146, 125, 90)))):
        field = c.tile((4+120*second, 4, 112, 112), im, c.rgb)
        # The body, printed circuitry, caps and rotor islands share a texture.
        # Separate colored resin from graphite, retaining source paint detail.
        color = np.ptp(field, axis=2) > 26
        lum = field @ np.array([.26, .53, .21])
        field[:] = 29 + field*.78
        field[color] = (.70+.46*lum[color, None]/165)*pigment
        u = c.x-120*second
        blade = (u < 17) & (u > 4) & (c.y > 19) & (c.y < 27)
        c.coat(blade, (68, 73, 69), rough=160)
        c.coat(blade & (abs(u-7) < 1.65), TAPE, .22)
        c.coat((abs(u-102) < 5) & (abs(c.y-62) < 21), pigment, .27, 134, 82)
    weave = c.tile((5, 127, 72, 102), carbon, c.rgb)
    weave[:] = 49 + weave*.91
    c.depth[127*SS:229*SS, 5*SS:77*SS] = weave[:, :, 0]/225
    return c


def quad_cover(c, second):
    if second:
        stations = [(-.090, .031, .108, .137), (-.078, .046, .108, .147),
                    (.030, .047, .108, .147), (.067, .044, .107, .144), (.090, .026, .107, .129)]
    else:
        stations = [(-.090, .027, .109, .131), (-.054, .044, .108, .149),
                    (.049, .046, .108, .149), (.073, .044, .106, .144), (.088, .035, .106, .136)]
    return _lid(c, (86+79*second, 127, 66, 104), stations,
                (150, 138, 107) if second else (113, 129, 124), straps=True)
