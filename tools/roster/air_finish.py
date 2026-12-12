"""Fieldglass paint shop. Work on the cook's fitted charts, never the source GLBs.

The survey editions share a design language, not a texture allocation. Crewed
aircraft get pigment, relief and glazing in the miniature's neutral pose, across
the seams of the artist's chart. All added trim travels with the fixed body.
"""
import numpy as np


# Enamel, inset, tape and accent. Letters identify fictional paint editions;
# the inventory numbers already on the glider and flying wing remain intact.
EDITIONS = {
    'NATO':   ((105, 119, 128), (49, 61, 67), (184, 179, 156), (164, 126, 82), 'A'),
    'China':  ((136, 150, 139), (50, 74, 70), (178, 181, 159), (156, 135, 88), 'J'),
    'Russia': ((77, 91, 106), (42, 53, 66), (158, 173, 179), (108, 134, 148), 'R'),
    'Iran':   ((151, 127, 94), (73, 70, 53), (191, 172, 128), (134, 81, 58), 'S'),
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


def _mold(lid, letter, delta):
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
    if delta:
        # Flare the skirt, not the crown or its catches. The long blue
        # haunches, forward jade shield, square frost saddle and waisted
        # sandstone shell all use the same seven seated transverse sections.
        flare = {
            'A': (0, .74, .68, .41, .18, .04, 0),
            'J': (0, .03, .15, .53, .56, .18, 0),
            'R': (.29, .55, .51, .48, .41, .17, 0),
            'S': (0, .63, .17, .07, .33, .19, 0),
        }[letter]
        p[:, :, 0] *= 1+np.asarray(flare)[:, None]*np.clip((.95-crown)*1.65, 0, 1)
        lid.position[(count+2)*12:] = p[:, [0, -1]].reshape(-1, 3)
    lid.position[count*12:(count+2)*12] = p[[0, -1]].reshape(-1, 3)
    # Both cut ends used to sample one dark texel. Turn the existing hem
    # onto the caps, from the rubber bed to the matching enamel just inside
    # each strap. Keep the bottom on the original constant swatch.
    origin, size = lid.uv.min(0), np.ptp(lid.uv, axis=0)
    for i, ring in enumerate((p[0], p[-1])):
        u = .5+.28*ring[:, 0]/abs(ring[:, 0]).max()
        v = .013+.11*(ring[:, 1]-ring[0, 1])/np.ptp(ring[:, 1])
        start = (count+i)*12
        lid.uv[start:start+12] = origin+size*np.column_stack((u, v if i else 1-v))
    along, across = np.gradient(p, axis=(0, 1))
    lid.normal[:count*12] = _unit(np.cross(along, across)).reshape(-1, 3)
    return p


def _scout_edges(group, letter):
    """Refit the fixed outer panels in place, including the split UV edges.
    Transport the normals with each fold. Keep the roots and span endpoints.
    """
    if letter in ('A', 'S'):
        s = group[0]
        x, y, z = s.position.T*1000
        nx, ny, nz = s.normal.T
        outer = (abs(x) > 159) & (z > 29)
        t = (abs(x[outer])-159)/376
        rise, sweep, pinch = (29, -59, .15) if letter == 'A' else (7, 17, .36)
        dz = sweep-pinch*(z[outer]-110)
        s.position[outer, 1] += .001*t*rise
        s.position[outer, 2] += .001*t*dz
        nz[outer] /= 1-pinch*t
        nx[outer] -= np.sign(x[outer])*(ny[outer]*rise+nz[outer]*dz)/376
        # Kick out just the upper ears of the twin fins. Their roots and
        # the transverse member keep the donor's original common seam.
        ear = (z < -398) & (y > 162)
        t = (y[ear]-162)/72
        rake = (33 if letter == 'A' else -15)*np.sign(x[ear])
        s.position[ear, 0] += .001*t*rake
        ny[ear] -= nx[ear]*rake/72
        s.normal = _unit(s.normal)
    else:
        # The long triangles at the straight trailing seam span both tips.
        # Shape only the free, rounded lip and the outer ends of the V.
        for i, s in enumerate(group[1:4]):
            x, _, z = s.position.T*1000
            if i == 0:
                start, length = 295, 255
                slope = -.41 if letter == 'J' else .16
                dz = slope*np.maximum(z-194, 0)
                slope = np.where(z > 194, slope, 0)
            else:
                start, length = 6, 85
                slope = -.38 if letter == 'J' else .16
                dz = 9+slope*(z+406)
            t = np.maximum(0, abs(x)-start)/length
            s.position[:, 2] += .001*t*dz
            s.normal[:, 2] /= 1+slope*t
            s.normal[:, 0] -= np.where(t > 0, np.sign(x)*dz/length, 0)*s.normal[:, 2]
            s.normal = _unit(s.normal)


def _dress_edges(s, moved):
    # Only the hard-edged chamfers move. Average the incident faces within
    # each donor smoothing island; don't weld the printed returns together.
    a, b, c = s.position[s.faces].transpose(1, 0, 2)
    normals = np.zeros_like(s.normal)
    face = _unit(np.cross(b-a, c-a))
    for corner in s.faces.T:
        np.add.at(normals, corner, face)
    s.normal[moved] = _unit(normals[moved])


def _winglets(s, letter):
    # Only four corners per fixed end plate. Stay inside the overall bounds
    # and clear of the thin shell return stitched into this same primitive.
    _, y, z = s.position.T*1000
    upper = y > 166
    lower = (y < 90) & (z > -200)
    back, front, run, toe = {
        'A': (187, 171, -143, -154),  # long cut-back
        'J': (195, 158, -186, -133),  # high trailing crest
        'R': (185, 185, -123, -120),  # broad square return
        'S': (164, 191, -162, -169),  # peaked shoulder
    }[letter]
    s.position[upper, 1] = .001*np.where(z[upper] < -220, back, front)
    s.position[upper & (z > -220), 2] = .001*run
    s.position[lower, 2] = .001*toe
    _dress_edges(s, upper | lower)


def _racer(group, letter, fitted, offset):
    """Fold a pair of short cheek skins around the existing carbon deck.
    Each closes on itself below the deck lip. The unused half of this
    edition's paired resin chart holds the folded strip and enlarged lens.
    """
    shell = group[2]
    x, y, z = shell.position.T*1000
    roof, corner = y > 156, abs(x) > 44
    rise, bevel, stations = {
        'A': (6, 4, ((-122, 48, 94), (-76, 94, 112), (43, 75, 104), (112, 50, 95))),
        'J': (11, 9, ((-105, 49, 91), (7, 71, 103), (84, 97, 121), (119, 54, 97))),
        'R': (4, 2, ((-120, 57, 95), (-91, 88, 119), (86, 88, 119), (114, 57, 95))),
        'S': (8, 7, ((-105, 51, 96), (-20, 99, 110), (29, 93, 120), (110, 50, 94))),
    }[letter]
    shell.position[roof, 0] -= np.sign(x[roof])*bevel*.001
    shell.position[roof, 1] += .001*rise
    shell.position[roof, 2] -= .004*np.sign(z[roof]-135)
    shell.position[corner, 0] += .004*np.sign(x[corner])
    _dress_edges(shell, roof | corner)

    # Clockwise section looking from the front. Duplicate the inner edge
    # only for the UV seam. Four stations, 36 triangles per side incl. caps.
    rings = np.array([[(35, 93, z), (w-11, h, z), (w, h-16, z),
                       (.81*w, 53, z), (35, 43, z), (35, 93, z)] for z, w, h in stations])
    along, across = np.gradient(rings, axis=(0, 1))
    normals = _unit(np.cross(along, across))
    u = np.interp(rings[:, :, 2], rings[[0, -1], 0, 2], (8, 111))
    v = np.broadcast_to((6, 26, 35, 52, 56, 58), u.shape)
    tex = fitted(np.stack((u+offset, v), axis=-1).reshape(-1, 2))
    k = np.arange(24).reshape(4, 6)[:-1, :-1].reshape(-1, 1)
    sides = (k+[0, 6, 7, 0, 7, 1]).reshape(-1, 3)
    cap = np.array([(0, 1, 2), (0, 2, 3), (0, 3, 4)])
    # The end folds use face normals, not the interpolated side facing.
    faces = np.vstack((sides, cap+24, cap[:, ::-1]+29))
    ends = rings[[0, -1], :5].reshape(-1, 3)
    xyz = np.vstack((rings.reshape(-1, 3), ends))*.001
    normals = np.vstack((normals.reshape(-1, 3), np.repeat(((0, 0, -1), (0, 0, 1)), 5, axis=0)))
    tex = np.vstack((tex, tex[:5], tex[18:23]))
    for sign in (-1, 1):
        mirror = np.array((sign, 1, 1))
        group.append(type(shell)(xyz*mirror, normals*mirror, tex, faces if sign > 0 else faces[:, ::-1],
                                 shell.material, shell.node))

    # The circular insert used to cover less than five texels. Its front
    # disk has a separate UV seam from the black barrel and bevel.
    insert = group[10]
    x, y, z = insert.position.T*1000
    pane = (insert.normal[:, 2] > .8) & (z < 157)
    center = (offset+32, 92)
    insert.uv[pane] = fitted(center+1.98*np.column_stack((x[pane]-16, 128-y[pane])))
    return center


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
    kind = row['kind']
    rings = _mold(lid, letter, kind == 'Loiter')
    def fitted(coords):
        return (coords*(239/240)+[left+8.5, top+8.5])/len(paint)
    y, x = (np.indices((256, 256), dtype='f4')-7.5).clip(.5, 239.5)
    # Use the old pigment's value as a transfer plate. Preserve printed marks,
    # seam shadow, straps, weave, abrasions and the artist's tangent normals.
    value = paint[block][:, :, 1].astype('f4')
    relief = np.zeros_like(value)

    def dye(mask, color, mid, lift=0., rough=177):
        coat[mask, :3] = color+(value[mask, None]-mid)*.72
        coat[mask, 3] += (rough-coat[mask, 3])*.63
        relief[mask] = lift

    def ribbon(at, span, lead, depth, lower, stations):
        # Local coordinates follow the *actual* edge and the existing rear
        # seam. Distance across the chord is in fitted texels, not UV rows.
        c, mat = coat[at], surface[at]
        rgb = c[:, :3]
        chord = (lead/depth).clip(0, 1)
        textile = (value[at]-120)*.38
        def glaze(mask, color, opacity):
            rgb[mask] += opacity*(color+textile[mask, None]-rgb[mask])

        # Keep the survey markings, but make the largest changes of value
        # different lots of fabric. The small cuffs are worn transfer ink.
        if letter == 'A':
            d = span-.59-.068*chord
            glaze((span < .25) & (lead > 4), ink, .33)
            glaze(d > 0, ink, .52)
            glaze((d > 0) & (d < .039), tape, .72)
            glaze(abs(d-.082) < .013, flash, .80)
        elif letter == 'J':
            d = span-.44-.32*chord
            glaze(d > 0, ink, .67)
            glaze((span < .36-.16*chord) & (lead > 4), tape, .39)
            glaze((abs(d+.024) < .011) & (chord < .57), flash, .67)
            glaze((span > .90) & (lead > 4), tape, .44)
        elif letter == 'R':
            d = span+.085*chord
            glaze(d > .69, tape, .63)
            glaze(d > .96, ink, .68)
            glaze((span > .27) & (span < .49) & (chord < .62), flash, .52)
        else:
            d = span-.51-.34*abs(chord-.48)
            glaze(d > 0, ink, .48)
            glaze((d > 0) & (d < .078), flash, .89)
            glaze(abs(d-.083) < .012, tape, .64)
        if kind == 'Loiter':
            # Cut the central fabric to match the flared skirt. Keep the
            # outer cuffs and the badge and inventory areas clear of this.
            if letter == 'A':
                seam = span-.19-.19*chord
            elif letter == 'J':
                seam = span-.44+.31*chord
            elif letter == 'R':
                seam = span-.34+.11*(chord > .54)
            else:
                seam = span-.22-.32*abs(chord-.46)
            shoulder = (lead > 4) & (lead < depth-3)
            glaze(shoulder & (seam < 0), ink, .47)
            glaze(shoulder & (abs(seam) < .019), flash, .86)
            glaze(shoulder & (abs(seam-.037) < .009), tape, .82)

        # The underside is chalkier, the roots dirtier. Run a brushed lip,
        # compression marks and a narrow shadow along the donor's joins.
        rib = 108*np.minimum(abs(span-stations[0]), abs(span-stations[1]))
        aft = lead-depth
        gap = np.minimum.reduce((rib, abs(lead-3.9), abs(aft)))
        joint = _soft(gap, .79)
        scuff = np.sin(81*span+chord)*np.cos(163*span-3*chord)
        lip = _soft(lead-1.5, 1.46)*(.8+.2*scuff)
        rub = _soft(gap-1.6, .87)*(.7+.3*scuff)
        wash = _soft(aft-2.8, 4.5)+.84*_soft(rib, 3.8)
        fade = 6*np.sin(17*span+2*chord)+4*scuff-16*_soft(span-.13, .097)
        rgb += (fade+15*lower-11*wash-24*joint+15*rub+24*lip)[:, None]
        c[:, 3] += 12*wash+16*joint-55*lip-22*rub
        mat[:, 2] = np.maximum(mat[:, 2], 53*lip+27*rub)
        mat[:, 3] = mat[:, 3]*(1-.19*joint-.07*wash)
        coat[at], surface[at] = c, mat
        relief[at] = .32*lip+.16*rub-.53*joint

    if kind == 'Loiter' or row['credit'] == 'twinboom':
        # Keep the existing moving surface. Unstack just the twin's black
        # islands into the spare strip below its paint; the other prop is
        # already projected lengthwise. No body paint crosses a moving seam.
        if kind == 'Recon':
            prop = next(nodes[m['node']][0] for m in row['parts'] if m['joint'] == 'prop')
            px, py, _ = prop.position.T*1000
            prop.uv = fitted(np.column_stack((94+.58*(px-.7), 220+.69*(py-123.4))))
            run, across = abs(x-94)/81, (y-220)/13
            strip = (y > 197) & (x < 185)
        else:
            run, across = abs(x-44)/36, (y-221)/9
            strip = (y > 204) & (x < 85)
        # Graphite weave, turned alloy edge, paired copper ferrules and
        # weathered linen tip. Match the returns on either face.
        rim = _soft(abs(across)-.75, .19)
        coat[strip, :3] = [60, 68, 69]+(26*rim[strip]+9*across[strip])[:, None]
        coat[strip, 3] = 153-37*rim[strip]
        surface[strip, 2] = 47+69*rim[strip]
        cuff = strip & ((abs(run-.24) < .036) | (abs(run-.83) < .046))
        coat[cuff, :3] = flash
        coat[strip & (run > .92), :3] = np.multiply(tape, .82)
        boss = strip & (run < .16)
        coat[boss] = (115, 116, 102, 109)
        surface[boss, 2] = 127
        relief[cuff] = .32

    if kind == 'FPV':
        second = letter in ('J', 'S')
        u = x-120*second
        resin = (u < 117) & (u > 3) & (y < 116) & (value > 80)
        resin &= abs(coat[:, :, 0]-coat[:, :, 2]) > (25 if second else 9)
        dye(resin, field, 128, rough=160)
        # Keep the carbon and the dark bezel, not a solid block of bright
        # resin. These are the two offset halves of the donor's shared map.
        arm = resin & (u > 12) & (u < 41) & (y > 90) & (y < 106)
        band = u+.5*(y-98)
        dye(arm & (band > 30), ink, 111, .14)
        dye(arm & (abs(band-29) < 1.45), flash, 122, .24)
        # Roll a colored brow over the original stepped camera box, leaving
        # the square black bezel and the offset lens on their own islands.
        face = (abs(u-14.6) < 8.3) & (abs(y-57.8) < 13.1)
        dye(face, ink, 78, rough=161)
        brow = (abs(u-31.5) < 6.1) & (abs(y-58.2) < 13.6)
        dye(brow, field, 113, rough=151)
        dye(brow & (abs(u-35) < 1.2), tape, 120, .22)
        dye(face & (y > 61) & (abs(u-13.9) < 4.8), field, 92, .17)
        dye(face & (y > 63) & (abs(u-14) < 1.6), flash, 91, .33)
        rim = (abs(u-11.45) < 6.8) & (abs(y-81) < 6.7)
        dye(rim, ink, 76, .19, 123)
        surface[rim, 2] = 76
        offset = 120*(not second)
        lens_x, lens_y = _racer(nodes[name], letter, fitted, offset)
        a = x-offset
        # The eight-texel page inset puts this split at packed row 72,
        # between mip-3 blocks. Extend the cheek through its last block;
        # the lens gets a separate 64x56 cell in this unused resin half.
        panel = (a >= 0) & (a < 120) & (y < 64)
        coat[panel, :3] = field
        coat[panel, 3] = 159
        surface[panel] = (128, 128, 21, 245)
        if letter == 'A':
            shape = a-.34*y-26
        elif letter == 'J':
            shape = 88-a-.45*y
        elif letter == 'R':
            shape = abs(a-59)-34
        else:
            shape = a-22-1.26*abs(y-24)
        sill = panel & ((shape < 0) | (y > 34))
        coat[sill, :3] = ink
        coat[panel & (abs(shape-4) < 3), :3] = flash
        coat[panel & (abs(shape-10) < 1.6) & (y < 35), :3] = tape
        edge = panel & ((abs(y-25) < 1.7) | (abs(y-49) < 1.5))
        coat[edge, :3] = np.multiply(tape, .78)
        coat[edge, 3] = 116
        surface[edge, 2] = 99
        relief[edge] = .42
        grille = panel & (abs(y-41) < 4.3) & (abs(a-57) < 28)
        coat[grille, :3] = [29, 36, 39]
        ribs = grille & ((a+.45*y) % 9 < 3.4)
        coat[ribs, :3] = field
        relief[grille & ~ribs] = -.49
        for cx in (17, 101):
            stud = panel & (np.hypot(a-cx, y-17) < 3.6)
            coat[stud] = (63, 70, 68, 122)
            coat[stud & (abs(a-cx) < 1.5), :3] = tape
            relief[stud] = -.27

        dx, dy = (x-lens_x)/20, (y-lens_y)/20
        lens = np.hypot(dx, dy)
        # Carry the bezel and its material through the corners too; circular
        # padding alone leaves resin in the diagonal filter footprints.
        pane = (a >= 0) & (a < 64) & (y >= 64) & (y < 120)
        glint = _soft(dy+.44-.26*dx, .19)*_soft(dx+.27, .52)
        glass = _soft(lens-.76, .16)+1.7*glint+.48*_soft(dy-.54, .27)
        coat[pane, :3] = [13, 24, 34]+glass[pane, None]*[42, 92, 105]
        coat[pane, 3] = 53
        surface[pane] = (128, 128, 25, 248)
        coat[pane & (lens > .91)] = (52, 57, 52, 132)
        coat[abs(lens-.92) < .056] = (159, 156, 119, 91)
    elif row['credit'] == 'twinboom':
        # The original upper and lower skins, vertical returns and boom
        # sides all run in different directions. Paint them in model space
        # to carry the same cuff around a corner without turning the grain.
        (iy, ix), (sx, sy, sz), _, _ = _pixels(nodes[name][0], len(paint))
        at = iy-top, ix-left
        a = abs(sx)
        enamel = (x < 190) & (y < 190) & (value > 53)
        dye(enamel, field, 131)
        enamel = enamel[at]  # leave both black bands and recesses intact
        wing = enamel & (sz >= 29) & (sz <= 196) & (a > 54) & (sy >= 107)
        ribbon(tuple(k[wing] for k in at), a[wing]/535, (194-sz[wing])*.19,
               23., sy[wing] < 115, (.35, .635))
        c = coat[at]
        # Dipped nose, graphite lower sill, cuffs on the narrow rails and
        # worn tops on both upright tails. Keep the source's paint cracks.
        hull = enamel & (a < 56)
        rail = enamel & (a > 128) & (sz < 29) & (sz > -398)
        tail = enamel & (sz < -398)
        return_edge = np.minimum(abs(sz+63), abs(sz+364))
        dark = ((hull & ((sz > 410) | (sy < 63))) | (rail & (return_edge < 18))
                | (tail & ((sy > 188) | (sz < -456))))
        c[dark, :3] += .71*(ink-c[dark, :3])
        c[dark, 3] = 146
        recess = (hull*_soft(sz-303, 6)+rail*_soft(return_edge-18, 7)+tail*_soft(sz+454, 5))
        c[:, :3] += (12*rail-29*recess-16*hull*_soft(sy-106, 14))[:, None]
        coat[at] = c
        relief[at] -= .48*recess
        _scout_edges(nodes[name], letter)
    elif kind == 'Recon':
        a = abs(x-120)
        b = y-np.where(y < 42, 4, 46)
        marks = (x > 154) & (x < 181) & (y > 8) & (y < 27)
        dye(((y < 142) | (x < 51)) & (value > 86), field, 144)
        dye(marks & (x > 165) & (y > 11) & (value > 110), tape, 148)
        # Keep the printed 04 and the adjacent round cover. The lower half
        # has its own extrusion; it must meet the upper half at the nose.
        at = np.nonzero((y < 84) & ~marks & (value > 58))
        span = a[at]/116
        curve = 7.8*span**3.55
        ribbon(at, span, b[at]-curve, 25-curve, y[at] >= 42, (28/116, 66/116))
        tail = (x < 51) & (y > 145)
        dye(tail & (x > 34), ink, 68)
        dye(tail & (abs(x-31) < 1.4), flash, 176, .26)
        dye(tail & (y > 179) & (x < 29), ink, 101, -.16)
        ferrule = (y > 84) & (y < 141) & (abs(x-90) < 2.5)
        dye(ferrule, tape, 159, .18, 127)
        surface[ferrule, 2] = 89
        _scout_edges(nodes[name], letter)
    else:
        a = abs(x-120)
        b = np.where(y < 102, y-4, (y-106)*94/90)
        lead = b-.462*a
        depth = 53-.207*a
        # Preserve the donor's pale 27 and the dark seams. Keep the two
        # skins registered despite their different heights on the chart.
        number = (abs(x-204) < 7) & (abs(y-60) < 5.5) & (value > 144)
        wing = (y < 201) & (value > 59) & ~number
        dye(wing, field, 130)
        dye(wing & (lead >= depth), ink, 68, rough=153)
        at = np.nonzero(wing & (a < 102))
        ribbon(at, a[at]/116, lead[at], depth[at], y[at] >= 102, (.25, 71/116))
        du, dv = abs(x-204), abs(y-60)
        dye(wing & (du < 9) & (dv < 7) & (du+dv < 14), ink, 108, -.21)
        dye(wing & (a > 102), ink, 73)
        dye(wing & (abs(a-99) < 1.6), flash, 162, .19)
        _winglets(nodes[name][1], letter)
        # Wrap the same cut of enamel around the two fitted upright returns.
        # Keep the pale inventory number and the separate prop chart clear.
        fin = (x > 87) & (x < 159) & (y > 204) & (y < 238)
        sweep = x-124+{'A': .58, 'J': -1.1, 'R': 0., 'S': .92}[letter]*(y-220)
        coat[fin, :3] = ink
        coat[fin & (sweep > -4), :3] = field
        coat[fin & (abs(sweep-4) < 2.4), :3] = flash
        coat[fin & ((abs(sweep+4) < 1.3) | (y > 230)), :3] = tape
        coat[fin, 3] = 147
        relief[fin & (abs(y-218) < 1.1)] = -.32

        # Give the rectangular covers already in the fabric an inset tray,
        # raised hinge and recessed clasp rather than a barely visible loop.
        du, dv = a-51, b-.255*a-34
        box = np.maximum.reduce((abs(du)-8.6, abs(dv)-6, .7*(abs(du)+abs(dv)-12.5)))
        cover = wing & (box < 1.3)
        dye(cover & (abs(box) < .95), ink, 98, -.43, 175)
        inner = cover & (box < -1.1)
        coat[inner, :3] += .41*(ink-coat[inner, :3])
        dye(inner & (abs(dv+3) < 1.1), tape, 126, .44, 119)
        dye(inner & (abs(du) < 1.9) & (abs(dv-1.7) < 1.4), flash, 119, .36, 121)
        surface[inner, 2] = 61

    # Paint the lid in its own local chart. Keep all four catches, webbing and
    # mold shut lines; the inset is satin enamel with a harder rolled edge.
    uv = (lid.uv*len(paint)-[left+8.5, top+8.5])*240/239
    u, v = ((np.stack((x, y), axis=2)-uv.min(0))/np.ptp(uv, axis=0)).transpose(2, 0, 1)
    side = abs(u-.5)
    case = (side < .394) & (v > .05) & (v < .95) & (value > 68) & (value < 161)
    dye(case, field, 108, rough=164)
    # Set the stencil into a graphite plate between the raised straps.
    run = abs(v-.5)
    cut = np.maximum.reduce((side-.200, run-.222, side+run-.376))
    dye(case & (cut < 0), ink, 93, -.28, 146)
    dye(case & (abs(cut) < .018), field, 119, .23, 112)
    dye(case & (side > .31), ink, 83, .18, 172)
    plate = case & (cut < -.025)
    dye(plate & _stencil(letter, 20*(u-.46)+1.5, 18*(v-.5)+2.5), tape, 103, .12)
    dye(plate & (abs(u-.615) < .021) & (run < .118), flash, 97, .17)
    surface[case & (abs(cut) < .025), 3] = 192
    # The outer sidewalls, less legible than the crown at deployment zoom, have
    # dark rebated panels with glints on the proud lips in the inspection view.
    rebate = np.maximum(side-.405, abs(v-.50)-.187)
    flank = (side > .283) & (rebate < 0)
    dye(flank, ink, 99, -.36, 145)
    rib = flank & ((v+.23*side) % .076 < .029)
    dye(rib, field, 105, .47, 116)
    surface[rib, 2] = 81
    surface[flank & ~rib, 3] = 164
    roll = (side < .317) & (side > .270) & (abs(v-.5) < .385)
    coat[roll, :3] += 16
    coat[roll, 3] = 123
    surface[roll, 2] = 74
    # Broken highlights on raised paint edges, with a corresponding normal.
    dy, dx = np.gradient(relief)
    edge = np.hypot(dx, dy)
    coat[:, :, :3] += (edge*(13+28*np.sin(.81*x+.38*y)))[..., None]
    surface[:, :, :2] = np.rint(surface[:, :, :2]-36*np.stack((dx, dy), axis=2)).clip(0, 255)
    paint[block] = np.rint(coat).clip(0, 255)

    # Raise the actual straps over the changed mold, including the angled
    # shoulders. Endpoints are buried in the sidewall at both ends of each band.
    def point(c, d):
        texel = uv.min(0)+np.ptp(uv, axis=0)*[c, d]
        return fitted(texel)
    for v0 in (.19, .81):
        z0 = (1-v0)*rings[-1, 0, 2]+v0*rings[0, 0, 2]
        j = np.searchsorted(rings[:, 0, 2], z0)
        lo, hi = rings[j-1], rings[j]
        band = (lo+(hi-lo)*((z0-lo[0, 2])/(hi[0, 2]-lo[0, 2])))*1000
        band[[1, 10], 0] *= .84
        _bead(nodes[name], point(.123, .5), band[1:11], 3.9, (0, 0, 1))
        _bead(nodes[name], point(.212, .5), band[4:8]+[0, 3, 0], 2.4, (0, 0, 1))
    if kind != 'FPV':
        for j in (2, 9):
            rail = rings[:, j]*1000
            rail[[0, -1], 0] *= .64
            _bead(nodes[name], point(.123, .5), rail, 3.3, (1, 0, 0))


def _pixels(s, edge, source_uv=None):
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
    n = np.einsum('ij,ijk->ik', w, s.normal[s.faces[i]])
    sample = y, x
    if source_uv is not None:
        uv = np.einsum('ij,ijk->ik', w, source_uv[s.faces[i]])
        sx, sy = (uv.T*edge).astype(int)
        sample = sy, sx
    return (y, x), p.T*1000, _unit(n).T, sample


def _extrude(s, at, paint, detail, *, split=False):
    """Carry finished texels through the eight-pixel mip guard. Restrict each
    nearest-point search to one reserved chart, not the surrounding page.
    """
    from scipy.ndimage import distance_transform_edt

    if split:
        # _unfold's top, bottom and profile. The strip from x=464 is reserved
        # for glass and controls, and the source swatches start at y=496.
        cells = (np.s_[:376, :232], np.s_[:376, 232:464], np.s_[376:496, :464])
    else:
        # Both the fitted workshop window and the repacked narrow strip have
        # at least eight pixels of their own on every side of the UV bounds.
        x0, y0 = np.floor(s.uv.min(0)*len(paint)-8).astype(int)
        x1, y1 = np.ceil(s.uv.max(0)*len(paint)+8).astype(int)
        cells = (np.s_[y0:y1, x0:x1],)
    empty = np.ones(paint.shape[:2], dtype=bool)
    empty[at] = False
    for cell in cells:
        gap = empty[cell]
        nearest = distance_transform_edt(gap, return_distances=False, return_indices=True)
        source = tuple(nearest[:, gap])
        for page in (paint, detail):
            tile = page[cell]
            tile[gap] = tile[source]


def _bead(group, uv, path, radius, across, *, closed=False):
    """Rounded metal welt. Ends bed into the cabin. Sample existing paint as a
    swatch, so even close inspection needs no new chart, joint or material.
    """
    p = np.asarray(path)
    # A closed path has no repeated endpoint. Its first and last sections use
    # the same centered differences as every other pair, including at the seam.
    axis = _unit(np.roll(p, -1, axis=0)-np.roll(p, 1, axis=0) if closed else np.gradient(p, axis=0))
    u = _unit(np.cross(axis, across))
    v = np.cross(axis, u)
    theta = np.arange(6)[:, None]*(np.pi/3)
    n = u[:, None]*np.cos(theta)+v[:, None]*np.sin(theta)
    xyz = ((p[:, None]+radius*n)*.001).reshape(-1, 3)
    k = np.arange(len(xyz) if closed else len(xyz)-6)
    j = k+1-6*(k % 6 == 5)
    next_k, next_j = k+6, j+6
    if closed:
        next_k[-6:] -= len(xyz)
        next_j[-6:] -= len(xyz)
    faces = np.column_stack((k, j, next_j, k, next_j, next_k)).reshape(-1, 3)
    src = group[0]
    group.append(type(src)(xyz, n.reshape(-1, 3), np.broadcast_to(uv, (len(xyz), 2)), faces, src.material, src.node))


def _bubble(s):
    """Fair the angular amber insert, including its two end caps. Bisect the
    existing triangles on their own charts so the painted UV seams survive.
    Leave the bed where it meets the molded body.
    """
    x, y, z = s.position.T*1000
    select = ((abs(x) < 80) & (y > 355) & (z > 165) & (z < 681))[s.faces].all(1)
    corners = s.faces[select]
    # Blend the long planar shoulders across their split paint seams. Only
    # coincident exterior corners participate; retain the fin and hard lips.
    shell = np.flatnonzero((abs(x) < 181) & (y > 227) & (y < 444) & (z > -925) & (z < 1050))
    shell = np.setdiff1d(shell, corners)
    points, group = np.unique(s.position[shell].round(6), axis=0, return_inverse=True)
    blend = np.zeros_like(points)
    np.add.at(blend, group.ravel(), s.normal[shell])
    mean = _unit(blend)[group.ravel()]
    align = np.einsum('ij,ij->i', mean, s.normal[shell])
    keep = align > .49
    ids = shell[keep]
    s.normal[ids] = _unit(.46*s.normal[ids]+.54*mean[keep])

    edges, ix = np.unique(np.sort(np.stack((corners, np.roll(corners, -1, 1)), 2).reshape(-1, 2), 1),
                          axis=0, return_inverse=True)
    a, b, c = corners.T
    ab, bc, ca = ix.reshape(-1, 3).T+len(x)
    split = np.column_stack((a, ab, ca, ab, b, bc, bc, c, ca, ab, bc, ca)).reshape(-1, 3)
    s.faces = np.vstack((s.faces[~select], split))
    def bisect(arr):
        return np.vstack((arr, arr[edges].mean(1)))
    s.position = bisect(s.position)
    s.normal = _unit(bisect(s.normal))
    s.uv = bisect(s.uv)
    ids = np.unique(split)
    x, y, z = s.position[ids].T*1000
    stations = (166, 323, 466, 567, 680)
    bed = np.interp(z, stations, (355, 360, 370, 371, 355))
    high = np.interp(z, stations, (431, 504, 508, 483, 409))-bed
    width = np.interp(z, stations, (15, 55, 74, 70, 31))
    v = ((y-bed)/high).clip(0, 1)
    # Round the corners without pinching the flat crown or opening a crack
    # where an end cap meets its curved neighbors.
    s.position[ids, 0] = (2.4+(x-2.4)*(1-.30*v**3))*.001
    s.position[ids, 1] = (y+v*(6-12*((x-2.4)/width)**2))*.001
    slope = np.interp(z, stations, (-.54, -.19, .05, .41, .72))
    bulb = np.column_stack(((x-2.4)/width, v**2*1.15, slope*v))
    curved = (v > .015) & (abs(s.normal[ids, 2]) < .94)
    s.normal[ids[curved]] = _unit(.76*bulb[curved]+.24*s.normal[ids[curved]])


def _soft(d, width):
    return np.exp(-np.square(d/width))


# Crown, half-width, depths of the seat silhouettes, frame breaks, reflected
# tint. Coordinates here and below are thousandths of a *game* unit.
_LIGHTS = {
    'falcon': ([(166, 430), (323, 505), (466, 512), (567, 485), (680, 409)],
               73, (442,), (323, 566), (154, 139, 105)),
    'chengdu': ([(447, 356), (578, 394), (752, 392), (916, 307)],
                64, (661,), (470, 778), (87, 158, 179)),
    'flanker': ([(407, 305), (542, 339), (650, 354), (770, 343), (911, 281)],
                59, (674,), (547, 774), (112, 157, 177)),
    'phantom': ([(307, 385), (492, 424), (655, 421), (899, 358), (1043, 252)],
                80, (507, 774), (368, 643, 895), (100, 143, 137)),
    'apache': ([(638, 519), (706, 526), (829, 503), (1011, 427), (1073, 363)],
               99, (740, 926), (644, 839, 1013), (102, 168, 171)),
    'tiger': ([(327, 600), (460, 599), (592, 535), (746, 517), (807, 396)],
              105, (446, 667), (330, 586, 745), (93, 161, 147)),
    'hind': ([(751, 360), (820, 356), (895, 314), (981, 277), (1093, 216)],
             76, (832, 996), (770, 917, 1055), (114, 144, 173)),
    'cobra': ([(474, 425), (529, 448), (796, 439), (865, 421), (975, 308)],
              98, (602, 814), (514, 717, 875), (148, 128, 99)),
}


def _unfold(s, edge):
    """The blue twin-fin donor stacks unrelated triangles in one camouflage
    tile. Keep sampling the original pigment, but give top, bottom and profile
    separate projections before placing any position-dependent marks.
    """
    a, b, c = s.position[s.faces].transpose(1, 0, 2)
    n = _unit(np.cross(b-a, c-a))
    chart = np.where(abs(n[:, 1]) < .58, 2, n[:, 1] < 0)
    ids, tri = np.unique(s.faces+len(s.position)*chart[:, None], return_inverse=True)
    region, old = np.divmod(ids, len(s.position))
    s.position, s.normal = s.position[old], s.normal[old]
    s.faces = tri.reshape(-1, 3)
    source = s.uv[old]
    x, y, z = s.position.T*1000
    u = np.where(region == 2, 234+.147*z, 119+227*region+.111*x)
    v = np.where(region == 2, 480-.15*y, 192+.118*z)
    s.uv = np.column_stack((u, v))/edge
    return source


def _window(air, s, edge):
    # Unwrap the separate cabin inserts. The workshop and bronze cabins
    # retain their slots; the blue twin fin used a single constant swatch.
    # On the latter the glass and controls share a 48px strip, including
    # eight texels of extrusion at each edge, aligned to mip-3 blocks.
    if air == 'flanker':
        lo, hi = np.array((472.5, 32))/edge, np.array((503.5, 174))/edge
    else:
        lo, hi = s.uv.min(0), s.uv.max(0)
    x, y, z = s.position.T*1000
    # An angular wrap stays monotone down the sides, even on the rounded
    # insert where the lower lip curves *back* towards the centerline.
    outline, width = _LIGHTS[air][:2]
    arc = np.arctan2(x, y-np.interp(z, *zip(*outline))+.95*width)
    coords = np.column_stack((arc, z))
    s.uv = lo+(coords-coords.min(0))*(hi-lo)/np.ptp(coords, axis=0)


def _glass(air, p, coat, surface):
    # Opaque miniature glazing: dark coaming, seat backs, harness, helmet and
    # visor shapes behind a continuous curved reflection. The narrow specular
    # highlight comes from the game's lighting, not a painted white spot.
    x, y, z = p
    if air == 'hind':
        x = x+46
    outline, width, seats, frames, tint = _LIGHTS[air]
    h = (np.interp(z, *zip(*outline))-y).clip(0)
    arc = (abs(x)+.48*h)/width
    t = (z-outline[0][0])/(outline[-1][0]-outline[0][0])
    falloff = np.clip(1.17-.59*arc, .15, 1)
    coaming = _soft(arc-1.26, .105)+_soft(arc-.97, .046)*.68
    base = np.array([11, 18, 24])+falloff[:, None]*[11, 18, 20]
    base += coaming[:, None]*[28, 27, 23]
    u = (abs(x)+.24*h)/width
    for seat in seats:
        k = (z-seat)/width
        # Clipped seat corners and a dark surround keep the bright head below
        # the glass rather than sitting on the skin like a decal.
        back = (u < .70) & (k > -1.14) & (k < .61) & (u-k < 1.57)
        base[back] = [11, 20, 26]
        base[back & ((abs(k+.88) < .073) | (abs(u-.55) < .068))] = [69, 75, 69]
        straps = back & (abs(u+.18*k-.34) < .081) & (k > -.81)
        base[straps] = [116, 107, 80]
        d = np.hypot(u, .90*k)
        shell = (d < .455) & (k < .4)
        base[shell] = [58, 69, 68]+(1-d[shell, None]/.46)*[78, 79, 62]
        base[shell & (k > .115)] = [17, 38, 46]
        base[shell & (abs(k-.12) < .046)] = [127, 150, 146]
        base[(abs(k-.81) < .054) & (u < .24)] = [88, 147, 140]
        # The two steep cheek panes see the seat in profile, not from above.
        j = h/width-.84
        cheek = (u > .90) & (j > -.64)
        rest = cheek & (k > -.82) & (k < -.36+.33*j) & (j > -.35)
        base[rest] = [10, 14, 18]
        base[rest & (j < -.24)] = [86, 95, 87]
        side = cheek & (np.hypot(k, .92*j) < .44)
        base[side] = [51, 65, 66]-j[side, None]*[61, 62, 58]
        base[side & (k > .13) & (j > -.25)] = [12, 23, 32]
        base[side & (k > .16) & (abs(j+.17) < .045)] = [124, 156, 152]
        base[side & (np.hypot(k+.1, j-.03) < .15)] = [30, 40, 45]
    # A broad transmission window through the crown, a cool grazing band
    # bending down each cheek and a warmer bounce off the sill. Avoid thin
    # white glints that blink in and out of the narrowest fitted charts.
    cloud = arc-.72-.19*np.cos(4.6*t)-.11*x/width
    sky = _soft(cloud, .235)
    reflect = (.065+.17*falloff+.38*sky+.19*_soft(cloud-.18, .086)
               +.12*_soft(arc-.30+.19*t, .11)+.13*_soft(t-.80+.18*arc, .10))
    rgb = base*(.93-.27*sky[:, None])+reflect[:, None]*tint
    rgb += _soft(cloud-.17, .103)[:, None]*[9, 18, 26]
    rgb += _soft(arc-1.43+.15*t, .075)[:, None]*[33, 31, 24]
    line = np.minimum.reduce([abs(z-z0) for z0 in frames])
    # Carry the sky around the side lights. A dark, planar cheek used to
    # swallow both the pilot's profile and the lower edge of the glass.
    profile = np.clip((arc-.76)/.39, 0, 1)
    horizon = h/width-.60-.21*np.sin(5.4*t)+.09*x/width
    sheen = profile*(.13+.22*_soft(horizon, .34)+.13*_soft(horizon+.16, .074))
    rgb += sheen[:, None]*tint
    rgb += (profile*_soft(horizon-.51, .17))[:, None]*[23, 17, 9]
    seal = np.maximum(_soft(line, 8.5), .73*_soft(arc-1.68, .12))
    rgb *= (1-.68*seal)[:, None]
    rgb += (_soft(line-12, 5.1)+.7*_soft(arc-1.57, .059))[:, None]*[37, 37, 33]
    coat[:, :3] = rgb
    coat[:, 3] = 45+11*arc+9*sky+85*seal
    surface[:, :2] = 128
    surface[:, 2] = 15+17*reflect
    surface[:, 3] = 247-57*seal


def _metalwork(group, paint, detail, air):
    # Match the small rounded trim to actual loaded enamel and alloy texels.
    # No material slot, extra range, rotor copy or new animation socket.
    colors = paint.astype('f4')
    def swatch(color, metallic=14):
        d = colors-np.asarray(color, 'f4')
        score = np.einsum('ijk,ijk->ij', d, d)
        score += .32*(detail[:, :, 2].astype('f4')-metallic)**2
        score[colors[:, :, 3] == 0] = np.inf
        y, x = np.unravel_index(score.argmin(), score.shape)
        return (np.array((x, y))+.5)/len(paint)
    trim = swatch((119, 123, 107, 139), 54)
    if air in _PLATES:
        # Fold an alloy binding around the existing aft lips. Keep the
        # graphite donor's six flats and use a short hem on the pearl skin,
        # which is close to the assembly's triangle limit.
        centers, level, z, radius, count = {
            'falcon': ((2.4,), 302.5, -1318, 95, 6),
            'chengdu': ((0,), 185.3, -1271, 68, 10),
            'flanker': ((-151, 157.5), 95.8, -1199, 45, 12),
            'phantom': ((-69.8, 69), 172.8, -745, 62, 14),
        }[air]
        angle = np.arange(count)*(2*np.pi/count)
        for center in centers:
            path = np.column_stack((center+radius*np.cos(angle), level+radius*np.sin(angle),
                                    np.full(count, z)))
            _bead(group, trim, path, 5.5, (0, 0, 1), closed=True)
        if air == 'chengdu':
            return
        if air == 'flanker':
            for hand in (-1, 1):
                edge = [(28, 282, 465), (49, 273, 564), (57, 273, 642),
                        (56, 266, 761), (46, 259, 843), (29, 250, 909)]
                _bead(group, trim, np.array(edge)*[hand, 1, 1], 5.2, (1, 0, 0))
            return
    rubber = swatch((36, 43, 42, 183))
    metal = swatch((156, 149, 124, 110), 97)
    if air in ('tiger', 'phantom'):
        _framing(group, trim, rubber, air == 'tiger')
    if air == 'falcon':
        for z, width, top, sill in ((323, 54, 508, 422), (566, 70, 487, 414)):
            arch = [(2.4+width*x, sill+(top-sill)*h, z) for x, h in
                    ((-.88, -.08), (-.98, .20), (-.85, .58), (-.64, .84), (-.39, .97),
                     (0, 1.02), (.39, .97), (.64, .84), (.85, .58), (.98, .20), (.88, -.08))]
            _bead(group, rubber, arch, 7.6, (0, 0, 1))
        for side in (-1, 1):
            path = [(2.4+side*x, y, z) for x, y, z in
                    ((10, 423, 183), (54, 431, 319), (74, 427, 469), (69, 420, 567), (28, 384, 680))]
            _bead(group, trim, path, 7.5, (1, 0, 0))
    if air == 'apache':
        # Paired bright inner returns, just inside the workshop's dark seal.
        for side in (-1, 1):
            path = [(59, 510, 642), (64, 520, 690), (64, 517, 729), (64, 500, 827),
                    (65, 490, 854), (74, 417, 1010), (72, 360, 1072), (65, 353, 1070)]
            _bead(group, trim, np.array(path)*[side, 1, 1], 5.4, (1, 0, 0))
    if air == 'cobra':
        for side in (-1, 1):
            for path in ([(90, 418, 474), (87, 436, 528), (81, 431, 795), (84, 408, 859), (84, 294, 972)],
                         [(98, 304, 547), (108, 322, 550), (105, 291, 733), (104, 254, 941), (82, 296, 972)],
                         [(97, 291, 711), (106, 296, 711), (90, 431, 717), (71, 434, 717)]):
                _bead(group, trim, np.array(path)*[side, 1, 1], 6.8, (1, 0, 0))
            _bead(group, metal, np.array([(151, 12, 280), (161, 21, 316), (160, 22, 505), (151, 11, 554)])*
                  [side, 1, 1], 6, (1, 0, 0))
        _bead(group, rubber, [(1, 432, 794), (1, 437, 818), (1, 422, 863),
                              (1, 309, 975), (1, 294, 977)], 6.2, (1, 0, 0))
    if air == 'hind':
        for z, w, h, drop in ((899, 78, 318, 87), (1050, 68, 247, 74)):
            angle = np.linspace(-1.59, 1.59, 11)
            path = np.column_stack((-46+w*np.sin(angle), h-drop*(1-np.cos(angle)), z-13*np.cos(angle)))
            path[[0, -1], 0] = (-95, 3)
            _bead(group, rubber, path, 7, (0, 0, 1))
        for hand in (-1, 1):
            rim = [(58, 289, 780), (74, 272, 810), (73, 262, 850), (66, 253, 894),
                   (60, 243, 917), (68, 228, 956), (73, 210, 1022), (57, 188, 1059)]
            _bead(group, trim, np.array(rim)*[hand, 1, 1]+[-46, 0, 0], 6.7, (1, 0, 0))
    if air in ('tiger', 'apache'):
        # Sculpted sidewall stripe and stepped bright wheel boss on the flat
        # black wheels. Endpoints intentionally cross into the wheel and body.
        tiger = air == 'tiger'
        x, y, z, radius = (283, 80, 448, 48) if tiger else (200, 61, 599, 35)
        a = np.linspace(0, 2*np.pi, 16, endpoint=False)
        for side in (-1, 1):
            for r, offset, color, gauge in ((radius, 0, rubber, 8), (radius*.68, 2, trim, 8),
                                            (radius*.34, 4, metal, 10)):
                ring = np.column_stack((np.full_like(a, side*(x+offset)), y+r*np.sin(a), z+r*np.cos(a)))
                _bead(group, color, ring, gauge, (1, 0, 0), closed=True)
            if tiger:
                steps = [(103, 198, 383), (151, 175, 389), (231, 83, 454), (236, 80, 454)]
                _bead(group, trim, np.array(steps)*[side, 1, 1], 13, (1, 0, 0))
                rail = [(108, 239, 489), (150, 222, 515), (141, 219, 735), (104, 248, 740)]
                _bead(group, metal, np.array(rail)*[side, 1, 1], 7.5, (1, 0, 0))
            else:
                link = [(151, 62, 596), (151, 110, 668), (148, 171, 706), (135, 193, 706)]
                _bead(group, trim, np.array(link)*[side, 1, 1], 9, (1, 0, 0))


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


# Swept outer skins: chord edges and inboard, intermediate and outboard
# stations taken from the fitted artwork. Values are decorative cut lines.
_PLATES = {
    'falcon': ((268, 527, 778, 1042), (-91, -231, -376, -546), (-488, -515, -552, -587), 292, 351),
    'chengdu': ((170, 344, 566, 744), (55, -175, -446, -662), (-674, -675, -683, -686), 70, 177),
    'flanker': ((252, 478, 707, 944), (95, -117, -394, -685), (-593, -680, -762, -844), 79, 207),
    'phantom': ((209, 354, 580, 795), (344, 185, -72, -312), (-315, -347, -410, -482), 100, 231),
}


# Cabin side hatch (station, height, half-length, half-height) and the
# kicked-up lower paint edge at the tail, shoulder and front sill.
_CABINS = {
    'apache': ((392, 365, 97, 80), (254, 238, 207)),
    'tiger':  ((354, 332, 81, 59), (349, 304, 254)),
    'hind':   ((188, 251, 125, 91), (239, 156, 128)),
    'cobra':  ((106, 373, 105, 69), (198, 164, 127)),
}


def _panels(air, p, normal, skin, coat, surface):
    """Cut broad paint fields, then brush recesses and picked-out fasteners.
    Return a height field, not a high-contrast lighting direction in albedo.
    """
    x, y, z = p
    a = abs(x+46) if air == 'hind' else abs(x)
    rgb, rough = coat[:, :3], coat[:, 3]
    planes = air in _PLATES
    side = abs(normal[0]) > .52
    top = normal[1] > .47
    grain = np.sin(.24*x+.061*z+np.sin(.11*y))*np.cos(.19*y-.06*x)
    drift = np.sin(.013*z+.017*x+.025*y)+.54*np.sin(.044*x-.023*y)
    streak = np.sin(.16*a+.33*np.sin(.067*y)-.009*z)*np.cos(.065*x-.006*z)
    joint = np.zeros_like(x)
    bead = np.zeros_like(x)
    stain = np.zeros_like(x)

    def dye(mask, color, finish=159, metal=12, strength=1.):
        take = skin & mask
        rgb[take] += strength*(np.asarray(color)-rgb[take])
        rough[take] = finish
        surface[take, 2] = metal

    def cut(mask, d, run, width=5.2):
        # A seal darkens the recess and catches a broken lip with alternating
        # rivets. Carry the wash farther than the actual edge of the stamping.
        delta, lane = abs(d[mask]), run[mask]
        joint[mask] = np.maximum(joint[mask], _soft(delta, width))
        wash = _soft(delta, 19)
        stain[mask] = np.maximum(stain[mask], wash)
        pin = _soft(delta-12, 4.6)*_soft(lane % 42-21, 6.)
        bead[mask] = np.maximum(bead[mask], pin)

    if planes:
        span, front, rear, floor, ceiling = _PLATES[air]
        lip = np.interp(a, span, front)
        heel = np.interp(a, span, rear)
        wing = skin & (a > span[0]) & (a <= span[-1]) & (y >= floor) & (y <= ceiling)
        wing &= (z > heel-40) & (z < lip+60) & (abs(normal[1]) > .47)
        q = (lip-z)/(lip-heel)
        rib = np.minimum(abs(a-span[1]-.055*(z-heel)), abs(a-span[2]-.025*(z-heel)))
        cut(wing, rib, z)
        cut(wing, lip-z-24, a)
        cut(wing, (z-heel)-.19*(lip-heel), a)
        cut(wing & (a < span[2]), z-heel-.48*(lip-heel), a, 3.4)
        rgb[wing] += (np.where(q < .12, -16, np.where(q > .81, -14, 4))
                      +np.where(a > span[2], -10, 1)+4*streak)[wing, None]
        # A rubbed leading return and a dark, segmented walk strip just
        # outside the root. The strip follows the swept sheet, not a UV row.
        nose = lip-z
        rub = _soft(nose-11, 8.4)*(.77+.21*streak)
        rgb[wing] += rub[wing, None]*([165, 166, 157]-rgb[wing])
        rough[wing] -= 49*rub[wing]
        surface[wing, 2] += 85*rub[wing]
        # Roll the pale top lip down the thin vertical return. Keep the
        # broad upper panel, its walk strip and the hinge break legible.
        edge = ((a > span[0]+28) & (a < span[-1]-15) & (y >= floor) & (y <= ceiling)
                & (nose > -34) & (nose < 29) & (z > heel+39))
        facing = edge & (abs(normal[1]) <= .47)
        rgb[facing] += .49*([106, 116, 117]-rgb[facing])
        rough[facing] = 133
        surface[facing, 2] = 76
        stitch = edge & (normal[1] > .47) & (nose < 18)
        dye(stitch, (172, 173, 164), 128, 71, .42)
        dye(stitch & (abs(a-span[1]) < 15), (84, 90, 88), 159, 37, .76)
        distance = a-span[0]-.094*nose
        walk = wing & top & (q > .12) & (q < .80)
        strip = walk & (distance < 81) & (distance > -13)
        dye(strip, (44, 52, 52), 192, 6, .49)
        rgb[strip] += (9*drift+8*grain+8*streak)[strip, None]
        cut(walk, distance-82, z, 4.3)
        dye(walk & (abs(distance-94) < 5) & (q < .68), (179, 177, 151), 162, 14, .56)
        # Flush plates, a warm tab and interrupted white ink, differently scaled
        # from the larger, softer sheets of the earlier paint pass.
        xx = abs(a-(span[1]+span[2])*.5)
        dz = abs(z-heel-.32*(lip-heel))
        cover = np.maximum.reduce((xx-48, dz-24, .7*(xx+dz-61)))
        cut(wing, cover, a+z, 4.)
        dye(wing & (cover < -3), (70, 82, 84), 130, 53, .42)
        dye(wing & (cover < -4) & (xx < 12) & (dz < 8), (207, 171, 100), 112, 87)
        stripe = (a-span[1])+.22*(z-heel)
        dye(wing & (abs(stripe+49) < 6) & (z % 81 < 54), (186, 182, 161), 166, 12, .62)
        fin = skin & (y > ceiling+74) & (z < -579) & side
        body = skin & ~wing & ~fin & (a < (236 if air != 'flanker' else 276))
        section = z+.19*y-.11*a
        times = (-985, -721, -518, -205, 86, 275, 558, 841, 1065)
        cut(body, np.minimum.reduce([abs(section-j) for j in times]), a+y)
        cut(body & (z > -857) & (z < 294) & top, a-51-.027*z, z, 4.1)
        cut(body & (z > -650) & (z < 688) & side, y-ceiling+48+.055*z, z)
        spine = body & (z > -699) & (z < 214) & top
        dye(spine & (a < 36), (53, 69, 77), 143, 31, .26)
        dye(spine & (a < 36) & (abs((z+13) % 243-122) < 11), (143, 142, 126), 121, 73)
        # Darker enamel around the sill, and paired small gold and ivory
        # stencil bars below it. They read from either side of a banking pose.
        roof = _LIGHTS[air][0]
        sill = np.interp(z, *zip(*roof))-y
        canopy = body & (z > roof[0][0]-35) & (z < roof[-1][0]+55)
        fade = ((121-sill)/56).clip(0, 1)*((110-a)/33).clip(0, 1)
        fade *= (np.minimum(z-roof[0][0]+35, roof[-1][0]+55-z)/89).clip(0, 1)
        rgb[canopy] += (.42*fade[canopy, None])*([44, 55, 59]-rgb[canopy])
        # Faded shoulder sheets and a recessed arc around the coaming.
        # The change in finish runs through the split dorsal charts.
        shoulder = body & (z > -810) & (z < roof[-1][0])
        crown = ((normal[1]-.12)/.74).clip(0, 1)
        tone = 13*crown-9*(1-crown)+6*_soft(a-103, 36)*streak
        rgb[shoulder] += tone[shoulder, None]
        rough[shoulder] += (13*crown-9)[shoulder]
        edge = a-.085*(sill-64)-_LIGHTS[air][1]-21
        cut(canopy & (sill < 137) & (sill > 39), edge, z, 5.6)
        panel = canopy & side & (abs(z-_LIGHTS[air][2][0]) < 62)
        dye(panel & (abs(sill-149) < 7), (194, 154, 82), 135, 52)
        dye(panel & (abs(sill-171) < 5) & (z % 34 < 23), (207, 203, 178))
        if air in ('falcon', 'flanker'):
            # Short paired dark combs on graphite, long and widely set on blue.
            center, rake, start, length = (83, .46, 212, 81) if air == 'falcon' else (148, -.21, 418, 119)
            slats = spine & (abs(a-center) < 24) & (abs(z+start+rake*a) < length)
            dye(slats, (47, 54, 59), 185, 14, .86)
            dye(slats & ((z+rake*a) % 27 < 10), (160, 159, 145), 107, 115)
        else:
            # Pearl has one recessed shield. The earth finish has two brushed
            # panels each with a warm latch and a dark chamfered edge.
            du, dv = abs(a-(0 if air == 'chengdu' else 89)), abs(z+193)
            plate = np.maximum.reduce((du-37, dv-115, .70*(du+dv-126)))
            cut(spine, plate, a+z, 5.)
            dye(spine & (plate < -4), (69, 84, 87), 134, 52, .36)
            dye(spine & (plate < -9) & (abs(dv-69) < 8), (189, 161, 107), 117, 91)
        dye(body & (z < -812) & (y < ceiling), (81, 79, 79), 116, 132, .42)
        cut(fin, z+.32*y+833, y, 5)
        if air == 'falcon':
            sweep = a+.44*z-611
            dye(wing & (sweep > -62), (82, 99, 110), 155, 24, .77)
            dye(wing & (abs(sweep+57) < 11), (161, 157, 129), 144, 47)
            dye(wing & (abs(sweep+26) < 9), (154, 124, 78))
            dye(fin & (y > 727), (76, 88, 99), strength=.76)
            dye(fin & (abs(y-737) < 11), (172, 142, 83))
            dye(fin & _stencil('A3', 3.5-(z+922)*np.sign(x)/23, (690-y)/23), (202, 207, 192))
        elif air == 'chengdu':
            dye(wing & (a+.39*z > 382), (67, 93, 104), 151, 18, .61)
            dye(wing & (abs(a+.39*z-392) < 8), (187, 157, 97), 147, 54)
            dye(fin & _stencil('J8', 3.5-(z+1063)*np.sign(x)/20, (520-y)/20), (64, 88, 96))
        elif air == 'flanker':
            dye(wing & (q < .11), (167, 177, 177), 152, 24, .64)
            dye(wing & (abs(a-812+.073*z) < 43), (69, 88, 107), strength=.74)
            dye(wing & (abs(a-783+.073*z) < 12), (205, 207, 190))
            dye(fin & (y > 521), (50, 68, 83), strength=.76)
            dye(fin & (abs(y-540) < 13), (175, 190, 194))
            dye(fin & _stencil('88', 3.5-(z+872)/18, (468-y)/18), (198, 209, 210))
    else:
        # Keep the donor's camouflage as the dominant marking; carry the cabin
        # coaming seam into the tail, broken by doors and framed roof grilles.
        section = z+.21*y
        positions = (-889, -682, -377, -143, 88, 334, 596, 827)
        cut(skin, np.minimum.reduce([abs(section-j) for j in positions]), y+a, 5.6)
        (center, level, length, height), sill = _CABINS[air]
        low = y-np.interp(z, (-841, 0, 888), sill)
        cheek = skin & (a < 215) & (z < 1047) & (abs(normal[0]) > .29)
        cut(cheek, low, z)
        cut(skin & top & (z < -219), a-26, z)
        # Thin matte lower coat with a turned bright rim. Dust collects
        # just above it and on the inward face of the door rebate.
        keel = cheek & (low < 0)
        dye(keel, (48, 56, 52), 189, 6, .32)
        dust = _soft(low-16, 14)*(.75+.23*drift)
        rgb[cheek] += dust[cheek, None]*[18, 16, 11]
        tile = cheek & side & (z > -270) & (z < 613)
        dz, dy = abs(z-center+.12*(y-level)), abs(y-level)
        hatch = np.maximum.reduce((dz-length, dy-height, .7*(dz+dy-length-height+24)))
        cut(tile, hatch, z+y, 5.9)
        dye(tile & (hatch < -8), (56, 67, 61), 154, 29, .23)
        dye(tile & (dz < 26) & (abs(dy-height+19) < 8), (168, 155, 114), 119, 95)
        # The broad upper shell is visible behind the turning blades.
        # Bed the shoulder into the roof instead of a bright continuous slab.
        roof = skin & top & (z > -366) & (z < _LIGHTS[air][0][0][0]) & (a < 232)
        seam = a-.045*z-_LIGHTS[air][1]
        cut(roof, seam, z, 6.)
        rgb[roof] += (12*_soft(seam-42, 47)-16*_soft(seam+17, 29)+7*streak)[roof, None]
        rough[roof] -= (23*_soft(seam-38, 38))[roof]
        if air in ('apache', 'hind'):
            tail = (z < -386) & (y > 156)
            band = z+.32*y+769
            dye(tail & (abs(band) < 69), (49, 65, 61) if air == 'apache' else (70, 82, 99))
            dye(tail & (abs(band+37) < 11), (197, 157, 78) if air == 'apache' else (207, 205, 175))
            dye(tail & (abs(band-17) < 9), (186, 186, 160))
            code = 'A5' if air == 'apache' else 'R6'
            dye(tail & side & _stencil(code, 3.5-(z+565)*np.sign(x)/14, (352-y)/14), (214, 205, 161))
    dust = (drift+.53*grain+.9*streak).clip(.2, 1.8)
    # A broad dirty halo and a short, broken polished step. Leave most
    # fasteners in primer rather than a regular string of white dots.
    worn = (stain > .46) & (joint < .26) & (grain+.55*streak > .76)
    flecks = (bead > .49) | worn
    ledge = stain*(1-joint)*(1+.45*streak)
    wash = 5*drift+3*grain+4*streak+4*dust-16*stain-31*joint+16*ledge+23*bead+16*worn
    rgb[skin] += wash[skin, None]
    rough[skin] += (8*drift+10*grain+24*joint-22*ledge-32*flecks)[skin]
    surface[skin & flecks, 2] = 104
    surface[skin, 3] *= 1-(.29*joint+.095*stain)[skin]
    return np.where(skin, .76*joint-.53*bead+.14*stain, 0)


def _crew(air, s, paint, detail, *, glazing=False):
    old = _unfold(s, len(paint)) if air == 'flanker' and not glazing else None
    at, p, normal, sample = _pixels(s, len(paint), old)
    x, y, z = p
    coat = paint[sample].astype('f4')
    surface = detail[sample].astype('f4')
    rgb, rough = coat[:, :3], coat[:, 3]
    r, g, b = rgb.T
    a = abs(x)
    tiger, cobra = air == 'tiger', air == 'cobra'

    def pigment(mask, color, finish=169, metal=10):
        rgb[mask] = color
        rough[mask] = finish
        surface[mask, 2] = metal

    if glazing:
        _glass(air, p, coat, surface)
        paint[at] = np.rint(coat).clip(0, 255)
        detail[at] = np.rint(surface).clip(0, 255)
        _extrude(s, at, paint, detail)
        return
    glass = np.zeros(len(x), bool)
    if cobra:
        # The donor's small print and circular insignia are part of its artwork.
        # Reserve their islands, including the fine antialias fringe.
        cy, cx = at
        text = (((abs(cx-52) < 12) & (np.minimum(abs(cy-34), abs(cy-99)) < 8)) |
                ((abs(cx-139) < 23) & (np.minimum(abs(cy-32), abs(cy-99)) < 8)) |
                ((abs(cx-198) < 12) & (np.minimum(abs(cy-19), abs(cy-86)) < 7)))
        roundel = np.hypot(cx-170, np.minimum(abs(cy-27), abs(cy-93))) < 6
        prints = (text & (g > 82) & (abs(r-b) < 19)) | roundel | ((cx > 225) & (g > 105))
        skin = ~prints & (y > 110) & (g > 18) & (g < 150)
        rough[skin] = 167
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
        # A dark top panel slopes away immediately below the windscreen.
        # Give its flat facets a rolled shoulder and a recessed sill.
        cowl = (z > 817) & (z < 1160) & (a < 93) & (y > 238) & (normal[1] > .42)
        rim = _soft(a+.052*(z-818)-71, 7)
        bead = _soft(z-854+.19*a, 6.)
        rgb[cowl] = ([59, 72, 71]+(32*rim-23*bead+12*normal[1])[cowl, None]
                     +.31*rgb[cowl])
        rough[cowl] = 176-48*rim[cowl]
        surface[cowl, 2] = 23+37*rim[cowl]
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
    elif air == 'phantom':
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
        # Bed the donor's two printed yellow disks in smoked bronze.
        ring = np.hypot(a-69.4, y-172.8)
        inset = (ring < 64) & (z < -684) & (z > -754)
        oxide = _soft(ring-43, 6)+.62*_soft(ring-23, 4)
        rgb[inset] = [33, 32, 30]+oxide[inset, None]*[44, 37, 28]
        rough[inset] = 137
        surface[inset, 2] = 91
        skin &= ~inset
    elif air in ('falcon', 'chengdu'):
        if air == 'falcon':
            window = (a < 81) & (z > 162) & (z < 685) & (y > 354)
        else:
            window = (a < 73) & (z > 439) & (z < 920) & (y > 266)
        glass = window & (surface[:, 2] > 26) & (surface[:, 2] < 49) & (rough < 175)
        skin = (g > 44) & (abs(r-b) < 52) & ~glass
        if air == 'falcon':
            skin &= (y > 218) & (a < 1045)
            rgb[skin] = rgb[skin]*[.88, .92, .98]+[10, 12, 14]
        rough[skin] = 154+rough[skin]*.095
        surface[skin, 2] = 16
    elif air == 'flanker':
        skin = g > 36
        rough[skin] = 163
        surface[skin, 2] = 15
    elif air == 'apache':
        skin = (g > 40) & (y > 134) & (abs(r-b) < 60)
        rgb[skin] = rgb[skin]*[1.12, 1.07, 1.02]+[7, 6, 3]
        rough[skin] = 168
        surface[skin, 2] = 13
    else:  # Existing painted glazing embedded in the mottled cabin artwork.
        glass = (z > 739) & (z < 1099) & (y > 151) & (abs(x+46) < 88) & (b > r+6)
        skin = (g > 56) & (y > 123) & ~glass
        rgb[skin] *= [.9, .94, .97]
        surface[skin, 2] = 19
        rough[skin] = 176

    height = _panels(air, p, normal, skin, coat, surface)
    # Reject texture neighbours from another island. A one-pixel gutter
    # alone cannot prevent the next chart embossing its edge on this one.
    sheet = np.full(paint.shape[:2], -1, 'i4')
    sheet[at] = np.arange(len(x), dtype='i4')
    iy, ix = at
    for k, (dy, dx) in enumerate(((0, 1), (1, 0))):
        lo, hi = sheet[iy-dy, ix-dx], sheet[iy+dy, ix+dx]
        valid = skin & (lo >= 0) & (hi >= 0) & skin[lo] & skin[hi]
        for axis in p:
            valid &= (abs(axis[lo]-axis) < 38) & (abs(axis[hi]-axis) < 38)
        surface[valid, k] += 44*(height[hi[valid]]-height[lo[valid]])
    if glass.any():
        panes, finish = coat[glass], surface[glass]
        _glass(air, p[:, glass], panes, finish)
        coat[glass], surface[glass] = panes, finish
    paint[at] = np.rint(coat).clip(0, 255)
    detail[at] = np.rint(surface).clip(0, 255)
    if air == 'flanker':
        _extrude(s, at, paint, detail, split=True)


def _tip(s, mount, paint, detail):
    """Turn the shared solid straw swatch into a wrapped, rubbed paint edge.
    A one-dimensional gradient fits both blade sets with four texels of
    guard on either side. The original end geometry is untouched.
    """
    x, y = (s.uv[0]*len(paint)).astype(int)
    cell = np.s_[y-8:y+8, x-8:x+8]
    strip = paint[cell]
    strip[:, :5] = (86, 85, 73, 159)
    strip[:, 5:7] = (158, 134, 89, 151)
    strip[:, 7:11] = (176, 169, 135, 176)
    strip[:, 11:] = (130, 129, 110, 132)
    detail[cell][:, :, 2] = 34
    r = np.linalg.norm(s.position-mount['pivot'], axis=1)
    s.uv[:, 0] = (x-3.5+7*(r-r.min())/np.ptp(r))/len(paint)


def _moving(air, mount, s, paint, detail):
    # Brush only the source surfaces that move. No blade, cap or silhouette
    # is added to the stationary mesh or to the rotating one.
    old = None
    if air == 'flanker':
        old = s.uv
        x, _, z = s.position.T*1000
        strip = 248 if mount['side'] < 0 else 371
        span = abs(x)
        u = 472.5+31*(span-span.min())/np.ptp(span)
        s.uv = np.column_stack((u, strip+.14*(z+1235)))/len(paint)
    at, (x, y, z), _, sample = _pixels(s, len(paint), old)
    coat = paint[sample].astype('f4')
    surface = detail[sample]
    grain = np.sin(.137*x-.041*z)*np.cos(.084*z+.052*y)
    if mount['joint'] in ('rotor', 'tailrotor'):
        tail = mount['joint'] == 'tailrotor'
        cx, cy, cz = mount['pivot']
        r = np.hypot(y-cy*1000 if tail else x-cx*1000, z-cz*1000)
        blade = r > (47 if tail else 144)
        if air == 'tiger':
            # Here the tip is painted into the shank chart.
            tip = blade & (coat[:, 0] > 151)
            coat[tip, :3] += .72*([169, 160, 128]-coat[tip, :3])
            blade &= ~tip
        axis = 1 if tail else 0
        radius = np.hypot(s.position[:, axis]-(cy if tail else cx), s.position[:, 2]-cz).max()*1000
        run = r[blade]/radius
        cuff = _soft(run-.93, .029)
        polish = _soft(run-.81, .16)
        wash = coat[blade, :3].mean(1)
        # Two narrow returns and a brushed sleeve, not a row of equally
        # spaced high-contrast bars that flashes in motion.
        root = _soft(run-.33, .092)
        edge = _soft(run-.42, .019)+.68*_soft(run-.53, .016)
        tone = .39*wash+3*grain[blade]+17*polish-19*cuff-19*root+31*edge
        coat[blade, :3] = [42, 48, 48]+tone[:, None]
        coat[blade, 3] = 171+11*grain[blade]-34*polish+25*cuff-36*edge
        surface[blade, 2] = 32+31*polish+36*edge
        rim = blade & (abs(r-(68 if tail else 204)) < (8 if tail else 18))
        coat[rim] = (126, 126, 108, 128)
        surface[rim, 2] = 113
        coat[blade & (abs(r-(82 if tail else 239)) < (5 if tail else 8))] = (40, 45, 44, 191)
    else:
        a = abs(x)
        aft = mount['node'].startswith('Stabilator')
        strip = a-.12*z if aft else a+.12*z
        end = {'falcon': 683 if aft else 770, 'chengdu': 318,
               'phantom': 462, 'flanker': 690}[air]
        d = strip-end
        seam = _soft(d+67, 7)+_soft(d+182, 7)
        lip = _soft(d+52, 11)
        coat[:, :3] += (5*grain-34*seam-14*(d > -70)+15*lip)[:, None]
        coat[:, 3] = 162+11*grain+18*seam-28*lip
        surface[:, 2] = 18+32*lip
        coat[abs(d+42) < 8] = (155, 151, 130, 135)
        coat[abs(d+17) < 7] = (75, 81, 79, 162)
        surface[abs(d+42) < 8, 2] = 68
    paint[at] = np.rint(coat).clip(0, 255)
    detail[at] = surface
    if old is not None:
        _extrude(s, at, paint, detail)


def finish(row, glb, nodes, pages, layer):
    if row['kind'] in ('Recon', 'Loiter', 'FPV'):
        _survey(row, nodes, *pages.layers[layer-1])
        return
    body = nodes['Body']
    air = row['credit'].removeprefix('aviation-')
    paint, detail = pages.layers[layer-1]
    if air == 'falcon':
        _bubble(body[0])
    # On the twin-fin edition, sample the old paint for each control before
    # the body receives its new projections. The narrow rim is unoccupied.
    for mount in row['parts']:
        if mount['joint'] in ('control', 'rotor', 'tailrotor'):
            for s in nodes[mount['node']]:
                if glb.material(s.material)['name'] == 'Muted straw tip':
                    _tip(s, mount, paint, detail)
                else:
                    _moving(air, mount, s, paint, detail)
    for s in body:
        material = glb.material(s.material)['name']
        if material in ('Glass', 'OpaqueGlazing'):
            _window(air, s, len(paint))
            _crew(air, s, paint, detail, glazing=True)
        elif material in ('Finished exterior', 'Body', 'lambert1', 'lambert2', 'Camo'):
            _crew(air, s, paint, detail)
        elif air == 'flanker' and material in ('Metal', 'Grey'):
            x, y = (s.uv[0]*len(paint)).astype(int)
            patch = np.s_[y-8:y+8, x-8:x+8]
            paint[patch] = (64, 72, 79, 94) if material == 'Metal' else (132, 141, 146, 127)
            detail[patch][..., 2] = 114
    _metalwork(body, paint, detail, air)
