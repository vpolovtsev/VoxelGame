"""Non-destructive extraction of rigid attachment pieces from generated GLBs.
All selection planes are in an oriented, normalized source bounding box. Cut
vertices retain interpolated source UVs and normals. Only newly exposed closed
cut contours receive caps (with paint sampled at the corresponding source cut).
"""
import numpy as np


def components(p,f):
    # Weld only for connectivity analysis, never weld normals or UV seams.
    pts,remap=np.unique(np.round(p,4),axis=0,return_inverse=True); remap=remap.flatten()
    weld=remap[f];parent=list(range(len(pts)))
    def root(i):
        while i!=parent[i]:
            parent[i]=parent[parent[i]];i=parent[i]
        return i
    for a,b,c in weld:
        a,b,c=root(a),root(b),root(c);lo=min(a,b,c);parent[a]=parent[b]=parent[c]=lo
    _,labels=np.unique([root(k) for k in range(len(parent))],return_inverse=True)
    return labels[weld[:,0]]


def ears(points):
    """Triangulate one cut contour, handling concavity and collinear samples."""
    points=np.asarray(points);idx=list(range(len(points)))
    def cross(a,b):return a[0]*b[1]-a[1]*b[0]
    area=sum(cross(a,b) for a,b in zip(points,np.roll(points,-1,axis=0)))
    if area<0:idx.reverse()
    while len(idx)>2:
        for j,b in enumerate(idx):
            a,c=idx[j-1],idx[(j+1)%len(idx)];pa,pb,pc=points[[a,b,c]]
            turn=cross(pb-pa,pc-pb)
            if abs(turn)<1e-11:
                idx.pop(j);break
            if turn<0:continue
            if any(cross(pb-pa,points[k]-pa)>1e-10 and cross(pc-pb,points[k]-pb)>1e-10 and
                   cross(pa-pc,points[k]-pc)>1e-10 for k in idx if k not in (a,b,c)):continue
            yield (a,b,c);idx.pop(j);break
        else:break  # intersecting/open source surface: never bridge unrelated components


def clip(vertices,tri,plane):
    normal=np.asarray(plane[:3],float);dist=vertices[:,:3]@normal-plane[3];normal/=np.linalg.norm(normal)
    inside=dist<=1e-9;mask=inside[tri]; kept=list(tri[mask.all(axis=1)]); verts=list(vertices)
    section={};links={}; coords={}; cap_uv={}
    def cut(a,b):
        k=(min(a,b),max(a,b))
        if k not in section:
            q=vertices[a]+(vertices[b]-vertices[a])*(dist[a]/(dist[a]-dist[b]));section[k]=len(verts);verts.append(q)
        return section[k]
    for face in tri[mask.any(axis=1)&~mask.all(axis=1)]:
        polygon=[];seam=[]
        for a,b in zip(face,face[[1,2,0]]):
            if inside[a]:polygon.append(a)
            if inside[a]!=inside[b]:
                k=cut(a,b);polygon.append(k);seam.append(k)
        for j in range(1,len(polygon)-1): kept.append([polygon[0],polygon[j],polygon[j+1]])
        if len(seam)!=2:continue
        a,b=[tuple(np.rint(verts[k][:3]*1e6).astype(int)) for k in seam]
        if a==b:continue
        for k,v in zip((a,b),seam):coords[k]=verts[v][:3];cap_uv[k]=verts[v][6:8]
        links.setdefault(a,set()).add(b);links.setdefault(b,set()).add(a)
    # A cut through an already open shell can produce open chains. Keep those
    # open rather than inventing a surface through unrelated geometry.
    unused=set(links);axis=np.eye(3)[np.argmin(np.abs(normal))];axis=np.cross(axis,normal);axis/=np.linalg.norm(axis);ay=np.cross(normal,axis)
    while unused:
        start=min(unused);group={start};stack=[start]
        while stack:
            for k in links[stack.pop()]:
                if k not in group:group.add(k);stack.append(k)
        unused-=group
        if len(group)<3 or any(len(links[k])!=2 for k in group):continue
        loop=[start];previous=start;current=min(links[start]);
        while current!=start:
            loop.append(current);nxt=next(k for k in links[current] if k!=previous);previous,current=current,nxt
        pos=np.array([coords[k] for k in loop]);first=len(verts);swatch=cap_uv[start]
        verts.extend(np.concatenate((q,normal,swatch)) for q in pos)
        for face in ears(np.column_stack((pos@axis,pos@ay))):kept.append([first+k for k in face])
    if not kept:raise ValueError('extraction removed the entire piece')
    return np.array(verts),np.array(kept)


def extract(p,n,uv,f,fit,*,refit=True):
    if any(k in fit for k in ('keep','drop','componentAbove','componentBelow','componentAhead')):
        ids=components(p,f); selected=np.ones(len(f),bool)
        if 'keep' in fit:selected &= np.isin(ids,fit['keep'])
        if 'drop' in fit:selected &= ~np.isin(ids,fit['drop'])
        for key,axis,sgn in [('componentAbove',1,1),('componentBelow',1,-1),('componentAhead',2,1)]:
            if key in fit:
                for k in np.unique(ids):
                    mask=ids==k;vert=p[f[mask].ravel(),axis];center=(vert.min()+vert.max())*.5
                    if sgn*(center-fit[key])<0:selected[mask]=False
        f=f[selected]
    vertices=np.column_stack((p,n,uv))
    for plane in fit.get('clip',[]):vertices,f=clip(vertices,f,plane)
    # Compact identical complete attributes only. Positions at UV islands can
    # share a topological boundary but still address different paint texels.
    v,remap=np.unique(vertices[f.ravel()],axis=0,return_inverse=True);f=remap.reshape(-1,3)
    if not refit:return v[:,:3],v[:,3:6],v[:,6:8],f
    lo=v[:,:3].min(0);hi=v[:,:3].max(0);extent=(hi-lo)*.5
    if (extent<1e-8).any():raise ValueError('flat or empty extracted attachment')
    p=(v[:,:3]-(lo+hi)*.5)/extent;n=v[:,3:6]*extent;n/=np.maximum(1e-20,np.linalg.norm(n,axis=1,keepdims=True))
    return p,n,v[:,6:8],f
