"""Offline ground art loader: scene-space vertices and disjoint visual islands.
Coordinates are the artist's, never dimensions from an equipment specification.
"""
from pathlib import Path
import sys
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
ROOT = Path(__file__).resolve().parents[2]
SHELF = ROOT/'references/asset-library/roster/ground'
sys.path.insert(0, str(ROOT/'tools/meshy'))
from import_glb import Glb, Surface


def surfaces(g):
    d = g.doc
    def visit(i, parent):
        node = d['nodes'][i]; w = parent @ Glb.matrix(node)
        if 'mesh' in node:
            m = d['meshes'][node['mesh']]
            for pr in m['primitives']:
                assert pr.get('mode',4)==4 and 'skin' not in node
                a=pr['attributes']; p=g.accessor(a['POSITION'])@w[:3,:3].T+w[:3,3]
                f=(g.accessor(pr['indices']).ravel() if 'indices' in pr else np.arange(len(p))).astype(np.int32).reshape(-1,3)
                if np.linalg.det(w[:3,:3]) < 0: f=f[:,[0,2,1]]
                if 'NORMAL' in a: n=g.accessor(a['NORMAL'])@np.linalg.inv(w[:3,:3])
                else:
                    n=np.zeros_like(p); fn=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]])
                    for j in range(3):np.add.at(n,f[:,j],fn)
                n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-25)
                uv=g.accessor(a['TEXCOORD_0']).astype(float) if 'TEXCOORD_0' in a else np.zeros((len(p),2));mat=pr.get('material',-1)
                yield m.get('name',''),Surface(p,n,uv,f,mat,i)
        for j in node.get('children',[]):yield from visit(j,w)
    for i in d['scenes'][d.get('scene',0)]['nodes']:yield from visit(i,np.eye(4))


def islands(s):
    """Weld positions for selection only. UVs, sharp corners and normals survive."""
    span=max(np.ptp(s.position,axis=0).max(),1e-12)
    xyz,ii=np.unique(np.rint((s.position-s.position.min(0))/(span*1e-6)).astype(np.int32),return_inverse=True,axis=0)
    t=ii.ravel()[s.faces];adj=coo_matrix((np.ones(t.size,dtype=np.bool_), (t.ravel(),t[:,[1,2,0]].ravel())),shape=(len(xyz),len(xyz)))
    _,labels=connected_components(adj,directed=False);return labels[t[:,0]]


def part(s,select):
    f=s.faces[select];ix,ii=np.unique(f,return_inverse=True)
    return Surface(s.position[ix],s.normal[ix],s.uv[ix],ii.reshape(-1,3),s.material,s.node)


def roof_station(row,nodes):
    """Split entire painted islands from the three prepared turret nodes.
    Bounds are measured in these GLBs' fitted rest spaces. Never clip an
    island, synthesize a replacement skin, or leave it in its former parent.
    """
    family=row['factions'][0]
    def box(lo,hi,a,b):
        return np.all(lo>a) and np.all(hi<b)
    def joint(lo,hi):
        if family=='China' and box(lo,hi,[-.18,.612,-.012],[-.07,.74,.282]):
            return 'Bearing' if lo[1]<.66 else 'Secondary'
        if family=='Russia':
            if box(lo,hi,[-.21,.61,.03],[-.109,.70,.54]):return 'Secondary'
            if box(lo,hi,[-.182,.546,.041],[-.136,.62,.102]):return 'Bearing'
        if family=='Iran':
            if box(lo,hi,[-.267,.64,-.121],[-.103,.751,.31]):return 'Secondary'
            if box(lo,hi,[-.162,.601,-.112],[-.094,.692,.02]):return 'Bearing'
        return 'Turret'
    groups={k:[] for k in ('Turret','Bearing','Secondary')}
    for surface in nodes['Turret']:
        labels=islands(surface); names=[]
        for island in range(labels.max()+1):
            points=surface.position[surface.faces[labels==island]].reshape(-1,3)
            names.append(joint(points.min(0),points.max(0)))
        picked=np.array(names)[labels]
        for k,dest in groups.items():
            use=picked==k
            if use.any():dest.append(part(surface,use))
    if not all(groups.values()):raise ValueError(f'{family}: incomplete painted roof station')
    pieces=[dict(node=k,joint=k.lower(),parent='Turret') for k in ('Bearing','Secondary')]
    return {**row,'parts':row['parts']+pieces},{**nodes,**groups}


def inspect(path):
    g=Glb(path)
    for k,(name,s) in enumerate(surfaces(g)):
        l=islands(s);p=s.position
        fmt=lambda v:' '.join(f'{x:.3f}' for x in v)
        print(f'{k:3} {name[:45]:45} m{s.material} f{len(s.faces)} xyz[{fmt(p.min(0))}]..[{fmt(p.max(0))}] c{len(np.unique(l))} uv[{fmt(s.uv.min(0))}]..[{fmt(s.uv.max(0))}]')
        if '--islands' in sys.argv:
            for j in np.unique(l):
                f=s.faces[l==j];v=p[np.unique(f)];print(f'    {j} f{len(f)} {fmt(v.min(0))} : {fmt(v.max(0))}')

if __name__=='__main__':inspect(Path(sys.argv[1]))
