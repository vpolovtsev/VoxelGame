"""Build an independently swappable FGA2 audition package.
python -B tools/meshy/import_variant.py tools/meshy/import_library.json
Add --publish only for the chosen release; other candidates stay outside assets/.
Paths in recipes are repository-relative. The preserved FGA1's 19 original
records and 38 texture planes are copied byte-for-byte; only the optional NATO
studio assembly changes. Offline: Python, NumPy, OpenCV, Pillow and Node.js.
"""
import argparse
import filecmp
import fnmatch
import json
import shutil
import struct
from collections import defaultdict
from pathlib import Path
import numpy as np
from PIL import Image
from import_atlas import ROOT,EDGE,PIECES,HEADER,ENTRY,FORMAT,Glb,bake,digest,normalized,pack_mesh,pipe,draw,rows,material_sheet
from import_glb import Surface
from import_credits import atlas_credits
from import_cut import extract
from import_charts import pages
from import_treads import cutout,BeltPath

AUDITION=ROOT/'build/comparisons/realism-art'
RIG=struct.Struct('<II10f');MOUNT=struct.Struct('<HH11fiHHf')
JOINT=['Hull','Turret','Gun','Wheel','Belt','Aerial']


def source_path(value):
    p=(ROOT/value).resolve();p.relative_to(ROOT);return p


def read_base():
    file=AUDITION/'text-atlas.fga';index=AUDITION/'text-sources.json'
    if not file.exists():
        # Reproducible from a clean checkout, without touching a selected release.
        base=AUDITION/'text';bake(base);file=base/'atlas.fga';index=base/'atlas.sources.json'
    data=memoryview(file.read_bytes());manifest=json.loads(index.read_text('utf-8'))
    if digest(data)!=manifest['atlas_sha256']:raise ValueError('baseline package and manifest do not match')
    magic,count,e,tail=HEADER.unpack_from(data)
    if magic!=b'FGA1' or count!=len(PIECES) or e!=EDGE or len(data)!=tail+count*e*e*8:raise ValueError('invalid preserved baseline')
    start=HEADER.size;geom=[]
    for i,name in enumerate(PIECES):
        rec=data[start:start+ENTRY.size];n,nv,ni=ENTRY.unpack(rec);start+=ENTRY.size;end=start+16*nv+2*ni
        if n.rstrip(b'\0').decode()!=name:raise ValueError('unexpected baseline record order')
        geom.append((rec,i+1,data[start:end]));start=end
    if start!=tail:raise ValueError('baseline geometry offset mismatch')
    return geom,data[tail:tail+count*e*e*4],data[tail+count*e*e*4:],manifest


def hierarchy(g):
    d=g.doc;world={}
    def visit(key,m):
        m=m@g.matrix(d['nodes'][key]);world[key]=m
        for k in d['nodes'][key].get('children',[]):visit(k,m)
    for k in d['scenes'][d.get('scene',0)]['nodes']:visit(k,np.eye(4))
    return world


def bounds(p):return (p.min(0)+p.max(0))*.5,(p.max(0)-p.min(0))*.5


def roof_point(surfaces,x,z):
    hits=[]
    for s in surfaces:
        t=s.position[s.faces];a=t[:,0];b=t[:,1]-a;c=t[:,2]-a;dx=x-a[:,0];dz=z-a[:,2]
        den=b[:,0]*c[:,2]-b[:,2]*c[:,0];keep=np.abs(den)>1e-12
        u=(dx[keep]*c[keep,2]-dz[keep]*c[keep,0])/den[keep];v=(b[keep,0]*dz[keep]-b[keep,2]*dx[keep])/den[keep]
        inside=(u>=0)&(v>=0)&(u+v<=1);hits.extend((a[keep,1]+b[keep,1]*u+c[keep,1]*v)[inside])
    if not hits:raise ValueError('chosen marking socket misses the turret roof')
    return np.array([x,max(hits),z])


