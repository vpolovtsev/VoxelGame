"""Fieldglass tailoring in the Mercenaries author's local Y-up fitting space.

These are garment patterns, not new skeleton parts. Their small charts share a
single material; the source outfit keeps its own UVs, folds and painted detail.
"""
import numpy as np
from PIL import Image

# Shell cloth, webbing, trouser cloth, complexion. Fictional fabric studies;
# the pattern and panel construction, not the face, distinguish each look.
CLOTH = {
    'NATO':   ((132,124,99), (104,96,70), (118,107,81), (197,149,114)),
    'China':  ((100,124,95), (69,86,68), (86,104,77), (172,125,88)),
    'Russia': ((109,115,120), (72,77,82), (107,103,92), (215,163,131)),
    'Iran':   ((165,138,103), (128,102,74), (146,119,88), (133,87,62)),
}
CHART = {
    'gusset': (4,4,92,104), 'flap': (100,4,178,104), 'strap': (186,4,252,200),
    'welt': (4,112,178,140), 'collar': (4,148,178,190), 'lens': (4,198,100,252),
    'rim': (108,198,178,252),
}
UP = np.array([0.,1.,0.])


def unit(n):
    return n / np.linalg.norm(n)


def vertex(p,n,chart,u,v):
    x,y,r,b = CHART[chart]
    return np.array([*p,*unit(n),(x+u*(r-x))/256,(y+v*(b-y))/256])


def stitch(tris, rows):
    """Join profile rows, using the outward shading hints for mirrored pieces."""
    for a,b in zip(rows,rows[1:]):
        for i in range(1,len(a)):
            tris.extend(((a[i-1],a[i],b[i-1]),(a[i],b[i],b[i-1])))


def facing(tris):
    t = np.asarray(tris)
    a,b,c = t[:,:,:3].transpose(1,0,2)
    flip = (np.cross(b-a,c-a)*t[:,:,3:6].sum(1)).sum(1)<0
    t[flip] = t[flip][:,[0,2,1]]
    return t


def fit_shell(p):
    # Suppress the original flare below the ears. Use only position, so both
    # sides of every painted seam still meet, even on the inside of the lip.
    x,y,z = np.moveaxis(p,-1,0)
    flare = np.clip((8.75-y)*.6,0,.29)*np.clip((y-8.16)/.06,0,1)
    x -= np.sign(x-.016)*np.maximum(abs(x-.016)-.44,0)*flare
    y -= np.clip((z-.52)*.08,0,.026)*np.clip((y-8.49)*10,0,1)


def brow(tris):
    # Half-contour taken at the lower break of the author's dome. The return
    # tucks inside the shell, leaving a round, dark binding over the brow.
    right = np.array([[.016,8.598,.868],[.218,8.597,.819],[.354,8.581,.708],
                      [.460,8.561,.584],[.564,8.471,.455],[.588,8.301,.331],
                      [.597,8.235,.074],[.564,8.231,-.055],[.511,8.228,-.159],
                      [.378,8.242,-.287],[.211,8.274,-.378],[.016,8.296,-.420]])
    contour = np.vstack((right[::-1],right[1:]*[-1,1,1]+[.032,0,0]))
    fit_shell(contour)
    rows = []
    for i,p in enumerate(contour):
        n = unit((p-[.016,0,.20])*[1,0,.83])
        row = []
        for h,r,k,v in ((-.016,-.061,-1,1),(-.019,.012,-.48,.76),
                        (.024,.018,.1,.25),(.074,-.014,.7,0)):
            row.append(vertex(p+n*r+UP*h,n+UP*k,'welt',i/(len(contour)-1),v))
        rows.append(row)
    stitch(tris,rows)


