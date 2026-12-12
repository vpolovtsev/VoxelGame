"""Fieldglass coachwork. All coordinates are local to the prepared artworks.

Paint the fitted charts, then stitch the luggage and trim into Body. No extra
material, attachment, or changes to the moving meshes (including workshop art).
"""
import numpy as np
from scipy.ndimage import gaussian_filter

from formats import EDGE
from ground_source import Surface


# These are chart coordinates on the pinned 512 sheets, not source GLB UVs.
# The final eleven 16px swatches are vacant even on the 21-colour truck.
# Cloth goes into a separate gutter away from the atlas's released 16px cell.
#                            case enamel,    faded canvas,  cloth x,y,w,h
FINISHES = {
    'type98':       ((85, 96, 69),    (168, 151, 105), (368, 176, 112, 80)),
    't90':          ((102, 105, 83),  (157, 137, 90),  (400, 144, 112, 80)),
    't72':          ((119, 96, 69),   (189, 157, 107), (0, 304, 192, 96)),
    'lys':          ((85, 102, 98),   (168, 147, 111), (48, 496, 256, 16)),
    'lys-ochre':    ((138, 98, 64),   (199, 170, 120), (48, 496, 256, 16)),
    'msta':         ((91, 95, 84),    (149, 125, 90),  (0, 288, 192, 96)),
    'msta-olive':   ((78, 99, 80),    (151, 158, 125), (0, 288, 192, 96)),
    'humvee-signal':((107, 114, 103), (165, 126, 82),  (0, 432, 176, 64)),
    'komodo-signal':((92, 107, 87),   (169, 149, 102), (0, 368, 192, 96)),
    'ural-signal':  ((93, 95, 76),    (163, 138, 103), (0, 320, 192, 96)),
    'gaz-signal':   ((120, 94, 65),   (114, 117, 98),  (64, 416, 192, 80)),
}


def _byte(a):
    return np.clip(a, 0, 255).astype(np.uint8)


def _grain(h, w):
    # Fine tooth, wind-scoured flecks and a slower, broken wash. Independent of
    # source loading order and of any other author's random sequence.
    fine=np.random.default_rng(394).standard_normal((h,w),dtype=np.float32)
    return fine*2.4 + gaussian_filter(fine,1.3)*11 + gaussian_filter(fine,6)*73


def _grade(page, rect, shade, sun, *, strength=.8, wear=1, metal=24):
    """Two pigments over the existing shaded artwork; retain painted creases,
    specular wear and the donor's tangent normals rather than painting them flat.
    """
    x,y,w,h=rect
    paint,detail=(a[y:y+h,x:x+w] for a in page)
    old=paint[:,:,:3].astype(np.float32)
    tone=old @ np.array([.32,.55,.13],np.float32)
    lift=np.minimum(1,tone/36)
    ink=lift[:,:,None]*np.asarray(shade,np.float32) + (tone/143)[:,:,None]*(np.subtract(sun,shade).astype(np.float32))
    flecks=_grain(h,w)*wear
    edge=tone-gaussian_filter(tone,1.2)
    value=flecks + np.clip(edge,-20,24)*.43
    paint[:,:,:3]=_byte(old*(1-strength) + ink*strength + (lift*value)[:,:,None])
    paint[:,:,3]=_byte(paint[:,:,3]*.27 + 130 - value*1.5)
    detail[:,:,2]=_byte(detail[:,:,2]*.18 + metal + np.maximum(0,value-7)*1.5)
    detail[:,:,3]=_byte(detail[:,:,3]*np.clip(.87+tone/410,.88,1))


def _swatch(page,x,y,rgb,rough,metal=0):
    page[0][y:y+16,x:x+16]=(*rgb,rough)
    page[1][y:y+16,x:x+16]=(128,128,metal,255)


