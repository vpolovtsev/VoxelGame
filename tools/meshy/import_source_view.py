"""Inspect *untouched* model geometry before writing an attachment recipe.
python -B tools/meshy/import_source_view.py references/meshy/pilots/abrams/photo.glb photo
Writes F:-local source-axes.png and component-bounds.json in the audition folder.
Bounds are in a centered unit box after the chosen forward/up orientation.
"""
import argparse
import json
import numpy as np
from import_atlas import draw,normalized,Glb,material_sheet,digest
from import_variant import source_path,AUDITION,bounds
from import_treads import cutout
from import_cut import components


def inspect(source,candidate,forward,up):
    src=source_path(source);out=(AUDITION/candidate).resolve();out.relative_to(AUDITION);out.mkdir(parents=True,exist_ok=True)
    g=Glb(src);surfaces=list(g.surfaces());fwd=normalized(np.array([forward],float))[0];right=normalized(np.cross([up],fwd))[0];basis=np.column_stack((right,np.cross(fwd,right),fwd))
    if np.linalg.det(basis)<.999:raise ValueError('inspection axes must define a proper rotation')
    for s in surfaces:s.position=s.position@basis;s.normal=normalized(s.normal@basis)
    mid,ext=bounds(np.concatenate([s.position for s in surfaces]));drawable=[];st=[];norm=[];uv=[];idx=[];base=0;clusters=[]
    for s in surfaces:
        labels=components((s.position-mid)/ext,s.faces);ids,counts=np.unique(labels,return_counts=True)
        for k in np.argsort(counts)[::-1][:64]:
            q=(s.position[np.unique(s.faces[labels==ids[k]])]-mid)/ext
            clusters.append({'node':g.doc['nodes'][s.node].get('name',''),'material':s.material,'label':int(ids[k]),'faces':int(counts[k]),'lo':q.min(0).round(5).tolist(),'hi':q.max(0).round(5).tolist()})
        m=g.material(s.material)
        if m.get('alphaMode','OPAQUE')!='OPAQUE':
            image=g.picture(m['pbrMetallicRoughness']['baseColorTexture']);s=cutout(s,image,160)
        drawable.append(s)
    sheet,_=material_sheet(g,drawable,1024,cutout_baked=True)
    for s in drawable:
        st.append(s.position);norm.append(s.normal);uv.append(s.uv);idx.append(s.faces+base);base+=len(s.position)
    path=out/'component-bounds.json';path.write_text(json.dumps({'source':source,'sha256':digest(src.read_bytes()),'forward':forward,'up':up,'mid':mid.tolist(),'extent':ext.tolist(),'components':clusters},indent=2)+'\n','utf-8')
    draw(f'{candidate} | untrimmed GLB | forward {forward}, up {up} | {sum(map(len,idx)):,} faces',np.concatenate(st),np.concatenate(norm),np.concatenate(uv),np.concatenate(idx),sheet,300,samples=2).save(out/'source-axes.png')
    for c in sorted(clusters,key=lambda c:-c['faces'])[:24]:print(c['node'],c['label'],c['faces'],c['lo'],c['hi'])
    print(path)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter);parser.add_argument('source');parser.add_argument('candidate');parser.add_argument('--forward',nargs=3,type=float,default=[0,0,1]);parser.add_argument('--up',nargs=3,type=float,default=[0,1,0]);args=parser.parse_args();inspect(args.source,args.candidate,args.forward,args.up)
