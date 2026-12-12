"""Recreate the retained, paint-ready China Plane from the artist's compressed GLB.

python -B tools/roster/aviation_chengdu.py PATH/meshopt_decoder.mjs

Only re-cutting the artist's scene needs the external decoder (meshoptimizer
1.3.0). Normal edits and offline roster publication use the retained cut.
"""
from copy import copy
from hashlib import sha256
from pathlib import Path
import argparse
import json
import struct
import subprocess
import tempfile

import numpy as np
from PIL import Image
from scipy.spatial import cKDTree
from aviation_geometry import DOMAIN, ROOT, GLB, Model

ORIGINAL = DOMAIN / 'originals/chengdu.glb'
DIGEST = 'e447107c6e5877e336b2810ae88f9b5fa8329586b32486abba21ac8fb1159cc2'
CUT = DOMAIN / 'finish-charts/chengdu.glb'
GALLERY = 'https://airmuseums.co.uk/hangar/chengdu-j-10'
PUBLIC_FILE = 'https://airmuseums.co.uk/models/aircraft/chengdu-j-10.glb'
CC0 = 'https://creativecommons.org/publicdomain/zero/1.0/'
DECODER_SHA = '10b313edaa0e322b0c1b46443f6c8b186b42139fe1eca189d50c09511d0ebedc'


def credit(meta):
    if (meta['uid'] != '6060d4d53f2c4e80abdf4059b912db3a' or GALLERY not in meta['description']
            or meta['license']['url'].replace('http:', 'https:') != CC0):
        raise ValueError('China Plane: expected the artist’s CC0 publication and linked gallery')
    return {'title':meta['name'], 'author':meta['user']['displayName'], 'source':meta['viewerUrl'],
            'license':'Creative Commons Zero v1.0 Universal (CC0-1.0)', 'license_url':CC0,
            'original':ORIGINAL.relative_to(ROOT).as_posix(), 'original_sha256':DIGEST,
            'retrieval':PUBLIC_FILE, 'creator_profile':meta['user']['profileUrl'],
            'attribution':f'Aviation Gazetteer: {GALLERY} (public GLB download). The artist describes the original as a procedural Blender model created with AI assistance.'}


# The download has one compressed geometry buffer and one set of embedded WebPs.
# Use the reference decoder for its quantized and octahedral attribute streams.
DECODE = """
import fs from 'node:fs';
import {pathToFileURL} from 'node:url';
const {MeshoptDecoder:d}=await import(pathToFileURL(process.argv[1]));
await d.ready;
const src=fs.readFileSync(0), n=src.readUInt32LE(12);
const doc=JSON.parse(src.subarray(20,20+n)), bin=src.subarray(28+n);
const dst=Buffer.alloc(doc.buffers[1].byteLength);
for(const v of doc.bufferViews) if(v.buffer===1) {
    const x=v.extensions.EXT_meshopt_compression;
    d.decodeGltfBuffer(dst.subarray(v.byteOffset,v.byteOffset+v.byteLength),x.count,x.byteStride,
        bin.subarray(x.byteOffset,x.byteOffset+x.byteLength),x.mode,x.filter);
}
fs.writeFileSync(1,dst);
"""

# Unlike the generic packer, keep the adjoining projection charts separate:
# a triangle crossing a paint boundary would interpolate between unrelated UVs.
SIMPLIFY = """
import fs from 'node:fs';
import {pathToFileURL} from 'node:url';
const {MeshoptSimplifier:s}=await import(pathToFileURL(process.argv[1]));
await s.ready;
const src=fs.readFileSync(0), n=Number(process.argv[2]), limit=Number(process.argv[3]);
const pos=new Float32Array(src.buffer,src.byteOffset,3*n);
const attrs=new Float32Array(src.buffer,src.byteOffset+12*n,5*n);
const tri=new Uint32Array(src.buffer,src.byteOffset+32*n,(src.byteLength-32*n)/4);
const [result]=s.simplifyWithAttributes(tri,pos,3,attrs,5,[.04,.04,.04,.25,.25],null,
    3*limit,1,process.argv[4]==='single' ? ['Permissive'] : []);
fs.writeFileSync(1,new Uint8Array(result.buffer,result.byteOffset,result.byteLength));
"""


