"""Bake/review the Fieldglass rigid-piece atlas, relative to this file, not cwd.

python -B tools/meshy/import_atlas.py inspect [Shape ...]  # raw axes/contact sheets
python -B tools/meshy/import_atlas.py bake                 # text-derived baseline only
python -B tools/meshy/import_atlas.py baseline             # FGA1 in build/comparisons; leaves release intact
python -B tools/meshy/import_atlas.py review               # source vs disk package
Needs Python with NumPy/Pillow and Node.js; no package install or network at bake.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import struct
import subprocess

import numpy as np
from PIL import Image, ImageDraw

from import_glb import Glb, material_sheet
from import_credits import atlas_credits
from import_cut import extract

TOOL = Path(__file__).resolve().parent
ROOT = TOOL.parents[1]
SOURCE = ROOT/'references/meshy/source'
OUT = ROOT/'assets/models'
REVIEW = ROOT/'captures/mesh-import'
PIECES = [f'{kind}{f}' for kind in ('Hull','Jet','Heli') for f in 'ABCD'] + ['Carrier','Cab','Body','Head','Boot','Glider','Crank']
EDGE = 512
HEADER = struct.Struct('<4sIII')  # magic, rows, tile edge, first texel offset
ENTRY = struct.Struct('<12sII')  # Shape name, vertex count, index count
FORMAT = np.dtype([('p','<i2',3),('n','<i2',3),('uv','<u2',2)])
BUDGET = {'Hull':4500,'Jet':5000,'Heli':4100,'Carrier':4300,'Cab':2700,'Body':1500,'Head':1200,'Boot':580,'Glider':2500,'Crank':2300}
# Typical visible Part proportions. The actual fitted half extents stay in the
# unit poses, including variant differences, mud, shadow and animated attachments.
DISPLAY = {'Hull':[1.1,.336,1.9],'Carrier':[1.1,.336,2.1],'Jet':[.38,.303,2.5],'Heli':[.35,.4,1.31],
           'Cab':[.746,.291,.59],'Body':[.184,.235,.122],'Head':[.092,.117,.1],'Boot':[.069,.059,.131],
           'Glider':[1,.14,.56],'Crank':[1,.16,.58]}
VIEWS = ['+Z / front','+X / side','−Z / rear','+Y / top','Three-quarter']


def category(name):
    return name[:-1] if name.startswith(('Hull','Jet','Heli')) else name


def normalized(rows):
    return rows / np.maximum(1e-20,np.linalg.norm(rows,axis=1,keepdims=True))


def read_source(name):
    glb = Glb(SOURCE/(name+'.glb')); surfaces = list(glb.surfaces())
    if not surfaces: raise ValueError(f'{name}: default scene contains no mesh')
    sheet = material_sheet(glb, surfaces, EDGE)
    idx = []; n = 0
    for s in surfaces:
        idx.append(s.faces+n); n += len(s.position)
    p=np.concatenate([s.position for s in surfaces]); normal=np.concatenate([s.normal for s in surfaces])
    uv=np.concatenate([s.uv for s in surfaces]); f=np.concatenate(idx)
    used,f=np.unique(f.ravel(),return_inverse=True)
    p=p[used]; normal=normal[used]; uv=uv[used]
    if not np.isfinite(p).all() or not np.isfinite(normal).all() or not np.isfinite(uv).all() or not (p.max(0)>p.min(0)).all():
        raise ValueError(f'{name}: non-finite attributes or flat scene bounds')
    return p,normalized(normal),uv,f.reshape(-1,3),sheet


def alignment(name,p,n,fit):
    # From inspected front and up directions in GLB scene coordinates. Written
    # as vectors so arbitrary source yaw/roll (not just 90-degree turns) works.
    def unit(v):
        v=np.asarray(v,dtype=float); return v/np.linalg.norm(v)
    ahead=unit(fit['forward']); up=unit(fit['up']); right=unit(np.cross(up,ahead)); up=unit(np.cross(ahead,right))
    basis=np.column_stack((right,up,ahead))
    if not np.isfinite(basis).all(): raise ValueError(f'{name}: invalid orientation')
    p=p@basis; n=n@basis
    lo=p.min(0); hi=p.max(0); extent=(hi-lo)*.5
    if (extent<=1e-10).any(): raise ValueError(f'{name}: flat bounds')
    return (p-(lo+hi)*.5)/extent, normalized(n*extent)


def pipe(mode,p,n,uv,f,target,texture=None):
    data=b''.join((struct.pack('<IIII',len(p),len(f),texture.shape[0] if texture is not None else EDGE,target),p.astype('<f4').tobytes(),n.astype('<f4').tobytes(),
                   uv.astype('<f4').tobytes(),f.astype('<u4').tobytes(),texture.tobytes() if texture is not None else b''))
    return subprocess.run(['node',str(TOOL/'import_geometry.mjs'),mode],input=data,stdout=subprocess.PIPE,check=True).stdout


def pack_mesh(name,p,n,uv,f,budget=None):
    if budget is None:budget=BUDGET[category(name)]
    if len(f)>budget:
        f=np.frombuffer(pipe('simplify',p,n,uv,f,budget),dtype='<u4').reshape(-1,3)
    if len(f)>budget*1.25: raise ValueError(f'{name}: simplifier could not satisfy detail budget ({len(f)} triangles)')
    # Quantize before winding/degen checks; run validations in the same float
    # domain as the renderer, not against ideal full-precision source positions.
    vertex=np.empty(len(p),FORMAT); vertex['p']=np.rint(p*32767); vertex['n']=np.rint(n*32767); vertex['uv']=np.rint(uv*65535)
    xyz=vertex['p'].astype(np.float32)*(np.float32(1)/32767); n=vertex['n'].astype(np.float32)*(np.float32(1)/32767)
    g=np.cross(xyz[f[:,1]]-xyz[f[:,0]],xyz[f[:,2]]-xyz[f[:,0]])
    signed=np.sum(g*(n[f[:,0]]+n[f[:,1]]+n[f[:,2]]),axis=1)
    valid=(np.abs(signed)>1e-12)&(np.sum(g*g,axis=1)>1e-18)
    f=f[valid].copy(); back=signed[valid]<0; f[back]=f[back][:,[0,2,1]]
    used,idx=np.unique(f.reshape(-1),return_inverse=True); compact=vertex[used]
    if not len(idx) or len(used)>65535 or np.any(np.linalg.norm(compact['n'].astype(float)/32767,axis=1)<.99):
        raise ValueError(f'{name}: missing surface, zero normals or vertex budget exceeded')
    return compact,idx.astype('<u2')


def draw(label,p,n,uv,f,sheet,dim=180,*,samples=1):
    side=dim*samples
    result=pipe('render',p,n,uv,f,side,sheet);card=Image.new('RGB',(5*dim,dim+40),(38,42,43));title=ImageDraw.Draw(card)
    title.text((5,3),label,fill=(233,231,217))
    for i,heading in enumerate(VIEWS):
        lo=i*side*side*3;view=Image.frombytes('RGB',(side,side),result[lo:lo+side*side*3])
        if samples!=1:view=view.resize((dim,dim),Image.Resampling.LANCZOS)
        card.paste(view,(i*dim,19))
        title.text((i*dim+4,dim+20),heading,fill=(207,216,208))
    return card


def rows(cards):
    out=Image.new('RGB',(cards[0].width,sum(c.height for c in cards))); y=0
    for card in cards: out.paste(card,(0,y)); y+=card.height
    return out


def digest(data): return hashlib.sha256(data).hexdigest()


def fit_recipe(): return json.loads((TOOL/'import_fit.json').read_text('utf-8'))


def bake(out=OUT):
    fits=fit_recipe(); geometry=io.BytesIO(); sheets=[]; details=[]; provenance=[]
    for name in PIECES:
        p,n,uv,source_f,(sheet,detail)=read_source(name);p,n=alignment(name,p,n,fits[name])
        p,n,uv,f=extract(p,n,uv,source_f,fits[name])
        v,i=pack_mesh(name,p,n,uv,f);geometry.write(ENTRY.pack(name.encode(),len(v),len(i)));geometry.write(v.tobytes());geometry.write(i.tobytes());sheets.append(sheet);details.append(detail)
        file=SOURCE/(name+'.glb'); provenance.append({'shape':name,'source':file.relative_to(ROOT).as_posix(),'source_sha256':digest(file.read_bytes()),
            'receipt':f'references/meshy/receipts/{name}.json','material_layer':len(sheets)-1,'source_triangles':len(source_f),
            'atlas_triangles':len(i)//3,'atlas_vertices':len(v),'fit':fits[name],'rgba_sha256':digest(sheet),'detail_sha256':digest(detail)})
        print(f'{name}: {len(source_f):,} -> {len(i)//3:,} triangles; {len(v):,} chart vertices',flush=True)
    out.mkdir(parents=True,exist_ok=True);asset=out/'atlas.fga';tmp=asset.with_suffix('.part')
    with tmp.open('wb') as dest:
        dest.write(HEADER.pack(b'FGA1',len(PIECES),EDGE,HEADER.size+geometry.tell()));dest.write(geometry.getbuffer())
        for sheet in sheets:dest.write(memoryview(sheet))
        for detail in details:dest.write(memoryview(detail))
    tmp.replace(asset)
    manifest={'generator':'tools/meshy/import_atlas.py','meshoptimizer':'1.3.0 (MIT), authoring only',
              'layout':'CCW; +Z forward, +Y up; normalized Part half-extents. RGBA8 sRGB albedo + roughness; paired UNORM tangent normal XY + metalness + occlusion.',
              'atlas_sha256':digest(asset.read_bytes()),'pieces':provenance}
    (out/'atlas.sources.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    (out/'atlas.CREDITS.txt').write_text(atlas_credits(),encoding='utf-8')


def decoded():
    raw=(OUT/'atlas.fga').read_bytes(); magic,count,edge,tex=HEADER.unpack_from(raw); at=HEADER.size
    fga2=magic==b'FGA2';layers=count
    if fga2:
        layers,mounts=struct.unpack_from('<II',raw,at);at+=48+60*mounts
    if magic not in (b'FGA1',b'FGA2') or edge!=EDGE or len(raw)!=tex+layers*edge*edge*8:raise ValueError('invalid baked atlas')
    for k in range(count):
        name,nv,ni=ENTRY.unpack_from(raw,at); at+=ENTRY.size; name=name.rstrip(b'\0').decode()
        layer=k if not fga2 else struct.unpack_from('<I',raw,at)[0]-1
        if fga2:at+=4
        v=np.frombuffer(raw,FORMAT,nv,at);at+=nv*FORMAT.itemsize;f=np.frombuffer(raw,'<u2',ni,at).reshape(-1,3);at+=ni*2
        if name not in PIECES:continue
        sheet=np.frombuffer(raw,'u1',edge*edge*4,tex+layer*edge*edge*4).reshape(edge,edge,4)
        detail=np.frombuffer(raw,'u1',edge*edge*4,tex+(layer+layers)*edge*edge*4).reshape(edge,edge,4)
        yield name,v['p']/32767,v['n']/32767,v['uv']/65535,f,sheet,detail
    if at!=tex: raise ValueError('incorrect baked geometry offset')


def review(names,raw):
    REVIEW.mkdir(parents=True,exist_ok=True); count=0;cards=[]
    if raw:
        for name in names or PIECES:
            p,n,uv,f,(sheet,_)=read_source(name); card=draw(f'{name} | source axes | {len(f):,} triangles',p,n,uv,f,sheet)
            card.save(REVIEW/(name+'-axes.png')); count+=1
    else:
        fits=fit_recipe()
        for name,p,n,uv,f,sheet,detail in decoded():
            if names and name not in names: continue
            sp,sn,suv,sf,(ssheet,sdetail)=read_source(name);sp,sn=alignment(name,sp,sn,fits[name])
            sp,sn,suv,sf=extract(sp,sn,suv,sf,fits[name])
            if not np.array_equal(sheet,ssheet) or not np.array_equal(detail,sdetail):raise ValueError(f'{name}: disk surface maps differ from GLB rebake')
            scale=np.asarray(DISPLAY[category(name)])
            src=draw(f'{name} | fitted GLB | {len(sf):,} triangles',sp*scale,normalized(sn/scale),suv,sf,ssheet)
            pkg=draw(f'{name} | decoded runtime atlas | {len(f):,} triangles',p*scale,normalized(n/scale),uv,f,sheet)
            thumb=Image.new('RGB',(290,164),(38,42,43));ImageDraw.Draw(thumb).text((5,3),name,fill='white')
            for j,view in enumerate([1,4]):
                snap=pkg.crop((view*180,19,(view+1)*180,199)).resize((145,145),Image.Resampling.LANCZOS)
                thumb.paste(snap,(145*j,19))
            cards.append(thumb)
            rows([src,pkg]).save(REVIEW/(name+'-comparison.png')); count+=1
    if cards and not names:
        gallery=Image.new('RGB',(4*290,((len(cards)+3)//4)*164),(38,42,43))
        for k,card in enumerate(cards):gallery.paste(card,(k%4*290,k//4*164))
        gallery.save(REVIEW/'atlas-contact.png')
    print(f'{count} contact sheets: {REVIEW}')


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('mode',choices=['inspect','bake','baseline','review']);ap.add_argument('shapes',nargs='*'); args=ap.parse_args()
    if any(n not in PIECES for n in args.shapes): ap.error('unrecognized Shape name')
    if args.mode=='baseline':
        if args.shapes:ap.error('baseline requires the complete set')
        bake(ROOT/'build/comparisons/realism-art/text');raise SystemExit(0)
    if args.mode=='bake':
        if args.shapes: ap.error('bake always emits the complete package atomically')
        asset=OUT/'atlas.fga'
        if asset.exists():
            with asset.open('rb') as fp:
                if fp.read(4)==b'FGA2':ap.error('selected studio release exists; use import_variant.py with its recipe and --publish')
        bake()
    else:review(args.shapes,args.mode=='inspect')