def _trimmings(page,name):
    case,canvas,rect=FINISHES[name]
    materials={
        'shadow':((35,37,35),210,5), 'strap':((66,58,47),197,0),
        'steel':((103,107,102),135,116), 'case':(case,171,32),
        'lip':(tuple(c+24 for c in case),157,35), 'brass':((176,151,105),130,95),
        'chalk':((207,197,160),183,8), 'amber':((215,116,49),87,18),
        'rubber':((51,51,45),219,0), 'welt':(tuple(c-35 for c in canvas),232,0),
        'glint':((162,165,155),103,136),
    }
    uv={}
    for j,(key,(rgb,rough,metal)) in enumerate(materials.items()):
        x=336+16*j
        _swatch(page,x,496,rgb,rough,metal)
        uv[key]=(x+8,504)
    # Seamed waxed linen. Pleats collect either side of the two buckles.
    x,y,w,h=rect
    v,u=np.mgrid[:h,:w].astype(np.float32)
    u=(u-4)/(w-9);v=(v-4)/(h-9)
    crease=np.minimum(abs(u-.23),abs(u-.77))
    fold=np.sin(39*v+4*np.sin(7*u)+3*np.sin(13*u+v))*np.exp(-crease*8)
    cloth=_grain(h,w)+15*fold - 26*np.exp(-crease*26) - 15*(abs(u-.5)>.47)
    p,d=(a[y:y+h,x:x+w] for a in page)
    p[:,:,:3]=_byte(cloth[:,:,None]+canvas)
    p[:,:,3]=_byte(222-cloth*.7)
    d[:,:,:2]=_byte(128-np.stack(np.gradient(cloth)[::-1],axis=-1)*1.6)
    d[:,:,2]=0;d[:,:,3]=_byte(243+cloth)
    uv['linen']=np.array([x+4.5,y+4.5]),np.array([w-9,h-9])
    return uv


# Wound quads in an attachment's local frame. The little pressed edges face
# the sky, so they read at a distance without painting a white outline.
_BOX=np.array([[[-1,-1,-1],[-1,1,-1],[1,1,-1],[1,-1,-1]],
               [[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]],
               [[-1,-1,-1],[-1,-1,1],[-1,1,1],[-1,1,-1]],
               [[1,-1,-1],[1,1,-1],[1,1,1],[1,-1,1]],
               [[-1,-1,-1],[1,-1,-1],[1,-1,1],[-1,-1,1]],
               [[-1,1,-1],[-1,1,1],[1,1,1],[1,1,-1]]],float)*.5
_CAP=[[0,1,2,3],[0,3,4,7],[7,4,5,6]]