def contact(out,recipe,records,mounts,tiles,pivot,parts,art):
    # Decode the actual disk file for the presentation portrait, not a screen
    # grab from the source listing. Turn just the turret subtree in the last row.
    buf=(out/'atlas.fga').read_bytes();off=HEADER.size+RIG.size+MOUNT.size*len(mounts);packed=[]
    for j in range(len(PIECES)+len(records)):
        _,nv,ni=ENTRY.unpack_from(buf,off);off+=ENTRY.size;layer=struct.unpack_from('<I',buf,off)[0]-1;off+=4
        v=np.frombuffer(buf,FORMAT,nv,off);off+=16*nv;f=np.frombuffer(buf,'<u2',ni,off).reshape(-1,3);off+=ni*2
        if j>=len(PIECES):packed.append((v,f,layer-len(PIECES)))
    count=len(tiles);grid=int(np.ceil(np.sqrt(count)));sheet=np.zeros((grid*EDGE,grid*EDGE,4),np.uint8)
    for i in range(count):
        at=off+(i+len(PIECES))*EDGE*EDGE*4;sheet[i//grid*EDGE:(i//grid+1)*EDGE,i%grid*EDGE:(i%grid+1)*EDGE]=np.frombuffer(buf,'u1',EDGE*EDGE*4,at).reshape(EDGE,EDGE,4)
    mats=sorted(art);source_edge=art[mats[0]][0].shape[0];g=int(np.ceil(np.sqrt(len(mats))))
    original=np.zeros((source_edge*g,source_edge*g,4),np.uint8);pp=[];nn=[];uv=[];idx=[];base=0
    for j,m in enumerate(mats):original[j//g*source_edge:(j//g+1)*source_edge,j%g*source_edge:(j%g+1)*source_edge]=art[m][0]
    for s,_,_,_ in parts:
        j=mats.index(s.material);pp.append(s.position);nn.append(s.normal);uv.append((s.uv+[j%g,j//g])/g);idx.append(s.faces+base);base+=len(s.position)
    result=[draw(recipe['title']+' | extracted source / original UV sheets',np.concatenate(pp),np.concatenate(nn),np.concatenate(uv),np.concatenate(idx),original,240,samples=2)]
    for yaw in [0,.83]:
        pp=[];nn=[];tt=[];ii=[];base=0;c,s=np.cos(yaw),np.sin(yaw);rotation=np.array([[c,0,-s],[0,1,0],[s,0,c]])
        for m in mounts:
            if m['frame']:continue
            v,f,layer=packed[m['extra']];size=np.array(m['size']);p=v['p']/32767*size*.5+m['center'];n=normalized(v['n']/size)
            if m['joint'] in ('Turret','Gun','Aerial'):p=(p-pivot)@rotation+pivot;n=n@rotation
            pp.append(p);nn.append(n);tt.append((v['uv']/65535+[layer%grid,layer//grid])/grid);ii.append(f.astype(np.int32)+base);base+=len(v)
        result.append(draw(recipe['title']+(' | decoded package / assembled rest' if not yaw else ' | turret turned; ground gear held'),np.concatenate(pp),np.concatenate(nn),np.concatenate(tt),np.concatenate(ii),sheet,240,samples=2))
    rows(result).save(out/'studio-assembly.png')


def build(recipe):
    path=source_path(recipe['source']);origin=recipe['provenance'];file_sha=digest(path.read_bytes())
    if 'original_sha256' in origin and digest(source_path(origin['original']).read_bytes())!=origin['original_sha256']:
        raise ValueError('source archive differs from the credited original')
    if file_sha!=recipe['source_sha256']:raise ValueError('source SHA-256 differs from inspected fit')
    if 'receipt' in origin:
        receipt=json.loads(source_path(origin['receipt']).read_text('utf-8'))
        if receipt['model']['sha256']!=file_sha or receipt['source_manifest']!=origin['rights_record']:
            raise ValueError('studio source does not match its recorded reconstruction')
        for image in receipt['inputs']:
            if digest(source_path(image['path']).read_bytes())!=image['sha256']:
                raise ValueError(f"processed input differs from receipt: {image['path']}")
    for k in ('credit','license','source_url','modifications','rights_record'):
        if not origin.get(k):raise ValueError(f'missing attribution field {k}')
    creditfile=source_path(origin['rights_record']);rights_sha=digest(creditfile.read_bytes())
    out=(AUDITION/recipe['candidate']).resolve();out.relative_to(AUDITION)
    if out==AUDITION:raise ValueError('candidate requires an independent subdirectory')
    g=Glb(path);nodes=g.doc['nodes'];world=hierarchy(g);surfaces=list(g.surfaces());named={i:n.get('name','') for i,n in enumerate(nodes)}
    ahead=normalized(np.array([recipe['forward']],float))[0];right=normalized(np.cross([recipe['up']],ahead))[0];up=np.cross(ahead,right);rot=np.column_stack((right,up,ahead))
    if np.linalg.det(rot)<.999:raise ValueError('invalid fit axes')
    for s in surfaces:s.position=s.position@rot;s.normal=normalized(s.normal@rot)
    scene_mid,scene_extent=bounds(np.concatenate([s.position for s in surfaces]));groups=defaultdict(list);parts=[];source_used=set()
    for rule in recipe['parts']:
        picks=[s for s in surfaces if fnmatch.fnmatchcase(named[s.node],rule['node'])]
        if not picks:raise ValueError(f"missing source node: {rule['node']}")
        for s in picks:
            name=rule.get('name',named[s.node]);joint=rule['joint'];fit=rule.get('selection');source_used.add(s.node)
            part=Surface(s.position,s.normal,s.uv,s.faces,s.material,s.node)
            if fit:
                p,n,uv,f=extract((part.position-scene_mid)/scene_extent,normalized(part.normal*scene_extent),part.uv,part.faces,fit,refit=False)
                part=Surface(p*scene_extent+scene_mid,normalized(n/scene_extent),uv,f,s.material,s.node)
            track=None
            if rule.get('alpha_cut'):
                tex=g.material(part.material)['pbrMetallicRoughness']['baseColorTexture'];track=BeltPath(part) if rule.get('frames',1)>1 else None
                part=cutout(part,g.picture(tex),rule['alpha_cut']);print(f'{name}: {len(part.faces):,} textured cutout triangles',flush=True)
                if len(part.faces)>rule['budget']:
                    center,ext=bounds(part.position);idx=np.frombuffer(pipe('simplify',(part.position-center)/max(ext),part.normal,part.uv,part.faces,rule['budget']),'<u4').reshape(-1,3);part.faces=idx
            item=(part,rule,name,track);parts.append(item);groups[(rule['page_group'],part.material)].append(item)
    if source_used!={s.node for s in surfaces}:
        raise ValueError('unaccounted mesh nodes: inspect the complete source or export a documented subset')
    hulls=[p.position[p.faces.reshape(-1)] for p,r,_,_ in parts if r['joint']=='Hull'];hmid,hext=bounds(np.concatenate(hulls));scale=recipe['hull_length']/(2*hext[2]);anchor=np.array(recipe['origin']) if 'origin' in recipe else np.array([hmid[0],min(s.position[:,1].min() for s in surfaces),hmid[2]])
    def game(p):return (np.asarray(p)-anchor)*scale
    if 'turret_pivot_node' in recipe:
        [node]=[k for k,v in named.items() if v==recipe['turret_pivot_node']];pivot=world[node][:3,3]@rot
    else:pivot=scene_mid+scene_extent*recipe['turret_pivot_normalized']
    turrets=[s for s,r,_,_ in parts if r['joint']=='Turret'];guns=np.concatenate([s.position[s.faces.reshape(-1)] for s,r,_,_ in parts if r['joint']=='Gun']);z=guns[:,2].max();rim=guns[guns[:,2]>=z-(np.ptp(guns[:,2])*.01)];tip=(rim.min(0)+rim.max(0))*.5;tip[2]=z
    mx,mz=recipe['mark_offset'];mark=roof_point(turrets,pivot[0]+mx/scale,pivot[2]+mz/scale);mark[1]+=.002/scale
    tiles=[];records=[];mounts=[];art={};partlog=[]
    for (group,mat),items in groups.items():
        if mat not in art:
            art[mat]=material_sheet(g,[items[0][0]],recipe['source_edge'],cutout_baked=any(r.get('alpha_cut') for _,r,_,_ in items),require_paint=False)
        sheet,detail=art[mat];first=len(tiles);maps,uvsets=pages([x[0] for x in items],sheet,detail,items[0][1].get('pages',1));tiles.extend(maps)
        for (s,r,name,track),(uv,lids) in zip(items,uvsets):
            if not np.all(lids[s.faces]==lids[s.faces[:,0],None]):raise ValueError('triangle crosses unrelated atlas islands')
            joint=r['joint'];side=-1 if 'L' in name and joint in ('Wheel','Belt') else 1 if 'R' in name and joint in ('Wheel','Belt') else 0
            count=r.get('frames',1);cyc=r.get('pitch',0);pivot_at=world[s.node][:3,3]@rot if r.get('node_pivot') else bounds(s.position[s.faces.ravel()])[0]
            if 'pivot_normalized' in r:pivot_at=scene_mid+scene_extent*r['pivot_normalized']
            for frame in range(count):
                p,n=track.pose(s.position,s.normal,cyc*frame/count) if track else (s.position,s.normal)
                for layer in np.unique(lids[s.faces]):
                    mask=np.all(lids[s.faces]==layer,axis=1);faces=s.faces[mask];used,idx=np.unique(faces.ravel(),return_inverse=True);vertices=p[used];mid,ext=bounds(vertices);ext=np.maximum(ext,1e-6/scale)
                    target=max(64,round(r['budget']*len(faces)/len(s.faces)));v,i=pack_mesh(name,(vertices-mid)/ext,normalized(n[used]*ext),uv[used],idx.reshape(-1,3),target)
                    m={'extra':len(records),'source_node':name,'joint':joint,'center':game(mid).tolist(),'size':(2*ext*scale).tolist(),'pivot':game(pivot_at).tolist(),'yaw':0,'spin':1,'side':side,'frame':frame,'frames':count,'cycle':cyc*scale}
                    mounts.append(m);records.append((name,first+int(layer),v,i));partlog.append({'node':name,'frame':frame,'triangles':len(i)//3,'page':first+int(layer)})
            print(f'{name}: {joint}, {len(s.faces):,} triangles, {count} poses',flush=True)
    old,rgba,linear,manifest=read_base();geom=[]
    if manifest['atlas_sha256']!=recipe['base_fga_sha256']:raise ValueError('baseline differs from the inspected 19-piece reference')
    manifest['base_generator']=manifest['generator'];manifest['generator']='tools/meshy/import_variant.py'
    for header,layer,payload in old:geom.extend((header,struct.pack('<I',layer),payload))
    for j,(name,layer,v,i) in enumerate(records):
        geom.extend((ENTRY.pack(f'Studio{j}'.encode(),len(v),len(i)),struct.pack('<I',len(old)+layer+1),memoryview(v).cast('B'),memoryview(i).cast('B')))
    descriptors=[MOUNT.pack(m['extra'],JOINT.index(m['joint']),*m['center'],*m['size'],*m['pivot'],m['yaw'],m['spin'],m['side'],m['frame'],m['frames'],m['cycle']) for m in mounts]
    rig=RIG.pack(len(old)+len(tiles),len(mounts),*game(pivot),*game(tip),*game(mark),recipe['mark_size']);tail=HEADER.size+len(rig)+sum(map(len,descriptors))+sum(map(len,geom))
    if len(old)+len(records)>128 or len(old)+len(tiles)>64 or len(mounts)>160 or tail>32*1024**2:raise ValueError('studio atlas exceeds runtime safety budgets')
    out.mkdir(parents=True,exist_ok=True);asset=out/'atlas.fga';temp=asset.with_suffix('.part')
    with temp.open('wb') as dst:
        dst.write(HEADER.pack(b'FGA2',len(old)+len(records),EDGE,tail));dst.write(rig);dst.writelines(descriptors);dst.writelines(geom)
        dst.write(rgba);dst.writelines(memoryview(t[0]) for t in tiles);dst.write(linear);dst.writelines(memoryview(t[1]) for t in tiles)
    temp.replace(asset);manifest['base_fga_sha256']=manifest['atlas_sha256'];manifest['atlas_sha256']=digest(asset.read_bytes());manifest['studio']={'recipe':recipe,'rights_record_sha256':rights_sha,'turretPivot':game(pivot).tolist(),'barrelTip':game(tip).tolist(),'markPoint':game(mark).tolist(),'markSize':recipe['mark_size'],'mounts':mounts,'geometry':partlog,'new_material_layers':len(tiles)}
    (out/'atlas.sources.json').write_text(json.dumps(manifest,indent=2)+'\n','utf-8')
    (out/'atlas.CREDITS.txt').write_text(atlas_credits(origin),'utf-8')
    if origin.get('license_file'):shutil.copyfile(source_path(origin['license_file']),out/'atlas.LICENSE.txt')
    contact(out,recipe,records,mounts,tiles,game(pivot),parts,art);print(f'{asset}: {asset.stat().st_size:,} bytes, {len(records)} parts/poses, {len(tiles)} new layers',flush=True);return out

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter);ap.add_argument('recipe',type=Path);ap.add_argument('--publish',action='store_true');args=ap.parse_args();recipe=json.loads(args.recipe.read_text('utf-8'));out=build(recipe)
    if args.publish:
        release=ROOT/'assets/models';release.mkdir(parents=True,exist_ok=True)
        # Install credits with the asset. Only copy declared products, not
        # reference images, mockups or another trial's license.
        files=['atlas.CREDITS.txt','atlas.sources.json','atlas.fga']
        if recipe['provenance'].get('license_file'):files.insert(0,'atlas.LICENSE.txt')
        for f in files:
            if (release/f).is_file() and filecmp.cmp(out/f,release/f,shallow=False):continue
            tmp=release/(f+'.part');shutil.copyfile(out/f,tmp);tmp.replace(release/f)
