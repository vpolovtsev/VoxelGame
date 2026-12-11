"""Compare two actual FGR2 payloads. No GLB previews, camera refits or exposure matching.
python -B tools/roster/workshop_review.py path/to/prior-roster.fga
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from common import ROOT,SOURCE,OUT,KINDS,FACTIONS,JOINTS,load,digest_file
from finish_inputs import FINISH,derivative
from formats_review import decode
from formats import Glb
from import_atlas import normalized,pipe

REVIEW=ROOT/'captures/relief/models'
TARGETS=[('Russia','Tank','ground/rigs/t90.glb'),('NATO','Heli','aviation/apache.glb')]


def parts(package,faction,kind):
    slots,rigs,pieces,paint=package
    rig=rigs[slots[KINDS.index(kind),FACTIONS.index(faction)]]
    vertices=[];normals=[];charts=[];indices=[];count=0;pages=set()
    for mesh,j,s,parent,_,*v in rig:
        if v[12]:continue
        p,f,layer=pieces[mesh];half=np.array(v[3:6])*.5
        vertices.append(v[:3]+half*p['p']/32767);normals.append(normalized(p['n'].astype(float)/half));charts.append(p['uv']/65535.)
        indices.append(count+f.astype(np.int32));count+=len(p);pages.add(layer)
    if len(pages)!=1:raise ValueError('Expected exactly one shared page per actor')
    return (np.vstack(vertices),np.vstack(normals),np.vstack(charts),np.vstack(indices),paint[pages.pop()]),rig


def project(model,basis,aim,px,size):
    xyz,norm,uv,f,paint=model;ss=2;dim=size*ss
    # Force the rasterizer's measuring box to a fixed game-space crop,
    # independent of edition or silhouette. Downsample identically for both.
    r=.89*size/(2*px);p=xyz@basis-aim
    if np.max(abs(p[:,:2]))>=r:raise ValueError('Comparison clipping would move the camera')
    verts=np.vstack((p,[-r,-r,0],[r,r,0]));ns=np.vstack((norm@basis,[[0,1,0]]*2));uvs=np.vstack((uv,[[0,0]]*2))
    raw=pipe('render',verts,ns,uvs,f,dim,paint)
    return Image.frombytes('RGB',(dim,dim),raw[:3*dim*dim]).resize((size,size),Image.Resampling.LANCZOS)


def material_report(src,dst):
    from scipy.spatial import cKDTree
    def metrics(path):
        g=Glb(path);names=[m['name'] for m in g.doc['materials']];maps={}
        for m in g.doc['materials']:
            for name,channel in [('normalTexture','RGB'),('occlusionTexture','R')]:
                if name not in m:continue
                im=g.picture(m[name]);tex=im.convert('RGB') if channel=='RGB' else im.getchannel(channel)
                maps.setdefault(name,set()).add(hashlib.sha256(tex.tobytes()).hexdigest())
        corners={}
        for s in g.surfaces():
            if 'baseColorTexture' not in g.material(s.material)['pbrMetallicRoughness']:continue
            node=g.doc['nodes'][s.node]['name'];idx=np.unique(s.faces)
            corners.setdefault(node,[]).append(np.column_stack((s.position[idx],s.uv[idx])))
        return names,maps,{k:np.vstack(v) for k,v in corners.items()}
    old,base,source=metrics(src);new,end,cooked=metrics(dst);pos_error=uv_error=0.
    for node,points in source.items():
        # Exporters may reorder vertices or split them at a hard edge. Compare
        # each original paint coordinate on the SAME moving part in rest space.
        target=cooked[node];_,ix=cKDTree(target).query(points);err=abs(target[ix]-points)
        pos_error=max(pos_error,float(err[:,:3].max()));uv_error=max(uv_error,float(err[:,3:].max()))
    return {'before_materials':old,'after_materials':new,'donor_detail_pixels_preserved':{k:v<=end[k] for k,v in base.items()},
            'donor_textured_vertices_compared':sum(map(len,source.values())),'max_donor_paint_position_error':pos_error,'max_donor_paint_uv_error':uv_error}


def report(before,after):
    REVIEW.mkdir(exist_ok=True,parents=True)
    packs=[decode(p.read_bytes()) for p in (before,after)]
    report={'before_sha256':digest_file(before),'after_sha256':digest_file(after),'surface':'Offline projection of shipped FGR2 vertices, indices and paint; no D3D, material-normal or AO lighting pass.', 'actors':{}}
    for faction,kind,rel in TARGETS:
        pair=[parts(p,faction,kind) for p in packs];models,rigs=zip(*pair);a,b=rigs;src=SOURCE/rel;dst=derivative(src)
        key,change=FINISH[rel];artist=load(SOURCE/rel.split('/')[0]/'sources.json')[key]
        same=all((m[1:5]+m[17:20])==(n[1:5]+n[17:20]) for m,n in zip(a,b)) and len(a)==len(b)
        if not same:raise ValueError(f'{kind}: changed a joint, parent, side or belt phase')
        r={'faction':faction,'kind':kind,'credit':artist['title']+' — '+artist['author'],'license':artist['license_url'],'source':artist['source'],
           'rest_triangles':[len(m[3]) for m in models], 'mounts':len(a),'joint_sequence':[JOINTS[m[1]] for m in a],
           'max_pivot_shift_units':max(float(np.linalg.norm(np.subtract(m[11:14],n[11:14]))) for m,n in zip(a,b)),
           'max_axis_shift':max(float(np.linalg.norm(np.subtract(m[14:17],n[14:17]))) for m,n in zip(a,b)),
           'max_axle_radius_shift_units':max(abs(m[20]-n[20]) for m,n in zip(a,b)),
           **material_report(src,dst),'views':[]}
        r['rest_faces_opposing_packed_shading']=[]
        for xyz,n,_,f,_ in models:
            a,b,c=xyz[f].transpose(1,0,2);geo=np.cross(b-a,c-a)
            r['rest_faces_opposing_packed_shading'].append(int(np.count_nonzero(np.einsum('ij,ij->i',geo,n[f].sum(1))<=0)))
        w=1108;sheet=Image.new('RGB',(w,692),(29,34,36));d=ImageDraw.Draw(sheet)
        regular=ImageFont.load_default(15);small=ImageFont.load_default(13);title=ImageFont.load_default(24)
        def label(x,y,t,font=regular,ink=(220,223,213)):d.text((x,y),t,fill=ink,font=font)
        label(24,14,f'{faction.upper()}  /  {kind.upper()}      |      RIGID EXTERIOR',title)
        label(24,54,'01   SHIPPED BEFORE');label(568,54,'02   WORKSHOP FINISH')
        for name,yaw,elev,px,size,top in [('FRONT QUARTER',.86,.56,171,542,77),('REAR QUARTER',2.38,.65,84,274,417),('DEPLOYMENT',.66,.88,20,76,459)]:
            back=np.array([math.sin(yaw)*math.cos(elev),math.sin(elev),math.cos(yaw)*math.cos(elev)]);right=np.array([math.cos(yaw),0,-math.sin(yaw)]);basis=np.stack((right,np.cross(back,right),back)).T
            old=models[0][0]@basis;aim=(old.max(0)+old.min(0))*.5
            # The hero image is square during projection; crop only the empty
            # letterbox bands equally. Metadata retains the actual fixed aim.
            r['views'].append({'name':name,'yaw':yaw,'elevation':elev,'pixels_per_game_unit':px,'aim_in_camera_basis':aim.tolist()})
            for col,model in enumerate(models):
                pic=project(model,basis,aim,px,size)
                if name=='FRONT QUARTER':
                    rgb=np.asarray(pic);mask=np.max(np.abs(rgb.astype(int)-47),2)>4
                    value=rgb[mask]@np.array([.2126,.7152,.0722]);r['views'][-1].setdefault('visible_srgb_luma_p10_p50_p90',[]).append(np.percentile(value,[10,50,90]).round(1).tolist())
                    sheet.paste(pic.crop((0,103,size,size-103)),(10+col*548,top))
                elif name=='REAR QUARTER':sheet.paste(pic.crop((0,27,size,size-27)),(10+col*548,top))
                else:sheet.paste(pic,(306+col*548,top))
        for col in range(2):
            x=col*548;label(x+298,428,'DEPLOYMENT SCALE',small);label(x+298,546,'720p / span 36',small)
            label(x+298,581,'Fixed camera, light & pose',small);label(x+298,604,'Shipped triangles + albedo',small)
        label(14,648,f'{artist["title"]}  /  {artist["author"]}  /  {artist["license"]}     |     Packed mesh inspection, not a game screenshot.',small)
        # Attribution accompanies each independent plate as text metadata as well.
        from PIL.PngImagePlugin import PngInfo
        info=PngInfo();info.add_text('Attribution',r['credit']+' | '+r['source']+' | '+artist['license']+' | '+r['license']+' | '+change)
        sheet.save(REVIEW/(src.stem+'-comparison.png'),pnginfo=info)
        report['actors'][src.stem]=r
    (REVIEW/'measurements.json').write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n','utf8')
    print(json.dumps({k:{a:r[a] for a in ['rest_triangles','mounts','max_pivot_shift_units','max_axis_shift','donor_detail_pixels_preserved']} for k,r in report['actors'].items()},indent=2))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('before',type=Path);parser.add_argument('--after',type=Path,default=OUT/'roster.fga');args=parser.parse_args();report(args.before,args.after)