class _Trim:
    def __init__(self,uv,patches,center,basis):
        self.uv=uv;self.patches=patches;self.center=center;self.basis=basis

    def at(self,point,side=0,rise=0):
        # A side-mounted item faces out. Rise follows the actual fitted skin
        # along +Z, including sloping boots, rather than a flat world plane.
        c=1/np.hypot(1,rise);s=rise*c
        frame=np.array([[1,0,0],[0,c,-s],[0,s,c]])
        if side:frame=np.array([[0,0,-side],[0,1,0],[side,0,0]])@frame
        return _Trim(self.uv,self.patches,point@self.basis+self.center,frame@self.basis)

    def panels(self,points,material):
        p=np.asarray(points).reshape(-1,4,3)@self.basis+self.center
        uv=self.uv[material] if isinstance(material,str) else material
        self.patches.append((p,np.broadcast_to(uv,p.shape[:2]+(2,))))

    def box(self,center,size,material):
        self.panels(_BOX*size+center,material)

    def surface(self,body):
        p,uv=(np.concatenate(a) for a in zip(*self.patches))
        n=np.cross(p[:,1]-p[:,0],p[:,3]-p[:,0]);n/=np.linalg.norm(n,axis=1)[:,None]
        faces=(np.arange(len(p))[:,None]*4+[0,1,2,0,2,3]).reshape(-1,3)
        return Surface(p.reshape(-1,3),np.repeat(n,4,axis=0),uv.reshape(-1,2)/EDGE,faces,body.material,body.node)

    def band(self,left,right,material):
        self.panels(np.stack([left,np.roll(left,-1,0),np.roll(right,-1,0),right],1),material)

    def case(self,w,h,d):
        # Octagonal travel trunk, inset handle, overhanging lid and clasps.
        a=w*.5;b=d*.5;r=min(h,d)*.12
        ring=np.array([[-a+r,0,-b],[-a,0,-b+r],[-a,0,b-r],[-a+r,0,b],
                       [a-r,0,b],[a,0,b-r],[a,0,-b+r],[a-r,0,-b]])
        seam=ring+[0,h*.64,0];lid=ring*1.025+[0,h*.73,0]
        brow=lid+[0,h*.17,0];top=ring*[.97,1,.91]+[0,h,0]
        self.panels(ring[_CAP][:,::-1],'rubber');self.band(ring,seam,'case')
        self.band(seam,lid,'shadow');self.band(lid,brow,'case');self.band(brow,top,'lip')
        self.panels(top[_CAP],'case')
        for side in (-1,1):
            self.box((side*w*.30,h,0),(w*.053,h*.09,d*.78),'lip')
            self.box((side*w*.30,h*.66,b),(w*.065,h*.36,d*.075),'steel')
            self.box((side*w*.30,h*.68,b*1.08),(w*.042,h*.14,d*.032),'brass')
        self.box((0,h+.0008,0),(w*.23,.003,d*.24),'shadow')
        self.box((0,h+.004,0),(w*.18,.005,d*.09),'steel')

    def roll(self,w,h,d):
        # Gathered ends and recessed straps follow the actual silhouette.
        t=np.arange(-4,4)*np.pi/4
        prev=None
        origin,scale=self.uv['linen']
        for u,r in ((0,.76),(.05,.96),(.15,1.03),(.20,.88),(.26,.88),(.32,1),(.56,1.05),
                    (.69,1),(.74,.88),(.80,.88),(.87,1.04),(.96,.98),(1,.79)):
            y=np.cos(t)*r;z=np.sin(t)*r
            ring=np.column_stack([w*(u-.5)+.004*y*np.sin(11*u), h*(.46+.48*y), d*.5*z])
            if prev is None:self.panels(ring[_CAP][:,::-1],'welt')
            else:
                v=np.arange(8)/8
                uv=np.empty((8,4,2));uv[:,:,0]=[start,start,u,u];uv[:,:,1]=v[:,None]+[0,.125,.125,0]
                self.band(prev,ring,'strap' if u in (.26,.80) else origin+scale*uv)
            prev=ring;start=u
        self.panels(ring[_CAP],'welt')
        for side in (-1,1):
            self.box((side*w*.27,h*.89,0),(w*.083,h*.07,d*.20),'brass')
            self.box((side*w*.27,h*.935,0),(w*.045,h*.025,d*.12),'strap')

    def step(self,length):
        for side in (-1,1):
            self.box((side*length*.36,0,.016),(.023,.032,.09),'rubber')
        self.box((0,.005,.04),(length,.018,.064),'steel')
        self.box((0,.016,.043),(length*.92,.006,.037),'rubber')
        self.box((0,.008,.072),(length*.83,.01,.006),'glint')

    def rack(self,w,d):
        for sign in (-1,1):
            self.box((0,.007,sign*d*.38),(w,.022,.025),'rubber')
            self.box((sign*w*.48,.022,0),(.016,.022,d),'steel')
            for z in (-.36,.36):
                self.box((sign*w*.48,.044,z*d),(.012,.04,.016),'steel')
            self.box((sign*w*.48,.064,0),(.014,.013,d*.84),'lip')


# The two scans have only a 40px clear corner at upper left, measured against
# the UV triangles of *all* their original pieces. Leave at least 8px clear.
# On the solid-colour carriers use the wider spaces between the cloth charts.
#                         x, y, size, rim fraction
_HUBS={
    'lys':(0,0,32,.79), 'lys-ochre':(0,0,32,.79), 't72':(208,320,128,.73),
    'humvee-signal':(208,432,64,.51), 'komodo-signal':(208,368,96,.64),
    'ural-signal':(208,320,96,.46),
}