def glasses(tris):
    # Curved smoke lenses with separate rubber surround and a narrow bridge.
    shape = np.array([[.029,.028],[.054,.089],[.184,.103],[.321,.089],
                      [.394,.054],[.387,-.044],[.332,-.094],[.203,-.111],
                      [.109,-.094],[.070,-.043]])
    for s in (-1,1):
        def lens(x,y,depth,kind,u,v):
            z = .789-1.32*x*x-.06*x-.65*y*y+depth
            return vertex([.016+s*x,8.407+y,z],[s*(2.64*x+.06),1.3*y,1],kind,u,v)
        frame = []
        glass = []
        center = lens(.211,0,.002,'lens',.5,.5)
        for x,y in shape:
            def ring(scale,d,v):
                return lens(.211+(x-.211)*scale,y*scale,d,'rim',x*2.45,v)
            frame.append([ring(1.04,-.086,1),ring(1.07,.002,.54),
                          ring(.98,.019,.32),ring(.85,.001,0)])
            glass.append(lens(.211+(x-.211)*.85,y*.85,.001,'lens',x*2.45,.5-4.4*y))
        stitch(tris,frame+frame[:1])
        for i,b in enumerate(glass):
            tris.append((center,glass[i-1],b))
        temple = []
        for i,(x,y,z) in enumerate(((.37,8.43,.598),(.426,8.43,.487),(.46,8.40,.324),(.39,8.35,.085))):
            temple.append([vertex([.016+s*(x+r),y+h,z],[s,k,.15],'rim',i/3,v)
                           for h,r,k,v in ((-.036,0,-.5,.05),(.025,.002,.5,.47),(.034,-.045,1,.85))])
        stitch(tris,temple)
    bridge = []
    for x in (-.087,0,.087):
        bridge.append([vertex([.016+x,y-.13*abs(x),z-.13*abs(x)],[x,k,1],'rim',.5+x,v)
                       for y,z,k,v in ((8.409,.785,-.5,0),(8.464,.81,.3,.36),(8.489,.741,1,.85))])
    stitch(tris,bridge)


def shoulder(tris,s):
    # Outer line and pitch across the garment. Each cross-section leans down
    # the deltoid; the turned edges tuck into the shirt rather than hovering.
    path = [(.735,6.32,.780,.56),(.712,6.61,.808,.56),(.668,6.86,.849,.46),
            (.66,7.14,.751,.37),(.65,7.38,.646,.36),(.643,7.57,.512,.29),
            (.646,7.715,.395,.36),(.651,7.815,.243,.42),(.657,7.876,.082,.47),
            (.666,7.934,-.125,.67),(.668,7.931,-.30,.47),(.655,7.882,-.461,.38),
            (.625,7.715,-.612,.44),(.596,7.52,-.719,.4),(.576,7.17,-.764,.24)]
    rows = []
    for i,(x,y,z,pitch) in enumerate(path):
        delta = np.subtract(path[min(i+1,len(path)-1)],path[max(i-1,0)])
        n = unit(np.array([0,-delta[2],delta[1]]))
        across = np.array([s,0,0])
        row = []
        for u,r,k in ((0,-.102,-1),(.11,0,-.29),(.89,0,.29),(1,-.132,1)):
            w = (u-.5)*(.26 if i<3 else .302)
            p = [s*x,y,z]+w*across+(r-pitch*w)*n
            row.append(vertex(p,n+across*(k+pitch),'strap',u,1-i/(len(path)-1)))
        rows.append(row)
    stitch(tris,rows)


def side_pocket(tris,s):
    yaw = s*.77
    across = np.array([np.cos(yaw),0,-np.sin(yaw)])
    front = np.array([np.sin(yaw),0,np.cos(yaw)])
    base = np.array([s*.734,5.37 if s<0 else 5.30,.642])
    loop = [(-.76,-1),(.76,-1),(1,-.53),(1,.60),(.78,1),(-.78,1),(-1,.60),(-1,-.53)]
    rows = []
    for h,width,depth,tilt,v in ((-.358,.82,.71,-.73,1),(-.292,1,.95,-.24,.92),
                                 (.057,.96,.94,-.08,.39),(.088,1.05,1.17,-.17,.326),
                                 (.295,1,1.03,.27,.065),(.363,.83,.61,.88,0)):
        row = []
        for x,z in loop:
            w = x*width*(.35 if s<0 else .298)
            p = base+across*w+UP*(h+.05*w)+front*(z*.198*depth)
            u = .5+x*(.61 if z==1 else .5)
            row.append(vertex(p,across*x*.62+front*z+UP*tilt,'gusset',u,v))
        rows.append(row)
    stitch(tris,[r+r[:1] for r in rows])
    for row,n in ((rows[0],-UP),(rows[-1],UP)):
        cap = np.array(row)
        cap[:,3:6] = n
        cap[:,6:8] = np.mean(cap[:,6:8],axis=0)
        for i in range(2,len(cap)):
            tris.append((cap[0],cap[i-1],cap[i]))


