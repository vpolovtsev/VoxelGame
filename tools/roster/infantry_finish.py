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
    'rim': (108,198,178,252), 'tab': (186,208,252,252),
}
# Centre of the unused 84-pixel square inside the C-shaped underbrim UV.
# Keep a gutter on both the donor and the facing before mip reduction.
INLAY = np.array([78.,701.])/1024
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
    # Draw in the sides of a steep crown or square off a padded one. Taper
    # the extra fullness to zero at the single crest; keep the neck seat and
    # portrait height used by the wearer-specific brow and jaw masks.
    breadth,back,drop,peak,brim = {
        'NATO':   (.020,.038,.032,-.027,.088),
        'China':  (-.065,.021,.014,-.046,.016),
        'Russia': (.093,.078,.095,.053,.039),
        'Iran':   (.019,.137,.158,.012,.069)}[faction]
    dome = clamp((y-8.18)*3.8)
    x += (x-.016)*(breadth*dome+peak*1.68*clamp((y-8.75)*4))
    z += brim*clamp((z-.556)*3.4)*clamp((y-8.48)*9)*clamp((9.04-y)*2.5)
    z -= back*clamp((.16-z)*2)*dome
    y += peak*stroke(y-8.963,.177)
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
        # The donor now supplies the full underturn. Only the soft piping
        # needs an exterior contour, with the two edges buried in the cloth.
        for h,r,k,v in ((-.022,-.048,-1,1),(.002,.026,-.18,.49),(.068,-.019,.84,0)):
            row.append(vertex(p+n*r+UP*h,n+UP*k,'welt',i/(len(contour)-1),v))
        rows.append(row)
    stitch(tris,rows)


def binding(tris,faction):
    # Lapped band on the actual 8.70 contour. The outer corners follow the
    # dome slope; both edges turn under, into the canvas.
    right = np.array([[.016,-.406],[.186,-.370],[.332,-.277],[.451,-.129],
                      [.533,.096],[.534,.347],[.444,.571],[.348,.696],[.213,.802],[.016,.850]])
    path = np.vstack((right,right[-2::-1]*[-1,1]+[.032,0]))
    width,lean,bank = {'NATO':(.057,.059,.014),'China':(.043,-.024,0),
                       'Russia':(.104,.027,.019),'Iran':(.074,-.021,-.071)}[faction]
    rows = []
    for i,(x,z) in enumerate(path):
        n = unit(np.array([x-.016,0,(z-.215)*.79]))
        row = []
        for t,d,k,v in ((-1,-.045,-1,1),(-.86,.024,-.28,.87),
                        (.82,.025,.42,.116),(1,-.045,1,0)):
            h = width*t+.034+lean*(z-.2)+bank*n[0]
            p = [x,8.70+h,z]+(d-.33*h)*n
            row.append(vertex(fit_shell(p,faction),n+UP*k,'collar',i/(len(path)-1),v))
        rows.append(row)
    stitch(tris,rows)
    # Follow two measured meridians of the donor. The narrow raised seam
    # of the green cover becomes a broad turned panel on the heavier slate
    # one; the ochre one laps over on one side. Ends tuck under the band.
    course = ((.320,8.620,-.298,.61,.19,-.77),(.307,8.766,-.264,.63,.32,-.71),
              (.270,8.918,-.207,.55,.57,-.61),(.214,9.027,-.101,.40,.81,-.43),
              (.205,9.090,.075,.33,.93,-.17),(.242,9.090,.183,.38,.92,-.06),
              (.242,9.090,.300,.38,.92,.06),(.205,9.090,.408,.34,.93,.17),
              (.228,9.025,.568,.45,.78,.45),(.290,8.921,.638,.61,.52,.60),
              (.328,8.765,.690,.69,.25,.68),(.338,8.617,.705,.55,.16,.82))
    widths = {'NATO':(.089,.089),'China':(.047,.047),
              'Russia':(.122,.122),'Iran':(.062,.151)}[faction]
    for s,half in zip((-1,1),widths):
        rows = []
        for i,(x,y,z,nx,ny,nz) in enumerate(course):
            n = unit([s*nx,ny,nz])
            across = unit([s,0,0]-nx*n)
            row = []
            for t in (-1,0,1):
                depth = -.046 if i in (0,len(course)-1) else .036-.05*abs(t)
                p = [.016+s*x,y,z]+n*depth+across*half*t
                row.append(vertex(fit_shell(p,faction),n+.46*t*across,'strap',
                                  .5+.44*t,.36+.30*i/(len(course)-1)))
            rows.append(row)
        stitch(tris,rows)