def node(script, data, *args):
    return subprocess.run(['node','--input-type=module','-e',script,*map(str,args)],
                          input=data,stdout=subprocess.PIPE,check=True).stdout


def decode(decoder, raw):
    if sha256(decoder.read_bytes()).hexdigest() != DECODER_SHA:
        raise ValueError('Expected meshopt_decoder.mjs from meshoptimizer 1.3.0')
    size = struct.unpack_from('<I',raw,12)[0]
    scene = GLB({},[])
    scene.g = json.loads(raw[20:20+size])
    scene.bin = bytearray(raw[28+size:])
    for view in scene.g['bufferViews']:
        if view['buffer'] == 1:
            view['byteOffset'] += len(scene.bin)
            view['buffer'] = 0
            del view['extensions']
    scene.bin.extend(node(DECODE,raw,decoder))
    scene.g['buffers'] = [{}]
    for texture in scene.g['textures']:
        texture['source'] = texture['extensions']['EXT_texture_webp']['source']
    with tempfile.TemporaryDirectory(dir=DOMAIN) as tmp:
        decoded = Path(tmp)/'author.glb'
        scene.write(decoded)
        return Model(decoded)


# Island IDs in the digest-locked glTF. Keep the display shell, opaque glass,
# its drawn frame and the metal trim. Omit the parked display's extras, hidden
# interior and lettering. The two halves of each moving patch must travel together.
BODY = {
    1:(0,1,2,3,4,5,7,8,9,10,12,14,16,18,19,20,24,25,28,29,30,31,32,33,34),
    2:(0,1,2,3,4,5,7,8,9,10,11,12,15,16,17,19,21,22,24,25,29,30,32,33,34,35,36,37,38,39,40),
    3:(0,1,2,3,4,7,8,13,15,16,17,18,19,21,23,25,26,29,30,31,37,38,39,40,41,42),
    0:(28,29,31,32,33,34,39,41,57,88), 4:(0,), 6:(0,)
}
MOVING = {'CanardL':(6,6), 'CanardR':(26,31)}


def simplify(group, target):
    offsets = np.cumsum([0,*(len(s.pos) for s in group)])
    faces = np.vstack([s.tri+offset for s,offset in zip(group,offsets)])
    p = np.vstack([s.pos for s in group])
    attrs = np.vstack([np.column_stack((s.norm,s.uv)) for s in group])
    if len(group) == 3:
        # The side projection was quantized separately. Rejoin its coincident
        # borders before reducing all three charts in one pass to avoid cracks.
        side = p[offsets[2]:]
        distance,nearest = cKDTree(p[:offsets[2]]).query(side)
        seam = distance < np.ptp(p[:,2])*.0001
        side[seam] = p[nearest[seam]]
    data = p.astype('<f4').tobytes()+attrs.astype('<f4').tobytes()+faces.astype('<u4').tobytes()
    library = ROOT/'tools/meshy/import_vendor/meshopt_simplifier.mjs'
    raw = node(SIMPLIFY,data,library,len(p),target,'single' if len(group)==1 else 'charted')
    triangles = np.frombuffer(raw,'<u4').reshape(-1,3)
    charts = np.searchsorted(offsets[1:],triangles,side='right')
    if np.any(charts != charts[:,:1]):
        raise ValueError('Paint boundary crossed by the working mesh')
    for k,s in enumerate(group):
        s.pos = p[offsets[k]:offsets[k+1]]
        s.tri = triangles[charts[:,0]==k]-offsets[k]