def front_pockets(tris):
    # Relief over the three existing lower cloth panels, below the openings.
    for slot in (-1,0,1):
        rows = []
        for h,d,tilt,v in ((5.758,-.15,-1,1),(5.839,.027,-.34,.89),(6.146,.017,-.3,.406),
                           (6.18,.063,-.14,.32),(6.378,.038,.33,.059),(6.415,-.07,.94,0)):
            row = []
            for u in (0,.12,.5,.88,1):
                x = .016+slot*.532+(u-.5)*(.461 if slot else .438)
                edge = u==0 or u==1
                z = (1.08 if not slot else 1.125-abs(x)*.205)+d-(.108 if edge else 0)
                p = [x,h+.032*slot*(u-.5),z]
                row.append(vertex(p,[(u-.5)*(2 if edge else .57)+.2*slot,tilt,1],'flap',u,v))
            rows.append(row)
        stitch(tris,rows)


def collar(tris):
    rows = []
    for i,a in enumerate(np.linspace(.055,2*np.pi-.055,15)):
        n = np.array([np.sin(a),0,np.cos(a)])
        # Lower at the throat. Both ends turn back into the zip at center.
        fall = max(n[2],0)**4
        row = []
        for h,r,k,v in ((7.49,.59,-.56,1),(7.795,.565,.12,.59),
                        (7.932,.515,.63,.128),(7.91,.408,1,0)):
            p = [0,h-.207*fall+.033*n[0],-.058]+n*[r,0,r+.14]
            row.append(vertex(p,n+k*UP,'collar',i/14,v))
        rows.append(row)
    stitch(tris,rows)


def cargo(s):
    rows = []
    for h,d,k,v in ((3.365,.945,-1,1),(3.44,1.167,-.24,.9),(3.845,1.16,-.04,.39),
                    (3.883,1.211,-.26,.32),(4.106,1.126,.24,.04),(4.163,.93,1,0)):
        row = []
        for u in (0,.116,.5,.884,1):
            z = .115+.628*(u-.5)
            edge = u==0 or u==1
            p = [s*(d-(.29 if edge else .18*(u-.5)**2)),h+.04*(u-.5),z]
            n = [s,k,(u-.5)*(2.2 if edge else .75)]
            row.append(vertex(p,n,'gusset',u,v))
        rows.append(row)
    tris = []
    stitch(tris,rows)
    return facing(tris)


def fittings(pieces):
    head = []
    fit_shell(pieces['head',0][:,:,:3])
    brow(head)
    glasses(head)
    vest = []
    collar(vest)
    front_pockets(vest)
    for s in (-1,1):
        shoulder(vest,s)
        side_pocket(vest,s)
    return {('head',0): facing(head), ('spine',0): facing(vest),
            ('thigh',-1): cargo(-1), ('thigh',1): cargo(1)}


def clamp(x):
    return np.clip(x,0,1)


def stroke(d,width):
    return clamp(1-abs(d)/width)


def mix(a,b,f):
    return a+(b-a)*np.asarray(f)[...,None]


def channels(rgb,orm,norm,height,edge):
    """Increasing image rows follow +V and the runtime bitangent. Positive
    height is raised, so the tangent normal opposes both height derivatives."""
    dy,dx = np.gradient(height)
    norm[:,:,0] -= np.clip(dx,-.55,.55)
    norm[:,:,1] -= np.clip(dy,-.55,.55)
    norm /= np.maximum(np.linalg.norm(norm,axis=2,keepdims=True),.01)
    def image(a):
        src = Image.fromarray(np.rint(np.clip(a,0,255)).astype('uint8'))
        return src.resize((edge,edge),Image.Resampling.LANCZOS) if edge!=src.width else src
    return image(rgb),image(orm),image(127.5*(norm+1))


