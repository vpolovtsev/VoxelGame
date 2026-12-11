"""Fit one faction marking on a donor's final quantized exterior, offline.

Use the actual stationary skin and test occlusion against the entire assembled
neutral vehicle. Orthographic queries run in lazy 2D bins of each view, not an
all-triangles scan per footprint sample. No new meshes, UVs or artwork.
"""
import math
import numpy as np


class View:
    def __init__(self,tri,direction):
        d=np.asarray(direction,dtype=float);d/=np.linalg.norm(d)
        x=np.cross([0.,1.,0.],d) if d[1]<.999 else np.array([1.,0.,0.]);x/=np.linalg.norm(x)
        self.basis=np.stack((x,np.cross(d,x),d)).T
        projected=tri@self.basis
        lo=projected[:,:,:2].min(1);hi=projected[:,:,:2].max(1)
        a,b,c=projected.transpose(1,0,2);u=b-a;v=c-a;det=u[:,0]*v[:,1]-u[:,1]*v[:,0]
        self.idx=np.flatnonzero(det>1e-15);self.a=a[self.idx];self.u=u[self.idx];self.v=v[self.idx];self.inv=1/det[self.idx]
        self.origin=lo.min(0);self.scale=24/np.maximum(hi.max(0)-self.origin,1e-9)
        self.lo=np.floor((lo[self.idx]-self.origin)*self.scale).astype(int)
        self.hi=np.floor((hi[self.idx]-self.origin)*self.scale).astype(int);self.cells={}

    def hit(self,point):
        x,y,z=point@self.basis;s,t=np.floor(([x,y]-self.origin)*self.scale).astype(int)
        key=(s,t)
        if key not in self.cells:
            self.cells[key]=np.flatnonzero((self.lo[:,0]<=s)&(self.hi[:,0]>=s)&(self.lo[:,1]<=t)&(self.hi[:,1]>=t))
        k=self.cells[key]
        if not len(k):return -1,0.
        dx=x-self.a[k,0];dy=y-self.a[k,1]
        w=(dx*self.v[k,1]-dy*self.v[k,0])*self.inv[k];h=(self.u[k,0]*dy-self.u[k,1]*dx)*self.inv[k]
        ids=np.flatnonzero((w>=-1e-8)&(h>=-1e-8)&(w+h<=1+1e-8))
        if not len(ids):return -1,0.
        j=k[ids];depth=self.a[j,2]+w[ids]*self.u[j,2]+h[ids]*self.v[j,2];best=depth.argmax()
        return self.idx[j[best]],depth[best]-z


def mark_socket(tri,skin):
    a,b,c=tri.transpose(1,0,2);u=b-a;v=c-a;faces=np.cross(u,v);area=np.linalg.norm(faces,axis=1)
    normal=faces/np.maximum(1e-30,area[:,None]);eligible=skin&(normal[:,1]>.32)&(area>1e-10)
    if not eligible.any():raise ValueError('no upward-facing fixed exterior for faction identification')
    shell=tri[skin].reshape(-1,3);lo=shell.min(0);span=shell.max(0)-lo
    top=View(tri,[0.,1.,0.]);angles=.66+np.arange(4)*math.pi/2
    views=[View(tri,[math.sin(y)*math.cos(.88),math.sin(.88),math.cos(y)*math.cos(.88)]) for y in angles]
    candidates=[]
    # Grid samples find broad panels even on a finely tessellated roof. The
    # inscribed centres additionally find narrow wings and sloped fairings.
    steps=np.linspace(.025,.975,33)
    xs=steps*span[0]+lo[0];zs=steps*span[2]+lo[2]
    for x in xs:
        for z in zs:
            p=np.array([x,0.,z]);j,height=top.hit(p)
            if j>=0 and eligible[j]:p[1]=height;candidates.append((p,j))
    weights=np.stack((np.linalg.norm(b-c,axis=1),np.linalg.norm(v,axis=1),np.linalg.norm(u,axis=1)),axis=1)
    perimeter=weights.sum(1);ids=np.flatnonzero(eligible)
    rank=(area[ids]/perimeter[ids])*(.45+.55*normal[ids,1]);ids=ids[np.argsort(-rank,kind='stable')[:128]]
    for j in ids:
        p=weights[j]@tri[j]/perimeter[j];k,delta=top.hit(p)
        if k>=0 and eligible[k] and abs(delta)<.001:
            p[1]+=delta;candidates.append((p,k))
    visible=[]
    for p,j in candidates:
        n=normal[j];scores=[]
        for view in views:
            cos=n@view.basis[:,2];hit,delta=view.hit(p)
            scores.append(math.sqrt(cos) if cos>.12 and hit>=0 and abs(delta)<.0015 else 0.)
        # A mark that disappears entirely on the far side of the vehicle is
        # worse than a slightly smaller one visible from every player quarter.
        score=(.45*np.mean(scores)+.55*min(scores))*(.85+.15*n[1])
        if score>0:visible.append((score,p,n))
    visible.sort(key=lambda c:-c[0]);diameter=min(.22,.21*min(span[0],span[2]))
    sizes=diameter*.84**np.arange(18);best=0.;result=None
    ring=np.arange(12)*math.pi/6
    for weight,p,n in visible:
        if diameter*weight<=best:break
        x=np.cross(n,[0.,0.,1.]);x/=np.linalg.norm(x);z=np.cross(x,n)
        rim=np.cos(ring)[:,None]*x+np.sin(ring)[:,None]*z
        for size in sizes:
            if size*weight<=best or size<.015:break
            gap=0.;tolerance=min(.0034,.035*size)
            for offsets in (rim*.5,rim[::2]*.25):
                backed=True
                for pt in p+offsets*size:
                    k,dy=top.hit(pt)
                    if k<0 or not skin[k] or normal[k]@n<.75 or abs(dy)>tolerance:
                        backed=False;break
                    gap=max(gap,dy)
                if not backed:break
            if backed:
                # Raise the plane just enough to clear a convex shell. The
                # consumer adds only its depth-fighting bias along the normal.
                result=(p+n*(gap*n[1]),n,size);best=size*weight;break
    if result is None:raise ValueError('no visible, skin-backed faction marking footprint on donor')
    return result
