"""Fieldglass paint shop. Work on the cook's fitted charts, never the source GLBs.

The survey editions share a design language, not a texture allocation. The
three crewed substitutes keep their artist's layout and get panel work in the
rest space of the painted body, across the seams of its packed UV islands.
"""
import numpy as np


# Enamel, inset, tape and accent. Letters identify fictional paint editions;
# the inventory numbers already on the glider and flying wing remain intact.
EDITIONS = {
    'NATO':   ((112, 134, 148), (43, 57, 66), (218, 216, 196), (213, 128, 66), 'A'),
    'China':  ((170, 181, 171), (53, 83, 81), (223, 219, 192), (191, 151, 75), 'J'),
    'Russia': ((85, 98, 114), (47, 55, 65), (200, 209, 212), (131, 161, 175), 'R'),
    'Iran':   ((177, 148, 108), (79, 66, 56), (224, 204, 157), (157, 83, 54), 'S'),
}
GLYPHS = {'A': (2, 5, 7, 5, 5), 'J': (7, 1, 1, 5, 2), 'R': (6, 5, 6, 5, 5),
          'S': (7, 4, 7, 1, 7), '3': (7, 1, 7, 1, 7), '8': (7, 5, 7, 5, 7),
          '5': (7, 4, 7, 1, 7), '6': (7, 4, 7, 5, 7)}