def accessories(faction):
    """Sewn edges, bar tacks, flap returns and lens coating. Extrude each
    rectangle through the gutters so reduction into the roster page is safe."""
    shell,tape,_,_ = np.array(CLOTH[faction],dtype=np.float32)
    rgb = np.full((256,256,3),tape,np.float32)
    orm = np.full_like(rgb,[230,207,0])
    normal = np.full_like(rgb,[0,0,1])
    height = np.zeros((256,256),np.float32)
    for name,(l,t,r,b) in CHART.items():
        tile = np.s_[t-4:b+4,l-4:r+4]
        j,i = np.mgrid[t-4:b+4,l-4:r+4].astype(np.float32)+.5
        u,v = clamp((i-l)/(r-l)),clamp((j-t)/(b-t))
        grain = 2*np.sin(2.74*i+.5*j)+1.3*np.sin(2.93*j-.7*i)
        a = abs(u-.5)
        dark = np.zeros_like(u)
        raised = np.zeros_like(u)
        base = np.broadcast_to(tape,(*u.shape,3))
        if name in ('flap','gusset'):
            # Two lines of topstitch around the turn, stitched center pull,
            # shadow below the loose lower edge, and sun on the folded crown.
            f = v-.326+.16*a*a
            yoke = stroke(f,.038)
            welt = stroke(a-.417,.027)+stroke(v-.878,.023)
            thread = stroke(a-.375,.021)*(np.sin(v*82)>-.24)
            thread += stroke(f+.058,.018)*(np.sin(u*73)>-.1)
            band = clamp((.136-a)*85)*clamp((.65-v)*48)
            tab = stroke(a-.095,.024)*band*(np.sin(v*85)>-.36)
            seam = clamp((v-.33)*43)*stroke(a-.245,.065)
            fastener = np.hypot((u-.5)*.85,v-.526)
            dark = .44*yoke+.27*welt+.16*seam+.25*band+.26*stroke(fastener,.068)
            raised = .27*thread+.15*welt+.28*tab+.21*stroke(f+.106,.085)
            raised += .29*stroke(fastener-.045,.013)
            height[tile] = .9*band+raised*3-1.14*dark+.55*clamp(-17*f)
            base = mix(tape,shell,.26+.3*clamp(-28*f)+.11*np.sin(6*v+7*u))
            orm[tile][:,:,1] = 207-84*clamp((.052-fastener)*103)
        elif name=='strap':
            hem = stroke(a-.358,.038)
            thread = stroke(a-.287,.026)*(np.cos(147*v)>-.05)
            box = np.maximum(a/.312,abs(v-.232)/.089)
            buckle = stroke(box-1,.19)
            under = clamp((1-box)*10)
            rib = stroke(abs((v*.97+.027)%.158-.079)-.024,.015)
            dark = .42*stroke(a-.458,.11)+.26*hem+.26*rib+.48*under+.62*buckle
            raised = .28*thread+.18*stroke(a-.238,.047)+.4*stroke(box-1.12,.067)
            raised += .31*stroke(v-.232,.017)*under+.13*stroke(v-.48,.025)
            height[tile] = .9*buckle+.62*raised-.78*hem-.5*rib
            base = mix(tape,shell,.21+.19*stroke(a,.38))
            orm[tile][:,:,1] = 201-104*buckle
            orm[tile][:,:,2] = 59*buckle
        elif name=='collar':
            seam = stroke(v-.24,.071)
            pleat = np.sin(43*u+4*v)*.07+np.sin(83*u+v)*.046
            dark = .42*seam+.25*v+pleat+.3*stroke(a-.463,.019)
            raised = .21*stroke(v-.123,.075)+.22*stroke(v-.382,.053)*(np.sin(132*u)>.05)
            height[tile] = 1.3*(raised-dark)
            base = mix(tape,shell,.41)
        elif name=='welt':
            dark = .25+.47*v+.2*stroke(v-.28,.12)
            raised = .32*stroke(v-.14,.09)+.17*stroke(v-.57,.085)*(np.sin(115*u)>-.07)
            height[tile] = 1.45*(raised-dark)
            orm[tile][:,:,1] = 167
        elif name=='lens':
            # Broad cool reflection above a dark ground gradient; a narrow
            # rolled highlight stays readable after minification at play scale.
            horizon = v-.421-.10*u+.11*u*u
            sky = clamp(.48-6*horizon)*(.72+.28*np.cos(u*4))
            glint = stroke(u+v*.36-.42,.075)*stroke(v-.242,.31)
            rgb[tile] = mix(np.array([21,24,26]),np.array([86,118,131]),sky)
            rgb[tile] += glint[:,:,None]*69+stroke(horizon+.102,.056)[:,:,None]*21
            orm[tile] = [253,49,54]
            continue
        else:
            base = np.array([39,37,34])
            raised = .58*stroke(v-.35,.093)
            dark = .42*v
            orm[tile][:,:,1] = 126
        rgb[tile] = base*(1-dark+raised)[:,:,None]+grain[:,:,None]
        orm[tile][:,:,0] = 248-113*clamp(dark)
    return channels(rgb,orm,normal,height,256)


