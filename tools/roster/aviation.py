"""Rebuild the eight aircraft interchange GLBs and manifests, without network access.

python -B tools/roster/aviation.py [--gltfpack PATH] [--only falcon ...]
Requires gltfpack 1.3 for the two dense source sculpts; no compression extension
or optimizer is required by the game. The China Plane has its own editable
cut in finish-charts; aviation_chengdu.py can recreate it from the archive.
"""
from collections import defaultdict
from copy import copy
from hashlib import sha256
from pathlib import Path
import argparse
import json
import shutil
import subprocess
import tempfile

import numpy as np
from PIL import Image
from aviation_geometry import DOMAIN, ROOT, GLB, Model
from aviation_skin import TARGETS as PAINTED, bake as finish_airframe

PIN = 'https://huggingface.co/datasets/allenai/objaverse/resolve/d77892b9b88fbd7967754d6f022fe8fe2bec15a9/'
# faction, longitudinal direction in the artist's active scene, game-space length, record shard, source SHA-256.
OBJAVERSE = {
 'falcon': ('NATO','+X',2.65,'033','befc09d643bb534b2741f9b455e8216969bb07cbc9ca88796021d732f11dc711'),
 'flanker': ('Russia','+Z',2.96,'101','45b69cd0c5e6f6c9fab4e20f4e84327b35cce8b395dfac25ed204e9d5a034fc5'),
 'phantom': ('Iran','+X',2.82,'044','a9465b69f7a83151e052cd17619b92ddf79471909985c22447e28dbf0af6f719'),
 'apache': ('NATO','+Z',2.8,'124','45279ea9c9191c6cfaa949bd2546ebe0a8fcc817af09e69f01f7649419628363'),
 'tiger': ('China','+Z',2.69,'110','f8c3e5d8bd02520e8274b6788db89a89da333976cff1431993cda233d8a397b9'),
 'hind': ('Russia','+Z',2.98,'069','041289805cad6ac427a42db8c0029ef08814980c43ade2afa43c2e788309bba4'),
 'cobra': ('Iran','-X',2.75,'129','a6c5d27a0f1635a9689589413a9b6dc7ac13de0667c3c0886c9198b714e79513'),
}
DEPICTION = {
 'falcon':'F-16 family; single-fin Falcon with the donor’s grey, amber and yellow-accented finish.',
 'chengdu':'J-10 family game exterior from mgg8’s Chengdu J-10 artwork, with a fictional pearl-grey and slate finish. Not a verified subvariant or livery.',
 'flanker':'Su-27 Flanker family; one airframe extracted from the artist’s formation, retaining its twin fins and twin nacelles.',
 'phantom':'F-4 slot: British FGR.2 Phantom II family donor, not an Iranian F-4E. Fictional earth and rust finish, raised canopy frames and a 56 stencil; downturned tailplanes retained.',
 'apache':'AH-64 Apache family, four main blades, tandem cabin and tail wheel; artist’s olive exterior.',
 'tiger':'Z-10 slot: EC665 Tiger class proxy, not a Chinese Z-10. Fictional jade and mist repaint of the artist’s pattern with raised cabin trim, smoked glass and a 38 stencil. Original four-blade rotor.',
 'hind':'Mi-24 Hind family; broad fuselage, painted glazing and five-blade main rotor. No claim of a particular Russian subvariant.',
 'cobra':'AH-1 Cobra family: four-blade rendition, not an Iranian two-blade AH-1J. Fictional sun-faded ochre finish with bronze glass over the artist’s olive scheme; original lettering and insignia retained.',
}
CHANGES = {
 'falcon':'Separated both trailing-edge flaps and both tailplanes along existing component boundaries. Retained original authored material colors.',
 'chengdu':'Kept the artist’s exterior, raised glazing frames and painted surfaces. Separated both foreplanes for the paired game animation. Omitted static display extras, interior and lettering. Rejoined paint seams, simplified the mesh and adapted the projected maps, glazing and trim for a fictional game livery.',
 'flanker':'Selected the central neutral aircraft, removed the four other formation aircraft and underwing accessories. Isolated both rear horizontal control surfaces at their roots, recolored the original camouflage in slate-blue shades and collapsed fine geometry.',
 'phantom':'Separated both original downturned tailplanes; applied a fictional olive, ochre and sand finish in place of the original RAF display colors, retaining the original UVs and surface detail.',
 'apache':'Separated the authored main-rotor and tail-rotor assemblies. Converted the diffuse/specular material to rough PBR and made the transparent canopy an opaque shaded exterior; hidden cabin interior omitted.',
 'tiger':'Separated the authored rotors; retained the fixed tail support and original hand paint. Omitted seating behind the opaque shaded canopy.',
 'hind':'Separated both original rotors. Preserved authored wheel assemblies and covers in the fixed rest model, without importing the Wheels and Rotor animation clip. Rendered the artist’s original painted finish.',
 'cobra':'Separated the modeled main blades and tail rotor from the body, kept the nonrotating mast support and landing skids fixed. Simplified the dense donor without replacing its exterior geometry or camouflage.',
}
BASE_CHANGES='Flattened source scene transforms, oriented +Z forward, set uniform game-scale proportions and ground origin; optimized and resampled embedded maps for RTS display. '
# Pivots are calibrated in the original scene coordinates (not in real-world units).
HUBS={
 'apache':{11:('MainRotor',[0,4.036,0]),13:('TailRotor',[.75,4.21,-9.061])},
 'tiger':{24:('MainRotor',[.70,226,-2.589]),6:('TailRotor',[-50.582,159.407,-783.997])},
 'hind':{7:('MainRotor',[0,3.52,2.075]),15:('TailRotor',[.495,3.31,-6.81])},
 'cobra':{17:('MainRotor',[-14.31,32.54,-.029]),15:('TailRotor',[56.408,18.966,3.21])},
}
BASIS={'+Z':np.eye(3),'+X':np.array([[0,0,-1],[0,1,0],[1,0,0]]),'-X':np.array([[0,0,1],[0,1,0],[-1,0,0]])}


