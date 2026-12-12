"""Fieldglass tailoring in the Mercenaries author's local Y-up fitting space.

These are garment patterns, not new skeleton parts. Their small charts share a
single material; the source outfit keeps its own UVs, folds and painted detail.
"""
import numpy as np
from PIL import Image

# Shell cloth, webbing, trouser cloth, complexion. Fictional fabric studies;
# the pattern and panel construction, not the face, distinguish each look.
CLOTH = {
    'NATO':   ((146,138,109), (113,102,73), (135,124,94), (205,153,118)),
    'China':  ((106,130,99), (75,88,66), (94,114,83), (191,139,102)),
    'Russia': ((119,127,133), (80,86,89), (113,115,106), (219,169,138)),
    'Iran':   ((179,144,105), (134,97,66), (158,127,91), (161,106,76)),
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


def fit_shell(p,faction):
    # Suppress the original flare below the ears. Use only position, so both
    # sides of every painted seam still meet, even on the inside of the lip.
    x,y,z = (p[...,i:i+1] for i in range(3))
    flare = np.clip((8.75-y)*.6,0,.29)*np.clip((y-8.16)/.06,0,1)
    x -= np.sign(x-.016)*np.maximum(abs(x-.016)-.44,0)*flare
    y -= np.clip((z-.52)*.08,0,.026)*np.clip((y-8.49)*10,0,1)
    # A closer sidewall, squarer cold-weather cover or deeper rear skirt.
    # Preserve the sole vertical crest and neck seat for the local face mask.
    breadth,back,drop = {'NATO': (.014,.036,.039),'China': (-.053,.03,.014),
                         'Russia': (.058,.069,.079),'Iran': (.002,.106,.122)}[faction]
    dome = clamp((y-8.18)*3.8)
    x += (x-.016)*breadth*dome
    z -= back*clamp((.16-z)*2)*dome
    y -= drop*clamp((.35-z)*2)*clamp((8.9-y)*2.3)*clamp((y-8.16)*14)
    return p


def brow(tris,faction):
    # Half-contour taken at the lower break of the author's dome. The return
    # tucks inside the shell, leaving a round, dark binding over the brow.
    right = np.array([[.016,8.598,.868],[.218,8.597,.819],[.354,8.581,.708],
                      [.460,8.561,.584],[.564,8.471,.455],[.588,8.301,.331],
                      [.597,8.235,.074],[.564,8.231,-.055],[.511,8.228,-.159],
                      [.378,8.242,-.287],[.211,8.274,-.378],[.016,8.296,-.420]])
    contour = np.vstack((right[::-1],right[1:]*[-1,1,1]+[.032,0,0]))
    fit_shell(contour,faction)
    rows = []
    for i,p in enumerate(contour):
        n = unit((p-[.016,0,.20])*[1,0,.83])
        row = []
        for h,r,k,v in ((-.016,-.061,-1,1),(-.019,.012,-.48,.76),
                        (.024,.018,.1,.25),(.074,-.014,.7,0)):
            row.append(vertex(p+n*r+UP*h,n+UP*k,'welt',i/(len(contour)-1),v))
        rows.append(row)
    stitch(tris,rows)


def binding(tris,faction):
    # Lapped band on the actual 8.70 contour. The outer corners follow the
    # dome slope; both edges turn under, into the canvas. A short doubled
    # length of webbing crosses each side rather than a painted perfect ring.
    right = np.array([[.016,-.406],[.186,-.370],[.332,-.277],[.451,-.129],
                      [.533,.096],[.534,.347],[.444,.571],[.348,.696],[.213,.802],[.016,.850]])
    path = np.vstack((right,right[-2::-1]*[-1,1]+[.032,0]))
    width,lean = {'NATO':(.057,.044),'China':(.046,-.012),
                  'Russia':(.081,.016),'Iran':(.065,-.018)}[faction]
    rows = []
    for i,(x,z) in enumerate(path):
        n = unit(np.array([x-.016,0,(z-.215)*.79]))
        row = []
        for t,d,k,v in ((-1,-.045,-1,1),(-.86,.024,-.28,.87),
                        (.82,.025,.42,.116),(1,-.045,1,0)):
            h = width*t+.034+lean*(z-.2)+.012*n[0]
            p = [x,8.70+h,z]+(d-.33*h)*n
            row.append(vertex(fit_shell(p,faction),n+UP*k,'collar',i/(len(path)-1),v))
        rows.append(row)
    stitch(tris,rows)
    for s in (-1,1):
        keep = []
        for i,(h,x,k) in enumerate(((8.566,.494,-.67),(8.65,.565,-.18),
                                    (8.794,.526,.33),(8.858,.412,.88))):
            row = []
            for u,d in ((0,-.056),(.21,0),(.79,0),(1,-.054)):
                p = np.array([.016+s*(x+d),h,.197+.143*(u-.5)+s*(h-8.71)*.26])
                row.append(vertex(fit_shell(p,faction),[s,k,(u-.5)*1.4],'strap',u,1-i/3))
            keep.append(row)
        stitch(tris,keep)


def glasses(tris):
    # Curved smoke lenses with separate rubber surround and a narrow bridge.
    shape = np.array([[.029,.028],[.054,.089],[.184,.103],[.321,.089],
                      [.394,.054],[.387,-.044],[.332,-.094],[.203,-.111],
                      [.109,-.094],[.070,-.043]])
    for s in (-1,1):
        def lens(x,y,depth,kind,u,v):
            z = .802-1.32*x*x-.06*x-.65*y*y+depth
            return vertex([.016+s*x,8.407+y,z],[s*(2.64*x+.06),1.3*y,1],kind,u,v)
        frame = []
        glass = []
        center = lens(.211,0,.023,'lens',.5,.5)
        for x,y in shape:
            def ring(scale,d,v):
                return lens(.211+(x-.211)*scale,y*scale,d,'rim',x*2.45,v)
            frame.append([ring(1.04,-.098,1),ring(1.09,.002,.54),
                          ring(.99,.019,.32),ring(.89,.004,0)])
            glass.append(lens(.211+(x-.211)*.89,y*.89,.004,'lens',x*2.45,.5-4.4*y))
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


def side_pocket(tris,s,faction):
    yaw = s*.77
    across = np.array([np.cos(yaw),0,-np.sin(yaw)])
    front = np.array([np.sin(yaw),0,np.cos(yaw)])
    dip = {'NATO':-.054,'China':.092,'Russia':-.112,'Iran':.143}[faction]
    base = np.array([s*.756,5.394+s*dip,.627])
    loop = [(-.76,-1),(.76,-1),(1,-.53),(1,.60),(.78,1),(-.78,1),(-1,.60),(-1,-.53)]
    rows = []
    for h,width,depth,tilt,v in ((-.358,.82,.71,-.73,1),(-.292,1,.95,-.24,.92),
                                 (.057,.96,.94,-.08,.39),(.088,1.05,1.17,-.17,.326),
                                 (.295,1,1.03,.27,.065),(.363,.83,.61,.88,0)):
        row = []
        for x,z in loop:
            w = x*width*(.352 if s<0 else .303)
            p = base+across*(w+h*dip)+UP*(h-.16*w*s)+front*(z*.221*depth)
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


def front_pockets(tris,faction):
    # Close each of the donor's three square openings with its own fitted
    # tongue. The rounded turnover casts a short shadow onto the lower bellows.
    pitch,cuts = {'NATO':(.084,(.018,.097,0)),'China':(.012,(0,.032,0)),
                  'Russia':(-.038,(.091,.008,.088)),'Iran':(.213,(0,.048,.103))}[faction]
    for slot in (-1,0,1):
        rows = []
        rise = cuts[slot+1]
        for h,d,tilt,v in ((5.732,-.119,-1,1),(5.817,.025,-.19,.91),(6.266,.043,-.18,.417),
                           (6.304,.097,-.46,.334),(6.401,.092,-.036,.27),
                           (6.802,.063,.27,.086),(6.865,.003,.81,.029),(6.836,-.192,1,0)):
            row = []
            for u in (0,.12,.5,.88,1):
                x = .016+slot*.526+(u-.5)*(.533 if slot else .508)
                edge = u==0 or u==1
                lip = stroke(v-.333,.115)
                fold = pitch*(u-.5) if faction=='Iran' else pitch*slot*(u-.5)
                z = (1.089 if not slot else 1.16-abs(x)*.235)+d
                z -= .114 if edge else .092*(u-.5)**2
                p = [x,h+(rise+fold)*(1-v)+lip*(.18*(u-.5)**2-.04),z]
                row.append(vertex(p,[(u-.5)*(2.3 if edge else .67)+.23*slot,tilt,1],'flap',u,v))
            rows.append(row)
        stitch(tris,rows)


def collar(tris,faction):
    radius,rise,dip,twist = {'NATO':(.614,.034,.247,.057),'China':(.558,.109,.227,-.025),
                            'Russia':(.646,.173,.189,.011),'Iran':(.667,.113,.183,-.143)}[faction]
    rows = []
    for i,a in enumerate(np.linspace(-.076,2*np.pi+.091,17)):
        n = np.array([np.sin(a),0,np.cos(a)])
        # Offset the closure at the throat so that it laps, not two matching
        # sharp corners. Two crests wrap the neck and cast onto one another.
        fall = max(n[2],0)**3
        sweep = -dip*fall+twist*n[0]+.035*np.sin(3*a+1.1)
        row = []
        for h,r,k,v in ((7.407,-.064,-.6,1),(7.566,.092,-.18,.816),
                        (7.715,-.012,.12,.658),(7.749,.048,-.37,.587),
                        (7.837,.069,.31,.388),(7.944,-.023,.7,.11),(7.917,-.198,1,0)):
            width = radius+r+(i==0)*.055
            p = [0,h+sweep+rise*(1-v),-.045]+n*[width,0,width+.137]
            row.append(vertex(p,n+k*UP,'collar',i/16,v))
        rows.append(row)
    stitch(tris,rows)


def cargo(s,faction):
    offset,pitch = {'NATO':(.014,.171),'China':(-.042,.021),
                    'Russia':(.066,-.058),'Iran':(-.027,.237)}[faction]
    rows = []
    for h,d,k,v in ((3.365,.945,-1,1),(3.44,1.167,-.24,.9),(3.845,1.16,-.04,.39),
                    (3.883,1.211,-.26,.32),(4.106,1.126,.24,.04),(4.163,.93,1,0)):
        row = []
        for u in (0,.116,.5,.884,1):
            z = .157+.768*(u-.5)-.116*(h-3.7)
            edge = u==0 or u==1
            p = [s*(d+offset-(.319 if edge else .23*(u-.5)**2)),h+pitch*(u-.5)+s*.046,z]
            n = [s,k,(u-.5)*(2.2 if edge else .75)]
            row.append(vertex(p,n,'gusset',u,v))
        rows.append(row)
    tris = []
    stitch(tris,rows)
    return facing(tris)


def cuff(s):
    # A turned sleeve, not a rigid armband. A little more ease on the
    # outside; the narrow return runs back under the glove's original edge.
    axis = unit(np.array([s*.88,-.68,.30]))
    out = unit(np.array([s*.68,.88,0]))
    front = s*np.cross(axis,out)
    pivot = [s*2.82,5.72,.05]-.065*out-.026*front
    rows = []
    for i,a in enumerate(np.linspace(0,2*np.pi,10)):
        n = out*np.sin(a)+front*np.cos(a)
        row = []
        for d,r,k,v in ((-.344,.193,-.86,0),(-.281,.282,-.36,.16),
                        (-.081,.251,.33,.76),(-.029,.154,.88,1)):
            p = pivot+n*(r+.014*np.sin(a*3))+axis*(d+.048*np.cos(a+.21))
            row.append(vertex(p,n+axis*k,'collar',i/9,v))
        rows.append(row)
    tris = []
    stitch(tris,rows)
    return facing(tris)


def pack_canvas(faction):
    """Normalized scan space; outward is -Z. Keep the original top, back
    contact face and base inside the shoulder attachment and belt envelope."""
    tris = []
    spread,fall,slant = {'NATO':(.221,-.024,.103),'China':(.198,.021,-.035),
                         'Russia':(.243,-.048,-.092),'Iran':(.213,.039,.159)}[faction]
    # Sew onto the irregular scanned hood, tuck in under the gathered middle
    # and pick up the sides of the bulging front pocket above the bottom seam.
    for s in (-1,1):
        rows = []
        path = ((.417,-.037,.87),(.375,-.297,.45),(.318,-.32,.17),
                (.177,-.304,-.17),(.064,-.39,.40),(-.068,-.451,.07),
                (-.173,-.465,-.03),(-.293,-.399,-.24),(-.409,-.318,-.53),(-.426,-.11,-.93))
        for i,(h,z,k) in enumerate(path):
            row = []
            for u,d in ((0,.121),(.16,0),(.84,0),(1,.116)):
                x = spread+(u-.5)*.101+.014*np.sin(h*10+s)-.035*h
                bias = (.056 if s>0 else 0)*clamp((h-.046)*5)
                p = [s*x,h+.016*s,z+d+bias+.068*(u-.5)]
                row.append(vertex(p,[s*(.48+1.37*(u-.5)),k,-1],'strap',u,i/(len(path)-1)))
            rows.append(row)
        stitch(tris,rows)
    rows = []
    for h,d,k,v in ((-.268,-.297,-1,1),(-.217,-.478,-.25,.9),(-.047,-.506,-.25,.441),
                    (-.023,-.554,-.6,.328),(.067,-.503,.39,.097),(.107,-.274,.92,0)):
        row = []
        for u in (0,.11,.47,.89,1):
            x = (u-.5)*(spread*1.76)
            z = d+.56*x*x+(.14 if u==0 or u==1 else 0)
            row.append(vertex([x,h+fall+slant*x,z],[1.87*(u-.5),k,-1],'gusset',u,v))
        rows.append(row)
    stitch(tris,rows)
    return facing(tris)


def fittings(faction):
    head = []
    brow(head,faction)
    binding(head,faction)
    glasses(head)
    vest = []
    collar(vest,faction)
    front_pockets(vest,faction)
    for s in (-1,1):
        shoulder(vest,s)
        side_pocket(vest,s,faction)
    return {('head',0): facing(head), ('spine',0): facing(vest),
            ('thigh',-1): cargo(-1,faction), ('thigh',1): cargo(1,faction),
            ('forearm',-1): cuff(-1), ('forearm',1): cuff(1)}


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
        grain = 3.4*np.sin(1.59*i+.5*j)+1.8*np.sin(2.13*j-.7*i)
        grain += 3*_flecks(i*.23,j*.27)
        a = abs(u-.5)
        dark = np.zeros_like(u)
        raised = np.zeros_like(u)
        base = np.broadcast_to(tape,(*u.shape,3))
        if name in ('flap','gusset'):
            # Two lines of topstitch around the turn, stitched center pull,
            # shadow below the loose lower edge, and sun on the folded crown.
            # The chest and thigh do not share the same cut. Let the flap
            # drape across the centre, with a box pleat on the deeper bag.
            fold = {'NATO':.19,'China':.036,'Russia':.106,'Iran':.288}[faction]
            f = v-.332+fold*a*a+(.028*np.sin(5*u) if name=='gusset' else 0)
            yoke = stroke(f,.051)
            welt = stroke(a-.417,.027)+stroke(v-.878,.023)
            thread = stroke(a-.375,.021)*(np.sin(v*82)>-.24)
            thread += stroke(f+.058,.018)*(np.sin(u*73)>-.1)
            half = {'NATO':.114,'China':.198,'Russia':.159,'Iran':.081}[faction]
            band = clamp((half-a)*85)*clamp((.65-v)*48)
            tab = stroke(a-.095,.024)*band*(np.sin(v*85)>-.36)
            dart = a-.255+.048*np.sin(4*v)+.01*np.sin(24*v)
            seam = clamp((v-.33)*43)*stroke(dart,.074)
            fastener = np.hypot((u-.5)*.85,v-.523)
            pinch = stroke(v-.805+.28*a+.038*np.sin(u*23),.042)*clamp((a-.13)*5)
            dark = .48*yoke+.29*welt+.23*seam+.26*band+.39*stroke(fastener,.088)+.22*pinch
            raised = .31*thread+.18*welt+.28*tab+.22*stroke(f+.096,.086)
            raised += .38*stroke(fastener-.056,.016)+.15*stroke(dart+.069,.06)*(v>.36)
            height[tile] = .9*band+raised*3-1.14*dark+.62*clamp(-17*f)-.81*pinch
            base = mix(tape,shell,.25+.55*clamp(-28*f)+.14*np.sin(6*v+7*u))
            tint = print_dye(faction,u.ravel(),v.ravel()*1.15,(u+.3*v).ravel())
            base += (.25 if name=='flap' else .51)*tint.reshape(base.shape)
            orm[tile][:,:,1] = 210-108*clamp((.061-fastener)*95)
        elif name=='strap':
            hem = stroke(a-.358,.038)
            thread = stroke(a-.287,.026)*(np.cos(147*v)>-.05)
            box = np.maximum(a/.312,abs(v-.232)/.089)
            buckle = stroke(box-1,.19)
            under = clamp((1-box)*10)
            rib = stroke(abs((v*.97+.027)%.158-.079)-.024,.015)
            dart = stroke(abs(v-.751)-.079,.018)
            dark = .41*stroke(a-.458,.11)+.31*hem+.18*rib+.57*under+.69*buckle+.51*dart
            raised = .38*thread+.19*stroke(a-.238,.047)+.5*stroke(box-1.12,.067)
            raised += .43*stroke(v-.232,.017)*under+.20*stroke(v-.48,.025)
            raised += .24*stroke(abs(v-.751)-.057,.014)
            height[tile] = 1.3*buckle+.86*raised-.84*hem-.67*rib-.93*dart
            base = mix(tape,shell,.38+.26*stroke(a,.38))
            orm[tile][:,:,1] = 201-104*buckle
            orm[tile][:,:,2] = 59*buckle
        elif name=='collar':
            seam = stroke(v-.24,.071)
            pleat = np.sin(43*u+4*v)*.082+np.sin(83*u+v)*.064
            gather = v-.614+.081*np.sin(13*u)+.063*np.cos(27*u)
            dark = .42*seam+.22*v+pleat+.38*stroke(a-.463,.019)+.27*stroke(gather,.098)
            raised = .22*stroke(v-.123,.075)+.29*stroke(v-.382,.053)*(np.sin(132*u)>.05)
            raised += .24*stroke(gather-.135,.109)
            height[tile] = 1.65*(raised-dark)
            base = mix(tape,shell,.58)+_flecks(16*u,6*v)[:,:,None]*11
        elif name=='welt':
            dark = .25+.47*v+.2*stroke(v-.28,.12)
            raised = .32*stroke(v-.14,.09)+.17*stroke(v-.57,.085)*(np.sin(115*u)>-.07)
            height[tile] = 1.45*(raised-dark)
            orm[tile][:,:,1] = 167
        elif name=='lens':
            # Broad cool reflection above a dark ground gradient; a narrow
            # rolled highlight stays readable after minification at play scale.
            horizon = v-.476-.10*u+.16*u*u
            sky = clamp(.48-6*horizon)*(.70+.30*np.cos(u*4))
            glint = stroke(u+v*.36-.426,.085)*stroke(v-.276,.31)
            rgb[tile] = mix(np.array([24,26,27]),np.array([122,151,164]),sky)
            rgb[tile] += glint[:,:,None]*91+stroke(horizon+.102,.056)[:,:,None]*31
            orm[tile] = [253,53,43]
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


# One deterministic roll of print stock. Sample it in garment coordinates
# rather than repeating the same motif at each UV island or joint.
_STOCK = np.random.default_rng(741).uniform(-1,1,(128,128)).astype(np.float32)


def _flecks(u,v):
    x,y = np.floor(u).astype(np.int32),np.floor(v).astype(np.int32)
    s,t = u-x,v-y
    s *= s*(3-2*s)
    t *= t*(3-2*t)
    a,b = x&127,(x+1)&127
    c,d = y&127,(y+1)&127
    return (1-t)*((1-s)*_STOCK[c,a]+s*_STOCK[c,b])+t*((1-s)*_STOCK[d,a]+s*_STOCK[d,b])


def print_dye(faction,x,y,z):
    """A coarse field carries smaller chipped shapes. Keep all three tones
    distinct after reduction, including where the roll crosses a fold."""
    if faction=='China':
        x,y,z = (np.floor(v*14)/14 for v in (x,y,z))
    u,v = 2.82*x+2.13*z+.32*y,4.45*y+1.21*z-.62*x
    nap = _flecks(6.1*u-9*z,4.8*v)
    sprig = _flecks(2.79*v+nap,2.36*u+3*z)
    field = _flecks(u+.31*sprig,v+.38*sprig)+.39*_flecks(z*4-x,2.33*y)+.18*nap
    if faction=='NATO':
        d = field+.31*sprig
        worn = clamp((d-.27)*7)[:,None]*[42,34,24]
        mulch = clamp((-d-.24)*7)[:,None]*[54,48,30]
        return worn-mulch+sprig[:,None]*[14,5,-1]
    if faction=='China':
        d = .79*field+.73*sprig
        return clamp((d-.32)*12)[:,None]*[45,36,17]-clamp((-d-.16)*11)[:,None]*[41,55,36]
    if faction=='Russia':
        d = .57*field+.73*sprig+.56*nap
        return clamp((d-.43)*9)[:,None]*[49,41,33]-clamp((-d-.19)*8)[:,None]*[45,47,44]
    d = _flecks(.71*u,1.72*v-1.09*u+.59*field)+.26*sprig+.16*nap
    return clamp((d-.246)*5)[:,None]*[29,29,27]-clamp((-d-.466)*7)[:,None]*[60,47,30]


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
        # Coherent fading and diagonal cotton threads, lit by the tangent
        # map, not a screen-space stipple. Keep skin separate from canvas.
        shade = clamp(1-dark)+light
        packed = orm[region]
        if region is not face and region is not neck:
            i,j = region
            warp = np.sin(j*1.67-i*.73)+.68*np.sin(i*2.08+j*.91)
            wash = _flecks(i*.121,j*.133)
            shade += .054*wash+.022*warp
            bump = bump+.149*warp+.13*wash
            roughness = roughness+8*wash
        rgb[region] = (color+contrast*detail)*shade[:,None]
        height[region] = bump
        packed[:,0] *= clamp(1-.48*dark)
        packed[:,1] = roughness+.25*(packed[:,1]-213)
        orm[region] = packed

    face = panels((608,527,675,729))
    neck = panels((458,886,524,1010))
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
    tuck = y-8.434+.058*np.sin(13*x)+.23*(z-.12)
    rear = clamp((.23-z)*2.5)
    fold = stroke(tuck,.043)*rear
    dark = .41*seam+.33*stripe+.27*turn+.31*fold+.21*clamp((8.512-y)*3.2)
    light = .28*thread+.19*stroke(crown-.033,.036)+.18*stroke(tuck-.06,.055)*rear
    paint(cap,shell+print_dye(faction,x,y,z)*.92,dark,light,
          .87*stripe+.63*thread-1.04*seam-.53*turn-.89*fold,216-35*stripe,.55)

    # Shade on the face belongs to the brow and frame, not a baked key light.
    x,y,z = coords(face)
    a = abs(x-.016)
    shade = .37*clamp((y-8.234)*4.7)+.14*clamp((.37-z)*5)
    beard = clamp((8.161-y+.18*a)*8)*clamp((z-.18)*6)
    lips = stroke(y-8.103+.69*a*a,.019)*clamp((.155-a)*37)
    cheeks = stroke(y-8.232,.118)*stroke(a-.207,.139)
    nose = stroke(a,.083)*stroke(y-8.251,.112)
    nostril = np.hypot((a-.053)*.81,y-8.194)
    laugh = stroke(a-.088+.63*(y-8.189),.026)*stroke(y-8.148,.076)
    philtrum = stroke(a,.027)*stroke(y-8.153,.036)
    color = skin+cheeks[:,None]*[19,-6,-8]+lips[:,None]*[1,-28,-21]
    color -= beard[:,None]*[22,14,8]
    shade += .49*stroke(nostril,.021)+.18*laugh+.153*philtrum+.31*lips
    paint(face,color,shade,.139*cheeks+.18*nose,.45*cheeks+.7*nose-.69*lips-.34*laugh,
          160+36*beard-17*nose,.61)
    x,y,z = coords(neck)
    paint(neck,skin,.21+.2*clamp((7.88-y)*2.4),0,0,186,.7)
    chin = panels((774,865,802,955),(771,606,802,860),(1,930,41,992),(444,283,451,315))
    x,y,z = coords(chin)
    turn = stroke(y-8.114-.17*z,.045)
    paint(chin,tape*.81,.25*turn,.19*stroke(y-8.164-.17*z,.026),-.87*turn,195,.41)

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
    elbow = np.hypot((along-1.31)*.87,z+.24)
    elbow_welt = stroke(elbow-.299,.044)*clamp((across-.03)*5)
    draw = along-1.674-.41*across+.081*np.sin(10*z)
    crease += stroke(draw,.055)*clamp((z+.32)*4)
    roll += stroke(draw-.069,.068)*clamp((z+.32)*4)
    dark = .34*piping+.35*hem+.29*crease+.25*cuff+.36*seam+.28*elbow_welt
    light = .235*roll+.36*thread+.19*stroke(panel-.059,.041)
    paint(sleeve,shell+print_dye(faction,x,y,z),dark,light,
          1.11*roll-crease-.86*piping+.68*thread-.62*hem-.85*seam-.93*elbow_welt,214-24*cuff)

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
    # A turned ankle, and opposing folds falling from the upper pocket seam.
    hem = y-.799-.044*np.sin(9*x+4*z)
    turn = stroke(hem,.043)
    grime = .14*clamp((1.29-y)*1.48)
    tucks = stroke(y-3.744+.537*z+.29*(a-.6),.061)*clamp((a-.35)*3)
    base = trouser+.92*print_dye(faction,x,y,z)
    base = mix(base,.78*tape,clamp((.021-hem)*19))
    paint(leg,base,.4*cord+.265*pinch+grime+.32*turn+.16*tucks,
          .32*thread+.205*raised+.24*stroke(hem-.077,.061),
          raised-pinch-.82*cord+.58*thread-1.17*turn-.73*tucks,213+38*grime)

    # Padded knee faces and the elastic turn around each side.
    pads = panels((182,705,291,920),(806,657,915,873),(458,779,592,886),(292,705,399,842))
    x,y,z = coords(pads)
    r = np.hypot((abs(x)-.738)/.316,(y-2.777)/.443)
    front = clamp((z-.505)*8)
    inset = clamp((1-r)*5)*front
    welt = stroke(r-1,.084)*front
    rim = stroke(r-1.103,.064)*front
    bands = stroke(abs(y-2.791)-.385,.06)*(1-front)
    ribs = stroke(abs(y-2.79)-.157-.107*r,.036)*inset
    tick = stroke(r-1.158,.037)*front*(np.cos(34*x+27*y)>.08)
    scuff = stroke(r-.66,.21)*clamp((y-2.612)*4)*inset
    pad = mix(tape,np.array([59,56,51]),.67)
    paint(pads,mix(tape,pad,inset),.38*welt+.28*bands+.27*ribs,
          .29*rim+.22*tick+.18*scuff,.9*rim-1.3*welt-.72*bands-.94*ribs,210-65*inset,.41)

    jacket = panels((458,317,679,527),(182,509,399,705),(898,317,990,430),(898,431,988,544))
    x,y,z = coords(jacket)
    tuck = y+.072*z-.025*abs(x)
    rib = stroke(abs((tuck-5.54)%.22-.11)-.065,.028)
    tape_edge = stroke(abs(x)-.646,.166)*clamp((y-6.25)*2)
    thread = stroke((tuck-5.54)%.22-.088,.018)*(np.cos(79*(x+.55*z))>-.23)
    yoke = stroke(y-7.217+.226*abs(x),.045)
    clasp = np.maximum(abs(x)/.332,abs(y-7.059)/.107)
    throat = clamp((z-.58)*11)
    tab = stroke(clasp-.91,.189)*throat
    paint(jacket,tape+.45*print_dye(faction,x,y,z),.231*rib+.33*tape_edge+.34*yoke+.35*tab,
          .284*thread+.16*stroke(clasp-.68,.14)*throat,-.76*rib+.35*thread-.81*yoke-.86*tab,208,.68)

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
                     (904,1,967,286),(915,657,977,796),(106,818,168,962),
                     (592,924,658,963),(608,729,674,768),(361,283,419,312),
                     (965,544,999,590),(41,930,76,976))
    x,y,z = coords(leather)
    boot = y<.67
    cuff = stroke(y-.284+.06*z,.023)*boot
    welt = stroke(y-.094-.022*z,.029)*boot
    wear = stroke(y-.117,.061)+.59*stroke(abs(x)-2.985,.072)
    toe = stroke(z-.494,.057)*boot
    dust = clamp((.286-y)*4)*boot
    upper = mix(tape,np.array([54,49,43]),.25 if faction in ('Iran','NATO') else .59)
    material = mix(tape*.66,upper,boot)
    paint(leather,material,.27*cuff+.41*welt+.34*toe,.32*wear+.23*dust,
          .68*wear-cuff-.77*toe-.96*welt,159+33*wear+24*dust,.79)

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
    # Bunched fabric at the side openings, and a worn, dusty lower gusset.
    pucker = y-.298-.242*a+.038*np.sin(28*x)
    sides = clamp((a-.24)*7)
    crimp = stroke(pucker,.026)*sides
    scuff = stroke(pucker-.039,.036)*sides
    sun = _flecks(x*17,y*15)+.66*_flecks(z*39,y*44)
    shade = .25*strap+.29*rim+.52*web+.38*turn+.33*welt+.29*patch+.29*crimp
    light = .25*thread+.31*keeper+.23*binding+.16*fold+.17*scuff+.121*sun
    rgb[covered] *= (1-shade+light)[:,None]
    rgb[covered] += (clamp((.306-y)*4)*(1-.65*shade))[:,None]*[23,19,11]
    height = np.zeros_like(covered,dtype=np.float32)
    height[covered] = 1.61*strap+.88*thread+1.92*web-.92*turn-welt+.81*patch-.48*binding+scuff-crimp
    orm[:,:,0][covered] *= 1-.43*shade
    orm[:,:,1][covered] *= 1-.41*web
    bleed(fringe,donor,rgb,orm,normal,height)
    return channels(rgb,orm,normal,height,256)