def project(tris):
    """Recover local garment coordinates in the artist's common 1K UV layout.
    Registration is independent of triangle reduction, posing or faction."""
    xyz = np.zeros((1024,1024,3),np.float32)
    uv = tris[:,:,6:8]*1024-.5
    lo = np.ceil(uv.min(1)).astype(int)
    hi = np.floor(uv.max(1)).astype(int)+1
    for t,(a,b,c),(x0,y0),(x1,y1) in zip(tris,uv,lo,hi):
        ab,ac = b-a,c-a
        det = ab[0]*ac[1]-ab[1]*ac[0]
        if abs(det)<1.e-7 or x0>=x1 or y0>=y1:
            continue
        j,i = np.ogrid[y0:y1,x0:x1]
        u = ((i-a[0])*ac[1]-(j-a[1])*ac[0])/det
        v = ((j-a[1])*ab[0]-(i-a[0])*ab[1])/det
        use = (u>=0)&(v>=0)&(u+v<=1)
        p,q,r = t[:,:3]
        xyz[y0:y1,x0:x1][use] = p+(q-p)*u[use,None]+(r-p)*v[use,None]
    # Extrude into black gutters before generating the mip chain. Keep a
    # lookup so all paint channels and all four plates bleed identically.
    covered = np.any(xyz!=0,axis=2)
    owner = np.arange(covered.size,dtype=np.int32).reshape(covered.shape)
    owner[~covered] = -1
    for _ in range(10):
        src = np.pad(owner,1,constant_values=-1)
        neighbor = np.maximum(np.maximum(src[1:-1,:-2],src[1:-1,2:]),
                              np.maximum(src[:-2,1:-1],src[2:,1:-1]))
        np.copyto(owner,neighbor,where=owner<0)
    fringe = (~covered)&(owner>=0)
    return xyz,covered,fringe,owner[fringe]


def print_dye(faction,x,y,z):
    """Print in garment space so each motif spans the panel seams. Different
    repeats: broken scrub, stepped reeds, small birch flecks, and wind streaks."""
    if faction=='China':
        x,y,z = (np.floor(v*16)/16 for v in (x,y,z))
    u = 3.8*x+2.9*z+1.8*np.sin(3*y+z)
    v = 6.6*y+1.24*x+1.2*np.cos(4*z-x)
    fleck = np.sin(4.7*u+1.8*v)+np.cos(4.1*v-2.3*u)+np.sin(9*z+7*u-v)
    if faction=='NATO':
        d = np.cos(u+np.sin(v))+.74*np.sin(v+.7*u)+.31*fleck
        dark = clamp((-d-.37)*3.3)
        light = clamp((d-.63)*3.6)
        return light[:,None]*[29,25,19]-dark[:,None]*[41,34,22]+np.sin(v*.83-u)[:,None]*[7,1,-5]
    if faction=='China':
        d = np.sin(2*u-.37*v)+np.sin(1.2*v)+.56*fleck
        return clamp((d-.54)*8)[:,None]*[34,28,12]-clamp((-d-.66)*9)[:,None]*[41,43,31]
    if faction=='Russia':
        d = .62*np.cos(2*u+v)+.42*np.cos(v)+.66*fleck
        return clamp((d-.85)*5)[:,None]*[37,34,24]-clamp((-d-.45)*4)[:,None]*[27,29,28]
    d = np.sin(v-1.13*u+.42*np.sin(u))+.38*np.sin(v+u)+.23*fleck
    return clamp((d-.36)*3)[:,None]*[28,22,19]-clamp((-d-.91)*6)[:,None]*[46,40,27]