def glasses(tris,faction):
    # Wrap the frame over the temples and expose the cheek planes under it.
    width,height,lift,rake = {'NATO':(1.02,.88,.021,.078),'China':(.95,.96,.014,-.038),
                              'Russia':(1.06,1.08,.013,.012),'Iran':(.99,.85,.024,.112)}[faction]
    shape = np.array([[.029,.028],[.054,.089],[.184,.103],[.321,.089],
                      [.394,.054],[.387,-.044],[.332,-.094],[.203,-.111],
                      [.109,-.094],[.070,-.043]])
    for s in (-1,1):
        def lens(x,y,depth,kind,u,v):
            y = height*y+rake*(x-.211)
            x *= width
            z = .811-1.32*x*x-.06*x-.65*y*y+depth
            return vertex([.016+s*x,8.407+lift+y,z],[s*(2.64*x+.06),1.3*y,1],kind,u,v)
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
        seat = .37*width
        for i,(x,y,z) in enumerate(((seat,8.43+lift+rake*.159,.811-1.32*seat*seat-.06*seat),
                                    (.426,8.43,.487),(.46,8.40,.324),(.39,8.35,.085))):
            temple.append([vertex([.016+s*(x+r),y+h,z],[s,k,.15],'rim',i/3,v)
                           for h,r,k,v in ((-.036,0,-.5,.05),(.025,.002,.5,.47),(.034,-.045,1,.85))])
        stitch(tris,temple)
    bridge = []
    for x in (-.087,0,.087):
        bridge.append([vertex([.016+x,y+lift-.13*abs(x),z-.13*abs(x)],[x,k,1],'rim',.5+x,v)
                       for y,z,k,v in ((8.409,.794,-.5,0),(8.464,.819,.3,.36),(8.489,.750,1,.85))])
    stitch(tris,bridge)