def tint(rgb):
    c=np.array(rgb)/255.
    return np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4).tolist()+[1.]


def material_bank(air,model,out):
    materials=out.g['materials']; bitmaps={}
    def put_image(index,style=None):
        key=(index,style)
        if key not in bitmaps:
            im=model.image(index);im.thumbnail((512,512),Image.Resampling.LANCZOS)
            if style=='slate':
                # Reuse the original pattern, remapping ink values rather than synthesizing noise.
                l=np.asarray(im.convert('L'),float)[:,:,None]/255.
                im=Image.fromarray(np.rint([77,91,104]+l*np.array([94,96,87])).astype('uint8'))
            elif style=='olive':
                l=np.asarray(im,float);im=Image.fromarray(np.uint8(np.clip(l*[.99,1.05,.91]+[21,23,18],0,255)))
            elif style=='tail':
                l=np.asarray(im.convert('L'),float)[:,:,None]/255.;im=Image.fromarray(np.uint8([60,68,55]+l*np.array([65,60,38])))
            elif style=='blade':
                im=Image.fromarray(np.uint8(np.asarray(im,float)*.72+[43,46,45]))
            if air=='hind':
                # Three rim vertices sample slightly across the v=0 repeat edge.
                # A one-row wrap border preserves their texels in a single atlas chart.
                assert im.height==512
                im=Image.fromarray(np.pad(np.asarray(im),((1,0),(0,0),(0,0)),mode='wrap'))
            bitmaps[key]=out.image(im)
        return {'index':bitmaps[key]}

    def solid(name,rgb,rough=.73):
        idx=len(materials);materials.append({'name':name,'doubleSided':True,'pbrMetallicRoughness':{'baseColorFactor':tint(rgb),'metallicFactor':.06,'roughnessFactor':rough}});return idx

    mat_lookup={}
    def lookup(s,finish=None):
        node,i=s.node,s.mat; special=None
        if air=='phantom' and node in (17,4):special=('Canopy',(57,79,81)) if node==17 else ('Radome',(83,84,74))
        if air=='phantom' and node in (7,13):special=('IntakePanels',(119,125,93))
        if model.g['materials'][i].get('alphaMode')=='BLEND':special=('OpaqueGlazing',(58,82,89) if air=='flanker' else (63,81,81))
        if finish=='tip':special=('Muted straw tip',(185,177,145))
        elif finish=='blade' and air=='tiger':special=('Blade charcoal',(75,80,76))
        key=special or (i,finish)
        if key in mat_lookup:return mat_lookup[key]
        if special:
            result=solid(*special,rough=.38 if special[0] in ('Canopy','OpaqueGlazing') else .74)
        else:
            orig=model.g['materials'][i]; p=orig.get('pbrMetallicRoughness',{});spec=orig.get('extensions',{}).get('KHR_materials_pbrSpecularGlossiness',{});pbr={'baseColorFactor':p.get('baseColorFactor',spec.get('diffuseFactor',[1,1,1,1]))[:3]+[1.], 'roughnessFactor':p.get('roughnessFactor',.78),'metallicFactor':p.get('metallicFactor',0.)}
            m={'name':orig['name'],'doubleSided':orig.get('doubleSided',False),'pbrMetallicRoughness':pbr}; paint=p.get('baseColorTexture',spec.get('diffuseTexture'));style=None
            if air=='flanker' and i==6:style='slate'
            if air=='apache':style='olive'
            if finish=='blade':style='blade'
            if air=='phantom':
                if i==1:pbr['baseColorFactor']=tint((214,187,142))
                if i==2:style='tail'
            if paint:pbr['baseColorTexture']=put_image(paint['index'],style)
            for src,dst,keyname in ((p,pbr,'metallicRoughnessTexture'),(orig,m,'normalTexture'),(orig,m,'occlusionTexture')):
                if keyname in src:dst[keyname]=put_image(src[keyname]['index'])
            result=len(materials);materials.append(m)
        mat_lookup[key]=result;return result
    return lookup