def _hub_paint(page,name,parts,nodes):
    # The UVs travel with the original vertices, including the separate hub
    # and tread materials. No added faces or changes to pivots or wheel radii.
    x,y,size,rim=_HUBS[name]
    radius=size*.394
    a,b=(np.mgrid[:size,:size].astype(np.float32)+.5-size*.5)/radius
    r=np.hypot(a,b);t=np.arctan2(a,b);u=r/rim
    enamel=np.asarray(FINISHES[name][0],np.float32)
    grain=_grain(size,size)
    # Stamped scallops, lip, little catch lights on the embossed centre.
    recess=np.exp(-((u-.63)*7)**2)*np.maximum(0,np.cos(8*t))**2
    stamp=32*(u<.28)-28*(abs(u-.36)<.056)+39*(abs(u-.91)<.047)-55*recess
    rubber=51+12*np.exp(-((r-.94)*31)**2)+6*np.cos(29*t)*(r>.84)
    p,d=(arr[y:y+size,x:x+size] for arr in page)
    rgb=np.where((u<1)[:,:,None],enamel+stamp[:,:,None],rubber[:,:,None]+[4,2,0])
    p[:,:,:3]=_byte(rgb+grain[:,:,None])
    p[:,:,3]=_byte(np.where(u<1,166,222)-grain*2)
    relief=gaussian_filter(stamp+25*(u<1),.64)
    d[:,:,:2]=_byte(128-np.stack(np.gradient(relief)[::-1],-1)*size*.03)
    d[:,:,2]=np.where(u<1,56,0);d[:,:,3]=_byte(255-66*recess)
    for part in parts:
        if part['joint'] not in ('wheel','steer'):continue
        wheel=nodes[part['node']]
        center=part['pivot'][1:]
        extent=np.maximum.reduce([abs(s.position[:,1:]-center).max(0) for s in wheel])
        for s in wheel:
            s.uv[:]=((s.position[:,1:]-center)[:,::-1]*(radius/extent[::-1])+[x+size*.5,y+size*.5])/EDGE


def _touring(page,kit,name):
    if name=='type98':
        _grade(page,(0,0,368,368),(40,49,33),(153,151,113),strength=.39,wear=.66,metal=36)
        kit.at((.438,.389,-.680),1,.025).roll(.266,.082,.131)
        kit.at((-.437,.389,-.687),-1,.025).case(.244,.071,.144)
        for s in (-1,1):
            kit.box((s*.534,.316,-.03),(.019,.016,1.38),'rubber')
            for z in (-.57,-.08,.42):kit.box((s*.543,.312,z),(.01,.032,.048),'steel')
    elif name=='t90':
        # Only glaze the workshop's main paint chart. Its wheel, luggage and
        # panel swatches and the authored relief charts remain untouched.
        _grade(page,(0,0,400,400),(24,29,26),(156,151,126),strength=.26,wear=.88)
        kit.at((.350,.365,-.635),1,.055).case(.178,.073,.151)
        kit.at((-.348,.365,-.634),-1,.055).roll(.195,.088,.137)
    elif name=='t72':
        for rect in ((0,0,296,296),(296,0,216,216)):
            _grade(page,rect,(30,27,22),(171,141,101),strength=.91,wear=1.38)
        kit.at((-.390,.407,-.702),-1).roll(.32,.107,.169)
        kit.at((.396,.411,-.712),1).case(.283,.094,.154)
        for s in (-1,1):
            for z in (-.65,-.22,.21,.64):
                p=kit.at((s*.527,.300,z),s)
                p.box((0,0,0),(.398,.026,.014),'case')
                p.box((0,.014,.006),(.39,.007,.009),'lip')
                p.box((-.162,0,.008),(.029,.052,.013),'steel')
            kit.at((s*.395,.360,.639),s,-.126).case(.261,.054,.126)
    elif name in ('lys','lys-ochre'):
        desert=name=='lys-ochre'
        shade,sun=((42,30,26),(194,156,105)) if desert else ((24,35,35),(132,151,146))
        _grade(page,(0,0,496,496),shade,sun,strength=.91,wear=1.14)
        for s in (-1,1):
            # The two touring editions carry their baggage differently. Keep
            # every pannier below the moving silhouette, outboard of the skin.
            k=kit.at((s*.534,.368,-.29),s)
            k.box((0,0,.009),(1.2,.025,.071),'steel')
            k.box((0,.109,.009),(1.2,.013,.017),'lip')
            if desert:
                k.at((0,.009,.045)).roll(.763,.106,.099)
                for end in (-1,1):k.box((end*.515,.036,.024),(.018,.076,.035),'brass')
            else:
                for x in (-.31,.19):k.at((x,.009,.037)).case(.356,.108,.079)
        if desert:
            kit.at((-.242,.471,.673),-1,-.262).case(.302,.092,.195)
            kit.at((.345,.454,.732),1,-.262).roll(.247,.106,.137)
        else:
            kit.at((.31,.467,.680),1,-.267).roll(.36,.117,.182)
    else:
        jade=name=='msta-olive'
        shade,sun=((52,75,63),(116,144,106)) if jade else ((33,34,29),(166,151,120))
        _grade(page,(0,0,264,264),shade,sun,strength=.95,wear=1.02,metal=9)
        for s in (-1,1):
            p=kit.at((s*.349,.372,.813),s,-.073)
            if jade:
                p.case(.308,.106,.17)
                for i in (-1,1):
                    p.box((i*.119,.107,0),(.012,.005,.133),'chalk')
                kit.at((s*.48,.311,-.22),s).step(.535)
            else:
                p.roll(.373,.116,.15)
                kit.box((s*.487,.297,-.12),(.02,.026,1.44),'rubber')
                for z in (-.73,-.21,.31):kit.box((s*.496,.30,z),(.014,.044,.045),'brass')
        if jade:kit.at((0,.381,-.94)).roll(.435,.083,.108)


