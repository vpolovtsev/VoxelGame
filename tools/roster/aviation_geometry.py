"""Rigid source-scene reader, component inspector and writer for the aviation cook."""
from dataclasses import dataclass
from pathlib import Path
import io
import json
import struct

import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial.transform import Rotation

ROOT = Path(__file__).resolve().parents[2]
DOMAIN = ROOT / 'references/asset-library/roster/aviation'


@dataclass
class Surface:
    node: int
    name: str
    path: str
    mat: int
    pos: np.ndarray
    norm: np.ndarray
    uv: np.ndarray
    tri: np.ndarray
    origin: np.ndarray

    def components(self):
        # Connect touching position copies across glTF's UV and normal splits.
        span = max(np.ptp(self.pos,axis=0).max(), 1e-8)
        _, welded = np.unique(np.rint((self.pos-self.pos.min(0)) / (span*1e-6)).astype(np.int64),axis=0,return_inverse=True)
        corners = welded[self.tri]
        n, labels = connected_components(coo_matrix((np.ones(corners.size,np.int8), (corners.ravel(), np.roll(corners,-1,1).ravel())), shape=(welded.max()+1,)*2).tocsr(), directed=False)
        face_labels = labels[corners[:,0]]
        return [(i, self.tri[face_labels==i]) for i in np.unique(face_labels)]


class Model:
    def __init__(self, path):
        raw = Path(path).read_bytes()
        size = struct.unpack_from('<I',raw,12)[0]
        self.g = json.loads(raw[20:20+size]); self.bin = memoryview(raw)[28+size:]
        self.surfaces = []
        def walk(i, world, path):
            n = self.g['nodes'][i]
            if 'matrix' in n:
                local = np.array(n['matrix']).reshape(4,4).T
            else:
                local=np.eye(4); local[:3,:3]=Rotation.from_quat(n.get('rotation',[0,0,0,1])).as_matrix()*n.get('scale',[1,1,1]);local[:3,3]=n.get('translation',[0,0,0])
            world=world@local; path=(*path, n.get('name',str(i)))
            if 'mesh' in n:
                assert 'skin' not in n and not self.g['meshes'][n['mesh']].get('weights')
                for prim in self.g['meshes'][n['mesh']]['primitives']:
                    assert prim.get('mode',4)==4
                    a=prim['attributes']; p=self.access(a['POSITION'])@world[:3,:3].T+world[:3,3]
                    norm=self.access(a['NORMAL'])@np.linalg.inv(world[:3,:3]); norm/=np.maximum(np.linalg.norm(norm,axis=1,keepdims=True),1e-20)
                    uv=self.access(a['TEXCOORD_0']) if 'TEXCOORD_0' in a else np.zeros((len(p),2))
                    tri=self.access(prim['indices']).reshape(-1,3).astype('i4') if 'indices' in prim else np.arange(len(p),dtype='i4').reshape(-1,3)
                    if np.linalg.det(world[:3,:3])<0: tri=tri[:,[0,2,1]]
                    self.surfaces.append(Surface(i,path[-1],'/'.join(path),prim.get('material',0),p,norm,uv,tri,world[:3,3]))
            for child in n.get('children',[]): walk(child,world,path)
        for root in self.g['scenes'][self.g.get('scene',0)]['nodes']:walk(root,np.eye(4),())

    def access(self,i):
        a=self.g['accessors'][i];v=self.g['bufferViews'][a['bufferView']];dtype=np.dtype({5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']]);width={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']];start=v.get('byteOffset',0)+a.get('byteOffset',0)
        ar=np.ndarray((a['count'],width), dtype=dtype, buffer=self.bin, offset=start,strides=(v.get('byteStride',width*dtype.itemsize),dtype.itemsize))
        return ar.astype('f4')/np.iinfo(dtype).max if a.get('normalized') else ar

    def image(self,index):
        v=self.g['bufferViews'][self.g['images'][self.g['textures'][index]['source']]['bufferView']]; off=v.get('byteOffset',0);return Image.open(io.BytesIO(self.bin[off:off+v['byteLength']])).convert('RGB')