def shoulder(tris,s):
    # Outer line and pitch across the garment. Each cross-section leans down
    # the deltoid; the turned edges tuck into the shirt rather than hovering.
    path = [(.716,6.59,.786,.56),(.676,6.915,.86,.49),(.634,7.118,.771,.39),
            (.614,7.35,.669,.33),(.609,7.569,.532,.29),(.642,7.715,.405,.37),
            (.683,7.837,.245,.43),(.706,7.906,.071,.52),(.696,7.951,-.175,.62),
            (.654,7.892,-.447,.38),(.625,7.728,-.611,.44),
            (.596,7.52,-.719,.4),(.576,7.17,-.764,.24)]
    rows = []
    for i,(x,y,z,pitch) in enumerate(path):
        delta = np.subtract(path[min(i+1,len(path)-1)],path[max(i-1,0)])
        n = unit(np.array([0,-delta[2],delta[1]]))
        across = np.array([s,0,0])
        # Padded at the top, then cinched as it feeds behind the flap.
        width = .246+.121*stroke(i-7,5)+.046*stroke(i-2,1.4)
        roll = .034*stroke(i-3,1.2)+.024*stroke(i-7,3)
        row = []
        for u,r,k in ((0,-.081,-1),(.11,0,-.29),(.89,0,.29),(1,-.096,1)):
            w = (u-.5)*width
            p = [s*x,y,z]+w*across+(r+roll-pitch*w)*n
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
            # Let the gusset swell against the belt. The folded-over lip
            # drops at the front, where the fabric is unsupported.
            sag = max(z,0)*(.048+.054*stroke(v-.326,.18))*(1-.44*x*x)
            p = base+across*(w+h*dip)+UP*(h-.16*w*s-sag)+front*(z*.221*depth)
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
    pitch,cuts,tab,point = {
        'NATO':   (.082,(.018,.123,0),.067,.074),
        'China':  (.012,(0,.032,0),.103,.009),
        'Russia': (-.074,(.105,.008,.104),.094,.039),
        'Iran':   (.268,(0,.058,.109),.058,.106)}[faction]
    for slot in (-1,0,1):
        rows = []
        rise = cuts[slot+1]
        for h,d,tilt,v in ((5.741,-.126,-1,1),(5.819,.042,-.32,.91),(6.237,.034,-.23,.415),
                           (6.281,.126,-.63,.334),(6.403,.112,.04,.245),
                           (6.788,.058,.36,.086),(6.906,.012,.87,.029),(6.832,-.192,1,0)):
            row = []
            for u in (0,.12,.5,.88,1):
                x = .016+slot*.526+(u-.5)*(.533 if slot else .508)
                edge = u==0 or u==1
                lip = stroke(v-.333,.115)
                fold = pitch*(u-.5) if faction=='Iran' else pitch*slot*(u-.5)
                # A stuffed belly below each free lip. The top falls back
                # against the chest; the two outer flaps wrap around it.
                belly = 1-4*(u-.5)**2
                pull = (.045+.038*slot*(u-.5))*belly
                z = (1.089 if not slot else 1.16-abs(x)*.235)+d
                # Run the return right across the opening. Cut only the
                # hanging edge on the bias, not the seam at the chest.
                z += .058*belly*stroke(v-.71,.42)
                z -= .126*clamp(v*6) if edge else .14*(u-.5)**2
                y = h+(rise+fold*lip)*(1-v)-pull*.68-point*belly*lip
                p = [x+.057*slot*v*(1-v),y,z]
                row.append(vertex(p,[(u-.5)*(2.3 if edge else .78)+.23*slot,tilt,1],'flap',u,v))
            rows.append(row)
        stitch(tris,rows)
        # The tab drapes over the *actual* folded centre of each pocket.
        # Sink both ends and turn the sides down to meet its rounded face.
        # A pointed lip can hang below the seam behind it. Start the turn
        # down the belly so the tab climbs over the lip without folding back.
        belly,seam,lip,top,root = (r[2][:3] for r in rows[1:6])
        path = ((.40*belly+.60*seam,-.023,-.84), (.20*belly+.80*seam,.074,-.54),
                (lip,.038,-.17), (top,.033,.24), (.42*root+.58*top,-.031,.74))
        tabs = []
        for i,(p,d,k) in enumerate(path):
            row = []
            for t in (-1,0,1):
                dx = tab*t+.19*pitch*(i-2)
                q = p+[dx,.47*pitch*dx,d-.235*slot*dx-.039*abs(t)]
                row.append(vertex(q,[.235*slot+.46*t,k,1],'tab',.5+.5*t,1-i/4))
            tabs.append(row)
        stitch(tris,tabs)


