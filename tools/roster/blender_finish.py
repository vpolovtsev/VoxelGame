"""Rebuild editable Blender workshop exteriors and their embedded GLBs, offline.

python -B tools/roster/blender_finish.py                     # from prepared donor GLBs
python -B tools/roster/blender_finish.py --from-blend t90    # publish a hand edit instead
python -B tools/roster/cook.py                              # ship the roster, not the .blends
"""
import argparse
import os
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image
from common import ROOT, SOURCE, digest_file
from finish_inputs import FINISH, derivative
from formats import Glb
import json

WORK = ROOT/'.cache/roster/blender-finish'
BLENDER = ROOT/'.cache/dcc/blender-4.5.17-windows-x64/blender.exe'


def environment():
    # Headless Blender and its embedded Python must not populate a user's C: profile.
    env = os.environ.copy()
    for sub, keys in [('temp', ('TEMP','TMP','TMPDIR')), ('profile', ('HOME','USERPROFILE')),
                      ('profile/roaming', ('APPDATA',)), ('profile/local', ('LOCALAPPDATA',)),
                      ('cache', ('XDG_CACHE_HOME','CUDA_CACHE_PATH','MESA_SHADER_CACHE_DIR')),
                      ('resources', ('BLENDER_USER_RESOURCES',)), ('scripts', ('BLENDER_USER_SCRIPTS',)),
                      ('config', ('BLENDER_USER_CONFIG',)), ('datafiles', ('BLENDER_USER_DATAFILES',)),
                      ('extensions', ('BLENDER_USER_EXTENSIONS',))]:
        path = WORK/sub;path.mkdir(parents=True, exist_ok=True)
        for key in keys:env[key]=str(path)
    env['PYTHONDONTWRITEBYTECODE']='1'
    return env


def maps(src):
    """Print a midtone separation plate, keeping the source layout and markings.
    Only the main paint image changes. Normal, occlusion and blade pages stay independent.
    """
    g=Glb(src)
    mat=next(m for m in g.doc['materials'] if 'baseColorTexture' in m['pbrMetallicRoughness'])
    im=np.asarray(g.picture(mat['pbrMetallicRoughness']['baseColorTexture']).convert('RGB'),dtype=np.float32)
    luma=(im @ np.array([.2126,.7152,.0722],np.float32))[:,:,None]
    # Bell-shaped toe lift; no washed-out blacks, white/red decals or additive lighting.
    toe=np.sin(np.pi*np.minimum(luma/170,1))
    if src.stem=='t90':
        neutral=np.clip((15-(im[:,:,1]-im[:,:,2]))/13,0,1)[:,:,None]
        lift=np.array([26,29,17])+neutral*np.array([17,12,14]);rgb=im+toe*lift
    else:rgb=im+toe*np.array([36,38,32])
    out=WORK/(src.stem+'-enamel.png');Image.fromarray(np.uint8(np.clip(rgb,0,255).round())).save(out)
    if src.stem=='t90':
        # One radial press-tool chart for the rotating wheel discs. Signed
        # distance to concave stampings drives pigment *and* tangent shading.
        y,x=np.mgrid[0:192,0:192]/191.*2-1
        r=np.hypot(x,y);phase=np.arctan2(y,x);local=(phase+np.pi/6)%(np.pi/3)-np.pi/6
        pocket=np.exp(-((r*np.cos(local)-.56)/.145)**4-(r*np.sin(local)/.103)**4)
        lip=np.exp(-((r-.758)/.035)**2);bead=np.exp(-((r-.33)/.034)**2)
        h=1.7*lip+.9*bead-4.8*pocket
        pigment=(1-.33*pocket+.086*lip+.048*bead+.018*np.cos(4*phase+9*r))[:,:,None]
        Image.fromarray(np.uint8(np.round(pigment*[106,112,87]))).save(WORK/'pressing.png')
        dy,dx=np.gradient(h);n=np.stack((-dx,dy,np.ones_like(r)),axis=2);n/=np.linalg.norm(n,axis=2,keepdims=True)
        Image.fromarray(np.uint8(np.rint((n+1)*127.5))).save(WORK/'pressing-normal.png')
    if src.stem=='apache':
        # Opaque soot-blue glazing, not a transparency or view-dependent baked sun.
        v,u=np.mgrid[0:128,0:128]/127.;v=1-v
        t=(.16+.63*v+.16*np.exp(-((v-.54+.11*u)/.18)**2))[:,:,None]
        rgb=[39,63,68]+t*np.array([83,92,88]);Image.fromarray(np.uint8(rgb)).save(WORK/'smoked-glass.png')


def emit(source,from_blend):
    asset=SOURCE/source;out=derivative(asset);out.parent.mkdir(exist_ok=True)
    env=environment()
    if not from_blend:maps(asset)
    blend=out.with_suffix('.blend')
    worker=Path(__file__).with_name('blender_workshop.py').resolve()
    cmd=[str(BLENDER),'--background','--factory-startup','--offline-mode','--threads','2']
    if from_blend:cmd.append(str(blend))
    subprocess.run([*cmd,'--python-exit-code','1','--python',str(worker),'--',source,'export' if from_blend else 'prepare'],env=env,cwd=ROOT,check=True)
    before=Glb(asset);after=Glb(out)
    def geometry(g):
        groups={}
        for s in g.surfaces():groups.setdefault(g.doc['nodes'][s.node]['name'],[]).append(s)
        return groups
    old,new=geometry(before),geometry(after)
    if new.keys()!=old.keys():raise ValueError('Workshop export changed the set of attachment nodes')
    def bounds(groups):
        p=np.concatenate([s.position for v in groups.values() for s in v]);return np.array([p.min(0),p.max(0)])
    box=bounds(new)
    if np.max(abs(box-bounds(old)))>.0001:raise ValueError('Finish escaped the calibrated rest silhouette bounds')
    def channels(g):
        return {k for m in g.doc['materials'] for d in [m,m['pbrMetallicRoughness']] for k in d if k.endswith('Texture')}
    if not channels(before)<=channels(after):raise ValueError('Lost authored PBR channels')
    credit,changes=FINISH[source];receipt={'source':asset.relative_to(ROOT).as_posix(),'source_sha256':digest_file(asset),
        'glb_sha256':digest_file(out),'editable':blend.name,'dcc':'Blender 4.5.17 LTS','credit':credit,'changes':changes,
        'nodes':list(old),'game_space_aabb':box.round(6).tolist(),'channels':sorted(channels(after)),
        'triangles_including_alternate_frames':{which:sum(len(s.faces) for group in gg.values() for s in group) for which,gg in [('donor',old),('edition',new)]}}
    out.with_suffix('.receipt.json').write_text(json.dumps(receipt,indent=2,ensure_ascii=False)+'\n','utf8')
    print(out.relative_to(ROOT),receipt['triangles_including_alternate_frames'],flush=True)


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--from-blend',action='store_true');ap.add_argument('asset',nargs='*',help='t90 and/or apache')
    args=ap.parse_args();names=args.asset or [Path(p).stem for p in FINISH]
    if set(names)-{Path(p).stem for p in FINISH}:ap.error('unknown workshop asset')
    for p in FINISH:
        if Path(p).stem in names:emit(p,args.from_blend)