def blade_paint(chunks,paint,geometry,pivot,axis):
    """Partition the source blade faces at one paint boundary; never overlay a disk or a second blade."""
    def radius(s):
        d=s.pos-pivot;return np.linalg.norm(d-np.outer(d@axis,axis),axis=1)
    extent=max(radius(s)[np.unique(t)].max() for s,t in geometry)
    for s,t in geometry:
        distance=radius(s)-extent*(.87 if axis[1] else .84)
        v=distance[t]; base=v.max(1)<=0.;tips=v.min(1)>0.
        if base.any():chunks[paint(s,'blade')].append((s,t[base]))
        if tips.any():chunks[paint(s,'tip')].append((s,t[tips]))
        data=np.column_stack((s.pos,s.norm,s.uv));split=[[],[]]
        for face in t[~(base|tips)]:
            polys=[[],[]]
            for j in range(3):
                a,b=face[j],face[(j+1)%3];side=int(distance[a]>0.)
                polys[side].append(data[a])
                if side!=int(distance[b]>0.):
                    edge=data[a]+(data[b]-data[a])*(distance[a]/(distance[a]-distance[b]))
                    polys[0].append(edge);polys[1].append(edge)
            for pieces,poly in zip(split,polys):
                for i in range(1,len(poly)-1):pieces.extend([poly[0],poly[i],poly[i+1]])
        for finish,pieces in zip(('blade','tip'),split):
            if not pieces:continue
            geom=copy(s);p=np.asarray(pieces);geom.pos=p[:,:3];geom.norm=p[:,3:6]/np.linalg.norm(p[:,3:6],axis=1,keepdims=True).clip(1e-12)
            geom.uv=p[:,6:8];tri=np.arange(len(p)).reshape(-1,3)
            chunks[paint(s,finish)].append((geom,tri))


def assemble(air,model):
    batches=defaultdict(list);joints={}
    def add(name,s,t=None):batches[name].append((s,s.tri if t is None else t))
    def control(s,t,pivot,side,label):
        name=label+('L' if side<0 else 'R');add(name,s,t);joints[name]=('control',pivot,side)
    for s in model.surfaces:
        node=s.node
        if air=='flanker':
            # Four more posed aircraft and their accessories surround this airframe in the source.
            if node<90:continue
            if node==102:
                # Beyond its root each stabilator is an isolated, closed outline, below the main wing.
                remaining=np.ones(len(s.tri),bool);centers=s.pos[s.tri].mean(1)
                for side in (-1,1):
                    mask=(centers[:,0]-4.555)*side>1.68
                    subset=copy(s);subset.tri=s.tri[mask];components=subset.components()
                    selected=[t for _,t in components if len(t)>200 and s.pos[np.unique(t),1].max()<4.05]
                    assert len(selected)==1
                    faces=selected[0];mask&=centers[:,1]<4.05;assert len(faces)==mask.sum()
                    control(s,faces,[4.555+side*1.68,3.804,-4.92],side,'Stabilator');remaining&=~mask
                add('Body',s,s.tri[remaining]);continue
        if air=='falcon' and node in (4,5):
            for i,t in s.components():
                if node==4 and i in (13,14):
                    side=1 if i==13 else -1;control(s,t,[-133,241,-side*205],side,'Flap')
                elif node==5 and i in (0,1):
                    side=1 if i==0 else -1;control(s,t,[-265,239,-side*94],side,'Stabilator')
                else:add('Body',s,t)
            continue
        if air=='phantom' and node in (22,24):
            side=-1 if node==22 else 1;control(s,s.tri,[-.095,.027,-side*.008],side,'Stabilator');continue
        if air=='apache' and node==9 or air=='tiger' and node in (12,20,22):continue
        if node in HUBS.get(air,{}):
            name,pivot=HUBS[air][node]
            if air=='cobra' and node==17:
                for i,t in s.components():add('Body' if i in (20,24,27) else name,s,t)
            else:add(name,s)
            joints[name]=('rotor' if name=='MainRotor' else 'tailrotor',pivot,0);continue
        add('Body',s)
    return batches,joints


