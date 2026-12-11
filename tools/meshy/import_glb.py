"""Read self-contained glTF 2.0 triangle pieces for the Fieldglass unit atlas.

Offline authoring only (Python, NumPy, Pillow). Positions/normals leave this
module in glTF scene coordinates; UV origin is top-left, as in glTF and D3D.
"""
import base64
import io
import json
import struct
from dataclasses import dataclass

import numpy as np
from PIL import Image


@dataclass
class Surface:
    position: np.ndarray
    normal: np.ndarray
    uv: np.ndarray
    faces: np.ndarray
    material: int
    node: int = -1


class Glb:
    def __init__(self, path):
        self.path = path
        data = memoryview(path.read_bytes())
        if len(data) < 20 or struct.unpack_from('<4sII', data) != (b'glTF', 2, len(data)):
            raise ValueError(f'{path}: not a complete GLB v2 file')
        chunks = {}
        offset = 12
        while offset < len(data):
            size, kind = struct.unpack_from('<I4s', data, offset)
            offset += 8
            if size % 4 or size > len(data) - offset or kind in chunks:
                raise ValueError('invalid GLB chunk table')
            chunks[kind] = data[offset:offset+size]
            offset += size
        self.doc = json.loads(bytes(chunks[b'JSON']))
        self.bin = chunks[b'BIN\0']
        if len(self.doc['buffers']) != 1 or self.doc['buffers'][0].get('uri'):
            raise ValueError('all geometry must be embedded in the GLB')
        unsupported = set(self.doc.get('extensionsRequired', [])) - {'KHR_texture_transform', 'KHR_mesh_quantization'}
        if unsupported:
            raise ValueError(f'unsupported required glTF extensions: {sorted(unsupported)}')

    def view(self, key):
        view = self.doc['bufferViews'][key]
        start, length = view.get('byteOffset', 0), view['byteLength']
        if view['buffer'] != 0 or start < 0 or start + length > len(self.bin):
            raise ValueError('buffer view outside embedded BIN')
        return self.bin[start:start+length], view.get('byteStride')

    def accessor(self, key):
        a = self.doc['accessors'][key]
        types = {5120:'i1', 5121:'u1', 5122:'<i2', 5123:'<u2', 5125:'<u4', 5126:'<f4'}
        dtype = np.dtype(types[a['componentType']])
        width = {'SCALAR':1, 'VEC2':2, 'VEC3':3, 'VEC4':4}[a['type']]
        def array(view, count, width, dtype, offset):
            buf, stride = self.view(view)
            stride = stride or width * dtype.itemsize
            return np.ndarray((count, width), dtype, buf, offset, (stride, dtype.itemsize))
        if 'bufferView' in a:
            result = array(a['bufferView'], a['count'], width, dtype, a.get('byteOffset', 0))
        else:
            result = np.zeros((a['count'], width), dtype)
        if 'sparse' in a:
            s = a['sparse']; i, v = s['indices'], s['values']
            indices = array(i['bufferView'], s['count'], 1, np.dtype(types[i['componentType']]), i.get('byteOffset', 0)).ravel()
            result = result.copy()
            result[indices] = array(v['bufferView'], s['count'], width, dtype, v.get('byteOffset', 0))
        if a.get('normalized'):
            result = np.maximum(-1, result.astype(float) / np.iinfo(dtype).max)
        return result

    def picture(self, texture):
        image = self.doc['images'][self.doc['textures'][texture['index']]['source']]
        if 'bufferView' in image:
            data, _ = self.view(image['bufferView'])
        elif image['uri'].startswith('data:') and ';base64,' in image['uri']:
            data = base64.b64decode(image['uri'].split(',', 1)[1], validate=True)
        else:
            raise ValueError('source texture not embedded')
        with Image.open(io.BytesIO(data)) as im:
            return im.convert('RGBA')

    @staticmethod
    def matrix(node):
        if 'matrix' in node:
            return np.array(node['matrix']).reshape(4,4).T
        x,y,z,w = node.get('rotation', [0,0,0,1]); q = np.eye(4)
        q[:3,:3] = [[1-2*y*y-2*z*z,2*x*y-2*z*w,2*x*z+2*y*w],
                     [2*x*y+2*z*w,1-2*x*x-2*z*z,2*y*z-2*x*w],
                     [2*x*z-2*y*w,2*y*z+2*x*w,1-2*x*x-2*y*y]]
        q[:3,:3] *= node.get('scale', [1,1,1]); q[:3,3] = node.get('translation', [0,0,0])
        return q

    def material(self, index):
        return self.doc['materials'][index] if index >= 0 else {}

    def surfaces(self):
        d = self.doc
        def walk(key, parent, ancestors):
            if key in ancestors:
                raise ValueError('cyclic scene graph')
            node = d['nodes'][key]; world = parent @ self.matrix(node)
            if 'mesh' in node:
                if 'skin' in node:
                    raise ValueError('expected independently attached rigid pieces, not a skeleton')
                for prim in d['meshes'][node['mesh']]['primitives']:
                    if prim.get('mode', 4) != 4 or 'targets' in prim:
                        raise ValueError('expected rigid indexed or nonindexed triangles')
                    attr = prim['attributes']; mat = prim.get('material', -1)
                    pbr = self.material(mat).get('pbrMetallicRoughness', {})
                    matdef=self.material(mat)
                    bound=[t for t in (pbr.get('baseColorTexture'),pbr.get('metallicRoughnessTexture'),
                                       matdef.get('normalTexture'),matdef.get('occlusionTexture')) if t]
                    tex=bound[0] if bound else {};transform=tex.get('extensions',{}).get('KHR_texture_transform',{})
                    def coord(t):
                        ext=t.get('extensions',{}).get('KHR_texture_transform',{})
                        return (ext.get('texCoord',t.get('texCoord',0)),tuple(ext.get('scale',[1,1])),
                                tuple(ext.get('offset',[0,0])),ext.get('rotation',0))
                    if any(coord(t)!=coord(tex) for t in bound):
                        raise ValueError('all authored material channels must share a UV transform or be rebaked')
                    xyz = self.accessor(attr['POSITION']) @ world[:3,:3].T + world[:3,3]
                    idx = (self.accessor(prim['indices']).ravel() if 'indices' in prim else np.arange(len(xyz))).astype(np.int32).reshape(-1,3)
                    if idx.min() < 0 or idx.max() >= len(xyz):
                        raise ValueError('out-of-range source triangle')
                    if np.linalg.det(world[:3,:3]) < 0:
                        idx = idx[:,[0,2,1]]
                    if 'NORMAL' in attr:
                        n = self.accessor(attr['NORMAL']) @ np.linalg.inv(world[:3,:3])
                    else:
                        face = np.cross(xyz[idx[:,1]]-xyz[idx[:,0]], xyz[idx[:,2]]-xyz[idx[:,0]])
                        n = np.zeros_like(xyz)
                        for k in range(3): np.add.at(n, idx[:,k], face)
                    coord = transform.get('texCoord', tex.get('texCoord', 0))
                    uv = self.accessor(attr[f'TEXCOORD_{coord}']).astype(float) if tex else np.zeros((len(xyz),2))
                    uv *= transform.get('scale', [1,1]); t = transform.get('rotation', 0); c,s = np.cos(t),np.sin(t)
                    uv = uv @ np.array([[c,s],[-s,c]]) + transform.get('offset', [0,0])
                    if tex and (uv.min() < -.0001 or uv.max() > 1.0001):
                        raise ValueError('piece has tiled UVs; unwrap into the source 0..1 texture domain before packing')
                    if 'COLOR_0' in attr and not np.allclose(self.accessor(attr['COLOR_0']), 1):
                        raise ValueError('non-white glTF vertex tints must be baked into the source base-color map')
                    # Some source panels share points across a two-sided sheet,
                    # leaving exactly zero averaged normals. Split just those
                    # corners and use their own face normal; retain all valid
                    # authored smooth normals, crease seams and UVs unchanged.
                    missing=(np.sum(n*n,axis=1)<1e-20)[idx]
                    if missing.any():
                        t,c=np.nonzero(missing);old=idx[t,c]
                        faces=idx[t];face=np.cross(xyz[faces[:,1]]-xyz[faces[:,0]],xyz[faces[:,2]]-xyz[faces[:,0]])
                        idx=idx.copy();idx[t,c]=len(xyz)+np.arange(len(old))
                        xyz=np.concatenate((xyz,xyz[old]));uv=np.concatenate((uv,uv[old]));n=np.concatenate((n,face))
                    yield Surface(xyz, n, np.clip(uv, 0, 1), idx, mat, key)
            for child in node.get('children', []):
                yield from walk(child, world, ancestors | {key})
        for key in d['scenes'][d.get('scene',0)]['nodes']:
            yield from walk(key, np.eye(4), set())


