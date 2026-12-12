"""Inspect every faction's drone editions from the quantized production cook.

python -B tools/roster/drones_inspect.py  (from repo root)
Uses a drones-only, in-memory preview; no player assets are published. No native
capture or simulation is claimed. Last two columns preserve Fieldglass 1080p
pixel scale exactly; the first two are independent closeups of the same rigs.
"""
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from common import SOURCE, FACTIONS, JOINTS, KINDS, load
from cook import cook
from formats_review import decode
from import_atlas import normalized, pipe

SHELF = SOURCE / 'drones'


def _unpack(rig, pieces):
    # Keep each mount in world-rest coordinates until the inspection pose is
    # applied. The packed box scales positions and normals in opposite ways.
    parts = []
    layer = None
    for piece, joint, side, _, _, *values in rig:
        center, size, pivot, axis = np.asarray(values[:12]).reshape(4, 3)
        vertices, faces, page = pieces[piece]
        if layer is not None and layer != page:
            raise ValueError('aircraft mounts must share a paint page')
        layer = page
        p = center + vertices['p']*(size*(.5/32767))
        n = normalized(vertices['n']/size)
        parts.append(((JOINTS[joint], side, pivot, axis), p, n, vertices['uv']/65535., faces))
    return parts, layer


def turn(axis,a):
    x,y,z=axis;v=np.array([[0.,-z,y],[z,0.,-x],[-y,x,0.]])
    return np.eye(3)+np.sin(a)*v+(1-np.cos(a))*(v@v)


def snapshot(parts,page,yaw,elev,phase,span,sz,*,focus=None):
    back=np.array([np.sin(yaw)*np.cos(elev),np.sin(elev),np.cos(yaw)*np.cos(elev)]);right=np.array([np.cos(yaw),0.,-np.sin(yaw)]);basis=np.column_stack([right,np.cross(back,right),back]);P=[];N=[];UV=[];F=[];base=0
    for (joint, side, pivot, axis), p, n, uv, f in parts:
        a = phase if joint in ('rotor', 'prop') else (.18*side*phase if joint=='control' else 0)
        if joint == 'tailrotor':
            a = 2.7*phase
        if a:
            r=turn(axis,a);p=(p-pivot)@r.T+pivot;n=n@r.T
        P.append(p@basis);N.append(n@basis);UV.append(uv);F.append(f+base);base+=len(p)
    p=np.concatenate(P);extent=np.ptp(p[:,:2],axis=0);desired=1080./span;side=max(48,int(np.ceil(extent.max()*desired/.89*2)));pixels=pipe('render',p,np.concatenate(N),np.concatenate(UV),np.concatenate(F),side,page)
    im=Image.frombytes('RGB',(side,side),pixels[:3*side**2]);scale=side*.89/extent.max();dim=max(1,round(side*desired/scale));im=im.resize((dim,dim),Image.Resampling.LANCZOS)
    # Fix the camera on the neutral bounds; moving blades must not jiggle it.
    if focus is None:
        rest=np.concatenate([surf[1] for surf in parts])
        focus=(rest.max(0)+rest.min(0))*.5
    focus=np.asarray(focus)@basis
    mid=(p[:,:2].max(0)+p[:,:2].min(0))*.5-focus[:2];out=Image.new('RGB',sz,(47,47,47));cx=sz[0]*.5+mid[0]*desired;cy=sz[1]*.5-mid[1]*desired
    out.paste(im,(round(cx-dim*.5),round(cy-dim*.5)));return out


def main():
    slots, rigs, pieces, paint = decode(cook(('drones',), False, preview=True))
    rows = [(kind, faction, rig) for kind in ('Recon', 'Loiter', 'FPV')
            for faction, rig in zip(FACTIONS, slots[KINDS.index(kind)])]
    bound = {rig for _, _, rig in rows}
    if 65535 in bound or len(bound) != len(rows):
        raise ValueError('expected a separate cooked drone rig for every role and faction')
    # The interchange manifest supplies captions only, never geometry or paint.
    names = {(row['kind'], faction): Path(row['asset']).stem
             for row in load(SHELF/'rigs.json') for faction in row['factions']}
    widths=[188,375,375,247,145,126];h=278;x0=np.cumsum([0]+widths);out=Image.new('RGB',(sum(widths),h*len(rows)+100),(29,36,39));d=ImageDraw.Draw(out);font=ImageFont.load_default(size=15);small=ImageFont.load_default(size=13)
    def text(x,y,s,color='#eff2f1',f=font):d.text((int(x),int(y)),s,fill=color,font=f)
    text(14,12,f'FIELDGLASS   /   LICENSED DRONE EXTERIORS   /   {len(rows)} EDITIONS');text(14,37,'Cooked mesh inspection   /   local orthographic render, not a game capture', '#a2b8bf')
    for i,s in enumerate(['Role / assignment','Rest / close','Second pose / close','Stopped / underside','1080p / span 12','1080p / span 39']):text(x0[i]+10,72,s,'#c8d9dd',small)
    for r, (kind, faction, rig) in enumerate(rows):
        y = 99+r*h
        parts, layer = _unpack(rigs[rig], pieces)
        page = paint[layer]
        nf = sum(len(faces) for _, _, _, _, faces in parts)
        text(12,y+20,kind.upper());text(12,y+44,names[kind,faction],'#b8d8df',small)
        text(12,y+72,faction)
        text(12,y+125,f'{nf:,} cooked triangles','#9aafb2',small)
        close=3.2 if kind=='FPV' else 4.0
        for col,span in enumerate([close,close,close*1.34,12,39],1):
            yaw,elev=.68,.87
            if col==2:yaw,elev=2.48,.44  # see the rotating parts and raised skins from the rear
            if col==2 and len(parts)==1:yaw,elev=-.45,.36  # rigid glider, reverse quarter not a fictitious animation
            if col==3:yaw,elev=-.45,-.64
            out.paste(snapshot(parts,page,yaw,elev,1.27 if col==2 else 0.,span,(widths[col]-1,h-1)),(int(x0[col]),y))
    out.save(SHELF/'camera-inspection.png',optimize=True)


if __name__=='__main__':main()