def write_json(path,value):path.write_text(json.dumps(value,ensure_ascii=False,indent=2)+'\n',encoding='utf8')


def fit_objaverse(air,optimizer,output):
    faction,facing,length,shard,expected=OBJAVERSE[air]; orig=DOMAIN/'originals'/(air+'.glb');meta_path=orig.with_suffix('.json');actual=sha256(orig.read_bytes()).hexdigest()
    if actual!=expected:raise ValueError(f'{orig}: source digest differs')
    meta=json.loads(meta_path.read_bytes());model=Model(orig);extra=model.g['asset']['extras'];lic='https://creativecommons.org/licenses/by/4.0/'
    assert meta['license']['url'].removeprefix('http:').removeprefix('https:')==lic[6:] and 'CC-BY-4.0' in extra['license'] and meta['uid'] in extra['source']
    portrait,keys=assemble(air,model);rot=BASIS[facing]; used={s.node:s for group in portrait.values() for s,_ in group};
    for s in used.values():s.pos=s.pos@rot.T;s.norm=s.norm@rot.T
    allpos=[s.pos[np.unique(t)] for group in portrait.values() for s,t in group];lo=np.min([a.min(0) for a in allpos],axis=0);hi=np.max([a.max(0) for a in allpos],axis=0);anchor=(hi+lo)*.5;anchor[1]=lo[1];scale=length/(hi[2]-lo[2]);
    for s in used.values():
        s.pos=(s.pos-anchor)*scale
        if air=='hind':
            s.uv=s.uv.copy();s.uv[:,1]=(s.uv[:,1]*512+1)/513
    out=GLB(extra,[]);material=material_bank(air,model,out);parts=[]
    for name in ['Body',*sorted(n for n in portrait if n!='Body')]:
        chunks=defaultdict(list)
        if name in ('MainRotor','TailRotor'):
            pivot=(rot@keys[name][1]-anchor)*scale
            blade_paint(chunks,material,portrait[name],pivot,np.array([0,1,0] if name=='MainRotor' else [1,0,0]))
        else:
            for s,t in portrait[name]:chunks[material(s)].append((s,t))
        out.node(name,chunks);part={'node':name,'joint':'body'}
        if name in keys:
            joint,pivot,side=keys[name];part.update(joint=joint,pivot=np.round((rot@pivot-anchor)*scale,8).tolist(),axis=[0,1,0] if joint=='rotor' else [1,0,0]);
            if side:part['side']=side
        parts.append(part)
    if air in ('cobra','flanker'):
        # -kn prevents gltfpack from merging the hinges into the fuselage. No runtime decode extensions.
        with tempfile.TemporaryDirectory(dir=DOMAIN) as tmp:
            p=Path(tmp)/'airframe.glb';out.write(p)
            subprocess.run([str(optimizer),'-i',str(p),'-o',str(output),'-noq','-kn','-km','-kv','-ke','-sp','-si','0.09' if air=='cobra' else '0.135','-sa'],check=True)
    else:out.write(output)
    creator=meta['user']['displayName']; credited=extra['author'].split(' (')[0]
    if credited!=creator:creator+=f' (credited in original as {credited})'
    source={'title':extra['title'],'author':creator,'source':extra['source'],'license':'CC BY 4.0','license_url':lic,'changes':BASE_CHANGES+CHANGES[air], 'original':orig.relative_to(ROOT).as_posix(),'original_sha256':actual,'retrieval':PIN+f'glbs/000-{shard}/{meta["uid"]}.glb','creator_profile':meta['user']['profileUrl'],
            'attribution':'Original distributed via Allen Institute for AI, Objaverse 1.0 (https://objaverse.allenai.org/objaverse-1.0/); database ODC-By 1.0. The artwork retains its individual CC BY 4.0 license.'}
    return faction,parts,source