def _glass(page,body,material):
    # Smoked glass: dark lower cabin, reflected sky and oblique highlights.
    # Reproject only the pane surfaces, not their donor frames or moving parts.
    y,x=np.mgrid[:64,:80].astype(np.float32);x/=79;y/=63
    sky=.22+.68*y+.17*np.tanh((y-.48)*16)
    streak=21*np.exp(-((x-.22*y-.45)*8)**2)+12*np.exp(-((x-.22*y-.59)*29)**2)
    p=page[0][400:464,432:512];d=page[1][400:464,432:512]
    p[:,:,:3]=_byte([26,34,38]+sky[:,:,None]*[54,84,93]+streak[:,:,None])
    p[:,:,3]=_byte(65+15*(1-y));d[:]=(128,128,39,255)
    if material is None:return
    pane=next(s for s in body if s.material==material)
    x,y,z=pane.position.T
    u=x+z*.61
    pane.uv[:]=np.column_stack((438+68*(u-u.min())/np.ptp(u),405+54*(y-y.min())/np.ptp(y)))/EDGE


def _repaint_panel(body,s,selection):
    # Split at the paint seam. Moving just the vertices on one side drags
    # diagonals through neighbouring charts on the donor's shared corners.
    from ground_source import part
    panel=part(s,selection)
    s.faces=s.faces[~selection]
    body.append(panel)
    return panel


def _enamel(page,s,rect,rgb):
    # A single swatch used to feed the entire cab. Project the coloured faces
    # through a raked rain wash; grime rises from the sill, not the roof.
    x,y,w,h=rect
    p,d=(a[y:y+h,x:x+w] for a in page)
    v=np.arange(h,dtype=np.float32)[:,None]/h
    grit=_grain(h,w)*.62
    patina=grit+gaussian_filter(grit,(6,.65))*.67 + 7 - 44*v**2.6
    p[:,:,:3]=_byte(patina[:,:,None]+rgb)
    p[:,:,3]=_byte(172+v*42-grit*2);d[:]=(128,128,24,255)
    a,b,c=s.position.T
    for axis,value,base,span in ((0,c+.55*a,x,w),(1,-b+.26*a-.12*c,y,h)):
        s.uv[:,axis]=(base+8+(span-16)*(value-value.min())/np.ptp(value))/EDGE


