"""Bake real cutout coverage into geometry; move authored tread charts around
an art-derived closed loop. Each phase is an immutable, batchable mesh, not
continuous CPU vertex streaming or a rectangular proxy over the original ring.
"""
import numpy as np
from PIL import Image
from import_glb import Surface


def cutout(s,image,resolution=160):
    mask=np.asarray(image.getchannel('A').resize((resolution,resolution),Image.Resampling.BOX))>=128
    # Cover occupied texels with non-overlapping rectangles. Coalesce identical
    # scanline runs vertically; triangulation clips actual GLB faces against
    # this disjoint support, so alpha holes also remain holes in shadow/depth.
    active={};rects=[]
    for y,row in enumerate(np.vstack((mask,np.zeros((1,resolution),bool)))):
        transitions=np.flatnonzero(np.diff(np.r_[False,row,False]));runs=set(zip(transitions[::2],transitions[1::2]))
        for run in active.keys()-runs:rects.append([run[0],active.pop(run),run[1],y])
        for run in runs-active.keys():active[run]=y
    boxes=np.array(rects)/resolution; emitted=[]; triangles=[]
    verts=np.column_stack((s.position,s.normal,s.uv));integral=np.pad(mask.astype('i4').cumsum(0).cumsum(1),((1,0),(1,0)))
    def emit(poly):
        if len(poly)<3:return
        base=len(emitted);emitted.extend(poly);triangles.extend((base,base+i,base+i+1) for i in range(1,len(poly)-1))
    for t in s.faces:
        face=verts[t];uv=face[:,6:8];lo=uv.min(0);hi=uv.max(0)
        x0,y0=np.clip(np.floor(lo*resolution).astype(int),0,resolution-1);x1,y1=np.clip(np.floor(hi*resolution).astype(int)+1,1,resolution)
        occupied=integral[y1,x1]-integral[y1,x0]-integral[y0,x1]+integral[y0,x0]
        if not occupied:continue
        if occupied==(x1-x0)*(y1-y0):emit(face);continue
        for x,y,u,v in boxes[(boxes[:,0]<=hi[0])&(boxes[:,1]<=hi[1])&(boxes[:,2]>=lo[0])&(boxes[:,3]>=lo[1])]:
            poly=list(face)
            for axis,sign,value in ((6,-1,x),(7,-1,y),(6,1,u),(7,1,v)):
                if not poly:break
                clipped=[];a=poly[-1];da=(a[axis]-value)*sign
                for b in poly:
                    db=(b[axis]-value)*sign
                    if (da<=0)!=(db<=0):clipped.append(a+(b-a)*(da/(da-db)))
                    if db<=0:clipped.append(b)
                    a=b;da=db
                poly=clipped
            emit(poly)
    if not triangles:raise ValueError('belt alpha removed all donor geometry')
    v,i=np.unique(np.round(emitted,9),axis=0,return_inverse=True);f=i[np.array(triangles)]
    flat=np.linalg.norm(np.cross(v[f[:,1],:3]-v[f[:,0],:3],v[f[:,2],:3]-v[f[:,0],:3]),axis=1)<1e-13
    return Surface(v[:,:3],v[:,3:6],v[:,6:8],f[~flat],s.material,s.node)


class BeltPath:
    def __init__(self,s):
        yz=s.position[:,1:3];self.center=(yz.min(0)+yz.max(0))*.5
        lines=np.concatenate((s.faces[:,[0,1]],s.faces[:,[1,2]],s.faces[:,[2,0]]));lines=np.unique(np.sort(lines,axis=1),axis=0)
        a=yz[lines[:,0]]-self.center;b=yz[lines[:,1]]-self.center;e=b-a
        def cross(a,b):return a[...,0]*b[...,1]-a[...,1]*b[...,0]
        points=[];self.count=384
        # Increasing angle goes toward +Z along the top and -Z along the
        # contact run. Sample mid-thickness from the source, not a vehicle spec.
        for theta in np.arange(self.count)*2*np.pi/self.count:
            d=np.array([np.cos(theta),np.sin(theta)]);den=cross(d,e);ok=np.abs(den)>1e-12;dist=cross(a[ok],e[ok])/den[ok];frac=cross(a[ok],d)/den[ok]
            dist=dist[(frac>=-1e-7)&(frac<=1+1e-7)&(dist>0)]
            if not len(dist):raise ValueError('source belt does not form a complete loop')
            points.append(self.center+d*.5*(dist.min()+dist.max()))
        self.path=np.array(points);self.arc=np.r_[0,np.cumsum(np.linalg.norm(np.roll(self.path,-1,axis=0)-self.path,axis=1))];self.length=self.arc[-1]
        self.tangent=np.roll(self.path,-1,axis=0)-np.roll(self.path,1,axis=0);self.tangent/=np.linalg.norm(self.tangent,axis=1,keepdims=True)

    def sample(self,dist):
        d=dist%self.length;i=np.searchsorted(self.arc,d,side='right')-1;j=(i+1)%self.count;t=((d-self.arc[i])/(self.arc[i+1]-self.arc[i]))[:,None]
        return self.path[i]*(1-t)+self.path[j]*t,self.tangent[i]*(1-t)+self.tangent[j]*t

    def pose(self,p,n,travel):
        if not travel:return p,n
        yz=p[:,1:3]-self.center;angle=np.arctan2(yz[:,1],yz[:,0])%(2*np.pi);f=angle*self.count/(2*np.pi);i=f.astype(int)%self.count
        arc=self.arc[i]+(f-i)*(self.arc[i+1]-self.arc[i]);old,t=self.sample(arc);new,u=self.sample(arc+travel)
        dt=np.arctan2(u[:,1],u[:,0])-np.arctan2(t[:,1],t[:,0]);c=np.cos(dt);s=np.sin(dt)
        def rotate(v):return np.column_stack((v[:,0]*c-v[:,1]*s,v[:,0]*s+v[:,1]*c))
        out=p.copy();out[:,1:3]=new+rotate(p[:,1:3]-old);norm=n.copy();norm[:,1:3]=rotate(n[:,1:3]);return out,norm