def _stencil(text, u, v):
    """Coordinates in strokes, independent of installed typefaces."""
    bits = np.array([GLYPHS[c] for c in text], 'u1')
    x, y = np.floor(u).astype(int), np.floor(v).astype(int)
    rows = bits[(x//4).clip(0, len(text)-1), y.clip(0, 4)]
    return (x >= 0) & (x < 4*len(text)) & (y >= 0) & (y < 5) & ((rows & (4 >> (x % 4))) != 0)


def _unit(v):
    return v / np.linalg.norm(v, axis=-1, keepdims=True).clip(1e-12)


def _mold(lid, letter):
    # Reprofile the existing twelve-point transverse sections from drones_finish.
    # The bed stays seated; the two hard caps follow the smooth upper molding.
    count = len(np.unique(lid.position[:, 2]))
    p = lid.position[:count*12].reshape(count, 12, 3)
    t = (p[:, :1, 2]-p[0, 0, 2])/np.ptp(p[:, 0, 2])
    foot = p[:, :1, 1]
    height = p[:, :, 1]-foot
    crown = height/height[:, 5:6]
    if letter == 'A':  # broad, stepped rear shoulder
        gain, width = 1.12+.34*(1-t), 1.14-.18*t
    elif letter == 'J':  # narrow forward crest
        gain, width = 1+.60*t, 1-.31*t
    elif letter == 'R':  # high, squared saddle
        gain, width = 1+.63*np.sin(t*np.pi), 1.12
    else:  # low rear, arched front
        gain, width = .99+.38*np.sin(t*t*np.pi), .76+.28*t
    p[:, :, 0] *= 1+(width-1)*crown
    p[:, :, 1] = foot+height*gain
    lid.position[count*12:(count+2)*12] = p[[0, -1]].reshape(-1, 3)
    along, across = np.gradient(p, axis=(0, 1))
    lid.normal[:count*12] = _unit(np.cross(along, across)).reshape(-1, 3)


def _survey(row, nodes, paint, detail):
    # One fitted 240px chart and its 8px extrusions, in any of the four slots.
    # Locate it from the UV of the actual lid, not the order of assignments.
    name = next(m['node'] for m in row['parts'] if m['joint'] == 'body')
    lid = nodes[name][-1]
    left, top = (lid.uv[0]*len(paint)).astype(int)//256*256
    block = np.s_[top:top+256, left:left+256]
    coat = paint[block].astype('f4')
    surface = detail[block]
    field, ink, tape, flash, letter = EDITIONS[row['factions'][0]]
    _mold(lid, letter)
    y, x = (np.indices((256, 256), dtype='f4')-7.5).clip(.5, 239.5)
    # Use the old pigment's value as a transfer plate. Preserve printed marks,
    # seam shadow, straps, weave, abrasions and the artist's tangent normals.
    value = paint[block][:, :, 1].astype('f4')
    relief = np.zeros_like(value)

    def dye(mask, color, mid, lift=0., rough=177):
        coat[mask, :3] = color+(value[mask, None]-mid)*.85
        coat[mask, 3] += (rough-coat[mask, 3])*.63
        relief[mask] = lift

    def ribbon(region, span, chord):
        # Coordinates follow each different wing planform. Primary cues remain
        # distinct in monochrome: double cuff, wedge, pale outer third, elbow.
        if letter == 'A':
            d = span-.59-.12*chord
            dye(region & (d > 0), ink, 121)
            dye(region & (d > 0) & (d < .093), tape, 130, .30)
            dye(region & (abs(d-.15) < .026), flash, 127, .35)
        elif letter == 'J':
            d = span-.36-.43*chord
            dye(region & (d > 0), ink, 127)
            dye(region & (abs(d+.045) < .021), flash, 140, .3)
            dye(region & (span > .88), tape, 96, .2)
        elif letter == 'R':
            d = span+.13*chord
            dye(region & (d > .70), tape, 141)
            dye(region & (d > 1.01), ink, 92)
            dye(region & (d > .41) & (d < .53), flash, 140, .21)
        else:
            d = span-.40-.39*abs(chord-.55)
            dye(region & (d > 0), flash, 129)
            dye(region & (d > .12), ink, 122)
            dye(region & (abs(d-.13) < .022), tape, 132, .32)

    kind = row['kind']
    a = abs(x-120)
    if kind == 'FPV':
        second = letter in ('J', 'S')
        u = x-120*second
        resin = (u < 117) & (u > 3) & (y < 116) & (value > 80)
        resin &= abs(coat[:, :, 0]-coat[:, :, 2]) > (25 if second else 9)
        dye(resin, field, 128, rough=141)
        # The four shoulders share this small island of printed resin.
        arm = resin & (u > 12) & (u < 41) & (y > 90) & (y < 106)
        dye(arm & (u+.5*(y-98) > 27), flash, 125, .25)
        dye(arm & (abs(u+.5*(y-98)-25) < 1.6), tape, 126, .34)
    elif row['credit'] == 'twinboom':
        dye((x < 190) & (y < 190) & (value > 53), field, 139)
        # Upper wing islands are turned through ninety degrees relative to one another.
        for u, v in ((x, y), (y, x-247*190/512)):
            wing = (u > 3) & (u < 90) & (v > 1) & (v < 32) & (value > 64)
            ribbon(wing & (abs(u-68) > 1.5), (u+7)/98, 1-v/32)
    elif kind == 'Recon':
        b = y-np.where(y < 42, 4, 46)
        dye(((y < 142) | (x < 51)) & (value > 86), field, 141)
        # Leave the original 04 and the round inset to its left unobstructed.
        marks = (x > 154) & (x < 181) & (y > 8) & (y < 27)
        ribbon((y < 84) & ~marks & (value > 85), a/116, (b-8*(a/116)**4)/25)
        dye((x > 28) & (x < 50) & (y > 145) & (value < 95), ink, 68)
        dye((abs(x-31) < 1.4) & (y > 145), flash, 176, .26)
    else:
        b = np.where(y < 102, y-4, (y-106)*94/90)
        chord = (b-.462*a)/(53-.207*a)
        wing = (y < 201) & (value > 61) & (value < 164)
        dye(wing, field, 130)
        ribbon(wing & (a < 97) & (chord > .08) & (chord < 1), a/116, chord)
        dye(wing & (chord >= 1), ink, 86)
        # Give the old pale 27 a dark surround even on the white outer panel.
        du, dv = abs(x-204), abs(y-60)
        dye(wing & (du < 9) & (dv < 7) & (du+dv < 14), ink, 108, -.21)
        dye((y < 201) & (a > 102) & (value > 53), ink, 73)
        dye((y < 201) & (abs(a-99) < 1.6), flash, 162, .26)
        dye((x > 90) & (x < 156) & (y > 218) & (y < 234) & (value < 97), field, 55)

    # Paint the lid in its own local chart. Keep all four catches, webbing and
    # mold shut lines; the inset is satin enamel with a harder rolled edge.
    uv = (lid.uv*len(paint)-[left+8.5, top+8.5])*240/239
    u, v = ((np.stack((x, y), axis=2)-uv.min(0))/np.ptp(uv, axis=0)).transpose(2, 0, 1)
    side = abs(u-.5)
    case = (side < .394) & (v > .05) & (v < .95) & (value > 68) & (value < 161)
    dye(case, field, 112, rough=155)
    cut = np.maximum.reduce((side-.217, abs(v-.5)-.193, side+abs(v-.5)-.346))
    dye(case & (cut < 0), ink, 108, -.45, 96)
    dye(case & (abs(cut) < .016), tape, 111, .24, 135)
    dye(case & (side > .31), flash, 95, .24, 153)
    dye(case & _stencil(letter, 18*(u-.5)+1.5, 22*(v-.5)+2.5), tape, 100, .2)
    # Broken highlights on raised paint edges, with a corresponding normal.
    dy, dx = np.gradient(relief)
    edge = np.hypot(dx, dy)
    coat[:, :, :3] += (edge*(19+55*np.sin(.81*x+.38*y)))[..., None]
    surface[:, :, :2] = np.rint(surface[:, :, :2]-36*np.stack((dx, dy), axis=2)).clip(0, 255)
    paint[block] = np.rint(coat).clip(0, 255)


def _pixels(s, edge):
    """Project texel centers onto the closest chart triangle, including a narrow
    bleed for bilinear filtering. A face interior always wins over a bleed.
    """
    tri = s.uv[s.faces]*edge-.5
    a, b, c = tri.transpose(1, 0, 2)
    e, f = b-a, c-a
    det = e[:, 0]*f[:, 1]-e[:, 1]*f[:, 0]
    lo = np.ceil(tri.min(1)-1).astype(int)
    hi = np.floor(tri.max(1)+1).astype(int)+1
    owner = np.full((edge, edge), -1, 'i4')
    best = np.full(owner.shape, -1., 'f4')
    # Barycentric weights scaled by each altitude are signed edge distances.
    alt = abs(det[:, None])/np.linalg.norm(tri-np.roll(tri, 1, axis=1), axis=2).clip(1e-10)
    for i in np.flatnonzero(abs(det) > 1e-6):
        x0, y0 = lo[i]
        x1, y1 = hi[i]
        x = np.arange(x0, x1)-a[i, 0]
        y = np.arange(y0, y1)[:, None]-a[i, 1]
        u = (x*f[i, 1]-y*f[i, 0])/det[i]
        v = (y*e[i, 0]-x*e[i, 1])/det[i]
        dist = np.minimum(np.minimum(u*alt[i, 0], v*alt[i, 1]), (1-u-v)*alt[i, 2])
        score = best[y0:y1, x0:x1]
        keep = dist > score
        score[keep] = dist[keep]
        owner[y0:y1, x0:x1][keep] = i
    y, x = np.nonzero(owner >= 0)
    i = owner[y, x]
    dx, dy = np.stack((x, y))-a[i].T
    u = (dx*f[i, 1]-dy*f[i, 0])/det[i]
    v = (dy*e[i, 0]-dx*e[i, 1])/det[i]
    w = np.column_stack((1-u-v, u, v)).clip(0, 1)
    w /= w.sum(1, keepdims=True)
    p = np.einsum('ij,ijk->ik', w, s.position[s.faces[i]])
    return (y, x), p.T*1000


def _bead(group, uv, path, radius, across):
    """Rounded metal welt. Ends bed into the cabin. Sample existing paint as a
    swatch, so even close inspection needs no new chart, joint or material.
    """
    p = np.asarray(path)
    axis = _unit(np.gradient(p, axis=0))
    u = _unit(np.cross(axis, across))
    v = np.cross(axis, u)
    theta = np.arange(6)[:, None]*(np.pi/3)
    n = u[:, None]*np.cos(theta)+v[:, None]*np.sin(theta)
    xyz = ((p[:, None]+radius*n)*.001).reshape(-1, 3)
    k = np.arange(len(xyz)-6)
    j = k+1-6*(k % 6 == 5)
    faces = np.column_stack((k, j, j+6, k, j+6, k+6)).reshape(-1, 3)
    src = group[0]
    group.append(type(src)(xyz, n.reshape(-1, 3), np.broadcast_to(uv, (len(xyz), 2)), faces, src.material, src.node))


def _framing(group, trim, rubber, tiger):
    if tiger:
        # The canopy steps down twice. Roll the exposed edge, inset a divider
        # across the two roof lights and pick out the sculpted rear shoulders.
        for hand in (-1, 1):
            side = np.array((hand, 1, 1))
            _bead(group, trim, side*[(111, 578, 321), (116, 603, 338), (108, 602, 459),
                                    (95, 537, 591), (82, 522, 748), (79, 393, 810), (69, 378, 810)],
                  8, (1, 0, 0))
            _bead(group, rubber, side*[(92, 405, 574), (98, 417, 576), (96, 536, 591)], 8, (1, 0, 0))
            _bead(group, rubber, side*[(106, 473, 329), (119, 419, 416), (101, 419, 577),
                                      (109, 312, 680), (107, 312, 763), (84, 380, 806)], 7, (1, 0, 0))
            _bead(group, trim, side*[(130, 541, -229), (153, 571, -221), (183, 576, -75),
                                    (175, 576, 60), (155, 542, 60)], 10, (1, 0, 0))
        for w, y, z in ((94, 536, 591), (82, 520, 748)):
            _bead(group, rubber, [(-w, y, z), (w, y, z)], 7, (0, 0, 1))
    else:
        angle = np.linspace(-.65*np.pi, .65*np.pi, 15)
        for z, h, w in ((368, 324, 77), (643, 330, 70), (895, 267, 67)):
            arch = np.column_stack((w*np.sin(angle), h+93*np.cos(angle), np.full_like(angle, z)))
            _bead(group, trim, arch, 8, (0, 0, 1))


def _crew(air, group, s, paint, detail, *, glazing=False):
    at, (x, y, z) = _pixels(s, len(paint))
    coat = paint[at].astype('f4')
    surface = detail[at]
    rgb, rough = coat[:, :3], coat[:, 3]
    r, g, b = rgb.T
    a = abs(x)
    tiger, cobra = air == 'aviation-tiger', air == 'aviation-cobra'
    grain = np.sin(.24*x+.061*z+np.sin(.11*y))*np.cos(.19*y-.06*x)
    drift = np.sin(.013*z+.017*x+.025*y)+.54*np.sin(.044*x-.023*y)

    def pigment(mask, color, finish=169, metal=10):
        rgb[mask] = color
        rough[mask] = finish
        surface[mask, 2] = metal

    if cobra:
        glass = np.full(len(x), glazing)
        # The donor's small print and circular insignia are part of its artwork.
        # Reserve their islands, including the fine antialias fringe.
        cy, cx = at
        text = (((abs(cx-52) < 12) & (np.minimum(abs(cy-34), abs(cy-99)) < 8)) |
                ((abs(cx-139) < 23) & (np.minimum(abs(cy-32), abs(cy-99)) < 8)) |
                ((abs(cx-198) < 12) & (np.minimum(abs(cy-19), abs(cy-86)) < 7)))
        roundel = np.hypot(cx-170, np.minimum(abs(cy-27), abs(cy-93))) < 6
        prints = (text & (g > 82) & (abs(r-b) < 19)) | roundel | ((cx > 225) & (g > 105))
        skin = ~glass & ~prints & (y > 110) & (g > 18) & (g < 150)
        fade = ((g[skin, None]-18)/28).clip(0, 1)
        rgb[skin] += fade*([21, 14, 7]+rgb[skin]*[.24, .16, .06])
        edge = abs(z+951-.51*(y-279))
        pigment(skin & (edge < 33), (89, 57, 44))
        pigment(skin & (edge < 11), (212, 185, 132))
    elif tiger:
        glass = (z > 320) & (z < 817) & (y > 295) & (a < 120) & (rough < 150)
        cabin = (a < 200) & (y > 190) & (z < 833)
        shoulder = (z > 140) & (z < 290) & (y > 327) & (y < 400) & (g > r+8)
        skin = (cabin | shoulder | ((z < -970) & (y > 270))) & (rough > 155) & (g > 26)
        # Re-key the *painted* brown/leaf/black shapes as mist, jade and graphite.
        mist = ((r-g)/23).clip(0, 1)
        rgb[skin] = (g[skin, None]*[.91, .98, .94]+[34, 41, 37]+mist[skin, None]*[65, 54, 54])
        pigment(skin & shoulder & (a > 374), (56, 73, 70))
        pigment(skin & shoulder & (abs(a-369) < 11), (201, 161, 93))
        stripe = z+765+.52*(y-328)
        pigment(skin & (abs(stripe) < 64), (49, 65, 62))
        pigment(skin & (abs(stripe+12) < 31), (213, 206, 171))
        pigment(skin & (abs(stripe-38) < 9), (190, 137, 64))
        pigment(skin & (y > 649) & (z < -1000), (58, 76, 74))
        pigment(skin & (abs(y-674) < 9) & (z < -1000), (187, 142, 71))
        code = _stencil('38', 3.5-(z+506)*np.sign(x)/22, (393-y)/22)
        pigment(skin & code, (227, 219, 188))
        # Recessed, clipped-corner cheek panels and a separate row of slats.
        dz, dy = abs(z-151), abs(y-519)
        lid = np.maximum.reduce((dz-86, dy-36, .72*(dz+dy-110)))
        side = skin & (a > 126)
        pigment(side & (lid < 4), (42, 55, 52))
        pigment(side & (lid < -6), (93, 114, 105))
        pigment(side & (lid < -6) & (abs(dz-64) < 6), (180, 171, 133), 137, 68)
        slot = z+77+.23*(y-507)
        vent = side & (abs(slot) < 96) & (abs(y-507) < 46)
        pigment(vent, (41, 52, 52))
        pigment(vent & ((slot+96) % 32 < 13), (101, 117, 105), 144, 60)
        hinge = (abs(y-285) < 7) & (abs(z-463) < 38)
        pigment(skin & hinge, (213, 169, 92), 139, 63)
        pigment(skin & (abs(y-256) < 6) & (z < 610) & (z > -300), (55, 67, 64))
    else:
        glass = (z > 301) & (z < 1051) & (a < 98) & (rough < 130) & (b > r+5)
        fin = (y > 409) & (z < -712)
        skin = ((y > 101) & (g > 63) & (r > 63) & ~glass) | fin
        rgb[skin] = rgb[skin]*[1.072, 1.024, .97]+[5, 3, 2]
        # A stepped rust cuff folds around both clipped outer tips. Carry its
        # cream pinline onto the fin, keeping the bent wing's existing joints.
        tip = skin & (a > 510) & (z > -590)
        d = a+.24*z-569
        pigment(tip & (d > 0), (102, 73, 57))
        pigment(tip & (d > 44), (70, 68, 57))
        pigment(tip & (abs(d+6) < 10), (216, 195, 150))
        pigment(fin, (82, 81, 65))
        pigment(fin & (y > 576), (103, 70, 49))
        pigment(fin & (abs(y-598) < 8), (214, 189, 143))
        pigment(fin & _stencil('56', 3.5-(z+1164)*np.sign(x)/19, (557-y)/19), (226, 207, 170))
        # A rebated access panel, with the painted latch toward the front.
        dz, dy = abs(z-409), abs(y-236)
        hatch = skin & (a > 185) & (dz < 92) & (dy < 53) & (dz+dy < 132)
        pigment(hatch, (72, 73, 56), 196)
        pigment(hatch & (dz < 82) & (dy < 43), (127, 120, 87))
        pigment(hatch & (z > 457) & (z < 476) & (dy < 12), (203, 179, 119), 134, 62)
        # Long double seam and staggered catches down the painted spine.
        spine = skin & (y > 370) & (z > -783) & (z < 294)
        pigment(spine & (abs(a-39) < 4), (76, 72, 58), 189)
        pigment(spine & (abs(a-28) < 5) & (abs((z+42) % 151-75) < 12), (191, 178, 135), 125, 78)

    # Restrained material wear, aligned to the section breaks rather than noise
    # over the whole image. No change to the donor's normal and occlusion maps.
    section = z+.22*y if tiger else z-.23*a
    seams = (-833, -286, 74, 386, 652) if tiger else (-939, -623, -127, 254, 836)
    joins = np.minimum.reduce([abs(section-j) for j in seams])
    groove = np.exp(-np.square(joins/5))
    rubbed = (joins > 6) & (joins < 15) & (grain > .18)
    rgb[skin] += (4*drift+4*grain-30*groove+30*rubbed)[skin, None]
    rough[skin] += (8*drift+7*grain+24*groove-31*rubbed)[skin]
    surface[skin & rubbed, 2] = 73

    if glass.any():
        # Opaque smoked glass with a soft sky band and a cooler rolled rim.
        width = 78 if not tiger and not cobra else 106
        crown = (1-a/width).clip(0, 1)
        horizon = y-(335 if cobra else 401 if tiger else 305)-.12*(z-600)
        sheen = .14+.50*crown+.31*np.exp(-np.square(horizon/34))+.11*np.sin(.021*z+.029*y)
        tint = [152, 116, 82] if cobra else [104, 144, 123] if tiger else [104, 133, 135]
        rgb[glass] = [23, 39, 45]+sheen[glass, None]*tint
        rough[glass] = 47+19*(1-crown[glass])
        surface[glass, 2] = 32
    paint[at] = np.rint(coat).clip(0, 255)
    detail[at] = surface
    if not cobra:
        def swatch(color):
            i = np.argmin((r-color[0])**2+(g-color[1])**2+(b-color[2])**2)
            return (np.array((at[1][i], at[0][i]))+.5)/len(paint)
        _framing(group, swatch((107, 121, 107) if tiger else (87, 75, 57)), swatch((42, 55, 52)), tiger)


def finish(row, glb, nodes, pages, layer):
    if row['kind'] in ('Recon', 'Loiter', 'FPV'):
        _survey(row, nodes, *pages.layers[layer-1])
    elif row['credit'] in ('aviation-tiger', 'aviation-phantom', 'aviation-cobra'):
        body = nodes['Body']
        if row['credit'] == 'aviation-cobra':
            for s in body:
                name = glb.material(s.material)['name']
                if name in ('Glass', 'Body'):
                    _crew(row['credit'], body, s, *pages.layers[layer-1], glazing=name == 'Glass')
        else:
            _crew(row['credit'], body, body[0], *pages.layers[layer-1])