def outfit(faction,source,layout):
    """Paint the original charts, preserving their crease normals, ambient
    occlusion and artist-painted shading. All distances here are garment units."""
    xyz,covered,fringe,donor = layout
    rgb,orm,normal = (np.array(im,dtype=np.float32) for im in source)
    normal = (normal-127.5)/127.5
    normal[:,:,:2] *= .76
    orm[:,:,2] = 0
    height = np.zeros_like(covered,dtype=np.float32)
    shell,tape,trouser,skin = np.array(CLOTH[faction],dtype=np.float32)

    def panels(*boxes):
        mask = np.zeros_like(covered)
        for l,t,r,b in boxes:
            mask[t:b,l:r] = covered[t:b,l:r]
        return np.nonzero(mask)

    def coords(region):
        return xyz[region].T

    def paint(region,color,dark,light,bump,roughness,contrast=.7):
        original = rgb[region]
        # Keep the artist's local, hand-painted colors and crease contrast;
        # assign the new textile to the broad flats, not the fold shadows.
        detail = original-original.mean(0)
        shade = clamp(1-dark)+light
        rgb[region] = (color+contrast*detail)*shade[:,None]
        height[region] = bump
        packed = orm[region]
        packed[:,0] *= clamp(1-.48*dark)
        packed[:,1] = roughness+.25*(packed[:,1]-213)
        orm[region] = packed

    # Crown with a broad central panel, stitched darts and a rear elastic.
    cap = panels((458,527,608,778))
    x,y,z = coords(cap)
    a = abs(x-.016)
    crown = a-.237-.142*(9.144-y)+.043*(z-.2)**2
    seam = stroke(crown,.027)
    thread = stroke(abs(crown)-.036,.014)*(np.sin(83*(z+y*.42))>-.21)
    band = y-8.687+.062*z
    stripe = stroke(band,.079)
    turn = stroke(abs(band)-.063,.016)
    dark = .38*seam+.31*stripe+.27*turn
    light = .23*thread+.15*stroke(crown-.022,.022)+.14*stroke(band-.041,.019)
    paint(cap,shell+print_dye(faction,x,y,z)*.81,dark,light,
          .87*stripe+.63*thread-1.04*seam-.53*turn,207-35*stripe,.59)

    # Shade on the face belongs to the brow and frame, not a baked key light.
    face = panels((608,527,675,729))
    x,y,z = coords(face)
    a = abs(x-.016)
    shade = .44*clamp((y-8.237)*3.8)+.14*clamp((.37-z)*5)
    beard = clamp((8.206-y+.18*a)*7)*clamp((z-.18)*6)
    lips = stroke(y-8.105+.69*a*a,.023)*clamp((.185-a)*28)
    cheeks = stroke(y-8.232,.096)*stroke(a-.217,.129)
    color = skin+cheeks[:,None]*[15,-5,-6]+lips[:,None]*[0,-24,-18]
    color -= beard[:,None]*[24,16,9]
    paint(face,color,shade,.09*cheeks,.34*cheeks-.51*lips,167+34*beard,.71)
    neck = panels((458,886,524,1010))
    x,y,z = coords(neck)
    paint(neck,skin,.21+.2*clamp((7.88-y)*2.4),0,0,186,.7)

    sleeve = panels((1,315,155,594),(553,1,701,280),(679,317,806,605),(701,1,820,289))
    x,y,z = coords(sleeve)
    along = (abs(x)-.96)*.76+(7.26-y)*.65
    across = (abs(x)-.96)*.65+(y-7.26)*.76
    # Broken folds trail away from elbow compression, with a small rolled cuff.
    wave = along+.087*np.sin(8*z+along*3)+.124*across
    crease = stroke(wave-1.04,.058)+stroke(wave-1.48,.084)+stroke(wave-1.806-.18*z,.063)
    roll = stroke(wave-1.125,.088)+stroke(wave-1.565,.097)+stroke(wave-1.884-.18*z,.092)
    panel = along-.641+.154*across
    piping = stroke(panel,.029)+stroke(along-2.13,.034)
    hem = stroke(z+.064+.02*np.sin(5*along),.025)*clamp(4*(across+.16))
    thread = stroke(abs(panel)-.047,.016)*(np.cos(86*(z+.45*across))>-.1)
    cuff = clamp((along-2.135)*11)
    pocket = np.maximum(abs(along-.512)/.251,abs(z+.104)/.34)
    outside = clamp((across-.194)*8)
    seam = stroke(pocket-1,.121)*outside
    dark = .29*piping+.31*hem+.23*crease+.22*cuff+.29*seam
    light = .19*roll+.31*thread+.16*stroke(panel-.059,.041)
    paint(sleeve,shell+print_dye(faction,x,y,z),dark,light,
          roll-.89*crease-.86*piping+.68*thread-.62*hem-.85*seam,217-27*cuff)

    leg = panels((1,1,182,315),(182,1,361,317),(361,1,552,283),(182,317,457,509))
    x,y,z = coords(leg)
    a = abs(x)
    # Double felled outer seam and soft compression folds, never a periodic
    # black stripe. At a bent knee the relief follows the original cut cloth.
    outside = clamp((a-.77)*3)
    outseam = z+.084+.077*(y-2.2)
    cord = stroke(outseam,.029)*outside
    thread = stroke(abs(outseam)-.046,.017)*outside*(np.cos(76*y)>-.28)
    fold = y+.083*np.sin(8*z+.76*a)+.064*np.sin(7*a+y)
    def creases(d):
        return (stroke(d-.811,.071)+stroke(d-1.185-.24*a,.093)+
                stroke(d-1.936,.101)+stroke(d-3.37-.31*z,.099)+
                stroke(d-4.178+.29*a,.091))
    pinch = creases(fold)
    raised = creases(fold-.107)
    grime = .21*clamp((1.29-y)*1.48)
    paint(leg,trouser+.92*print_dye(faction,x,y,z),.36*cord+.266*pinch+grime,
          .269*thread+.185*raised,raised-pinch-.74*cord+.5*thread,213+38*grime)

    # Padded knee faces and the elastic turn around each side.
    pads = panels((182,705,291,920),(806,657,915,873),(458,779,592,886),(292,705,399,842))
    x,y,z = coords(pads)
    r = np.hypot((abs(x)-.738)/.316,(y-2.777)/.443)
    front = clamp((z-.505)*8)
    inset = clamp((1-r)*5)*front
    welt = stroke(r-1,.084)*front
    rim = stroke(r-1.103,.064)*front
    bands = stroke(abs(y-2.791)-.385,.06)*(1-front)
    paint(pads,mix(tape,np.array([49,46,41]),inset),.35*welt+.24*bands,
          .24*rim,.9*rim-1.3*welt-.72*bands,204-72*inset,.41)

    jacket = panels((458,317,679,527),(182,509,399,705),(898,317,990,430),(898,431,988,544))
    x,y,z = coords(jacket)
    tuck = y+.072*z-.025*abs(x)
    rib = stroke(abs((tuck-5.54)%.22-.11)-.065,.028)
    tape_edge = stroke(abs(x)-.646,.166)*clamp((y-6.25)*2)
    thread = stroke((tuck-5.54)%.22-.088,.018)*(np.cos(79*(x+.55*z))>-.23)
    paint(jacket,tape+.37*print_dye(faction,x,y,z),.251*rib+.35*tape_edge,
          .214*thread,-.76*rib+.35*thread,208,.68)

    belt = panels((806,317,898,656),(821,1,904,210))
    x,y,z = coords(belt)
    a = abs(x)
    # A dark canvas waistband, double-needle loops and a brushed clasp.
    line = y-5.222-.033*z
    edge = stroke(abs(line)-.162,.03)
    loop = stroke(a-.338,.081)+stroke(a-.816,.085)
    stitch_line = stroke(abs(line)-.109,.019)*(np.sin(73*x)>-.12)
    clasp = np.maximum(abs(line)/.146,a/.233)
    plate = clamp((1-clasp)*15)*clamp((z-.42)*6)
    lip = stroke(clasp-.774,.156)*plate
    textile = mix(shell,tape,clamp((.232-abs(line))*21))
    paint(belt,mix(textile,np.array([57,55,48]),plate),
          .33*edge+.29*loop+.26*stroke(line,.024)*plate,
          .24*stitch_line+.42*lip+.18*stroke(line-.186,.029),
          1.36*loop-edge+.76*stitch_line+plate+.76*lip,213-116*plate)

    shoulder_top = panels((182,920,262,998))
    x,y,z = coords(shoulder_top)
    dart = stroke(abs(x)-.77,.034)
    paint(shoulder_top,tape,.29*dart,.16*stroke(abs(x)-.723,.023),
          -.8*dart,203,.39)

    # Keep the author's laces, fingers and worn edges. Select just the
    # leather charts, never a neighboring skin or equipment swatch.
    leather = panels((1,818,105,930),(292,842,396,954),(679,865,774,982),(806,874,900,990),
                     (904,1,967,286),(915,657,977,796),(106,818,168,962))
    x,y,z = coords(leather)
    cuff = stroke(y-.284+.06*z,.023)*(y<.51)
    wear = stroke(y-.117,.05)+.54*stroke(abs(x)-2.985,.064)
    paint(leather,mix(tape,np.array([36,33,31]),.57),.32*cuff,
          .27*wear,.68*wear-cuff,161+22*wear,.88)

    bleed(fringe,donor,rgb,orm,normal,height)
    return channels(rgb,orm,normal,height,512)


