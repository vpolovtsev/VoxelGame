"""Offline contact sheets of the *shipped* triangle/index/UV stream, not GLB thumbnails.

Camera uses Fieldglass' orthographic player projection, yaw .66, elevation .88,
720px viewport height, spans 6 and 36 (near and deployment). Light is a simple
directional study, NOT a D3D screenshot. Run after cook.py; final in-game check
remains the native FieldglassCheck art/motion journey.
"""
import argparse
import math
import struct

import numpy as np
from PIL import Image,ImageDraw
from common import ROOT,OUT,DOMAINS,KINDS,FACTIONS
from formats import HEADER,RIG,MOUNT,ENTRY,EDGE
from import_atlas import FORMAT,pipe,normalized


def decode(data):
    magic,edge,nl,npiece,nv,ni,nrig,nmount,end=HEADER.unpack_from(data)
    if magic!=b'FGR2' or edge!=EDGE:raise ValueError('not a cooked roster')
    at=HEADER.size
    def unpack(fmt):
        nonlocal at
        row=fmt.unpack_from(data,at);at+=fmt.size;return row
    slots=np.array(unpack(struct.Struct('<'+'H'*len(KINDS)*len(FACTIONS)))).reshape(-1,len(FACTIONS))
    rigs=[];pieces=[]
    for _ in range(nrig):
        count,*_=unpack(RIG);rigs.append([unpack(MOUNT) for _ in range(count)])
    for _ in range(npiece):
        name,n,j=unpack(ENTRY);layer,=unpack(struct.Struct('<I'))
        if n:
            v=np.frombuffer(data,FORMAT,n,at);at+=FORMAT.itemsize*n
            i=np.frombuffer(data,'<u2',j,at).reshape(-1,3);at+=2*j
        else:v,i,_=pieces[j]
        pieces.append((v,i,layer-1))
    if at!=end:raise ValueError('incorrect geometry boundary')
    paint=np.frombuffer(data,np.uint8,nl*EDGE*EDGE*4,end).reshape(nl,EDGE,EDGE,4)
    return slots,rigs,pieces,paint


def scene(rig,pieces):
    p=[];n=[];uv=[];f=[];total=0;page=None
    for m in rig:
        piece,joint,side,parent,reserved,*values=m
        c=np.asarray(values[:3]);half=np.asarray(values[3:6])*.5
        if values[12]:continue # only the neutral tread frame
        v,i,layer=pieces[piece]
        if page is not None and page!=layer:raise ValueError('review expects a shared model paint chart')
        page=layer;p.append(c+half*v['p'].astype(float)/32767);n.append(normalized(v['n'].astype(float)/half));uv.append(v['uv'].astype(float)/65535)
        f.append(i.astype(np.uint32)+total);total+=len(v)
    yaw,elev=.66,.88;back=np.array([math.sin(yaw)*math.cos(elev),math.sin(elev),math.cos(yaw)*math.cos(elev)])
    right=np.array([math.cos(yaw),0,-math.sin(yaw)]);basis=np.stack((right,np.cross(back,right),back)).T
    xyz=np.concatenate(p)@basis;xyz-=(xyz.max(0)+xyz.min(0))*.5
    return xyz,np.concatenate(n)@basis,np.concatenate(uv),np.concatenate(f),page


def view(scene,paint,span):
    xyz,n,uv,f,page=scene;zoom=720/span;extent=np.ptp(xyz[:,:2],axis=0).max();side=max(24,math.ceil((extent*zoom+6)/.89))
    # The existing inspection rasterizer normally auto-fits each assembly. Set
    # its measuring box to exactly the requested player pixels/world-unit so
    # recon aircraft do not silently appear the same size as the full-size jet.
    r=.89*side/(2*zoom);p=np.vstack((xyz,[-r,-r,0],[r,r,0]));normals=np.vstack((n,[[0,1,0]]*2));uvs=np.vstack((uv,[[0,0]]*2))
    raw=pipe('render',p,normals,uvs,f,side,paint[page]);return Image.frombytes('RGB',(side,side),raw[:3*side*side])


def main(kinds,domain,near_span):
    if domain:
        from cook import cook
        data=cook(domain,False,preview=True)
    else:data=(OUT/'roster.fga').read_bytes()
    slots,rigs,pieces,paint=decode(data);out=ROOT/'captures/roster/cooked'
    if near_span!=6:out/=f'span-{near_span:g}'
    out.mkdir(exist_ok=True,parents=True);cache={}
    for kind in kinds:
        cells=[]
        for faction,r in zip(FACTIONS,slots[KINDS.index(kind)]):
            if r==65535:continue # M1 is separately audited against the licensed selected source
            if r not in cache:
                model=scene(rigs[r],pieces);cache[r]=[view(model,paint,s) for s in (near_span,36)]
            cells.append((faction,*cache[r]))
        if not cells:continue
        width=max(a.width+max(88,b.width)+12 for _,a,b in cells);height=max(a.height for _,a,b in cells)+32
        sheet=Image.new('RGB',(width*2,height*math.ceil(len(cells)/2)+28),(47,47,47));d=ImageDraw.Draw(sheet)
        d.text((8,8),f'{kind} | COOKED EXTERIORS | 720p, span {near_span:g} (left) / 36 (right) | offline light',(235,235,230))
        for j,(faction,near,far) in enumerate(cells):
            x,y=j%2*width,28+j//2*height;sheet.paste(near,(x,y));sheet.paste(far,(x+near.width+4,y+(near.height-far.height)//2))
            d.text((x+8,y+height-24),f'{faction} / {kind}',(235,235,230))
        path=out/(kind.lower()+'.png');sheet.save(path);print(path)


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('kinds',nargs='*')
    ap.add_argument('--domain',nargs='+',choices=DOMAINS,help='review selected interchange inputs in memory before shipping')
    ap.add_argument('--near-span',type=float,default=6,help='player camera span for the inspection column, minimum 2.7')
    args=ap.parse_args()
    if not 2.7<=args.near_span<=36:ap.error('--near-span must be between 2.7 and 36')
    main(args.kinds or KINDS,args.domain,args.near_span)