def cook(air,optimizer,before_dir=None):
    output=DOMAIN/(air+'.glb')
    if air=='chengdu':
        from aviation_chengdu import CUT, ORIGINAL, DIGEST, credit as artist_credit
        if sha256(ORIGINAL.read_bytes()).hexdigest()!=DIGEST:raise ValueError(f'{ORIGINAL}: source digest differs')
        stage=CUT;faction='China';working=Model(stage)
        extra=working.g['asset']['extras']
        if extra['original_sha256']!=DIGEST:raise ValueError(f'{stage}: stale cut; rerun aviation_chengdu.py')
        parts=extra['parts']
        source=artist_credit(json.loads(ORIGINAL.with_suffix('.json').read_bytes()))
        source['changes']=BASE_CHANGES+CHANGES[air]
    else:
        stage=output
        faction,parts,source=fit_objaverse(air,optimizer,stage)
        working=Model(stage)
    # Display cues only. Sample the fixed cooked skin so neither coordinate
    # lands on a moving canard or rotor after the dense source is decimated.
    body=np.vstack([s.pos[np.unique(s.tri)] for s in working.surfaces if s.name=='Body'])
    if air in PAINTED:
        if before_dir:
            before_dir.mkdir(parents=True,exist_ok=True);shutil.copyfile(stage,before_dir/output.name)
        with tempfile.TemporaryDirectory(dir=DOMAIN) as tmp:
            finished=Path(tmp)/output.name;finish_airframe(air,stage,finished);finished.replace(output)
    credit='aviation-'+air;kind='Heli' if air in HUBS else 'Plane';record={'kind':kind,'factions':[faction],'asset':output.relative_to(ROOT).as_posix(),'credit':credit,'depiction':DEPICTION[air],'parts':parts}
    width=body[:,0].max()
    for field,band in [('noseCue',abs(body[:,0])<np.ptp(body[:,0])*.12),
                       ('wingCue',(body[:,0]>width*.54)&(body[:,0]<width*.70))]:
        region=body[band];record[field]=region[region[:,2].argmax()].round(7).tolist()
    if air in HUBS:source['changes']+=' Lightened blade finish and painted muted tip bands on the existing surfaces for map-scale rotor visibility.'
    if air in PAINTED:source['changes']+=' Baked panel breaks, local pigment and roughness variation and canopy frames/reflections on a new paint chart. Sampled existing PBR inputs through their original UVs; retained those coordinates as TEXCOORD_1.'
    source['changes']+=' Final game finish: fictional glazed cabin artwork, weathered metalwork and panel seams, moving-surface paint and fitted exterior trim.'
    if air=='falcon':source['changes']+=' Rounded the amber insert on its existing chart.'
    if air=='flanker':source['changes']+=' Transferred the original camouflage onto separate top, bottom and profile projections.'
    return record,credit,source


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--gltfpack',type=Path,default=ROOT/'.cache/roster/gltfpack/gltfpack.exe');p.add_argument('--only',nargs='+',choices=DEPICTION);p.add_argument('--before-dir',type=Path);args=p.parse_args()
    if args.only:
        rigs={r['credit']:r for r in json.loads((DOMAIN/'rigs.json').read_bytes())};sources=json.loads((DOMAIN/'sources.json').read_bytes())
    else:rigs={};sources={}
    for a in args.only or DEPICTION:
        r,k,s=cook(a,args.gltfpack,args.before_dir);rigs[k]=r;sources[k]=s;print(a,r['depiction'])
    keys=['aviation-'+a for a in DEPICTION]
    write_json(DOMAIN/'rigs.json',[rigs[k] for k in keys]);write_json(DOMAIN/'sources.json',{k:sources[k] for k in keys})
    files=sorted([*DOMAIN.glob('*.glb'),*DOMAIN.glob('*.json'),*DOMAIN.glob('CC*.txt'),*(DOMAIN/'originals').glob('*'),*(DOMAIN/'finish-charts').glob('*.npz'),*(DOMAIN/'finish-charts').glob('*.glb')])
    (DOMAIN/'SHA256SUMS').write_text(''.join(f'{sha256(f.read_bytes()).hexdigest()}  {f.relative_to(DOMAIN).as_posix()}\n' for f in files),'utf8')