def collar(tris,faction):
    # An open neckline folded across itself. The loose end sweeps down and
    # forward, while the other end rises from underneath near the jaw. Leave
    # room for the face to turn; no part of the collar rides on the head.
    radius,rise,dip,twist,lap,turn,drop = {
        'NATO':   (.580,-.026,.329,.044,.15,-.16,.078),
        'China':  (.548,.116,.284,-.019,.13,.14,.026),
        'Russia': (.656,.204,.241,.021,.38,-.29,.152),
        'Iran':   (.662,.121,.253,-.148,.48,.47,.257)}[faction]
    rows = []
    for i,a in enumerate(np.linspace(turn-lap,turn+2*np.pi+.18,17)):
        n = np.array([np.sin(a),0,np.cos(a)])
        fall = max(n[2],0)**3
        sweep = -dip*fall+twist*n[0]+.056*np.sin(3*a+.43)
        wrap = stroke(i,2.6)-stroke(16-i,2.3)
        row = []
        for h,r,k,v in ((7.392,-.081,-.63,1),(7.547,.065,-.19,.816),
                        (7.714,-.042,.13,.658),(7.759,.027,-.42,.587),
                        (7.831,.063,.26,.388),(7.959,-.046,.71,.11),(7.897,-.211,1,0)):
            width = radius+r+.085*wrap+.036*np.sin(a*4+v*5)
            tuck = (1-v)*(.15*wrap+rise)-.054*np.cos(a*2+v*4)
            # Keep the throat open for head turns. Let the lower fold
            # fall forward across the placket instead of standing in a tube.
            bib = fall*v
            p = [0,h+sweep+tuck-drop*bib,-.045]+n*[width,0,width+.137+.047*fall]
            p[2] += bib*(.184*stroke(v-.816,.251)-.05)
            row.append(vertex(p,n+UP*k,'collar',i/16,v))
        rows.append(row)
    stitch(tris,rows)


def cargo(s,faction):
    offset,pitch,width,length = {'NATO':(.014,.163,.784,.78),'China':(-.042,.018,.670,.696),
                                 'Russia':(.066,-.102,.823,.851),'Iran':(-.027,.245,.731,.803)}[faction]
    rows = []
    for h,d,k,v in ((3.365,.945,-1,1),(3.44,1.167,-.24,.9),(3.845,1.16,-.04,.39),
                    (3.883,1.211,-.26,.32),(4.106,1.126,.24,.04),(4.163,.93,1,0)):
        row = []
        for u in (0,.116,.5,.884,1):
            z = .157+width*(u-.5)-.116*(h-3.7)
            edge = u==0 or u==1
            y = 4.163-(4.163-h)*(length/.798)+pitch*(u-.5)+s*.046
            p = [s*(d+offset-(.319 if edge else .23*(u-.5)**2)),y,z]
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
    spread,fall,slant,width = {
        'NATO':   (.234,-.027,.118,.431),'China':(.174,.018,-.018,.311),
        'Russia': (.249,-.044,-.117,.491),'Iran':(.203,.024,.244,.404)}[faction]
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
                # The upper tapes converge over the scan's narrow hood.
                x = spread+(u-.5)*.104+.014*np.sin(h*10+s)-.093*h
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
            x = (u-.5)*width
            sag = stroke(v-.328,.18)*(.029-.064*abs(u-.5))
            z = d+.56*x*x+(.14 if u==0 or u==1 else 0)
            row.append(vertex([x,h+fall+slant*x-sag,z],[1.87*(u-.5),k,-1],'gusset',u,v))
        rows.append(row)
    stitch(tris,rows)
    # Cross the two existing tapes with the overhanging hood hem, pressing
    # the ends into the sides. It sits below the roll, clear of the mounts.
    rows = []
    for h,d,k,v in ((.105,-.233,-1,1),(.124,-.392,-.53,.78),
                    (.204,-.369,.23,.21),(.278,-.186,.89,0)):
        row = []
        for u in (0,.129,.50,.871,1):
            x = (u-.5)*(.615+.45*(width-.31))
            y = h-.35*fall+slant*x+.032*(2*u-1)**2
            z = d+1.04*x*x+.08*x+(.119 if u==0 or u==1 else 0)
            row.append(vertex([x,y,z],[1.82*x,k,-1],'collar',u,v))
        rows.append(row)
    stitch(tris,rows)
    return facing(tris)