def _light_truck(page,kit,body):
    cab=body[0]
    # Keep trim, lamps and all shared palette corners on the old palette.
    sand=(cab.uv[:,0]*EDGE<108)&(cab.uv[:,1]*EDGE>324)
    panel=_repaint_panel(body,cab,sand[cab.faces].all(1))
    _enamel(page,panel,(0,0,432,208),(177,156,123))
    _glass(page,body,None)
    # This donor has open window holes. Seat four panes just inside the
    # pressed doors and two trapezoids behind the split windscreen.
    mid=-.0513
    for s in (-1,1):
        pane=np.array([[mid+s*.016,.433,.243],[mid+s*.327,.433,.243],
                       [mid+s*.301,.559,.224],[mid+s*.016,.559,.224]])
        tex=np.array([[438,404],[505,404],[505,460],[438,460]])
        kit.panels(pane[::s],tex[::s])
        for a,b in ((-.256,-.083),(.004,.19)):
            pane=np.array([[mid+s*.354,.406,b],[mid+s*.354,.406,a],
                           [mid+s*.341,.532,a],[mid+s*.341,.532,b]])
            kit.panels(pane[::s],tex[::s])
            kit.box((mid+s*.370,.385,a+.049),(.019,.011,.058),'shadow')
        kit.at((mid+s*.35,.143,.013),s).step(.539)
        kit.box((mid+s*.298,.594,-.033),(.019,.014,.505),'steel')
        kit.box((mid+s*.292,.308,-.752),(.092,.038,.012),'shadow')
        kit.box((mid+s*.292,.314,-.76),(.074,.017,.008),'amber')
    boot=kit.at((mid,.533,-.465),rise=.27)
    boot.rack(.472,.289)
    boot.at((-.074,.017,0)).case(.265,.097,.207)
    boot.at((.136,.016,0),1).roll(.225,.109,.119)


def _panel_truck(page,kit,body):
    _grade(page,(0,0,360,360),(42,54,48),(153,160,124),strength=.68,wear=1.13,metal=2)
    # Replace the stretched reference linework on the bonnet with an inset
    # two-piece pressed panel. Keep the original paint at the window posts.
    skin=next(s for s in body if s.material==6)
    front=skin.position[skin.faces].min(1)
    panel=_repaint_panel(body,skin,(front[:,2]>.425)&(front[:,1]>.442))
    _enamel(page,panel,(312,368,112,120),(111,121,93))
    # Muted enamel for the donor's white factor-only perimeter trim.
    _swatch(page,64,496,(135,130,103),185,16)
    for s in (-1,1):
        ridge=kit.at((s*.178,.508,.59),rise=-.082)
        ridge.box((0,0,0),(.014,.011,.308),'rubber')
        ridge.box((s*.022,-.006,0),(.012,.009,.276),'lip')
        ridge.box((s*.086,-.008,.105),(.082,.006,.026),'chalk')
    _glass(page,body,5)
    kit.at((0,.714,-.623)).rack(.56,.311)
    kit.at((-.12,.73,-.625),-1).case(.245,.106,.221)
    kit.at((.126,.73,-.624),1).roll(.264,.128,.179)
    for s in (-1,1):
        kit.at((s*.344,.203,.043),s).step(.445)
        kit.box((s*.355,.483,.201),(.017,.014,.232),'lip')
        kit.box((s*.355,.448,.097),(.022,.024,.074),'shadow')
        kit.box((s*.367,.452,.102),(.011,.011,.063),'steel')
        kit.box((s*.358,.386,-.525),(.024,.017,.379),'rubber')
        kit.box((s*.234,.671,-.809),(.071,.025,.014),'amber')
        kit.box((s*.21,.537,-.807),(.014,.224,.017),'steel')
        kit.box((s*.056,.485,-.816),(.021,.086,.027),'rubber')
        for y in (.436,.593):kit.box((s*.212,y,-.819),(.089,.023,.018),'lip')


