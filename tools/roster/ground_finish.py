"""Fieldglass coachwork. All coordinates are local to the prepared artworks.

Paint the fitted charts and form the body panels in the existing assemblies.
Moving pieces keep their original geometry, joints and contact points.
"""
import numpy as np
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

from formats import EDGE
from ground_source import Surface, islands, part
from ground_fits import clip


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
    return fine*1.5 + gaussian_filter(fine,1.3)*9 + gaussian_filter(fine,6)*73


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


def _ridge(t):
    """A pressed reveal, in texels: shaded return and a softer rolled lip."""
    return 17*np.exp(-((t-1.6)/1.25)**2)-34*np.exp(-((t+.25)/1.07)**2)


def _press(x,y,w,h):
    # Half-extents and clipped corners; no diagonal through the middle.
    a=abs(x)-w;b=abs(y)-h
    return _ridge(np.maximum(np.maximum(a,b),.71*(a+b)+1.1))


def _relief(p,d,form):
    # The pigment, relief and roughness must agree even at grazing angles.
    # Add to, rather than flattening, any normal paint from the source.
    p[:,:,:3]=_byte(p[:,:,:3]+form[:,:,None])
    p[:,:,3]=_byte(p[:,:,3]-.7*form)
    slope=np.stack(np.gradient(gaussian_filter(form,.65))[::-1],-1)
    d[:,:,:2]=_byte(d[:,:,:2]-slope*2.1)
    d[:,:,3]=_byte(d[:,:,3]+np.minimum(0,form)*1.5)


def _texels(s):
    """Pixel centres inside the existing skin, with face and barycentrics.

    Some very small scan triangles bridge distant islands in the simplified
    donor. Don't drag a stain across the intervening unrelated artwork.
    """
    uv=s.uv[s.faces]*EDGE-.5
    pos=s.position[s.faces]
    span=np.linalg.norm(uv-np.roll(uv,1,1),axis=2)
    length=np.linalg.norm(pos-np.roll(pos,1,1),axis=2)
    a,b,c=uv.transpose(1,0,2)
    u=b-a;v=c-a
    det=u[:,0]*v[:,1]-u[:,1]*v[:,0]
    valid=(abs(det)>.1)&(span<length*512+5).all(1)
    lo=np.ceil(uv.min(1)).astype(int)
    w,h=(np.floor(uv.max(1)).astype(int)-lo+1).T
    n=np.where(valid,w*h,0)
    f=np.repeat(np.arange(len(n)),n)
    j=np.arange(len(f))-(n.cumsum()-n)[f]
    x=lo[f,0]+j%w[f];y=lo[f,1]+j//w[f]
    dx=(x-a[f,0])/det[f];dy=(y-a[f,1])/det[f]
    b=dx*v[f,1]-dy*v[f,0];c=dy*u[f,0]-dx*u[f,1]
    inside=(b>=0)&(c>=0)&(b+c<=1)
    return (y[inside],x[inside]),f[inside],b[inside],c[inside]