class GLB:
    def __init__(self,meta,materials):
        self.bin=bytearray();self.g={'asset':{'version':'2.0','generator':'Fieldglass exterior aviation cook','extras':meta},'scene':0,'scenes':[{'nodes':[]}],'nodes':[],'meshes':[],'materials':materials,'accessors':[],'bufferViews':[],'buffers':[{}]}

    def view(self,data,target=None):
        self.bin.extend(b'\0'*(-len(self.bin)%4));off=len(self.bin);self.bin.extend(data); v={'buffer':0,'byteOffset':off,'byteLength':len(data)}
        if target:v['target']=target
        self.g['bufferViews'].append(v);return len(self.g['bufferViews'])-1

    def accessor(self,data,typ,target):
        data=np.ascontiguousarray(data); a={'bufferView':self.view(data.tobytes(),target),'componentType':{'f':5126,'H':5123,'I':5125,'L':5125}[data.dtype.char],'type':typ,'count':len(data)}
        if typ=='VEC3':a.update(min=data.min(0).tolist(),max=data.max(0).tolist())
        self.g['accessors'].append(a);return len(self.g['accessors'])-1

    def image(self,im):
        mem=io.BytesIO();im.save(mem,'PNG',compress_level=6); i=len(self.g.setdefault('images',[]));self.g['images'].append({'bufferView':self.view(mem.getvalue()),'mimeType':'image/png'});self.g.setdefault('textures',[]).append({'source':i});return i

    def node(self,name,batches):
        i=len(self.g['nodes']);ps=[]
        for mat,chunks in batches.items():
            packed=[];idx=[];start=0
            for s,tri in chunks:
                used,ind=np.unique(tri,return_inverse=True);pack=np.column_stack((s.pos[used],s.norm[used],s.uv[used])).astype('<f4');packed.append(pack);idx.append(ind.ravel()+start);start+=len(used)
            v=np.vstack(packed);idx=np.concatenate(idx).astype('<u2' if len(v)<=65535 else '<u4')
            ps.append({'material':mat,'indices':self.accessor(idx,'SCALAR',34963),'attributes':{'POSITION':self.accessor(v[:,:3],'VEC3',34962),'NORMAL':self.accessor(v[:,3:6],'VEC3',34962),'TEXCOORD_0':self.accessor(v[:,6:],'VEC2',34962)}})
            if all(hasattr(s,'source_uv') for s,_ in chunks):
                original=np.vstack([s.source_uv[np.unique(tri)] for s,tri in chunks]).astype('<f4')
                ps[-1]['attributes']['TEXCOORD_1']=self.accessor(original,'VEC2',34962)
        self.g['nodes'].append({'mesh':i,'name':name});self.g['scenes'][0]['nodes'].append(i);self.g['meshes'].append({'name':name,'primitives':ps})

    def write(self,path):
        self.g['buffers'][0]['byteLength']=len(self.bin);self.bin.extend(b'\0'*(-len(self.bin)%4));j=json.dumps(self.g,separators=(',',':')).encode();j+=b' '*(-len(j)%4);Path(path).write_bytes(struct.pack('<4sII',b'glTF',2,28+len(j)+len(self.bin))+struct.pack('<I4s',len(j),b'JSON')+j+struct.pack('<I4s',len(self.bin),b'BIN\0')+self.bin)


if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description='List original source mesh nodes or their connected islands in world coordinates.')
    parser.add_argument('aircraft');parser.add_argument('--components',type=int,nargs='*');args=parser.parse_args();model=Model(DOMAIN/'originals'/(args.aircraft+'.glb'))
    def show(label,s,tri):
        p=s.pos[np.unique(tri)];print(f'{label:40} {len(tri):7} |',np.round((p.min(0)+p.max(0))/2,3),np.round(np.ptp(p,axis=0),3), 'origin',np.round(s.origin,3))
    for s in model.surfaces:
        if args.components is None:show(f'{s.node} {s.name}',s,s.tri)
        elif s.node in args.components:
            for i,t in s.components():show(f'{s.node}:{i} {s.name}',s,t)
