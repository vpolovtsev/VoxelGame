"""Art selections in pinned original GLBs, in the artist's scene coordinates.
No functions here consume simulation, targeting or physical equipment data.
"""
from ground_source import *
from collections import defaultdict
from scipy.spatial import ConvexHull


def spin(a):
    a=np.radians(a);return np.array([[np.cos(a),0,-np.sin(a)],[0,1,0],[np.sin(a),0,np.cos(a)]])

def transform(s,b,offset=(0,0,0)):
    n=s.normal@np.linalg.inv(b).T;n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-15)
    return Surface(s.position@b+offset,n,s.uv,s.faces,s.material,s.node)

def bounds(s):return np.array([s.position.min(0),s.position.max(0)])

def clip(s,plane):
    """Keep positive halfspace with exact interpolated UVs and shading on cut."""
    n=np.array(plane[:3]);dist=s.position@n-plane[3];keep=dist[s.faces]>=0
    verts=np.column_stack([s.position,s.normal,s.uv]);v=[verts];f=[s.faces[keep.all(1)]];start=len(verts)
    for tri in s.faces[keep.any(1)&~keep.all(1)]:
        poly=[];a=tri[-1]
        for b in tri:
            if (dist[a]>=0)!=(dist[b]>=0):poly.append(verts[a]+(verts[b]-verts[a])*(dist[a]/(dist[a]-dist[b])))
            if dist[b]>=0:poly.append(verts[b]);
            a=b
        v.append(poly);f.append([[start,start+j,start+j+1] for j in range(1,len(poly)-1)]);start+=len(poly)
    f=np.vstack(f)
    if not len(f):return None
    v=np.vstack(v);return part(Surface(v[:,:3],v[:,3:6],v[:,6:],f,s.material,s.node),slice(None))