def linear(rgb):
    return np.where(rgb <= .04045, rgb/12.92, ((rgb+.055)/1.055)**2.4)


def srgb(rgb):
    return np.where(rgb <= .0031308, rgb*12.92, 1.055*np.maximum(rgb, 0)**(1/2.4)-.055)


def material_sheet(glb, surfaces, edge, *, cutout_baked=False, require_paint=True):
    """One independent mip chain per piece. Keep the GLB's own UV islands.
    For multiple materials, pack complete source pages with extruded gutters.
    Images contain actual sRGB albedo and linear perceptual roughness in A.
    """
    used = sorted({s.material for s in surfaces}); grid = int(np.ceil(np.sqrt(len(used))))
    if len(used) > 16: raise ValueError('too many material pages on one rigid piece')
    sheet = np.empty((edge,edge,4), np.uint8); sheet[:] = [127,127,127,224]
    detail = np.empty_like(sheet);detail[:] = [128,128,0,255]
    has_texture = False
    for i, material in enumerate(used):
        m = glb.material(material); pbr = m.get('pbrMetallicRoughness', {})
        tex = pbr.get('baseColorTexture'); mr = pbr.get('metallicRoughnessTexture')
        if m.get('alphaMode', 'OPAQUE') != 'OPAQUE' and not cutout_baked:
            raise ValueError('unit base meshes must be opaque (glazing is a separate Part)')
        pad = 3 if grid > 1 else 0
        x0 = edge * (i % grid) // grid; x1 = edge * (i % grid + 1) // grid
        y0 = edge * (i // grid) // grid; y1 = edge * (i // grid + 1) // grid
        w,h = x1-x0-2*pad,y1-y0-2*pad
        rgb = glb.picture(tex) if tex else Image.new('RGB',(1,1),'white'); has_texture |= bool(tex)
        factor = pbr.get('baseColorFactor', [1]*4)
        # Filter each channel in scene-linear space, including fragments spanning
        # a high-contrast painted detail. Decode by LUT before filtering.
        lut = linear(np.arange(256,dtype=np.float32)/255)
        page = np.empty((h,w,4), np.uint8)
        for c in range(3):
            channel = Image.fromarray(lut[np.asarray(rgb.getchannel(c))]).resize((w,h), Image.Resampling.LANCZOS)
            page[:,:,c] = np.rint(255*np.clip(srgb(np.asarray(channel)*factor[c]),0,1)).astype(np.uint8)
        detail_page=np.empty_like(page);detail_page[:]=[128,128,0,255]
        norm=m.get('normalTexture');occ=m.get('occlusionTexture')
        # Glb.surfaces validates effective UV sets/transforms on all bound
        # channels, including detail-only glTF materials without a base map.
        def sized(t):return np.asarray(glb.picture(t).convert('RGB').resize((w,h),Image.Resampling.LANCZOS))
        rough=pbr.get('roughnessFactor',1);metal=pbr.get('metallicFactor',1)
        if mr:
            orm=sized(mr);page[:,:,3]=np.rint(orm[:,:,1]*rough);detail_page[:,:,2]=np.rint(orm[:,:,2]*metal)
        else:
            page[:,:,3]=round(255*rough);detail_page[:,:,2]=round(255*metal)
        if norm:
            direction=sized(norm).astype(np.float32)/127.5-1
            direction[:,:,:2]*=norm.get('scale',1);direction/=np.maximum(1e-10,np.linalg.norm(direction,axis=2,keepdims=True))
            detail_page[:,:,:2]=np.rint((direction[:,:,:2]+1)*127.5)
        if occ:
            shade=sized(occ)[:,:,0].astype(float);detail_page[:,:,3]=np.rint(255+(shade-255)*occ.get('strength',1))
        for dst,src in ((sheet,page),(detail,detail_page)):
            dst[y0:y1,x0:x1]=np.pad(src,((pad,pad),(pad,pad),(0,0)),mode='edge') if pad else src
        if grid > 1:
            for s in surfaces:
                if s.material == material:
                    s.uv = (s.uv * [w,h] + [x0+pad,y0+pad])/edge
    if not has_texture and require_paint:
        raise ValueError(f'{glb.path}: baseColorTexture missing; refusing a color-only substitute')
    return sheet,detail
