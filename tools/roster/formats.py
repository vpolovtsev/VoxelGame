"""Offline FGA2 surface adapter. Only the compact FGR2 records enter the player."""
from collections import defaultdict
import hashlib
import math
import struct
import sys

import numpy as np
from common import JOINTS, ROOT
sys.path.insert(0,str(ROOT/'tools/meshy'))
from import_glb import Glb, material_sheet
from import_atlas import EDGE, ENTRY, pack_mesh, normalized

HEADER=struct.Struct('<4s8I')
RIG=struct.Struct('<I25f')
MOUNT=struct.Struct('<HHbBH12fHHff')


def exterior_cue(tri,point,tolerance,label):
    """Nearest point on the simplified triangle soup (face interior or edge)."""
    a,b,c=tri.transpose(1,0,2);ab=b-a;ac=c-a;ap=point-a
    def dot(x,y):return np.einsum('ij,ij->i',x,y)
    normal=np.cross(ab,ac);den=np.maximum(1e-30,dot(normal,normal))
    u=dot(np.cross(ap,ac),normal)/den;v=dot(np.cross(ab,ap),normal)/den
    closest=a+ab*u[:,None]+ac*v[:,None]
    closest[(u<0)|(v<0)|(u+v>1)]=np.inf
    def edge(start,end):
        d=end-start;t=np.clip(dot(point-start,d)/np.maximum(1e-30,dot(d,d)),0,1)
        return start+d*t[:,None]
    candidates=np.concatenate((closest,edge(a,b),edge(b,c),edge(c,a)))
    distance=dot(candidates-point,candidates-point);index=distance.argmin()
    if distance[index]>tolerance*tolerance:raise ValueError(f'{label}: cue misses fitted body by {math.sqrt(distance[index]):.4g} units')
    return candidates[index]


def vec(value,what):
    a=np.asarray(value,dtype=float)
    if a.shape!=(3,) or not np.all(np.isfinite(a)) or np.abs(a).max()>64:
        raise ValueError(f'{what}: expected finite game-space vec3')
    return a