def palette(model, out):
    # Keep the donor's projected color/normal maps and the trim's palette strip.
    # Bake the original normal strength here; the paint pass expects unit strength.
    for i,name in enumerate(('Airframe','Airframe','Fin','Trim','Canopy','Lining')):
        m = model.g['materials'][6 if i==5 else i]
        pbr = dict(m['pbrMetallicRoughness'])
        mat = {'name':name, 'doubleSided':True, 'pbrMetallicRoughness':pbr}
        for key in ('baseColorTexture','metallicRoughnessTexture'):
            if key not in pbr:continue
            image = model.image(pbr[key]['index'])
            image.thumbnail((1024,1024),Image.Resampling.LANCZOS)
            pbr[key] = {'index':out.image(image)}
        if 'normalTexture' in m:
            normal = m['normalTexture']
            image = model.image(normal['index'])
            image.thumbnail((1024,1024),Image.Resampling.LANCZOS)
            v = np.asarray(image,dtype='f4')-127.5
            v[:,:,:2] *= normal['scale']
            v *= 127.5/np.linalg.norm(v,axis=2,keepdims=True)
            mat['normalTexture'] = {'index':out.image(Image.fromarray(np.rint(v+127.5).clip(0,255).astype('u1')))}
        out.g['materials'].append(mat)


def prepare(decoder):
    raw = ORIGINAL.read_bytes()
    if sha256(raw).hexdigest() != DIGEST:
        raise ValueError(f'{ORIGINAL}: source digest differs')
    meta = json.loads(ORIGINAL.with_suffix('.json').read_bytes())
    source = credit(meta)
    model = decode(decoder,raw)
    if sum(len(s.tri) for s in model.surfaces) != meta['faceCount']:
        raise ValueError('Gallery geometry does not match the published artwork')
    islands = {i:dict(model.surfaces[i].components()) for i in BODY}

    def select(i, ids):
        s = copy(model.surfaces[i])
        used,indices = np.unique(np.concatenate([islands[i][j] for j in ids]).ravel(),return_inverse=True)
        s.tri = indices.reshape(-1,3)
        s.pos,s.norm,s.uv = s.pos[used],s.norm[used],s.uv[used]
        return s

    groups = {'Body':[select(i,ids) for i,ids in BODY.items()]}
    for name,(a,b) in MOVING.items():
        groups[name] = [select(1,[a]),select(2,[b])]
    points = np.vstack([s.pos for s in groups['Body']])
    lo,hi = points.min(0),points.max(0)
    anchor = (lo+hi)*.5
    anchor[1] = lo[1]
    scale = 2.67/(hi[2]-lo[2])  # retain the previous game-space footprint
    parts = [{'node':'Body','joint':'body'}]
    for name,pieces in groups.items():
        for s in pieces:s.pos = (s.pos-anchor)*scale
        if name=='Body':
            simplify(pieces[:3],6450)
            for s,target in zip(pieces[3:],(1050,560,155)):simplify([s],target)
        else:
            side = -1 if name.endswith('L') else 1
            p = np.vstack([s.pos for s in pieces])
            x = abs(p[:,0])
            root = p[x<=x.min()+1e-5]
            pivot = ((root.min(0)+root.max(0))*.5).round(8).tolist()
            parts.append({'node':name,'joint':'control','pivot':pivot,'axis':[1,0,0],'side':side})
            simplify(pieces,325)
    extras = {key:source[key] for key in ('author','title','license','license_url','source','original_sha256','attribution')}
    out = GLB({**extras,'parts':parts},[])
    palette(model,out)
    for name,pieces in groups.items():
        out.node(name,{(5 if s.mat==6 else s.mat):[(s,s.tri)] for s in pieces})
    out.write(CUT)
    print(CUT,sum(len(s.tri) for group in groups.values() for s in group),'paint-ready triangles')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('decoder',type=Path)
    prepare(parser.parse_args().decoder)
