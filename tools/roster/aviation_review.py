"""Source-art review of the cooked neutral GLBs; no player, GPU or downloaded previews.
Pixel scale for the final two columns is the game's orthographic viewport height / camera span.
"""
from copy import copy
import argparse
import json
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.spatial.transform import Rotation
from aviation_geometry import ROOT, DOMAIN
from ground_review import Glb, materials, render, surfaces


def framed(pieces,mats,view,size,scale=None):
    # Twice the requested sampling density makes single-pixel blades legible without thickening them.
    return render(pieces,mats,view,(size[0]*2,size[1]*2),scale*2 if scale else None).resize(size,Image.Resampling.LANCZOS)


def pose(surface,part,phase,bank,control=17.,tail_ratio=2.7):
    s=copy(surface);x=part.get('joint');a={'rotor':phase,'tailrotor':phase*tail_ratio,'control':control*part.get('side',1)}.get(x,0.)
    p=np.array(part.get('pivot',[0.,0.,0.]));axis=np.array(part.get('axis',[1.,0.,0.]));r=Rotation.from_rotvec(axis*math.radians(a)).as_matrix();b=Rotation.from_rotvec([0.,0.,math.radians(bank)]).as_matrix()
    s.position=((s.position-p)@r.T+p)@b.T;s.normal=s.normal@r.T@b.T;return s