def _long_truck(page,kit,body):
    cab=next(s for s in body if s.material==4)
    _enamel(page,cab,(0,416,424,80),(107,117,98))
    _swatch(page,64,496,(91,99,78),169,35)
    _glass(page,body,9)
    # Original folded canopy, with a sun-bleached crown and weather streaks.
    p=page[0][:304,:304];d=page[1][:304,:304]
    v,u=np.mgrid[:304,:304].astype(np.float32)
    drape=(p[:,:,1].astype(np.float32)-54)*.82 + _grain(304,304)
    drape+=5*np.sin(v*.26+np.sin(u*.053+v*.071)) + 2*np.sin(v*.61+u*.1)
    drape+=10*((u>156)&(u<230))
    # A slouching fold and a stitched lower return across the canopy flap.
    edge=u-145+2*np.cos(.094*v)
    drape+=np.where((u>86)&(u<156),17*np.exp(-((edge+3)/2)**2)-27*np.exp(-(edge/2)**2),0)
    p[:,:,:3]=_byte([101,101,79]+drape[:,:,None]);p[:,:,3]=_byte(225-drape*.7)
    d[:,:,:2]=_byte(128-2*np.stack(np.gradient(drape)[::-1],-1));d[:,:,2]=0
    # Curved tie-downs turn over the hem, crown and return on the opposite side.
    for z in (-.845,-.618,-.218,.007):
        for s in (-1,1):
            profile=np.array([[.321,.442],[.304,.677],[.295,.706],[.263,.721],[0,.741]])
            edge=np.column_stack([s*profile[:,0],profile[:,1],np.full(len(profile),z)])
            ribbon=np.stack([edge[:-1],edge[1:],edge[1:]+[0,0,.016],edge[:-1]+[0,0,.016]],1)
            kit.panels(ribbon[:,::s],'strap')
            kit.box((s*.316,.415,z+.008),(.027,.079,.026),'case')
            kit.box((s*.33,.443,z+.008),(.009,.022,.031),'brass')
    for s in (-1,1):
        kit.box((s*.212,.57,-.934),(.015,.245,.011),'strap')
        kit.box((s*.212,.457,-.943),(.033,.023,.011),'brass')
        kit.box((s*.201,.399,-.927),(.096,.02,.01),'chalk')
        kit.box((s*.312,.398,-.425),(.011,.01,.966),'shadow')
        kit.box((s*.314,.459,-.425),(.011,.012,.982),'lip')
        kit.box((s*.243,.394,.429),(.008,.206,.009),'rubber')
        kit.box((s*.252,.397,.25),(.014,.206,.009),'rubber')
        kit.at((s*.244,.215,.34),s).step(.169)
        kit.box((s*.25,.393,.795),(.038,.015,.045),'amber')
    kit.at((0,.665,.342)).rack(.387,.19)
    kit.box((0,.676,.335),(.378,.014,.035),'steel')
    kit.at((0,.68,.335)).roll(.334,.109,.133)


def _cab_over(page,kit,body):
    _grade(page,(0,0,416,416),(33,27,23),(164,143,104),strength=.52,wear=.64,metal=5)
    _glass(page,body,1)
    # The fabric sides, rear flap and tucked top occupy one island on this
    # painted sheet. Retain the scan's folds and window seals beneath the dye.
    c=page[0][121:243,92:351];d=page[1][121:243,92:351]
    y,x=np.mgrid[121:243,92:351]
    cover=(x<=273)|(y<186)
    cloth=c[:,:,1].astype(np.float32)
    c[cover,:3]=_byte((cloth[cover,None]*[1.19,1.02,.8])+[15,12,10])
    c[cover,3]=222;d[cover,2]=1
    for z in (-.592,-.328,-.064):
        kit.box((0,.769,z),(.602,.009,.014),'welt')
        for s in (-1,1):
            kit.box((s*.301,.573,z),(.009,.39,.014),'strap')
            kit.box((s*.306,.391,z),(.012,.029,.024),'brass')
    kit.at((0,.738,.463)).rack(.453,.21)
    kit.at((0,.754,.465)).case(.375,.102,.158)
    for s in (-1,1):
        kit.box((s*.303,.403,-.327),(.013,.012,1.014),'welt')
        kit.box((s*.315,.554,.495),(.018,.012,.208),'lip')
        kit.box((s*.203,.513,-.857),(.013,.29,.016),'strap')
        kit.box((s*.203,.389,-.869),(.029,.032,.011),'brass')


_CARRIERS={'humvee':_light_truck,'komodo':_panel_truck,'ural':_long_truck,'gaz':_cab_over}


def finish(row,glb,nodes,pages,layer):
    page=pages.layers[layer-1];name=glb.path.stem
    body=nodes['Body']
    kit=_Trim(_trimmings(page,name),[],np.zeros(3),np.eye(3))
    if row['kind']=='Jammer':_CARRIERS[row['credit']](page,kit,body)
    else:_touring(page,kit,name)
    if name in _HUBS:_hub_paint(page,name,row['parts'],nodes)
    body.append(kit.surface(body[0]))