def fittings(faction):
    head = []
    brow(head,faction)
    binding(head,faction)
    glasses(head,faction)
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
            base = mix(tape,shell,.25+.55*clamp(-28*f)+.14*np.sin(6*v+7*u))
            if name=='flap':
                # Broad relief survives the page reduction: tucked sides,
                # a turned edge, and a darker recess below the hanging flap.
                gusset = clamp((a-.253)*5)*clamp((v-.32)*9)
                under = stroke(f-.074,.122)*clamp(29*f)
                lip = stroke(f+.048,.045)*(1-.9*a)
                dark = .35*yoke+.26*welt+.23*seam+.18*pinch+.21*gusset+.26*under
                raised += .23*lip+.139*stroke(dart-.079,.094)*clamp((v-.38)*12)
            height[tile] = .9*band+raised*3-1.14*dark+.62*clamp(-17*f)-.81*pinch
            tint = print_dye(faction,u.ravel(),v.ravel()*1.15,(u+.3*v).ravel())
            base += (.19 if name=='flap' else .39)*tint.reshape(base.shape)
            orm[tile][:,:,1] = 210-108*clamp((.061-fastener)*95)
        elif name=='tab':
            # Broad woven centre, bound edges and a single folded terminal.
            # Readable by value at a handful of pixels across the tab.
            seam = stroke(a-.318,.068)
            fold = stroke(v-.672,.086)
            thread = stroke(a-.222,.043)*(np.sin(43*v)>.03)
            tip = clamp((v-.71)*26)
            dark = .16+.23*seam+.18*tip+.23*fold
            raised = .24*thread+.32*stroke(v-.563,.082)+.19*stroke(a-.413,.052)
            base = mix(tape,shell,.18+.56*tip)
            height[tile] = 1.85*(raised-dark)+.77*tip
            orm[tile][:,:,1] = 195-41*tip
        elif name=='strap':
            hem = stroke(a-.358,.038)
            thread = stroke(a-.287,.026)*(np.cos(147*v)>-.05)
            box = np.maximum(a/.312,abs(v-.232)/.089)
            buckle = stroke(box-1,.19)
            under = clamp((1-box)*10)
            rib = stroke(abs((v*.97+.027)%.158-.079)-.024,.015)
            dart = stroke(abs(v-.751)-.079,.018)
            dark = .34*stroke(a-.458,.11)+.27*hem+.13*rib+.31*under+.43*buckle+.34*dart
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
            turn = clamp((.29-v)*13)
            base = mix(tape,shell,.39+.61*turn)+_flecks(16*u,6*v)[:,:,None]*7
        elif name=='welt':
            dark = .25+.47*v+.2*stroke(v-.28,.12)
            raised = .32*stroke(v-.14,.09)+.17*stroke(v-.57,.085)*(np.sin(115*u)>-.07)
            height[tile] = 1.45*(raised-dark)
            orm[tile][:,:,1] = 167
        elif name=='lens':
            # Broad cool reflection above a dark ground gradient; a narrow
            # rolled highlight stays readable after minification at play scale.
            horizon = v-.53-.13*u+.24*u*u
            sky = clamp(.48-6*horizon)*(.82+.18*np.cos(u*4))*clamp(.35+v*4)
            glint = stroke(u+v*.34-.397,.116)*stroke(v-.29,.32)
            rgb[tile] = mix(np.array([28,31,32]),np.array([137,157,162]),sky)
            rgb[tile] += glint[:,:,None]*79+stroke(horizon+.101,.099)[:,:,None]*47
            orm[tile] = [253,58,38]
            continue
        else:
            base = np.array([39,37,34])
            raised = .58*stroke(v-.35,.093)
            dark = .42*v
            orm[tile][:,:,1] = 126
        rgb[tile] = base*(1-np.minimum(dark,.72)+raised)[:,:,None]+grain[:,:,None]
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
    # The cover is cut from three panels. Shape the wide central panel over
    # the crown; draw the side panels into broad gathers at the binding.
    bias = {'NATO':.04,'China':-.046,'Russia':.076,'Iran':-.09}[faction]
    crown = a-.221-.215*(9.144-y)+.153*(z-.2)**2+bias*(z-.22)
    seam = stroke(crown,.031)
    thread = stroke(abs(crown)-.041,.015)*(np.sin(83*(z+y*.42))>-.21)
    dart = z-.19+.29*x+.073*np.sin(11*x)
    turnback = clamp((a-.24)*6)*clamp((y-8.54)*5)
    gathers = turnback*(stroke(dart-.223,.067)+stroke(dart+.213,.077))
    ridges = turnback*(stroke(dart-.304,.106)+stroke(dart+.12,.094))
    band = y-8.687+.062*z
    stripe = stroke(band,.079)
    turn = stroke(abs(band)-.063,.016)
    tuck = y-8.434+.058*np.sin(13*x)+.23*(z-.12)
    rear = clamp((.23-z)*2.5)
    fold = stroke(tuck,.043)*rear
    dark = .34*seam+.33*stripe+.27*turn+.31*fold+.21*clamp((8.512-y)*3.2)+.24*gathers
    light = .24*thread+.17*stroke(crown-.044,.05)+.18*stroke(tuck-.06,.055)*rear+.17*ridges
    paint(cap,shell+print_dye(faction,x,y,z)*.92,dark,light,
          .87*stripe+.63*thread-.98*seam-.53*turn-.89*fold+.94*ridges-.91*gathers,216-35*stripe,.55)

    # Shade on the face belongs to the brow and frame, not a baked key light.
    x,y,z = coords(face)
    a = abs(x-.016)
    shade = .27*clamp((y-8.251)*5.1)+.095*clamp((.37-z)*5)
    beard = clamp((8.142-y+.16*a)*9)*clamp((z-.18)*6)
    mouth = y-8.105+.74*a*a
    lips = stroke(mouth,.026)*clamp((.168-a)*31)
    chin = stroke(mouth+.042,.036)*stroke(a,.129)
    cheeks = stroke(y-8.219,.112)*stroke(a-.202,.14)
    nose = stroke(a,.082)*stroke(y-8.25,.096)
    nostril = np.hypot((a-.053)*.81,y-8.194)
    laugh = stroke(a-.088+.63*(y-8.189),.036)*stroke(y-8.148,.086)
    philtrum = stroke(a,.027)*stroke(y-8.153,.036)
    # A softer modelling plane above the cheek and a short shadow beneath
    # the spectacles. Leave the eye line and ink-driven stubble on the rig.
    frame = stroke(y-8.312+.021*np.cos(15*a),.05)*clamp((a-.061)*16)
    color = skin+cheeks[:,None]*[16,-2,-5]+lips[:,None]*[4,-23,-17]
    color -= beard[:,None]*[16,11,8]
    shade += .49*stroke(nostril,.027)+.15*laugh+.095*philtrum+.34*lips+.21*frame
    paint(face,color,shade,.158*cheeks+.188*nose+.153*chin,
          .59*cheeks+.72*nose-.69*lips-.31*laugh+.54*chin,153+31*beard-15*nose,.47)
    x,y,z = coords(neck)
    paint(neck,skin,.21+.2*clamp((7.88-y)*2.4),0,0,186,.7)
    chin = panels((774,865,802,955),(771,606,802,860),(1,930,41,992),(444,283,451,315))
    x,y,z = coords(chin)
    turn = stroke(y-8.114-.17*z,.045)
    paint(chin,tape*.81,.25*turn,.19*stroke(y-8.164-.17*z,.026),-.87*turn,195,.41)

    # The inside neckline is visible above the parted lap. Follow the
    # original front placket and both rear yoke charts up behind the neck.
    lining = panels((592,779,668,923),(915,797,983,918),(821,210,902,304))
    x,y,z = coords(lining)
    fall = y-7.765+.18*z-.095*abs(x)
    seam = stroke(fall+.122,.058)
    light = stroke(fall+.041,.064)
    shade = .2+.19*clamp((8.13-y)*2)+.24*seam
    paint(lining,mix(tape,shell,.38),shade,.15*light,.86*light-.93*seam,220,.45)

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
    # Bias-cut reinforcement over the upper arm, with long folds running
    # away from the stitched sides rather than across the team's label.
    ease = along-.219+.41*z+.27*across
    head = clamp((.903-along)*4)*clamp((along+.232)*6)
    valley = head*(stroke(ease-.13,.081)+stroke(ease+.29,.072))
    crest = head*(stroke(ease-.219,.096)+stroke(ease+.204,.075))
    dark = .29*piping+.26*hem+.29*crease+.25*cuff+.34*seam+.28*elbow_welt+.25*valley
    light = .235*roll+.31*thread+.19*stroke(panel-.059,.041)+.21*crest
    cloth = mix(shell+print_dye(faction,x,y,z),tape,.29*outside*clamp((1-pocket)*8))
    bump = 1.11*roll-crease-.86*piping+.68*thread-.62*hem-.85*seam-.93*elbow_welt
    paint(sleeve,cloth,dark,light,bump+1.06*crest-1.18*valley,214-24*cuff)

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
    # Compression beneath the side pocket and at the inseam. Keep the
    # broad contact tones on the trousers, not projected onto the boots.
    inset = clamp((a-.723)*4)*clamp((.614-abs(z-.16))*6)
    shadow = .221*stroke(y-3.336-.114*z,.182)*inset
    shadow += .134*clamp((.529-a)*3)*clamp((y-2.84)*1.23)
    paint(leg,base,.4*cord+.265*pinch+grime+.32*turn+.16*tucks+shadow,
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
    # Topstitched channels under the front tapes. Treat the centre closure
    # as a broad folded placket, not another horizontal stripe in the ribs.
    a = abs(x)
    tuck = y+.072*z-.058*a+.029*np.sin(x*8)
    rib = stroke(abs((tuck-5.54)%.22-.11)-.065,.033)
    tape_edge = stroke(a-.627,.212)*clamp((y-6.25)*2)
    thread = stroke((tuck-5.54)%.22-.088,.018)*(np.cos(79*(x+.55*z))>-.23)
    yoke = stroke(y-7.25+.29*a,.051)
    throat = clamp((z-.56)*10)
    clasp = np.maximum(abs(x+.027)/.339,abs(y-7.048+.059*x)/.128)
    border = stroke(clasp-1,.198)*throat
    inset = clamp((1-clasp)*8)*throat
    lap = stroke(clasp-.69,.147)*throat
    pleat = stroke(a-.422,.042)*throat*clamp((y-6.39)*3)
    canvas = mix(tape+.45*print_dye(faction,x,y,z),shell,.74*inset)
    paint(jacket,canvas,.17*rib+.34*tape_edge+.32*yoke+.44*border+.23*pleat,
          .21*thread+.19*lap,-.67*rib+.38*thread-.74*yoke-.8*border+.86*inset-.91*pleat,208,.62)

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
    # The folded underside of the yoke and trouser openings. The patch has
    # its own continuous tangent frame; no strips of label or cuff dye are
    # stretched across the exposed joint as the two pieces turn apart.
    cx,cy = (INLAY*1024).astype(int)
    tile = np.s_[cy-33:cy+33,cx-33:cx+33]
    v,u = (np.mgrid[-33:33,-33:33].astype(np.float32)+.5)/26
    crease = u+.24*v-.21*np.cos(3*v)
    seam = stroke(crease-.51,.082)
    roll = stroke(crease-.386,.137)
    pull = stroke(crease+.61,.175)
    lining = mix(tape,shell,.52+.21*v)
    rgb[tile] = lining*(1-.19*seam+.16*roll-.09*pull)[:,:,None]
    height[tile] = .85*roll-1.13*seam-.6*pull
    orm[tile] = [228,218,0]
    normal[tile] = [0,0,1]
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
