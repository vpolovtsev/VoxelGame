"""Rebuild the M1 Abrams rest GLB from its pinned local source.

Run: python -B tools/meshy/donor_abrams.py  (NumPy, Pillow; no network).
The component assignments are art selections in THIS source, not definitions of
vehicle parts inferred for other assets. The source listing/license is with it.
"""
import hashlib
import json
from pathlib import Path
import struct

import numpy as np

from import_cut import components
from import_glb import Glb

SHELF = Path(__file__).resolve().parents[2] / 'references/asset-library/m1-abrams-goyko'
SOURCE = SHELF / 'm1-abrams-source.glb'
TARGET = SHELF / 'm1-abrams-rest.glb'
DIGEST = '0de4c40c00852a3afd926fda7a32289832079c6498039ba2835a453be5f4d7b2'
# Rotate the author's -X nose to +Z; preserve Y up, handedness and scale.
BASIS = np.array([[0., 0., -1.], [0., 1., 0.], [1., 0., 0.]])
WHEEL_PAIRS = [(34, 35), (43, 44), (70, 71), (95, 96), (157, 158),
               (185, 186), (221, 222), (231, 232), (253, 254)]


def unit(v):
    return v / np.linalg.norm(v, axis=1, keepdims=True)


def export():
    if hashlib.sha256(SOURCE.read_bytes()).hexdigest() != DIGEST:
        raise ValueError('Component selections apply only to the identified source GLB.')
    src = Glb(SOURCE)
    s_track, s_body = src.surfaces()
    labels = components(s_body.position, s_body.faces)
    groups = {}
    pivots = {}
    parents = {}

    def add(name, surface, faces, pivot, parent=None):
        groups[name] = (surface, faces)
        pivots[name] = np.asarray(pivot) @ BASIS
        parents[name] = parent

    # Keep the belt alpha material on the belts only. Split at the empty space
    # between the left/right runs, not through their individual tread links.
    hull_dir = s_body.position[s_body.faces[labels == 15]].reshape(-1, 3)
    ground = (hull_dir.min(0) + hull_dir.max(0)) * .5
    ground[1] = s_track.position[:, 1].min()
    body_index = np.full(labels.max() + 1, 'Hull', dtype=object)

    def island(k):
        return s_body.position[s_body.faces[labels == k]].reshape(-1, 3)

    def center(k):
        v = island(k)
        return .5 * (v.min(0) + v.max(0))

    # The turret shell and roof fit above the fender/deck seam. Rear engine
    # grilles and lights lie aft of the basket and must remain with the hull.
    for k in range(len(body_index)):
        points = island(k)
        if points[:, 1].min() > -.082 and points[:, 0].min() < .41:
            body_index[k] = 'Turret'
    body_index[74] = 'Turret'  # independently modelled seat under the shell
    body_index[[0, 1, 2, 3, 4, 5, 6, 38, 46, 55]] = 'Gun'  # tube, trim and cradle
    body_index[[246, 247, 250]] = ['AerialL', 'AerialR', 'AerialRear']
    wheel_origins = {}
    for i, pair in enumerate(WHEEL_PAIRS):
        for side, k in zip('LR', pair):
            name = f'Wheel{side}{i}'
            body_index[k] = name
            wheel_origins[name] = center(k)
    face_group = body_index[labels]
    add('Hull', s_body, s_body.faces[face_group == 'Hull'], ground)
    add('Turret', s_body, s_body.faces[face_group == 'Turret'], center(74), 'Hull')
    # Mesh-space posing pivot at the back of the barrel where it enters the
    # cradle. Not a real vehicle dimension, control, or simulation constraint.
    tube = island(0)
    cradle = center(0)
    cradle[0] = tube[:, 0].max()
    add('Gun', s_body, s_body.faces[face_group == 'Gun'], cradle, 'Turret')
    for name, k in [('AerialL', 246), ('AerialR', 247), ('AerialRear', 250)]:
        base = center(k)
        base[1] = island(k)[:, 1].min()
        add(name, s_body, s_body.faces[face_group == name], base, 'Turret')
    # L/R here follows the game's -X/+X artwork convention, not map position.
    track_side = s_track.position[s_track.faces[:, 0], 2] > 0
    for side, positive in [('L', False), ('R', True)]:
        faces = s_track.faces[track_side == positive]
        v = s_track.position[faces].reshape(-1, 3)
        add('Track' + side, s_track, faces, .5 * (v.min(0) + v.max(0)), 'Hull')
        for i in range(len(WHEEL_PAIRS)):
            name = f'Wheel{side}{i}'
            add(name, s_body, s_body.faces[face_group == name], wheel_origins[name], 'Hull')
    if sum(len(f) for _, f in groups.values()) != len(labels) + len(s_track.faces):
        raise ValueError('Part selections must partition the authored faces.')

    # Only two source transforms, each with one primitive. Preserve authored
    # tangent frames (including their handedness), UV seams and smooth normals.
    geom = {}
    def walk(key, parent):
        node = src.doc['nodes'][key]
        world = parent @ src.matrix(node)
        if 'mesh' in node:
            prim, = src.doc['meshes'][node['mesh']]['primitives']
            s = s_track if prim['material'] == s_track.material else s_body
            tan = src.accessor(prim['attributes']['TANGENT'])
            normal = unit(s.normal @ BASIS)
            tangent = tan[:, :3] @ world[:3, :3].T @ BASIS
            tangent -= (tangent * normal).sum(1, keepdims=True) * normal
            geom[s.material] = (s.position @ BASIS, normal,
                                np.column_stack((unit(tangent), tan[:, 3])),
                                src.accessor(prim['attributes']['TEXCOORD_0']))
        for child in node.get('children', []):
            walk(child, world)
    for root in src.doc['scenes'][src.doc['scene']]['nodes']:
        walk(root, np.eye(4))

    data = bytearray()
    doc = {k: src.doc[k] for k in ('materials', 'samplers', 'textures')}
    doc.update(asset={'version': '2.0', 'generator': 'Fieldglass donor_abrams.py',
                      'extras': {**src.doc['asset']['extras'], 'changes': 'Separated rigid islands, authored rest pivots, +Z facing. Original UVs and embedded image bytes retained.'}},
               scene=0, scenes=[{'name': 'Rest', 'nodes': [0]}], nodes=[], meshes=[],
               accessors=[], bufferViews=[], images=[])

    def view(payload, target=None):
        data.extend(b'\0' * (-len(data) % 4))
        rec = {'buffer': 0, 'byteOffset': len(data), 'byteLength': len(payload)}
        if target is not None:
            rec['target'] = target
        data.extend(payload)
        doc['bufferViews'].append(rec)
        return len(doc['bufferViews']) - 1

    for image in src.doc['images']:
        payload, _ = src.view(image['bufferView'])
        doc['images'].append({**image, 'bufferView': view(payload)})

    def accessor(values, kind, bounds=False):
        index = kind == 'SCALAR'
        a = np.ascontiguousarray(values, dtype='<u2' if index else '<f4')
        v = view(memoryview(a).cast('B'), 34963 if index else 34962)
        rec = {'bufferView': v, 'componentType': 5123 if index else 5126,
               'count': len(a), 'type': kind}
        if bounds:
            rec.update(min=a.min(0).tolist(), max=a.max(0).tolist())
        doc['accessors'].append(rec)
        return len(doc['accessors']) - 1

    node_indices = {}
    for k, (name, (s, faces)) in enumerate(groups.items()):
        used, indices = np.unique(faces.ravel(), return_inverse=True)
        if len(used) > 65535:
            raise ValueError('Group exceeds uint16 index budget.')
        xyz, normal, tangent, uv = geom[s.material]
        position = xyz[used] - pivots[name]
        attributes = {key: accessor(a, kind, bounds=key == 'POSITION') for key, a, kind in (
            ('POSITION', position, 'VEC3'), ('NORMAL', normal[used], 'VEC3'),
            ('TANGENT', tangent[used], 'VEC4'), ('TEXCOORD_0', uv[used], 'VEC2'))}
        doc['meshes'].append({'name': name, 'primitives': [{'attributes': attributes,
                              'indices': accessor(indices.ravel(), 'SCALAR'), 'material': s.material}]})
        node = {'name': name, 'mesh': k}
        if parents[name]:
            parent = parents[name]
            doc['nodes'][node_indices[parent]].setdefault('children', []).append(k)
            node['translation'] = (pivots[name] - pivots[parent]).tolist()
        doc['nodes'].append(node)
        node_indices[name] = k
        print(f'{name:10s} {len(faces):5d} tris  pivot', (pivots[name] - pivots['Hull']).round(6))

    doc['buffers'] = [{'byteLength': len(data)}]
    header = json.dumps(doc, separators=(',', ':'), ensure_ascii=True, allow_nan=False).encode()
    header += b' ' * (-len(header) % 4)
    data.extend(b'\0' * (-len(data) % 4))
    with TARGET.open('wb') as f:
        f.write(struct.pack('<4sIIII', b'glTF', 2, 28 + len(header) + len(data), len(header), 0x4e4f534a))
        f.write(header)
        f.write(struct.pack('<I4s', len(data), b'BIN\0'))
        f.write(data)
    print(TARGET, TARGET.stat().st_size, hashlib.sha256(TARGET.read_bytes()).hexdigest())


if __name__ == '__main__':
    export()