def assign(key):
    groups=defaultdict(list);src=Glb(SHELF/'originals'/f'{key}.glb');ss=[s for _,s in surfaces(src)]
    def put(name,s,source=None):groups[name].append((source or key,s))
    def obj(k,name):put(name,ss[k])
    def chunk(k,fn):
        s=ss[k];labels=islands(s);selected=defaultdict(list)
        for j in np.unique(labels):
            ix=np.flatnonzero(labels==j);p=s.position[np.unique(s.faces[ix])];lo,hi=p.min(0),p.max(0);name=fn(int(j),lo,hi,(lo+hi)*.5,len(ix));
            if name:selected[name].append(ix)
        for name,indices in selected.items():put(name,part(s,np.concatenate(indices)))
    def wheel(x,z):return 'Wheel'+('L' if x<0 else 'R')+f'{int(round(z*1000)):+06}'
    b=np.eye(3);target=3.8;hinge=None;ring=None
    if key=='type98':
        b=spin(-90);ring=np.array([-.202,.542,.069]);neutral=spin(46.9);hinge=(np.array([.151,.684,.516])-ring)@neutral+ring
        for k in range(70):
            if 10<=k<=22:obj(k,'WheelL%02d'%k)
            elif k==37:
                centers=[bounds(ss[i]).mean(0)[:2] for i in range(10,23)]
                chunk(k,lambda j,l,h,c,f:'WheelR%02d'%(10+np.linalg.norm(centers-c[:2],axis=1).argmin()))
            elif k in (33,34):obj(k,'TrackL' if k==33 else 'TrackR')
            elif k>=41:
                s=transform(ss[k],neutral,ring-ring@neutral)
                if k==42:
                    labels=islands(ss[k])
                    for j in (5,14):put('Aerial'+str(j),part(s,labels==j))
                    put('Turret',part(s,~np.isin(labels,[5,14])))
                else:put('Gun' if k in (46,54) else 'Turret',s)
            else:obj(k,'Body')
    elif key=='t90':
        ring=[0,.45,-.32];hinge=[0,.76,.78]
        for k,s in enumerate(ss):
            c=bounds(s).mean(0);obj(k,'TrackL' if k==0 else 'TrackR' if k==31 else wheel(c[0],c[2]) if (1<=k<=15 or k==30) else 'Body' if k==16 else 'Gun' if k==23 else 'Aerial' if k==29 else 'Turret')
    elif key=='t72':
        ring=[0,8.52,-7.7];hinge=[0,10.34,-1.2]
        for k in range(3):
            def classify(j,l,h,c,f):
                if f==236 and abs(c[0])>8.6 and h[1]<7:return 'Track'+('L' if c[0]<0 else 'R')
                if (k==1 and (35<=j<=41 or 75<=j<=82)) or (k==2 and j in (1,2)):
                    zs=np.array([-23.75,-19.138,-13.89,-8.47,-3.467,1.68,7.054,11.16]);return wheel(c[0],zs[np.abs(zs-c[2]).argmin()])
                if k==0 and j==24:return 'Aerial'
                if k==2 and j==89 or k==1 and j==56:return 'Gun'
                return 'Turret' if k==1 and j==44 or (l[1]>8.42 and c[2]>-21) else 'Body'
            chunk(k,classify)
    elif key=='msta':
        ring=[-.009,1.46,-.49];hinge=[-.009,2.085,1.31];target=4.05
        chunk(1,lambda j,l,h,c,f:'Track'+('L' if c[0]<0 else 'R') if j in (0,2) else None) # the other two are filled inner decals across the wheels
        def cls(j,l,h,c,f):
            if j in (4,5,146,165) or 8<=j<=20 or 148<=j<=154 or 158<=j<=163:
                zs=np.array([-2.602,-1.924,-1.173,-.439,.422,1.440,2.401,3.098]);return wheel(c[0],zs[np.abs(zs-c[2]).argmin()])
            if j in (83,86,87,93,94,99,104):return 'Gun'
            if j==92:return 'Aerial'
            return 'Turret' if l[1]>1.45 else 'Body'
        chunk(2,cls)
    elif key=='lys':
        target=4.05;d=np.array([-.935,0,-.354]);d/=np.linalg.norm(d);base=np.stack([np.cross([0,1,0],d),[0,1,0],d],1);ring=[-.15,.74,-.96];hinge=[-.15,1.19,.34]
        for s in ss:
            s=clip(transform(s,base),(0,1,0,.10)) # discard ground and fused/overgrown lower gear
            top=clip(s,(0,1,0,.744));bottom=clip(s,(0,-1,0,-.744));put('Body',bottom)
            # Front upper deck belongs to hull. The elevated tube and its collar separate from the upper shell.
            nose=clip(top,(0,0,1,.49));rear=clip(top,(0,0,-1,-.49))
            if nose:
                body=clip(nose,(0,-1,0,-1.015));gun=clip(nose,(0,1,0,1.015));
                if body:put('Body',body)
                if gun:put('Gun',gun)
            if rear:put('Turret',rear)
        # Close the deck under the scan's occluded turret with paint sampled from its roof.
        top=np.concatenate([s.position for _,s in groups['Turret']]);rim=top[np.abs(top[:,1]-.744)<.002][:,[0,2]];rim=rim[ConvexHull(rim).vertices];xyz=np.column_stack([rim[:,0],rim[:,0]*0+.744,rim[:,1]]);v=np.vstack([xyz.mean(0),xyz]);
        roof=groups['Body'][0][1];uv=roof.uv[np.argmin(np.linalg.norm(roof.position-[-.15,.65,1.31],axis=1))];f=np.array([[0,1+(j+1)%len(xyz),1+j] for j in range(len(xyz))]);put('Body',Surface(v,np.tile([0,1,0],(len(v),1)),np.tile(uv,(len(v),1)),f,0))
        # Replace only the missing running gear with real separated track/wheel art; never overlay the photographed wheels.
        t=Glb(SHELF/'originals/t90.glb');ts=[s for _,s in surfaces(t)];scale=np.diag([.91,.78,.865]);off=np.array([-.15,.097,.01]);
        for k in [0,31,2,30,14,15]:
            s=transform(ts[k],scale,off);c=bounds(s).mean(0);put('TrackL' if k==0 else 'TrackR' if k==31 else wheel(c[0],c[2]),s,'t90')
        for k in [1,13]:
            s=transform(ts[k],scale,off);c=bounds(s).mean(0)
            for z in np.linspace(-1.95,1.94,7):put(wheel(c[0],z),transform(s,np.eye(3),[0,0,z-c[2]]),'t90')
    elif key=='humvee':
        target=2.95;b=spin(90);chunk(0,lambda j,l,h,c,f:wheel(c[2],-c[0]) if j in (15,16,131,132) else 'Body')
    elif key=='komodo':
        target=3.15;b=spin(-90)
        for k,s in enumerate(ss):
            if k in (0,1,2,3,6,7,8):
                # Tire, cleat, hub bolts and rims from different author materials share the same four axles.
                ctr=s.position[s.faces].mean(1);labels=(ctr[:,0]>20).astype(int)*2+(ctr[:,2]>4).astype(int)
                for j in np.unique(labels):put('Wheel'+str(j),part(s,labels==j))
            else:obj(k,'Body')
    elif key=='ural':
        target=3.65
        for k in range(len(ss)):
            if 28<=k<=33 or 35<=k<=40:
                j=k if k in (28,30,32,35,37,39) else k-1;c=bounds(ss[j]).mean(0);obj(k,wheel(c[0],c[2]))
            else:obj(k,'Body')
    elif key=='gaz':
        target=3.35
        for k,s in enumerate(ss):
            c=bounds(s).mean(0);obj(k,wheel(c[0],c[2]) if k in (1,8,9,10) else 'Body')
    return groups,b,target,ring,hinge