class Pages:
    """512px paint/detail slice pairs. Allocate square power-of-two charts in
    Morton order. An entire model shares one slice, even across dozens of joints.
    A small flat-painted figure doesn't consume a 512px texture per limb/color.
    """
    def __init__(self):
        self.layers=[];self.free=defaultdict(list);self.cached={}

    def allocate(self,size):
        if self.free[size]: return self.free[size].pop()
        if size==EDGE:
            if len(self.layers)>=24: raise ValueError('roster exceeds shared material page budget')
            paint=np.zeros((EDGE,EDGE,4),np.uint8);detail=np.empty_like(paint);detail[:]=[128,128,0,255]
            self.layers.append((paint,detail));return len(self.layers)-1,0,0
        k,x,y=self.allocate(size*2)
        self.free[size].extend(((k,x+size,y+size),(k,x,y+size),(k,x+size,y)))
        return k,x,y

    def release_swatch(self,layer,x,y,used):
        # One factor-only 16px swatch may share a full sheet's unused corner.
        # It has constant UV, hence no minification. Keep 128px clear of every
        # existing material (more than a bilinear footprint through mip 6).
        # At the coarsest mip it contributes at most 1/1024 of the whole sheet.
        if len(used)==EDGE//16 and not used.all():
            row,col=np.unravel_index(used.argmin(),used.shape)
            self.free[16].append((layer,x+int(col)*16,y+int(row)*16))


    def fit(self,glb,surfaces,preferred):
        # Keep identical glTF materials (including common factor-only colors)
        # together. Textured materials get most of the chart; constants use a
        # thin row of exact swatches rather than shrinking the paint texture.
        used=defaultdict(list)
        for s in surfaces: used[s.material].append(s)
        textured=[];solid=[]
        for k in sorted(used):
            mat=glb.material(k);pbr=mat.get('pbrMetallicRoughness',{})
            if mat.get('alphaMode','OPAQUE')!='OPAQUE': raise ValueError(f'{glb.path}: alpha must be baked to exterior geometry')
            if mat.get('extensions') or mat.get('emissiveTexture') or any(mat.get('emissiveFactor',[])):
                raise ValueError(f'{glb.path}: bake unsupported material extension/emission into standard opaque PBR')
            (textured if any((pbr.get('baseColorTexture'),pbr.get('metallicRoughnessTexture'),mat.get('normalTexture'),mat.get('occlusionTexture'))) else solid).append(k)
        smallest=16
        while (smallest//16)**2<len(solid): smallest*=2
        size=max(smallest,preferred if textured else 16)
        if size>EDGE: raise ValueError(f'{glb.path}: too many source materials in one assembly')
        paint=np.zeros((size,size,4),np.uint8);detail=np.empty_like(paint);detail[:]=[128,128,0,255]
        occupied=np.zeros((size//16,size//16),dtype=bool)
        transforms={};n=len(textured);swatch_h=16*math.ceil(len(solid)/(size//16))
        # Visible exterior area, not material count, allocates paint texels. A
        # rifle or headlamp should not take half a sheet away from a uniform.
        weights={}
        for k in textured:
            area=0.
            for s in used[k]:
                a,b,c=s.position[s.faces].transpose(1,0,2)
                area+=np.linalg.norm(np.cross(b-a,c-a),axis=1).sum()
            weights[k]=math.sqrt(max(area,1e-12))
        textured.sort(key=lambda k:-weights[k])
        def place(factor):
            x=y=h=0;layout={}
            for k in textured:
                cell=max(32,(int(weights[k]*factor)//8)*8)  # mip 3 blocks never cross a chart edge
                if x+cell>size:y+=h;x=h=0
                if cell>size or y+cell>size-swatch_h:return None
                layout[k]=(x,y,cell);x+=cell;h=max(h,cell)
            return layout
        layout=place(0)
        if layout is None:raise ValueError(f'{glb.path}: too many maps; pre-atlas this source')
        if textured:
            low,high=0,(size+1)/weights[textured[0]]
            for _ in range(18):
                t=(low+high)*.5;result=place(t)
                if result is None:high=t
                else:low=t;layout=result
        for j,k in enumerate(textured+solid):
            if j<n:
                x,y,cell=layout[k];pad=8;interior=cell-2*pad
            else:
                a=j-n;x=(a%(size//16))*16;y=size-swatch_h+a//(size//16)*16;cell=16;pad=0;interior=cell
            guard=128
            occupied[max(0,y-guard)//16:(y+cell+guard+15)//16,max(0,x-guard)//16:(x+cell+guard+15)//16]=True
            src=material_sheet(glb,used[k],interior,require_paint=False)
            for target,im in zip((paint,detail),src):
                target[y:y+cell,x:x+cell]=np.pad(im,((pad,pad),(pad,pad),(0,0)),mode='edge') if pad else im
            transforms[k]=([x+pad+.5,y+pad+.5],interior-1) if j<n else ([x+8,y+8],0)
        key=(size,hashlib.sha256(paint).digest(),hashlib.sha256(detail).digest(),occupied.tobytes())
        if key not in self.cached:
            loc=self.allocate(size);self.cached[key]=loc
            k,x,y=loc
            for target,image in zip(self.layers[k],(paint,detail)):target[y:y+size,x:x+size]=image
            self.release_swatch(k,x,y,occupied)
        k,x,y=self.cached[key]
        for m,group in used.items():
            delta,scale=transforms[m];origin=np.array(delta)+[x,y]
            for s in group:s.uv=(s.uv*scale+origin)/EDGE
        return k+1


def source_nodes(path,pages,preferred):
    glb=Glb(path);surfaces=list(glb.surfaces())
    if not surfaces: raise ValueError(f'{path}: empty active scene')
    layer=pages.fit(glb,surfaces,preferred);nodes={};names={}
    for s in surfaces:
        name=glb.doc['nodes'][s.node].get('name','')
        if not name or names.setdefault(name,s.node)!=s.node:raise ValueError(f'{path}: ambiguous mesh node name {name}')
        nodes.setdefault(name,[]).append(s)
    return glb,nodes,layer


def pack_node(glb,name,group,budget):
    vertices=[];normals=[];uvs=[];faces=[];n=0
    for s in group:
        used,idx=np.unique(s.faces.ravel(),return_inverse=True);f=idx.reshape(-1,3)
        p=s.position[used];normal=s.normal[used];uv=s.uv[used]
        if not all(np.isfinite(a).all() for a in (p,normal,uv)):raise ValueError(f'{name}: nonfinite vertex data')
        vertices.append(p);normals.append(normal);uvs.append(uv);faces.append(f+n);n+=len(p)
        # D3D's immutable model state culls backfaces. Preserve glTF sheets
        # without sending a two-sided rasterizer through every model draw.
        if glb.material(s.material).get('doubleSided',False):
            vertices.append(p);normals.append(-normal);uvs.append(uv);faces.append(f[:,[0,2,1]]+n);n+=len(p)
    p=np.concatenate(vertices);f=np.concatenate(faces);lo=p.min(0);hi=p.max(0);center=(hi+lo)*.5
    size=np.maximum(hi-lo,1e-4);vec(center,name);vec(size,name)
    # Runtime transforms per-piece unit-box normals by the inverse transpose.
    # Undo that scaling here so lighting matches the original world-rest normal.
    compact,idx=pack_mesh(name,2*(p-center)/size,normalized(np.concatenate(normals)*size),np.concatenate(uvs),f,budget)
    world=compact['p'].astype(float)/32767*(size*.5)+center
    # A valid normal/winding pair in the packed unit cube need not agree
    # after inverse-transpose scaling (particularly on a thin rotor or lip).
    # Use the actual quantized rest pose. Keep the artist-facing side; split
    # only dissenting triangles so fixing a bevel cannot flatten its neighbor.
    tri=idx.reshape(-1,3);a,b,c=world[tri].transpose(1,0,2)
    face=np.cross(b-a,c-a)
    shading=normalized(compact['n'].astype(float)/size)
    side=np.einsum('ij,ij->i',face,shading[tri].sum(1))
    split=side<=0
    if split.any():
        cut=tri[split];flip=side[split]<0
        cut[flip]=cut[flip][:,[0,2,1]]
        copies=compact[cut.ravel()]
        a,b,c=copies['p'].astype(np.float64).reshape(-1,3,3).transpose(1,0,2)
        normal=np.cross(b-a,c-a)
        copies['n']=np.repeat(np.rint(32767*normalized(normal)).astype('<i2'),3,axis=0)
        if len(compact)+len(copies)>65535:raise ValueError(f'{name}: crease vertices exceed 16-bit index range')
        tri[split]=np.arange(len(compact),len(compact)+len(copies)).reshape(-1,3)
        compact=np.concatenate((compact,copies));world=np.vstack((world,world[cut.ravel()]))
    return compact,idx.ravel(),center,size,world