def bleed(fringe,donor,*maps):
    for a in maps:
        a[fringe] = a.reshape((-1,*a.shape[2:]))[donor]


def rucksack(source,pack):
    """Trace the existing flap, gathered pocket and two tapes on the scan.
    Project after contraction so the topstitch follows the actual silhouette."""
    rgb,orm,normal = (np.array(im,dtype=np.float32) for im in source)
    normal = (normal-127.5)/127.5
    xyz,covered,fringe,donor = project(pack)
    span = np.ptp(pack[:,:,:3],axis=(0,1))
    x,y,z = (xyz[covered]/span*[1,1,-1]+.5).T
    a = abs(x-.492)
    # Tapes run up the shoulder seams, over the cap and through two keepers.
    tape = a-.202-.026*np.cos(7*y)
    back = clamp((z-.39)*6)
    strap = clamp((.056-abs(tape))*154)*back
    rim = stroke(abs(tape)-.052,.014)*back
    thread = stroke(abs(tape)-.034,.011)*(np.sin(142*y)>.02)*strap
    buckle = np.maximum(abs(tape)/.079,abs(y-.687)/.043)
    web = stroke(buckle-1,.291)*back
    keeper = stroke(y-.687,.013)*strap
    turn = stroke(y-.743-.25*a*a,.022)*back
    # A rounded seam around the pocket, broad lower scuff and an inset
    # stitched square on its face. Avoid tiny repeating hardware at a distance.
    panel = np.maximum((a-.147)/.123,(abs(y-.406)-.123)/.061)
    welt = stroke(panel-.84,.21)*back
    fold = stroke(y-.133-.034*np.sin(14*x),.041)
    square = np.maximum(a/.116,abs(y-.471)/.057)
    patch = clamp((1-square)*12)*back
    binding = stroke(square-.824,.128)*patch
    shade = .33*strap+.25*rim+.48*web+.28*turn+.32*welt+.23*patch
    light = .19*thread+.24*keeper+.18*binding+.11*fold
    rgb[covered] *= (1-shade+light)[:,None]
    height = np.zeros_like(covered,dtype=np.float32)
    height[covered] = 1.61*strap+.88*thread+1.92*web-.92*turn-welt+.81*patch-.48*binding
    orm[:,:,0][covered] *= 1-.43*shade
    orm[:,:,1][covered] *= 1-.41*web
    bleed(fringe,donor,rgb,orm,normal,height)
    return channels(rgb,orm,normal,height,256)