def plate():
    rigs=json.loads((DOMAIN/'rigs.json').read_text('utf8'));size=(1274,1144);im=Image.new('RGB',size,(28,33,35));d=ImageDraw.Draw(im)
    f=ImageFont.load_default(size=14);small=ImageFont.load_default(size=12);heading=ImageFont.load_default(size=19);white=(235,237,232);dim=(160,179,178);ink=(192,157,101)
    d.text((15,10),'FIELDGLASS  /  AVIATION',font=heading,fill=white);d.text((268,13),'LOCAL RIG INSPECTION    ·    SOURCE ART, NOT AN IN-GAME CAPTURE',font=f,fill=dim)
    labels=[(15,'ROSTER / DEPICTION'),(204,'FRONT QUARTER'),(438,'FIXED AIRFRAME ONLY'),(668,'CONTROL / ROTOR PHASE'),(935,'NEAR / 720p'),(1160,'MAP / 720p')]
    for x,v in labels:d.text((x,44),v,font=small,fill=dim)
    yaw=.68;el=.87;cam=(math.sin(yaw)*math.cos(el),math.sin(el),math.cos(yaw)*math.cos(el));names=['F-16','Chengdu J-10','Su-27','F-4 FGR.2','AH-64','EC665 · Z-10 proxy','Mi-24','AH-1 family']; h=132
    for i,row in enumerate(rigs):
        glb=Glb(ROOT/row['asset']);lookup={p['node']:p for p in row['parts']};m=materials(glb);pieces=[(s,lookup[glb.doc['nodes'][s.node]['name']]) for _,s in surfaces(glb)];ss=[s for s,p in pieces];fixed=[s for s,p in pieces if p['joint']=='body'];st=[pose(s,p,39.,-14. if row['kind']=='Plane' else 0.) for s,p in pieces];y=65+i*h
        im.paste((39,45,47),(9,y,1265,y+128));d.text((15,y+36),row['factions'][0].upper()+'   /   '+row['kind'].upper(),font=small,fill=dim);d.text((15,y+59),names[i],font=f,fill=white)
        d.text((15,y+83),'CLASS SUBSTITUTE' if i==5 else 'FAMILY DONOR',font=small,fill=ink if i==5 else dim)
        for x,parts,view,sz,scale in [(185,ss,(-1,.50,1.10),(222,119),None),(419,fixed,(1,.77,-1),(216,119),None),(645,st,(1,1.6,-.75),(219,119),None),(876,ss,cam,(238,123),720/13.7),(1120,ss,cam,(140,119),720/39.)]:
            im.paste(framed(parts,m,view,sz,scale),(x,y+(128-sz[1])//2))
    d.text((15,1126),'Column 2 omits every moving surface. Phase: 39° main rotor, 105° tail rotor or 17° paired controls with 14° bank. Near / map scale: 13.7 / 39 units high; default yaw and elevation.',font=small,fill=dim)
    im.save(DOMAIN/'source-review.jpg',quality=94,subsampling=0)


def motion():
    """Loop actual rig geometry at a nearby 720p camera footprint, fixed crop."""
    rigs=json.loads((DOMAIN/'rigs.json').read_text('utf8'));labels=['F-16','Chengdu J-10','Su-27','F-4 FGR.2','AH-64','EC665 / Z-10 proxy','Mi-24','AH-1 family']
    n=24;w,h=175,156;frames=[Image.new('RGB',(4*w,2*h+32),(40,46,49)) for _ in range(n)]
    font=ImageFont.load_default(size=13);eye=np.array([-.61,.94,.81]);eye/=np.linalg.norm(eye);right=np.cross([0,1,0],eye);right/=np.linalg.norm(right);up=np.cross(eye,right);basis=np.stack([right,-up],1);scale=720/14.
    def center(ss):
        a=np.vstack([s.position for s in ss])@basis;return (a.max(0)+a.min(0))*.5
    for i,row in enumerate(rigs):
        g=Glb(ROOT/row['asset']);lookup={p['node']:p for p in row['parts']};ms=materials(g)
        pieces=[(s,lookup[g.doc['nodes'][s.node]['name']]) for _,s in surfaces(g)];rest=center([s for s,_ in pieces])
        for k,frame in enumerate(frames):
            angle=2*math.pi*k/n;turn=math.sin(angle);bank=-27.5*turn if row['kind']=='Plane' else 0.
            ss=[pose(s,p,360*k/n,bank,10.3*turn,2.) for s,p in pieces]
            dx,dy=np.rint((center(ss)-rest)*scale).astype(int)
            x=i%4*w;y=32+i//4*h;frame.paste(framed(ss,ms,eye,(w,h-22),scale),(x+dx,y+dy));d=ImageDraw.Draw(frame);d.text((x+9,y+h-21),labels[i],font=font,fill=(221,226,222))
    for frame in frames:ImageDraw.Draw(frame).text((9,9),'AVIATION    /    HINGE STUDY     ·     NEAR CAMERA SCALE     ·     SLOWED ART INSPECTION',font=font,fill=(188,205,202))
    frames[0].save(DOMAIN/'source-motion.webp',save_all=True,append_images=frames[1:],duration=58,loop=0,quality=88,method=4)


def camera():
    """Close sheets from the final, in-memory aviation-only art stream: the
    actual quantized joints and charts, including the workshop substitution.
    """
    from common import FACTIONS, KINDS
    from cook import cook
    from drones_inspect import _unpack, snapshot
    from formats_review import decode

    slots, rigs, pieces, paint = decode(cook(('aviation',), False, preview=True))
    heading = ImageFont.load_default(size=22)
    label = ImageFont.load_default(size=17)
    for kind, centers in (
        ('Plane', [(0, .410, .43), (0, .319, .674), (0, .277, .665), (0, .313, .64)]),
        ('Heli', [(0, .332, .767), (0, .316, .515), (-.046, .253, .928), (0, .296, .72)]),
    ):
        widths = (772, 468, 522, 236)
        height = 550
        sheet = Image.new('RGB', (sum(widths), 110+4*height), (29, 36, 39))
        pen = ImageDraw.Draw(sheet)
        pen.text((16, 11), 'FIELDGLASS   /   '+kind.upper()+'   /   FITTED EXTERIORS',
                 font=heading, fill='#edf2ed')
        pen.text((16, 45), 'Quantized art and paint    /    local orthographic study, not an in-game capture',
                 font=label, fill='#a2b8bf')
        for x, caption in zip(np.cumsum((0, *widths)), ('Front quarter', 'Cabin detail / fixed body',
                              'Reverse / second pose', '1080p / span 14')):
            pen.text((int(x)+16, 79), caption, font=label, fill='#c8d9dd')
        for i, (faction, rig, center) in enumerate(zip(FACTIONS, slots[KINDS.index(kind)], centers)):
            parts, layer = _unpack(rigs[rig], pieces)
            fixed = [part for part in parts if part[0][0] == 'body']
            views = ((parts, .68, .76, .61, 4.95, None),
                     (fixed, -1.04, .39, 0., 2.46, center),
                     (parts, 2.33, .57, 1.43, 6.9, None),
                     (parts, .68, .87, 0., 14., None))
            x, y = 0, i*height+110
            for width, (assembly, yaw, elevation, phase, span, focus) in zip(widths, views):
                im = snapshot(assembly, paint[layer], yaw, elevation, phase, span,
                              (width-2, height-34), focus=focus)
                sheet.paste(im, (x, y))
                x += width
            pen.text((16, y+height-29), f'{faction.upper()}    /    {kind}    /    '
                     f'{sum(len(p[-1]) for p in parts):,} triangles', font=label, fill='#ccd9d6')
        sheet.save(DOMAIN/f'camera-{kind.lower()}.jpg', quality=95, subsampling=0)


if __name__=='__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--camera', action='store_true', help='draw the final fitted editions rather than the intermediate GLBs')
    if args.parse_args().camera:
        camera()
    else:
        plate()
        motion()