def _coachwork(page,panels,kit,parts,nodes):
    # Sample the actual fitted trim, including the backs of the baggage and
    # the long skirt returns. No projected shadow, decals or extra faces.
    q=np.concatenate([p for p,_,_ in kit.patches])
    w,h=np.ceil(np.linalg.norm(q[:,[1,3]]-q[:,:1],axis=2)/.022).astype(int).T+1
    n=w*h
    k=np.repeat(np.arange(len(q)),n)
    j=np.arange(len(k))-(n.cumsum()-n)[k]
    u=(j%w[k]/(w[k]-1))[:,None];v=(j//w[k]/(h[k]-1))[:,None]
    a=q[k,0]*(1-u)+q[k,1]*u;b=q[k,3]*(1-u)+q[k,2]*u
    trim=cKDTree(a*(1-v)+b*v)
    rolling=cKDTree(np.concatenate([s.position for m in parts if
        m['joint'] in ('wheel','steer','track') and not m.get('frame',0)
        for s in nodes[m['node']]]))

    # Accumulate *shading*, not positions. One texel may serve both sides
    # of a cab, or a number of nested panels. Shadows stay on fixed skins;
    # the moving wheels never carry a painted stationary shadow with them.
    wash=np.zeros((EDGE,EDGE,4),np.float32)
    for s in panels:
        ij,f,u,v=_texels(s)
        if not len(f):continue
        a,b,c=s.position[s.faces].transpose(1,0,2)
        p=a[f]+(b-a)[f]*u[:,None]+(c-a)[f]*v[:,None]
        wheel=rolling.query(p,distance_upper_bound=.36)[0]
        gap=trim.query(p,distance_upper_bound=.11)[0]
        contact=np.maximum(np.exp(-(wheel/.057)**2),np.exp(-(gap/.042)**2))
        x,y,z=p.T
        # Broken splash line, faint vertical runs and exposed chalky paint.
        # The wash crosses UV seams in the donor's rest space.
        cloud=np.sin(14*x+7*z)+np.sin(19*z-4*y+1.5*np.cos(9*x))
        runs=np.sin(93*x+118*z+2*np.sin(31*z-23*x)+3*y)**8
        road=np.exp(-(wheel/.183)**2)
        soil=np.clip(.23+.83*road-.55*y+.11*cloud+.17*runs,0,1)
        sun=np.clip(3*y-.62,0,1)
        tone=(4+4*cloud)*sun-6*runs-3*soil
        np.add.at(wash,ij,np.column_stack((contact,soil,tone,np.ones_like(tone))))
    # A single narrow reconstruction filter, including the bilinear footprint
    # just outside an island. Don't recolour the rest of the page.
    mask=wash[:,:,3]>0
    wash[mask]/=wash[mask,3,None]
    wash=gaussian_filter(wash,(.72,.72,0))
    use=wash[:,:,3]>.04
    contact,soil,tone=wash[use,:3].T
    paint,detail=page
    rgb=paint[use,:3].astype(np.float32)
    dust=soil*.34
    rgb+=(np.array([141,121,93],np.float32)-rgb)*dust[:,None]+tone[:,None]
    paint[use,:3]=_byte(rgb*(1-.26*contact[:,None]))
    paint[use,3]=_byte(paint[use,3]+28*soil+12*contact)
    detail[use,2]=_byte(detail[use,2]*(1-dust))
    detail[use,3]=_byte(detail[use,3]*(1-.39*contact))


def _seams(page,panels):
    """Bake wear from the actual folds, not the edges of the UV islands.

    Weld for adjacency only. Paint both charts at a hard corner. The vertex
    opposite the shared edge distinguishes an inside fold from an exposed one.
    """
    scuff=np.zeros((EDGE,EDGE),np.float32)
    joint=np.zeros_like(scuff)
    for s in panels:
        f=s.faces
        pos=s.position
        a,b,c=pos[f].transpose(1,0,2)
        normal=np.cross(b-a,c-a)
        normal/=np.maximum(np.linalg.norm(normal,axis=1,keepdims=True),1e-12)
        normal[np.einsum('ij,ij->i',normal,s.normal[f].sum(1))<0]*=-1
        _,weld=np.unique(np.rint(pos*40000).astype(np.int32),axis=0,return_inverse=True)
        t=weld.ravel()[f]
        other=t[:,[1,2,0]]
        key=(np.minimum(t,other)*len(pos)+np.maximum(t,other)).ravel()
        order=key.argsort()
        _,start,count=np.unique(key[order],return_index=True,return_counts=True)
        pair=order[start[count==2,None]+[0,1]]
        i,j=pair.T//3
        bend=np.clip((.92-np.einsum('ij,ij->i',normal[i],normal[j]))*1.5,0,1)
        # Don't paint the small facets of a curved casting or a triangulated scan.
        p=f[i,pair[:,0]%3];q=f[i,(pair[:,0]+1)%3]
        bend*=np.clip((np.linalg.norm(pos[p]-pos[q],axis=1)-.014)*24,0,1)
        outside=np.einsum('ij,ij->i',pos[f[j,(pair[:,1]+2)%3]]-pos[p],normal[i])<0
        for e in pair.T:
            uv0=s.uv[f.ravel()[e]]*EDGE
            uv1=s.uv[f[e//3,(e+1)%3]]*EDGE
            length=np.linalg.norm(uv1-uv0,axis=1)
            use=(bend>0)&(length>1.8)
            steps=np.ceil(length[use]*1.5).astype(int)
            k=np.repeat(np.flatnonzero(use),steps)
            u=(np.arange(len(k))+.5-np.repeat(steps.cumsum()-steps,steps))/np.repeat(steps,steps)
            x,y=(uv0[k]+(uv1[k]-uv0[k])*u[:,None]).astype(int).T
            np.maximum.at(scuff,(y,x),bend[k]*outside[k])
            np.maximum.at(joint,(y,x),bend[k]*~outside[k])

    # A dark, broad capillary stain, a narrow recess, and intermittent bare
    # metal on the *other* kind of fold. Keep the donor's tangent-space detail.
    y,x=np.nonzero(joint+scuff)
    if not len(y):return
    area=np.s_[max(0,y.min()-6):y.max()+7,max(0,x.min()-6):x.max()+7]
    paint,detail=(a[area] for a in page)
    recess=gaussian_filter(joint[area],.77)
    dirt=gaussian_filter(joint[area],2.1)
    grain=_grain(*dirt.shape)
    wear=gaussian_filter(scuff[area],.58)*np.clip(.61+.075*grain,.08,1)
    value=56*wear-52*recess-50*dirt
    paint[:,:,:3]=_byte(paint[:,:,:3]+value[:,:,None]*[.92,.97,1])
    paint[:,:,3]=_byte(paint[:,:,3]-46*wear+34*dirt)
    detail[:,:,2]=_byte(detail[:,:,2]+87*wear)
    detail[:,:,3]=_byte(detail[:,:,3]-100*recess-80*dirt)


def _lens_paint(page,uv):
    # Two ribbed reflectors in the gutter immediately below the glass.
    y,x=(np.mgrid[:32,:32].astype(np.float32)+.5-16)/12
    r=np.hypot(x,y)
    shine=np.exp(-((x+.24)**2+(y-.38)**2)*18)
    rib=14*np.cos(x*32)+7*np.cos(y*16)
    for j,(key,rgb) in enumerate((('lens',(186,193,181)),('indicator',(224,127,47)))):
        origin=432+j*32
        p,d=(a[464:496,origin:origin+32] for a in page)
        value=rib+shine*69-84*r**3+29*np.exp(-((r-.76)*13)**2)-34*y
        p[:,:,:3]=_byte(value[:,:,None]+rgb)
        p[:,:,3]=_byte(73+36*r)
        d[:,:,0]=_byte(128+35*x+12*np.sin(x*32))
        d[:,:,1]=_byte(128+35*y);d[:,:,2]=52;d[:,:,3]=255
        uv[key]=[origin+16,480]
    _swatch(page,496,464,(164,44,27),77,19)
    uv['red']=(504,472)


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
    # The seam falls underneath. The fabric stretches over the crown but
    # gathers diagonally into the ties and bunches up at the turned ends.
    t=2*np.pi*v
    fold=np.sin(6*t+4*np.sin(7*u)+3*np.sin(13*u+np.sin(t)))
    edge=np.minimum(u,1-u)
    cloth=_grain(h,w)*.7+18*fold*np.exp(-crease*9)-37*np.exp(-crease*26)
    cloth-=10+14*np.cos(t)+21*np.exp(-((edge-.044)*68)**2)
    cloth+=10*np.cos(9*t+u*48)*np.exp(-abs(edge)*15)
    # The lap turns under on the exposed face of a folded cover. A raised
    # cord and a worn stitch line flank the shadow just under the overlap.
    lap=v-.682-.018*np.sin(13*u+1.3)+.037*np.exp(-crease*18)
    cloth+=19*np.exp(-((lap+.037)*38)**2)-42*np.exp(-(lap*39)**2)
    cloth+=np.exp(-((lap+.073)*65)**2)*(10+12*np.cos(220*u))
    p,d=(a[y:y+h,x:x+w] for a in page)
    p[:,:,:3]=_byte(cloth[:,:,None]+canvas)
    p[:,:,3]=_byte(222-cloth*.7)
    d[:,:,:2]=_byte(128-np.stack(np.gradient(cloth)[::-1],axis=-1)*1.6)
    d[:,:,2]=0;d[:,:,3]=_byte(243+cloth)
    # Roll ends occupy the welt swatch. Preserve the dark centre sampled by
    # the other binding strips. A winding return breaks up the flat end caps.
    cx,cy=uv['welt']
    cap,normal=(a[cy-8:cy+8,cx-8:cx+8] for a in page)
    v,u=np.mgrid[:16,:16].astype(np.float32)-7.5
    r=np.hypot(u,v)
    _relief(cap,normal,13+17*np.sin(r*2.8+np.arctan2(v,u))-25*np.exp(-(r/2)**2))
    # Webbing and ash slats use the existing strap and chalk cells. Leave
    # their centre samples intact for plain trim; keep even the far ends
    # of a slat within the two mip-3 texel centres.
    cx,cy=uv['strap']
    p,d=(a[cy-8:cy+8,cx-8:cx+8] for a in page)
    seam=np.exp(-((abs(u)-2.6)*1.6)**2)
    _relief(p,d,seam*(39+19*np.cos(v*2.2))-15*np.exp(-((abs(u)-3.9)*2)**2))
    uv['binding']=[cx,cy]+np.array([[-3.8,-3.8],[-3.8,3.8],[3.8,3.8],[3.8,-3.8]])
    cx,cy=uv['chalk']
    p,d=(a[cy-8:cy+8,cx-8:cx+8] for a in page)
    grain=10*np.sin(v*3.1+.6*np.cos(u*.8))+5*np.sin(5*v+.3*u)
    board=(abs(u)>1)|(abs(v)>1)
    p[board,:3]=_byte([174,137,88]+grain[board,None])
    _relief(p,d,np.where(board,grain-58*np.exp(-((abs(v)-4)*1.4)**2),0))
    uv['ash']=[cx,cy]+np.array([[-3.8,-3.8],[-3.8,3.8],[3.8,3.8],[3.8,-3.8]])
    # The pressed case and skirt enamel share one die, with a grimy lower
    # return and a rubbed perimeter rather than a uniform bright outline.
    cx,cy=uv['case']
    p,d=(a[cy-8:cy+8,cx-8:cx+8] for a in page)
    stain=_grain(16,16)*.65+6*np.sin(u*.81+v*.28)-23*np.maximum(0,-v/5)
    p[:,:,:3]=_byte(case+stain[:,:,None]);p[:,:,3]=_byte(176-stain)
    _relief(p,d,_press(u,v,4,3.8)*.85)
    uv['pressed']=[cx,cy]+np.array([[-5,-5],[5,-5],[5,5],[-5,5]])
    uv['linen']=np.array([x+4.5,y+4.5]),np.array([w-9,h-9])
    if name.endswith('-signal'):_lens_paint(page,uv)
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

    def panels(self,points,material,*,rounds=False):
        p=np.asarray(points).reshape(-1,4,3)@self.basis+self.center
        uv=self.uv[material] if isinstance(material,str) else material
        self.patches.append((p,np.broadcast_to(uv,p.shape[:2]+(2,)),rounds))

    def box(self,center,size,material):
        self.panels(_BOX*size+center,material)

    def surface(self,body):
        p=np.concatenate([q for q,_,_ in self.patches])
        uv=np.concatenate([t for _,t,_ in self.patches])
        n=np.cross(p[:,1]-p[:,0],p[:,3]-p[:,0]);n/=np.linalg.norm(n,axis=1)[:,None]
        normals=np.repeat(n[:,None],4,axis=1)
        # Soften the round of a bedroll but not the corded ends or cinches.
        # The eight panels of each course share light, not vertices or UVs.
        start=0
        for q,_,rounds in self.patches:
            end=start+len(q)
            if rounds:
                arc=n[start:end].reshape(-1,8,3)
                edge=arc+np.roll(arc,1,axis=1)
                edge/=np.linalg.norm(edge,axis=2,keepdims=True)
                normals[start:end]=edge[:,(np.arange(8)[:,None]+[0,1,1,0])%8].reshape(-1,4,3)
            start=end
        faces=(np.arange(len(p))[:,None]*4+[0,1,2,0,2,3]).reshape(-1,3)
        return Surface(p.reshape(-1,3),normals.reshape(-1,3),uv.reshape(-1,2)/EDGE,faces,body.material,body.node)

    def band(self,left,right,material):
        self.panels(np.stack([left,np.roll(left,-1,0),np.roll(right,-1,0),right],1),material)

    def reverse(self):
        return _Trim(self.uv,self.patches,self.center,np.diag([-1,1,-1])@self.basis)

    def bar(self,start,end,width,material):
        # A narrow folded section between two points on a canted skin.
        axis=np.subtract(end,start)
        cross=np.cross(axis,[0,0,1])
        cross*=.5*width/np.linalg.norm(cross)
        depth=np.cross(axis,cross)/np.linalg.norm(axis)
        ring=np.array([cross+depth,-cross+depth,-cross-depth,cross-depth])
        self.band(ring+start,ring+end,material)
        self.panels([ring[::-1]+start,ring+end],material)

    def bumper(self,w,h,d):
        # Bent returns, worn top bevel and inset rubber rubbing strip.
        a=w*.5;b=d*.5
        ring=np.array([[-a+d,0,-b],[-a,0,-b*.61],[-a,0,-b*.27],[-a+d,0,b],
                       [a-d,0,b],[a,0,-b*.27],[a,0,-b*.61],[a-d,0,-b]])
        lower=ring*[.97,1,.77]-[0,h*.5,0]
        waist=ring-[0,h*.28,0];edge=ring+[0,h*.36,0]
        top=ring*[.99,1,.81]+[0,h*.5,0]
        self.panels(lower[_CAP][:,::-1],'shadow')
        self.band(lower,waist,'rubber');self.band(waist,edge,'pressed')
        self.band(edge,top,'lip');self.panels(top[_CAP],'case')
        self.box((0,0,b),(w-2.3*d,h*.32,.006),'rubber')

    def lamp(self,r,glass='lens'):
        t=np.arange(8)*np.pi/4+np.pi/8
        circle=np.column_stack((np.cos(t),np.sin(t),np.zeros(8)))
        rim=circle*r
        outer=rim+[0,0,.012]
        inner=rim*.82+[0,0,.016]
        self.band(rim-[0,0,.014],outer,'shadow')
        self.band(outer,inner,'glint')
        self.panels(inner[_CAP],self.uv[glass]+circle[_CAP,:2]*12)

    def grille(self,w,h,count):
        self.box((0,0,0),(w,h,.016),'shadow')
        for y in (-h*.51,h*.51):self.box((0,y,.007),(w+.012,.009,.012),'lip')
        for cx in np.linspace(-w*.465,w*.465,count):
            self.box((cx,0,.011),(.009,h,.016),'steel')

    def mirror(self,side):
        self.bar((0,0,0),(side*.078,.038,0),.009,'shadow')
        self.box((side*.078,.071,0),(.049,.088,.023),'rubber')
        self.box((side*.078,.071,-.012),(.04,.076,.004),'glint')

    def valance(self,width,profile,tilt=0):
        # An eight-point folded cross section, running across the body.
        contour=np.column_stack((np.zeros(8),profile))
        delta=np.array([1,tilt,0])*width*.5
        left=contour-delta;right=contour+delta
        self.panels(left[_CAP],'case');self.panels(right[_CAP][:,::-1],'case')
        for j,m in enumerate(('rubber','steel','case','lip','case','case','case','shadow')):
            k=(j+1)%8
            self.panels([left[j],right[j],right[k],left[k]],'pressed' if m=='case' else m)

    def case(self,w,h,d):
        # Octagonal travel trunk, inset handle, overhanging lid and clasps.
        a=w*.5;b=d*.5;r=min(h,d)*.12
        ring=np.array([[-a+r,0,-b],[-a,0,-b+r],[-a,0,b-r],[-a+r,0,b],
                       [a-r,0,b],[a,0,b-r],[a,0,-b+r],[a-r,0,-b]])
        seam=ring+[0,h*.64,0];lid=ring*1.025+[0,h*.73,0]
        brow=lid+[0,h*.17,0];top=ring*[.97,1,.91]+[0,h,0]
        self.panels(ring[_CAP][:,::-1],'rubber');self.band(ring,seam,'pressed')
        self.band(seam,lid,'shadow');self.band(lid,brow,'case');self.band(brow,top,'lip')
        # At mip 3 only two texels remain in a 16px swatch. Stay inside
        # their centres, including quantisation of the baked UVs.
        uv=self.uv['case']+top[:,[0,2]]*[3.9/a,3.9/b]
        self.panels(top[_CAP],uv[_CAP])
        for side in (-1,1):
            self.box((side*w*.30,h,0),(w*.053,h*.09,d*.78),'lip')
            self.box((side*w*.30,h*.66,b),(w*.065,h*.36,d*.075),'steel')
            self.box((side*w*.30,h*.68,b*1.08),(w*.042,h*.14,d*.032),'brass')
        self.box((0,h+.0008,0),(w*.23,.003,d*.24),'shadow')
        self.box((0,h+.004,0),(w*.18,.005,d*.09),'steel')

    def _wrap(self,rings,u,cap,*,rounds=False,closed=True):
        # Same cutting pattern as the cloth chart, with two actual bands
        # replacing the compressed strips. No coplanar strap overlays.
        self.panels(rings[0,_CAP][:,::-1],cap[_CAP][:,::-1])
        self.panels(rings[-1,_CAP],cap[_CAP])
        i=np.arange(len(u)-1)[:,None,None]+[0,0,1,1]
        j=np.arange(8 if closed else 7)[:,None]+[0,1,1,0]
        origin,scale=self.uv['linen']
        uv=np.empty((len(u)-1,len(j),4,2))
        uv[:,:,:,0]=u[i];uv[:,:,:,1]=j/8
        uv*=scale;uv+=origin
        uv[(u[:-1]==.20)|(u[:-1]==.74)]=self.uv['binding']
        self.panels(rings[i,j%8],uv.reshape(-1,4,2),rounds=rounds)

    def quilt(self,w,h,d,drop=0):
        # Folded waterproof: turned rear edge, stuffed crown, projecting
        # lap and tucked-under hem. The lip hangs past the bearer if there
        # is room, otherwise the bottom is buried in the fitted seat.
        profile=np.array([[0,-.45],[.62,-.5],[.91,-.37],[1,.23],
                          [.80,.45],[.42,.514],[.12,.493],[0,.41]])
        u=np.array([0,.20,.26,.53,.74,.80,1])
        fullness=np.array([.94,.78,.78,1,.83,.83,.88])[:,None]
        y,z=profile.T
        rings=np.empty((len(u),8,3))
        rings[:,:,0]=w*(u[:,None]-.5+.017*z*np.sin(9*u[:,None]))
        rings[:,:,1]=h*fullness*y-drop*np.array([0,0,0,0,0,.38,1,1])
        rings[:,:,2]=d*z*(.79+.21*fullness)
        origin,scale=self.uv['linen']
        cap=origin+scale*np.column_stack((.5+.72*z,.11+.62*y))
        self._wrap(rings,u,cap,closed=drop>0)

    def roll(self,w,h,d):
        # Gathered ends and recessed straps follow the actual silhouette.
        t=np.arange(-4,4)*np.pi/4
        cap=self.uv['welt']+3.9*np.column_stack((np.cos(t),np.sin(t)))
        u=np.array([0,.05,.15,.20,.26,.32,.56,.69,.74,.80,.87,.96,1])
        r=np.array([.76,.96,1.03,.88,.88,1,1.05,1,.88,.88,1.04,.98,.79])[:,None]
        y=np.cos(t)*r;z=np.sin(t)*r
        x=w*(u[:,None]-.5)+.004*y*np.sin(11*u[:,None])
        rings=np.stack((x,h*(.46+.48*y),d*.5*z),-1)
        self._wrap(rings,u,cap,rounds=True)
        for side in (-1,1):
            self.box((side*w*.27,h*.89,0),(w*.083,h*.07,d*.20),'brass')
            self.box((side*w*.27,h*.935,0),(w*.045,h*.025,d*.12),'strap')

    def slats(self,w,h,d):
        # The four boards close the top of the crate. The iron bands
        # continue over the ends and all the way down to the bearer.
        self.panels(_BOX[:5]*[w,h,d]+[0,h*.5,0],'strap')
        for z in (-.375,-.125,.125,.375):
            self.panels(_BOX[5]*[w,0,d*.25]+[0,h,z*d],'ash')
        for s in (-1,1):
            self.box((0,h*.45,s*d*.49),(w*.98,h*.67,d*.07),'welt')
            self.box((s*w*.36,h*.52,0),(w*.067,h*1.06,d*1.09),'steel')
            self.box((s*w*.36,h*.58,d*.551),(w*.05,h*.28,d*.034),'brass')

    def peak(self,w,d):
        # Folded rain visor. Wrap the leading edge back underneath; the
        # short end cheeks meet the window pillars, not the glass.
        a=w*.5
        left=np.array([[-a,0,0],[-.93*a,-.21*d,d],[-.93*a,-.32*d,d],
                       [-a,-.38*d,0]])
        right=left*[-1,1,1]
        self.panels([left[::-1],right],'case')
        for i,material in enumerate(('case','lip','shadow')):
            self.panels([left[i],left[i+1],right[i+1],right[i]],material)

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


def _tire_paint(page):
    # One full turn, with room either side of the seam. Continuous chevrons
    # across the crown, then short shoulder blocks and a dusted outer edge.
    y,x=np.mgrid[:192,:32].astype(np.float32)+.5
    x=(x-16)/12
    y=(y-15)/162
    v=np.abs(x)
    # Twenty-seven broad blocks per turn. The compressed centre of each
    # block rubs clean, but dry earth stays down either side of the tread.
    pitch=27*y+.53*v+.32*np.tanh((v-.6)*12)
    rib=np.cos(pitch*2*np.pi)
    valley=np.exp(-((v-.58)*17)**2)
    crown=np.tanh(2.2*(rib+.29))
    rubber=17*crown-27*valley+11*np.exp(-((v-.86)*8)**2)-18*v**5
    grit=_grain(192,32)*.7+5*np.cos(8*np.pi*y+3*x)
    silt=np.clip(.4-.42*crown+.42*valley+.037*grit,0,1)
    p,d=(a[208:400,464:496] for a in page)
    p[:,:,:3]=_byte([62,60,56]+(rubber+grit)[:,:,None]+silt[:,:,None]*[21,14,5])
    p[:,:,3]=_byte(208-.58*rubber+26*silt)
    d[:,:,:2]=_byte(128-2.5*np.stack(np.gradient(gaussian_filter(rubber,.62))[::-1],-1))
    d[:,:,2]=0;d[:,:,3]=_byte(221+rubber*1.7)


def _wrap_tire(s,center,radius):
    pos=s.position
    radial=pos[:,1:]-center
    crown=np.linalg.norm(radial,axis=1)>.88*radius
    faces=crown[s.faces].all(1)
    if not faces.any():return
    # Duplicate only the vertices along the UV break and the shoulder. The
    # original positions, normals and triangle order stay on their own axle.
    index=s.faces[faces]
    angle=np.arctan2(radial[:,1],radial[:,0])/(2*np.pi)+.5
    seam=np.ptp(angle[index],axis=1)>.5
    key=index+len(pos)*(seam[:,None]&(angle[index]<.5))
    unique,remap=np.unique(key,return_inverse=True)
    ids=unique%len(pos)
    s.faces[faces]=remap.reshape(-1,3)+len(pos)
    x=pos[ids,0]
    uv=np.column_stack([468+24*(x-x.min())/np.ptp(x),223+162*(angle[ids]+unique//len(pos))])
    s.position=np.vstack((pos,pos[ids]))
    s.normal=np.vstack((s.normal,s.normal[ids]))
    s.uv=np.vstack((s.uv,uv/EDGE))


def _belt_paint(page,parts,nodes):
    # The flat-colour belts, including the two scan derivatives, have a
    # complete separate island per pad. Refit the same finish in each phase
    # rather than indexing through the workshop's different vertex order.
    y,x=np.mgrid[:32,:16].astype(np.float32)+.5
    x=(x-8)/5;y=(y-16)/11
    rim=np.exp(-((abs(x)-.87)*7)**2)
    rib=np.exp(-((abs(y)-.64+.18*abs(x))*8)**2)
    recess=np.exp(-((abs(y)-.87)*10)**2)
    rub=39*rim+47*rib
    wear=rub-32*recess+_grain(32,16)*.72
    p,d=(a[304:336,496:512] for a in page)
    p[:,:,:3]=_byte([68,62,53]+wear[:,:,None]+rub[:,:,None]*[-.08,.03,.19])
    p[:,:,3]=_byte(203-1.18*rub+22*recess)
    d[:,:,:2]=_byte(128-2*np.stack(np.gradient(gaussian_filter(wear,.5))[::-1],-1))
    d[:,:,2]=_byte(38+rub*2);d[:,:,3]=_byte(224+rub-71*recess)
    for mount in parts:
        if mount['joint']!='track':continue
        for s in nodes[mount['node']]:
            labels=islands(s)
            # Principal direction in the side view follows the curved loop.
            for k in np.unique(labels):
                ids=np.unique(s.faces[labels==k])
                x,y,z=s.position[ids].T
                y=y-y.mean();z=z-z.mean()
                a=.5*np.arctan2(2*(y@z),z@z-y@y)
                v=y*np.sin(a)+z*np.cos(a)
                s.uv[ids,0]=(499+10*(x-x.min())/np.ptp(x))/EDGE
                s.uv[ids,1]=(309+22*(v-v.min())/np.ptp(v))/EDGE


def _hub_paint(page,name,parts,nodes):
    # The UVs travel with the original vertices, including the separate hub
    # and tread materials. No added faces or changes to pivots or wheel radii.
    x,y,size,rim=_HUBS[name]
    radius=size*.394
    a,b=(np.mgrid[:size,:size].astype(np.float32)+.5-size*.5)/radius
    r=np.hypot(a,b);t=np.arctan2(a,b);u=r/rim
    enamel=np.asarray(FINISHES[name][0],np.float32)
    grain=_grain(size,size)
    # Separate dished rim, circular bolt seats and rubber. Keep the smallest
    # scans readable with six wider impressions instead of subpixel studs.
    n=6 if size<=64 else 8
    recess=np.exp(-((u-.69)*6.2)**2)*np.maximum(0,np.cos(n*t))
    stud=np.exp(-((u-.46)*14)**2)*np.maximum(0,np.cos(n*t))**2
    inner=np.exp(-((u-.33)*16)**2)
    bead=np.exp(-((u-.93)*14)**2)
    stamp=28*np.exp(-(u/.24)**4)-32*inner+36*bead-56*recess+58*stud
    # A rubbed crescent and a patch of dry earth travel with the rotation;
    # no stationary top highlight baked into these charts.
    scuff=np.exp(-((r-.86)*6)**2)*np.maximum(0,np.cos(t+.76))**5
    rubber=50+13*np.exp(-((r-.94)*24)**2)+7*np.cos(27*t)*(r>.87)
    rubber+=14*np.exp(-((u-1.14)*17)**2)-13*np.exp(-((u-1.04)*22)**2)
    rubber-=9*np.exp(-((r-.82)*38)**2)
    p,d=(arr[y:y+size,x:x+size] for arr in page)
    rgb=np.where((u<1)[:,:,None],enamel+stamp[:,:,None],rubber[:,:,None]+[4,2,0])
    p[:,:,:3]=_byte(rgb+grain[:,:,None]+scuff[:,:,None]*[31,24,12])
    p[:,:,3]=_byte(np.where(u<1,171-27*bead-32*stud,220)+13*scuff-grain)
    relief=gaussian_filter(np.where(u<1,.72*stamp+24,rubber-50),.65)
    d[:,:,:2]=_byte(128-np.stack(np.gradient(relief)[::-1],-1)*size*.031)
    d[:,:,2]=_byte(np.where(u<1,38+85*stud+73*bead,0))
    d[:,:,3]=_byte(253-83*recess-37*inner-47*np.exp(-((u-1.04)*21)**2))
    road=name.endswith('-signal')
    if road:_tire_paint(page)
    for part in parts:
        if part['joint'] not in ('wheel','steer'):continue
        wheel=nodes[part['node']]
        center=part['pivot'][1:]
        extent=np.maximum.reduce([abs(s.position[:,1:]-center).max(0) for s in wheel])
        for s in wheel:
            s.uv[:]=((s.position[:,1:]-center)[:,::-1]*(radius/extent[::-1])+[x+size*.5,y+size*.5])/EDGE
            if road:_wrap_tire(s,center,max(extent))


def _road_dust(page,name,parts,nodes):
    # The remaining wheels and belts have authored UVs. Lift their dark
    # relief out of the chassis shadow, keeping the workshop hub artwork
    # intact. Shared texels get one coat, not one per wheel or belt phase.
    if name in _HUBS and name.endswith('-signal'):return
    mask=np.zeros((EDGE,EDGE),bool)
    for m in parts:
        if m['joint'] not in ('wheel','steer','track') or m.get('frame',0):continue
        if m['joint']!='track' and name in _HUBS:continue
        for s in nodes[m['node']]:
            ij,_,_,_=_texels(s)
            mask[ij]=True
    p,d=page
    rgb=p[mask,:3].astype(np.float32)
    rub=np.clip((rgb[:,1]-48)/66,0,1)
    earth=np.clip(1-rgb[:,1]/108,0,1)
    p[mask,:3]=_byte(rgb+earth[:,None]*[26,21,14]+rub[:,None]*[9,11,14])
    p[mask,3]=_byte(192+.18*(p[mask,3].astype(np.float32)-170)-54*rub+21*earth)
    d[mask,2]=_byte(.37*d[mask,2]+82*rub)


# Fold each exposed wheel-arch corner over the end of its existing skin.
# Entries are centre, span and the traced y,z contour of the turned edge.
_BROWS={
    'type98':(.432,.207,[(.191,.95),(.186,.973),(.207,.981),(.238,.976),
                         (.273,.945),(.305,.866),(.289,.863),(.232,.924)]),
    't90':(.359,.197,[(.227,.95),(.221,.972),(.241,.981),(.269,.977),
                      (.344,.923),(.354,.883),(.331,.877),(.273,.927)]),
    't72':(.408,.238,[(.21,.949),(.205,.972),(.222,.982),(.26,.974),
                      (.308,.942),(.34,.867),(.32,.864),(.25,.923)]),
    'msta':(.388,.205,[(.247,1.01),(.241,1.034),(.26,1.044),(.291,1.041),
                       (.355,.988),(.376,.946),(.358,.939),(.287,.985)]),
}


def _skirt(kit,name):
    # The original long blank side faces read as a single plastic slab.
    # Recessed returns break them into pressed, overlapping skirt sections.
    x,y,z0,z1,h,n={
        'type98':(.536,.237,-.728,.834,.12,6),
        't72':(.529,.263,-.767,.82,.061,5),
        't90':(.459,.291,-.70,.753,.111,6),
        'msta':(.49,.272,-.782,.786,.09,5),
        'msta-olive':(.49,.272,-.782,.786,.09,5),
    }[name]
    pitch=(z1-z0)/n
    cx,span,profile=_BROWS[name.split('-')[0]]
    for side in (-1,1):
        kit.at((side*cx,0,0)).valance(span,profile)
        for j in range(n):
            z=z0+(j+.5)*pitch
            offset=.012 if name=='t90' and z>.08 else 0
            panel=kit.at((side*(x+offset),y,z),side)
            w=pitch*.49
            # Tuck the top under the painted moulding; leave the lower
            # edge of the original skirt visible between each return.
            ring=np.array([[-w,-.27*h,0],[-w+.02,-.5*h,0],[w-.02,-.5*h,0],
                           [w,-.27*h,0],[w,.43*h,0],[w-.011,.50*h,0],
                           [-w+.011,.50*h,0],[-w,.43*h,0]])
            inset=ring*[.96,.82,1]+[0,0,.009]
            panel.band(ring-[0,0,.006],inset,'rubber')
            uv=panel.uv['case']+inset[:,:2]*[5/w,12/h]
            panel.panels(inset[_CAP],uv[_CAP])
            # Press the ridge into the panel instead of six box faces per
            # lip. This pays for the folded cover on the busiest assembly.
            rib=np.array([[-w*.78,.31*h-.005,.009],[-w*.75,.31*h,.013],
                          [-w*.78,.31*h+.005,.009]])
            far=rib*[-1,1,1]
            panel.panels([rib[0],far[0],far[1],rib[1]],'case')
            panel.panels([rib[1],far[1],far[2],rib[2]],'lip')


def _scan_nose(kit,body,desert):
    # The scan dissolved into thin spikes at the front corners. Cut the
    # distorted strip back to the intact paint, then continue its crossfall
    # with a single folded apron and two turned-down mudguards.
    body[0]=clip(body[0],(0,0,-1,-.914))
    kit.valance(.674,[(.287,.874),(.292,.954),(.327,.992),(.39,.999),
                      (.41,.988),(.445,.91),(.458,.859),(.391,.859)],-.034)
    for s in (-1,1):
        k=kit.at((s*.441,-s*.015,0))
        k.valance(.226,[(.348,.857),(.349,1.011),(.359,1.029),(.394,1.029),
                        (.416,1.009),(.445,.91),(.462,.852),(.419,.852)],-.034)
        k.box((0,.376,1.03),(.182,.018,.009),'rubber')
        k.box((0,.42,.994),(.126,.022,.032),'steel')
        k.box((0,.425,1.012),(.077,.014,.008),'chalk')
        k.box((s*.051,.425,1.012),(.017,.014,.008),'amber')
        kit.at((s*.554,.421,.584),s).box((0,0,0),(.514,.023,.02),'lip')
    if not desert:
        # Recessed louvres over the smeared black streaks on the scan.
        hood=kit.at((-.298,.557,.54))
        hood.box((0,0,0),(.343,.018,.285),'case')
        hood.box((0,.011,0),(.313,.009,.254),'shadow')
        for x in np.linspace(-.142,.142,12):
            hood.box((x,.018,0),(.012,.009,.238),'steel')


def _touring(page,kit,name,body):
    if not name.startswith('lys'):_skirt(kit,name)
    if name=='type98':
        _grade(page,(0,0,368,368),(40,49,33),(153,151,113),strength=.39,wear=.66,metal=36)
        kit.at((.438,.389,-.680),1,.025).roll(.266,.082,.131)
        kit.at((-.437,.389,-.687),-1,.025).case(.244,.071,.144)
        # Seat the blanket along the unmarked sloping shoulder.
        kit.at((-.431,.315,.736),rise=-.184).at((0,0,0),-1).quilt(.386,.083,.196)
        for s in (-1,1):
            kit.box((s*.534,.316,-.03),(.019,.016,1.38),'rubber')
            for z in (-.57,-.08,.42):kit.box((s*.543,.312,z),(.01,.032,.048),'steel')
    elif name=='t90':
        # Only glaze the workshop's main paint chart. Its wheel, luggage and
        # panel swatches and the authored relief charts remain untouched.
        _grade(page,(0,0,400,400),(24,29,26),(156,151,126),strength=.26,wear=.88)
        kit.at((.350,.365,-.635),1,.055).case(.178,.073,.151)
        kit.at((-.348,.365,-.634),-1,.055).roll(.195,.088,.137)
        kit.at((.354,.358,.737),rise=-.087).at((0,0,0),1).slats(.302,.069,.144)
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
        kit.at((-.395,.360,.639),rise=-.126).at((0,0,0),-1).case(.261,.054,.126)
        kit.at((.434,.354,.667),rise=-.13).at((0,0,0),1).quilt(.347,.081,.19,.058)
    elif name in ('lys','lys-ochre'):
        desert=name=='lys-ochre'
        shade,sun=((42,30,26),(194,156,105)) if desert else ((24,35,35),(132,151,146))
        _grade(page,(0,0,496,496),shade,sun,strength=.91,wear=1.14)
        _scan_nose(kit,body,desert)
        for s in (-1,1):
            # The two touring editions carry their baggage differently. Keep
            # every pannier below the moving silhouette, outboard of the skin.
            k=kit.at((s*.534,.368,-.29),s)
            k.box((0,0,.009),(1.2,.025,.071),'steel')
            k.box((0,.109,.009),(1.2,.013,.017),'lip')
            if desert:
                # Long double stow: folded fly below, bedroll above. The
                # outer hem clears the scan's rolling artwork.
                k.at((0,-.044,.058)).quilt(1.09,.086,.064,.018)
                k.at((0,.009,.045)).roll(.763,.106,.099)
                for end in (-1,1):k.box((end*.515,.036,.024),(.018,.076,.035),'brass')
            else:
                k.at((s*.32,.009,.037)).case(.454,.108,.079)
                k.at((-s*.216,.009,.037)).slats(.478,.092,.067)
        if desert:
            kit.at((-.275,.556,.575),-1).case(.302,.092,.195)
            kit.at((.345,.454,.732),1,-.262).roll(.247,.106,.137)
        else:
            kit.at((.31,.467,.680),1,-.267).roll(.36,.117,.182)
            kit.at((-.216,.444,.915),rise=-.425).slats(.403,.063,.115)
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
                kit.at((s*.502,.321,-.233),s).quilt(.418,.078,.083,.019)
            else:
                p.roll(.373,.116,.15)
                kit.box((s*.487,.297,-.12),(.02,.026,1.44),'rubber')
                for z in (-.73,-.21,.31):kit.box((s*.496,.30,z),(.014,.044,.045),'brass')
        if jade:
            kit.at((0,.381,-.94)).roll(.435,.083,.108)
            kit.at((0,.315,.825),rise=-.34).slats(.418,.058,.165)
        else:
            # Broad low cover over the rear return, hanging down rather
            # than building up into the swept space above the deck.
            kit.at((0,.373,-.953)).reverse().quilt(.514,.035,.142,.108)


def _glass(page,body,material):
    # Smoked glass: dark lower cabin, reflected sky and oblique highlights.
    # Reproject only the pane surfaces, not their donor frames or moving parts.
    y,x=np.mgrid[:64,:80].astype(np.float32)+.5
    x=(x-5)/70;y=(y-5)/54
    # Set the dark seat back, headrest and dash *behind* the reflections.
    # Keep the scene opaque; a second pane never leaks through the cabin.
    chair=((abs(x-.56)<.244)&(y<.35))|(((x-.56)/.136)**6+((y-.47)/.153)**6<1)
    shade=gaussian_filter(chair.astype(np.float32),1.25)
    skyline=.43+.037*np.sin(9*x)+.022*np.sin(27*x)+.009*np.cos(58*x)
    sky=.15+.53*y+.19*np.tanh((y-skyline)*16)
    # Cabin pillar and dash in the near field; a cool, broken horizon in
    # the reflection. Let the rim collect dust outside the wiped glass.
    pillar=np.exp(-((x+.12*y-.86)/.068)**4)
    dash=np.exp(-((y-.135-.035*x)/.039)**2)
    streak=28*np.exp(-((x-.36*y-.12)*8)**2)+13*np.exp(-((x-.36*y-.32)*27)**2)
    seal=np.minimum(np.minimum(x,1-x),np.minimum(y,1-y))
    gasket=np.clip((seal-.011)*38,0,1)
    border=np.exp(-((seal-.054)*27)**2)
    dust=np.clip((.13-seal)*7,0,1)*(1+.044*_grain(64,80))
    glare=streak-31*shade-18*pillar-13*(y<.12)+15*dash-33*np.exp(-((y-.99)*9)**2)
    p=page[0][400:464,432:512];d=page[1][400:464,432:512]
    rgb=[24,31,32]+sky[:,:,None]*[75,104,126]+glare[:,:,None]+dust[:,:,None]*[32,25,13]
    p[:,:,:3]=_byte(24+(rgb-24)*gasket[:,:,None])
    p[:,:,3]=_byte(194-147*gasket+16*(1-y)+34*dust)
    d[:,:,:2]=_byte(128-26*np.stack(np.gradient(border)[::-1],-1))
    d[:,:,2]=_byte(12+42*gasket);d[:,:,3]=_byte(148+107*gasket-23*border)
    if material is None:return
    pane=next(s for s in body if s.material==material)
    labels=islands(pane)
    for k in np.unique(labels):
        ids=np.unique(pane.faces[labels==k])
        x,y,z=pane.position[ids].T
        u=x if np.ptp(x)>np.ptp(z) else z
        pane.uv[ids,0]=(437+70*(u-u.min())/np.ptp(u))/EDGE
        pane.uv[ids,1]=(405+54*(y-y.min())/np.ptp(y))/EDGE


def _repaint_panel(body,s,selection):
    # Split at the paint seam. Moving just the vertices on one side drags
    # diagonals through neighbouring charts on the donor's shared corners.
    panel=part(s,selection)
    s.faces=s.faces[~selection]
    body.append(panel)
    return panel


def _enamel(page,s,rect,rgb):
    # Separate top, side and end projections so the folds of a door do not
    # leave a diagonal bruise on the roof. Mirrored sides share one chart.
    x,y,w,h=rect
    p,d=(a[y:y+h,x:x+w] for a in page)
    a,b,c=s.position[s.faces].transpose(1,0,2)
    axis=np.abs(np.cross(b-a,c-a)).argmax(1)
    # Split just the UV seams, retaining all faces for the crease wash.
    count=len(s.position)
    key,remap=np.unique(s.faces+axis[:,None]*count,return_inverse=True)
    ids=key%count;chart=key//count
    s.position=s.position[ids];s.normal=s.normal[ids]
    s.uv=np.empty((len(ids),2));s.faces=remap.reshape(-1,3)
    wall=w*2//3;roof=h//2
    grit=_grain(h,w)
    rain=gaussian_filter(grit,(7,.75))
    wash=grit*.83+rain*.84
    for plane,uv,box in ((1,(2,0),(0,0,w,roof)),(0,(2,1),(0,roof,wall,h)),
                         (2,(0,1),(wall,roof,w,h))):
        sel=chart==plane
        u,v=s.position[sel][:,uv].T
        x0,y0,x1,y1=box
        s.uv[sel,0]=(x+x0+4+(x1-x0-8)*(u-u.min())/np.ptp(u))/EDGE
        s.uv[sel,1]=(y+y0+4+(y1-y0-8)*(v.max()-v)/np.ptp(v))/EDGE
    wash[:roof]+=9
    depth=np.linspace(0,1,h-roof,dtype=np.float32)[:,None]
    wash[roof:]-=47*depth**2.4
    p[:,:,:3]=_byte(wash[:,:,None]+rgb)
    p[:,:,3]=_byte(176-wash*.95);d[:]=(128,128,24,255)
    return p,d


def _wipers(kit,inner,outer):
    # Both tips follow the rake of the windscreen, including the slight
    # horizontal wrap at its outer edge.
    for s in (-1,1):
        a=np.array(inner)*[s,1,1];b=np.array(outer)*[s,1,1]
        kit.bar(a,b,.006,'shadow')
        kit.bar(a+[s*.013,-.012,.001],a+(b-a)*.62+[0,0,.004],.005,'steel')


def _flaps(kit,x,y,z,width):
    for s in (-1,1):
        k=kit.at((s*x,y,z),rise=-.09)
        k.box((0,0,0),(width,.17,.012),'rubber')
        k.box((0,-.068,-.008),(width*.88,.012,.006),'steel')


def _fold_canvas(body,panel,ties):
    # Split the original stretched triangles between tie-downs. The vertices
    # at the cinches, hem and roof seat remain exactly on the donor. Sag the
    # fabric and turn its normals with it, retaining the original painted UVs.
    cuts=np.unique(np.linspace(ties[:-1],ties[1:],6))
    z=panel.position[panel.faces,2]
    lower=z.min(1);upper=z.max(1)
    # Cut each strip from the donor, never from recursively re-triangulated
    # remnants. A long canvas face stays linear in the number of folds.
    for start,end in zip(np.r_[-np.inf,cuts],np.r_[cuts,np.inf]):
        piece=part(panel,(upper>start)&(lower<end))
        if np.isfinite(start):piece=clip(piece,(0,0,1,start))
        if np.isfinite(end):piece=clip(piece,(0,0,-1,-end))
        x,y,z=piece.position.T
        pull=np.zeros(len(x));slope=np.zeros(len(x))
        for a,b in zip(ties,ties[1:]):
            t=np.clip((z-a)/(b-a),0,1)
            pull+=np.sin(np.pi*t)**2
            slope+=np.pi*np.sin(2*np.pi*t)/(b-a)
        hem=np.clip((y-.45)*11,0,1)
        side=np.clip((.755-y)*9,0,1)
        dx=.015*np.sign(x)*side*hem
        dy=-.013*np.clip((abs(x)-.12)*8,0,1)*(1-side)
        x+=dx*pull;y+=dy*pull
        n=piece.normal
        n[:,2]-=(n[:,0]*dx+n[:,1]*dy)*slope
        n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-12)
        body.append(piece)


def _light_truck(page,kit,body):
    cab=body[0]
    # Keep trim, lamps and all shared palette corners on the old palette.
    sand=(cab.uv[:,0]*EDGE<108)&(cab.uv[:,1]*EDGE>324)
    panel=_repaint_panel(body,cab,sand[cab.faces].all(1))
    p,d=_enamel(page,panel,(0,0,432,208),(171,150,115))
    # In the fitted overhead, side and end projections respectively: rolled
    # rain gutters, door pulls and a broad swage on the low tailboard.
    y,x=np.mgrid[:208,:432].astype(np.float32)+.5
    roof=_press(x-216,y-52,73,32)
    boot=_press(x-75,y-52,51,37)
    doors=np.minimum(abs(x-111),abs(x-161))
    pull=-34*np.exp(-((y-152)/2.4)**2-(doors/7)**4)
    tail=_press(x-359,y-164,40,10)+.76*_press(x-359,y-164,28,4)
    _relief(p,d,roof*.76+boot*.69+pull+tail)
    _glass(page,body,None)
    # This donor has open window holes. Seat four panes just inside the
    # pressed doors and two trapezoids behind the split windscreen.
    mid=-.0513
    nose=kit.at((mid,0,0))
    nose.at((0,.229,.714)).bumper(.682,.073,.084)
    nose.at((0,.308,.682)).grille(.242,.063,9)
    nose.at((0,.222,-.737)).reverse().bumper(.663,.064,.069)
    nose.at((0,.579,.208)).peak(.633,.087)
    _flaps(nose,.301,.176,-.696,.118)
    for s in (-1,1):
        nose.at((s*.16,.31,.684)).lamp(.034)
        nose.at((s*.311,.313,.678)).lamp(.023,'indicator')
        # Pressed reveal below the bonnet shoulder, turned at the leading edge.
        nose.bar((s*.206,.437,.257),(s*.206,.397,.524),.01,'welt')
        nose.bar((s*.206,.397,.524),(s*.206,.36,.66),.01,'welt')
        nose.box((s*.265,.592,-.022),(.013,.008,.427),'welt')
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
        kit.box((mid+s*.292,.296,-.76),(.072,.013,.008),'red')
    boot=kit.at((mid,.533,-.465),rise=.27)
    boot.rack(.472,.289)
    boot.at((-.074,.017,0)).case(.265,.097,.207)
    boot.at((.136,.016,0),1).roll(.225,.109,.119)
    # The folded tent covers the tailboard, below the sloped rack.
    kit.at((mid,.48,-.667),rise=.27).reverse().quilt(.536,.08,.135,.098)
    return (panel,)


def _panel_truck(page,kit,body):
    _grade(page,(0,0,360,360),(42,54,48),(153,160,124),strength=.68,wear=1.13,metal=2)
    # Replace the stretched reference linework on the bonnet with an inset
    # two-piece pressed panel. Keep the original paint at the window posts.
    skin=next(s for s in body if s.material==6)
    front=skin.position[skin.faces].min(1)
    panel=_repaint_panel(body,skin,(front[:,2]>.425)&(front[:,1]>.442))
    p,d=_enamel(page,panel,(312,368,112,120),(111,121,93))
    y,x=np.mgrid[:120,:112].astype(np.float32)+.5
    grooves=_press(x-52,y-30,40,10)
    vents=np.exp(-((y-30)/6.5)**6)*np.exp(-((x-27)/11)**6)
    _relief(p,d,grooves+vents*(26*np.cos((x-27)*1.37)-21))
    # The two rear doors are mirrored in the donor's narrow right strip.
    # Line up their pressed centres with the fitted hinges, not the sheet's
    # old drawing borders. The roof is on its own lengthwise projection.
    p,d=(a[:106,316:360] for a in page)
    y,x=np.mgrid[:106,:44].astype(np.float32)+.5
    _relief(p,d,_press(x-28,y-51,6,33)+.74*_press(x-28,y-50,3,21))
    pts=skin.position[skin.faces]
    top=_repaint_panel(body,skin,(pts[:,:,1].min(1)>.69)&(np.ptp(pts[:,:,0],axis=1)>.02))
    p,d=(a[160:360,368:432] for a in page)
    x,y,z=top.position.T
    top.uv[:,0]=(373+54*(x-x.min())/np.ptp(x))/EDGE
    top.uv[:,1]=(165+190*(z-z.min())/np.ptp(z))/EDGE
    yy,xx=np.mgrid[:200,:64]
    coat=_grain(200,64)+5*np.tanh(np.sin(yy*.052+xx*.128))-21*(abs(xx-32)>25)
    p[:,:,:3]=_byte([92,105,85]+coat[:,:,None]);p[:,:,3]=_byte(179-coat)
    d[:]=(128,128,17,255)
    _relief(p,d,.82*_press(xx-32,yy-103,23,78)+.55*_press(xx-32,yy-147,18,23))
    # Muted enamel for the donor's white factor-only perimeter trim.
    _swatch(page,64,496,(135,130,103),185,16)
    for s in (-1,1):
        ridge=kit.at((s*.178,.508,.59),rise=-.082)
        ridge.box((0,0,0),(.014,.011,.308),'rubber')
        ridge.box((s*.022,-.006,0),(.012,.009,.276),'lip')
        ridge.box((s*.086,-.008,.105),(.082,.006,.026),'chalk')
    _glass(page,body,5)
    _wipers(kit,(.041,.554,.422),(.251,.584,.409))
    kit.at((0,.34,.798)).bumper(.737,.093,.069)
    kit.at((0,.431,.796),rise=.41).grille(.449,.085,15)
    kit.at((0,.217,-.801)).reverse().bumper(.726,.077,.062)
    _flaps(kit,.307,.16,-.681,.121)
    kit.at((0,.714,-.623)).rack(.56,.311)
    kit.at((-.12,.73,-.625),-1).case(.245,.106,.221)
    kit.at((.126,.73,-.624),1).roll(.264,.128,.179)
    # Retracted awning laced to the kerbside gutter and a short roof
    # ladder fitted between the rear hinge straps and the door pulls.
    kit.at((.326,.696,-.224),1).quilt(.945,.096,.097,.04)
    # Pull and hinge leave x=.0665.. .1675. Leave .007 clear either
    # side of the stiles and turn both ends into the rear rack bearer.
    ladder=kit.at((.117,.31,-.824)).reverse()
    half_span=.037
    for x in (-half_span,half_span):
        ladder.box((x,.194,0),(.013,.397,.018),'steel')
        ladder.bar((x,.39,0),(x,.411,-.083),.012,'steel')
    for y in (.04,.148,.256,.364):
        ladder.box((0,y,0),(2*half_span+.006,.014,.013),'lip')
    for s in (-1,1):
        kit.at((s*.282,.426,.794),rise=.4).lamp(.037)
        kit.at((s*.333,.427,.793),rise=.4).lamp(.016,'indicator')
        kit.at((s*.337,.497,.346)).mirror(s)
        kit.bar((s*.302,.701,.29),(s*.301,.719,-.758),.014,'case')
        kit.box((s*.35,.355,.098),(.016,.021,.448),'case')
        kit.box((s*.274,.29,-.808),(.073,.024,.013),'red')
        kit.at((s*.344,.203,.043),s).step(.445)
        kit.box((s*.355,.483,.201),(.017,.014,.232),'lip')
        kit.box((s*.355,.448,.097),(.022,.024,.074),'shadow')
        kit.box((s*.367,.452,.102),(.011,.011,.063),'steel')
        kit.box((s*.358,.386,-.525),(.024,.017,.379),'rubber')
        kit.box((s*.234,.671,-.809),(.071,.025,.014),'amber')
        kit.box((s*.21,.537,-.807),(.014,.224,.017),'steel')
        kit.box((s*.056,.485,-.816),(.021,.086,.027),'rubber')
        for y in (.436,.593):kit.box((s*.212,y,-.819),(.089,.023,.018),'lip')
    return skin,top,panel


def _long_truck(page,kit,body):
    cab=next(s for s in body if s.material==4)
    p,d=_enamel(page,cab,(0,416,424,80),(105,116,96))
    # Twin bonnet shoulders and pressed channels below the canvas hem.
    y,x=np.mgrid[:80,:424].astype(np.float32)+.5
    hood=_press(x-372,y-20,34,5)
    door=_press(x-193,y-61,11,5)
    side=_press(x-78,y-59,70,3)
    tail=_press(x-353,y-59,58,3)
    _relief(p,d,hood+door+side+tail)
    _swatch(page,64,496,(91,99,78),169,35)
    _glass(page,body,9)
    # Original folded canopy, with a sun-bleached crown and weather streaks.
    p=page[0][:304,:304];d=page[1][:304,:304]
    v,u=np.mgrid[:304,:304].astype(np.float32)
    drape=(p[:,:,1].astype(np.float32)-54)*.82 + _grain(304,304)
    # The roof and two flanks run in different directions on the original
    # chart. Pull diagonal wrinkles toward the actual strap positions.
    roof=(u>=156)&(u<229)
    along=np.where(roof,(226-u)/67,np.where(v<87,(v-9)/77,(v-89)/77))
    cross=np.where(roof,(v-142)/115,(u-227)/67)
    phase=along*24+2*np.cos(cross*8+along*17)
    drape+=np.where(roof,14,0)+5*np.sin(phase)+3*np.sin(phase*2.5)
    for t in (.08,.31,.72,.95):
        fold=along-t+.011*np.sin(phase+cross*4)
        pull=abs(fold)-.068*(1-cross)
        drape+=(u>=156)*(12*np.exp(-((fold-.04)*28)**2)-35*np.exp(-(fold*34)**2)
                          -12*np.exp(-(pull*47)**2))
    # Broad flap inset, puckered centre overlap and two diagonal tension
    # creases running up from the actual rear tie positions.
    span=abs(v-152)
    edge=u-144+3*np.cos(.034*v)
    tension=span-94+.75*(145-u)
    drape+=np.where((u>86)&(u<156),_ridge(-edge)+.84*_ridge((span-2)/1.7)
                    +_ridge((span-99)/2)-21*np.exp(-(tension/6)**2),0)
    drape+=np.where(u>229,_ridge((u-237)/1.3)-17*np.exp(-((u-230)/9)**2),0)
    p[:,:,:3]=_byte([101,101,79]+drape[:,:,None]);p[:,:,3]=_byte(225-drape*.7)
    d[:,:,:2]=_byte(128-1.9*np.stack(np.gradient(gaussian_filter(drape,.6))[::-1],-1))
    d[:,:,2]=0;d[:,:,3]=_byte(243+np.minimum(12,drape))
    # Curved tie-downs turn over the hem, crown and return on the opposite side.
    ties=(-.845,-.618,-.218,.007)
    sheet=body.pop(next(i for i,s in enumerate(body) if s.material==17))
    _fold_canvas(body,sheet,np.add(ties,.008))
    for z in ties:
        for s in (-1,1):
            profile=np.array([[.321,.442],[.304,.677],[.295,.706],[.263,.721],[0,.741]])
            edge=np.column_stack([s*profile[:,0],profile[:,1],np.full(len(profile),z)])
            ribbon=np.stack([edge[:-1],edge[1:],edge[1:]+[0,0,.016],edge[:-1]+[0,0,.016]],1)
            kit.panels(ribbon[:,::s],'strap')
            kit.box((s*.316,.415,z+.008),(.027,.079,.026),'case')
            kit.box((s*.33,.443,z+.008),(.009,.022,.031),'brass')
    _wipers(kit,(.024,.536,.509),(.16,.563,.493))
    kit.at((0,.37,.912)).grille(.202,.105,11)
    kit.at((0,.255,.92)).bumper(.573,.059,.058)
    _flaps(kit,.253,.185,-.832,.119)
    for s in (-1,1):
        kit.at((s*.19,.337,.85)).lamp(.029)
        kit.bar((s*.109,.503,.552),(s*.097,.463,.851),.012,'case')
        kit.box((s*.296,.379,.671),(.018,.018,.246),'case')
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
    kit.at((0,.659,.419)).peak(.447,.085)
    # Lace the skirt back to the existing bed clips. Each pair of tapes
    # rises over the belly of its own bay, from clip to sewn tab and back.
    for a,b in zip(ties,ties[1:]):
        path=np.array([[-.5,0,.005],[-.24,.041,.009],[0,.102,.015]])*[b-a,1,1]
        left=path-[.007,0,0];right=path+[.007,0,0]
        tape=np.stack((left[:-1],right[:-1],right[1:],left[1:]),1)
        pair=np.stack((tape,tape[:,::-1]*[-1,1,1]))
        for s in (-1,1):
            bay=kit.at((s*.319,.444,(a+b)*.5+.008),s)
            bay.panels(pair,'welt')
            bay.box((0,.101,.011),(.041,.041,.011),'strap')
            bay.box((0,.104,.017),(.021,.014,.005),'brass')
    # Pull the storm flap over the outermost bow and turn it down the
    # back, clear of the badge bay.
    kit.at((0,.721,-.852)).reverse().quilt(.554,.059,.182,.136)
    return (cab,)


def _cab_over(page,kit,body):
    _grade(page,(0,0,416,416),(33,27,23),(164,143,104),strength=.52,wear=.64,metal=5)
    _glass(page,body,1)
    # The fabric sides, rear flap and tucked top occupy one island on this
    # painted sheet. Retain the scan's folds and window seals beneath the dye.
    c,d=(a[121:243,92:386] for a in page)
    y,x=np.mgrid[121:243,92:386].astype(np.float32)+.5
    cover=(x<=273)|(y<186)
    cloth=c[:,:,1].astype(np.float32)
    c[cover,:3]=_byte((cloth[cover,None]*[1.19,1.02,.8])+[15,12,10])
    c[cover,3]=222;d[cover,2]=1
    # One half of the crown is mirrored down its centre. Follow the
    # existing creases out of the tie shadows and around the folded back.
    tie=np.minimum(np.minimum(abs(x-136),abs(x-182)),abs(x-228))
    crease=tie-.11*np.maximum(0,185-y)+1.3*np.sin(.23*y+.13*x)
    side=11*np.exp(-((crease-4)/2.8)**2)-23*np.exp(-(crease/2.7)**2)
    side+=.74*_ridge(y-128)+.6*_ridge(y-187)+6*np.tanh((y-182)/4)
    flap=abs(x-330)-36
    rear=_ridge(flap)+_ridge(y-126+2*np.sin(.09*x))-18*np.exp(-((flap+.31*(y-130))/3)**2)
    _relief(c,d,np.where(cover,np.where(x<=273,side,rear),0))
    source=next(s for s in body if s.material==0)
    labels=islands(source)
    # The cloth is the highest continuous island in the cab-over artwork.
    canopy=labels[source.position[source.faces,1].max(1).argmax()]
    panel=part(source,labels==canopy)
    source.faces=source.faces[labels!=canopy]
    ties=(-.592,-.328,-.064)
    _fold_canvas(body,panel,ties)
    _wipers(kit,(.028,.572,.679),(.211,.612,.666))
    kit.at((0,.412,.781)).grille(.25,.136,11)
    _flaps(kit,.265,.183,-.672,.126)
    for z in ties:
        kit.box((0,.769,z),(.602,.009,.014),'welt')
        for s in (-1,1):
            kit.box((s*.301,.573,z),(.009,.39,.014),'strap')
            kit.box((s*.306,.391,z),(.012,.029,.024),'brass')
    kit.at((0,.738,.463)).rack(.453,.21)
    kit.at((0,.754,.465)).case(.375,.102,.158)
    kit.at((0,.708,.613)).peak(.546,.103)
    for s in (-1,1):
        # Three short rain hoods sit on the existing sewn window outlines.
        # Use only the solid bay between them for the hanging satchel.
        for z in (.083,-.211,-.696):
            kit.at((s*.298,.692,z),s).peak(.202,.061)
        kit.at((s*.341,.413,-.46),s).quilt(.213,.215,.086,.019)
        kit.at((s*.212,.347,.801)).lamp(.036)
        kit.at((s*.212,.419,.786)).lamp(.018,'indicator')
        kit.at((s*.31,.544,.534)).mirror(s)
        kit.box((s*.338,.417,.509),(.011,.015,.265),'case')
        kit.box((s*.303,.403,-.327),(.013,.012,1.014),'welt')
        kit.box((s*.315,.554,.495),(.018,.012,.208),'lip')
        kit.box((s*.203,.513,-.857),(.013,.29,.016),'strap')
        kit.box((s*.203,.389,-.869),(.029,.032,.011),'brass')
    return (source,)


_CARRIERS={'humvee':_light_truck,'komodo':_panel_truck,'ural':_long_truck,'gaz':_cab_over}


def finish(row,glb,nodes,pages,layer):
    page=pages.layers[layer-1];name=glb.path.stem
    body=nodes['Body']
    kit=_Trim(_trimmings(page,name),[],np.zeros(3),np.eye(3))
    if row['kind']=='Jammer':
        panels=_CARRIERS[row['credit']](page,kit,body)
        skins=panels
    else:
        _touring(page,kit,name,body)
        skins=[s for s in body if np.ptp(s.uv,axis=0).min()>.1]
        panels=skins+[s for s in nodes['Turret'] if np.ptp(s.uv,axis=0).min()>.1]
    _coachwork(page,skins,kit,row['parts'],nodes)
    _seams(page,panels)
    if name in ('lys','lys-ochre','t90'):_belt_paint(page,row['parts'],nodes)
    else:_road_dust(page,name,row['parts'],nodes)
    if name in _HUBS:_hub_paint(page,name,row['parts'],nodes)
    body.append(kit.surface(body[0]))
