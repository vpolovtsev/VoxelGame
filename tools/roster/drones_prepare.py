"""Fit licensed exterior art to the Fieldglass rigid-part interchange.

From the repo root: python -B tools/roster/drones_prepare.py
Requires Python, NumPy, Pillow, and Node. Uses only retained originals and the
repo's MIT meshoptimizer. No simulator, network, modeling service, or animation
clip download. Input positions are visual art coordinates, not physical data.
"""
from collections import defaultdict
from copy import deepcopy
from io import BytesIO
from pathlib import Path
import hashlib
import json
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SHELF = ROOT / 'references/asset-library/roster/drones'
RAW = SHELF / 'originals'
UTILS = ROOT / 'tools/meshy'
sys.path.insert(0, str(UTILS))
from import_glb import Glb
from import_cut import components, ears

PIN = {
    'racing-duo/original.glb': '167783758199e232b4a6ef9c5fb559a8bcc8fb1d27a51744b0bb0ab48c890d12',
    'twinboom/original.glb': '5b3656cc3350a05fb5ad7efafce6adcf4aae43dc2419d9690de6d9bbd4027f00',
    'wildfire/original.glb': '9b93d4c77423e471a6e149f7942c954956c704cc2b6a7b5e3b1a290c240e24fa',
    'zephyr/wing.dae': '14775bcd5dd2b610a128e73d35979f5434d94cc923dd7955e8ea1be3d92aadf1',
    'zephyr/wing.png': 'c8edac9caac9ce00cdc86f8f69d6fc3a16769f0615d348b605687f556d011b0d',
}


def norm(n):
    return n / np.maximum(1e-20, np.linalg.norm(n, axis=-1, keepdims=True))


def center(p):
    return (p.min(axis=0) + p.max(axis=0)) * .5


def compact(p, n, uv, f):
    rows, remap = np.unique(np.column_stack((p,norm(n),uv))[f.ravel()].astype('<f4'), axis=0, return_inverse=True)
    return rows[:, :3], rows[:, 3:6], rows[:, 6:], remap.reshape(-1, 3)


def reduce_mesh(p, n, uv, f, target):
    p,n,uv,f = compact(p,n,uv,f)
    if len(f) > target:
        data = struct.pack('<4I',len(p),len(f),0,target) + p.tobytes() + n.tobytes() + uv.tobytes() + f.astype('<u4').tobytes()
        out = subprocess.run(['node',str(UTILS/'import_geometry.mjs'),'simplify'],input=data,stdout=subprocess.PIPE,check=True).stdout
        f = np.frombuffer(out,'<u4').reshape(-1,3)
        p,n,uv,f = compact(p,n,uv,f)
    # Close the interchange as an ordinary backface-culled GLB too, not just
    # after FGA packing. Simplification can invert a small face at a hard seam.
    q=p[f];cross=np.cross(q[:,1]-q[:,0],q[:,2]-q[:,0]);signed=np.sum(cross*n[f].sum(axis=1),axis=1)
    valid=signed!=0
    if not valid.all() or (signed<0).any():
        f=f[valid].copy();back=signed[valid]<0;f[back]=f[back][:,[0,2,1]]
    return p,n,uv,f


def rgba_png(im):
    f = BytesIO(); im.convert('RGB').save(f, 'PNG');return f.getvalue()


class Art:
    def __init__(self,key,subject,kind,factions,depiction):
        self.key,self.subject,self.kind,self.factions,self.depiction = key,subject,kind,factions,depiction
        self.mesh = defaultdict(list);self.parts={};self.materials=[];self.images=[]

    def part(self, name, joint, pivot=None, axis=None, side=None):
        self.parts[name] = dict(node=name,joint=joint)
        if pivot is not None:self.parts[name]['pivot'] = np.array(pivot)
        if axis is not None:self.parts[name]['axis'] = norm(np.array(axis))
        if side is not None:self.parts[name]['side'] = int(side)

    def add(self,name,p,n,uv,f,mat,target):
        p,n,uv,f = reduce_mesh(p,n,uv,f,target)
        self.mesh[name].append((p,n,uv,f,mat))

    def image(self,data,mime='image/png'):
        self.images.append((data,mime));return {'index':len(self.images)-1}

    def save(self,width,base):
        # Uniform radius fit; no individual node AABB scaling. Pivots and normals
        # stay in the common neutral world basis consumed by the rigid renderer.
        v=np.concatenate([s[0] for group in self.mesh.values() for s in group]);o=center(v);o[1]=v[:,1].min();scale=width/np.ptp(v[:,0]);lift=[0,base,0]
        attrs=Glb(RAW/self.key/'original.glb').doc['asset']['extras'] if self.key!='zephyr' else {
            'author':'Cole Biesemeyer and Nate Koenig / Open Robotics','title':'Zephyr Delta Wing',
            'source':'https://app.gazebosim.org/OpenRobotics/fuel/models/Zephyr%20Delta%20Wing','license':'CC0-1.0'}
        d={'asset':{'version':'2.0','generator':'Fieldglass offline drone donor fit','extras':attrs},'scene':0,
           'scenes':[{'nodes':[]}],'nodes':[],'meshes':[],'materials':self.materials,'bufferViews':[],'accessors':[]}
        buf=bytearray()
        def view(data,target=None):
            buf.extend(bytes((-len(buf))%4));row={'buffer':0,'byteOffset':len(buf),'byteLength':len(data)};buf.extend(data)
            if target:row['target']=target
            d['bufferViews'].append(row);return len(d['bufferViews'])-1
        def acc(a,typ,fmt,pos=False):
            b=np.ascontiguousarray(a,dtype='<u2' if fmt==5123 else '<f4');k=view(b.tobytes(),34963 if fmt==5123 else 34962)
            row={'bufferView':k,'componentType':fmt,'count':len(b),'type':typ}
            if pos:row.update(min=b.min(0).tolist(),max=b.max(0).tolist())
            d['accessors'].append(row);return len(d['accessors'])-1
        if self.images:
            d['images']=[{'bufferView':view(data),'mimeType':mime} for data,mime in self.images];d['textures']=[{'source':i} for i in range(len(self.images))]
        for name,j in self.parts.items():
            prims=[]
            for p,n,uv,f,mat in self.mesh[name]:
                attr={'POSITION':acc((p-o)*scale+lift,'VEC3',5126,True),'NORMAL':acc(n,'VEC3',5126),'TEXCOORD_0':acc(uv,'VEC2',5126)}
                prims.append({'attributes':attr,'material':mat,'indices':acc(f.ravel(),'SCALAR',5123)})
            d['scenes'][0]['nodes'].append(len(d['nodes']));d['nodes'].append({'mesh':len(d['meshes']),'name':name});d['meshes'].append({'name':name,'primitives':prims})
            if 'pivot' in j:j['pivot']=((j['pivot']-o)*scale+lift).round(8).tolist()
            if 'axis' in j:j['axis']=j['axis'].round(8).tolist()
        d['buffers']=[{'byteLength':len(buf)}];buf.extend(bytes((-len(buf))%4));jc=json.dumps(d,separators=(',',':')).encode();jc+=b' '*((-len(jc))%4)
        dest=SHELF/(self.subject+'.glb');dest.write_bytes(struct.pack('<4sII',b'glTF',2,28+len(jc)+len(buf))+struct.pack('<I4s',len(jc),b'JSON')+jc+struct.pack('<I4s',len(buf),b'BIN\0')+buf)
        print(f'{dest.name}: {sum(len(s[3]) for g in self.mesh.values() for s in g)} triangles')
        return {'kind':self.kind,'factions':self.factions,'asset':dest.relative_to(ROOT).as_posix(),'credit':self.key,'depiction':self.depiction,'parts':list(self.parts.values())}


def scout():
    a=Art('twinboom','scout-twinboom','Recon',['NATO','Iran'],"Shivansh Singh's IAI-inspired twin-boom scout UAV artwork; class proxy, not a specific NATO or Iranian airframe.")
    g=Glb(RAW/a.key/'original.glb');mat=deepcopy(g.doc['materials'][0]);mat['name']='Scout painted metal';mat.pop('doubleSided',None)
    for i in g.doc['images']:
        src,_=g.view(i['bufferView']);im=Image.open(BytesIO(src));im.thumbnail((512,512),Image.Resampling.LANCZOS);a.image(rgba_png(im))
    a.materials=[mat];a.part('Scout shell','body')
    for s in g.surfaces():
        name='Scout shell'
        if s.node==6:
            name='Rear propeller';labels=components(s.position,s.faces);hub=s.position[s.faces[labels==1].ravel()];a.part(name,'prop',center(hub),[0,0,1])
        a.add(name,s.position,s.normal,s.uv,s.faces,0,1000)
    return a.save(1.07,.035)


def wildfire():
    a=Art('wildfire','scout-vtail','Recon',['China','Russia'],"Amadaraju's civilian wildfire-survey aircraft exterior; V-tail class proxy, not a Chinese or Russian service model. The source depicts no exposed propeller.")
    g=Glb(RAW/a.key/'original.glb');prim=g.doc['meshes'][0]['primitives'][0];tint=g.accessor(prim['attributes'].pop('COLOR_0'));assert np.all(tint==tint[0])
    a.materials=[{'name':'Survey shell','pbrMetallicRoughness':{'baseColorFactor':tint[0].tolist(),'roughnessFactor':.66,'metallicFactor':0}}]
    a.part('V-tail survey glider','body');g.doc['nodes'][0].pop('matrix')  # remove display tilt
    for s in g.surfaces():
        # Raw lateral axis Z; the long V tail is at +X, nose at -X.
        basis=np.array([[0,0,1],[0,1,0],[-1,0,0]])
        a.add('V-tail survey glider',s.position@basis.T,s.normal@basis.T,s.uv,s.faces,0,900)
    return a.save(1.10,.035)


def dae_matrix(node):
    m=np.eye(4)
    for el in node:
        op=el.tag.split('}')[-1]
        if op not in ('matrix','rotate','translate'):continue
        v=np.fromstring(el.text,sep=' ');a=np.eye(4)
        if op=='translate':a[:3,3]=v
        elif op=='matrix':a=v.reshape(4,4)
        else:
            x,y,z=norm(v[:3]);skew=np.array([[0,-z,y],[z,0,-x],[-y,x,0]]);theta=np.deg2rad(v[3]);a[:3,:3] += np.sin(theta)*skew+(1-np.cos(theta))*(skew@skew)
        m=m@a
    return m


def collada_mesh(mesh):
    # OpenCOLLADA uses separately indexed attributes and concave n-gons. Work
    # with its polygon corner order, not the Cartesian product of its arrays.
    src={el.get('id'):np.fromstring(el.findtext('{*}float_array'),sep=' ').reshape(-1,int(el.find('.//{*}accessor').get('stride'))) for el in mesh.findall('{*}source')}
    poly=mesh.find('{*}polylist');inputs={v.get('semantic'):(int(v.get('offset')),v.get('source')[1:]) for v in poly.findall('{*}input') if v.get('set','0')=='0'}
    count=max(int(e.get('offset')) for e in poly.findall('{*}input'))+1;corners=np.fromstring(poly.findtext('{*}p'),dtype=int,sep=' ').reshape(-1,count)
    xyz=src[mesh.find('{*}vertices/{*}input').get('source')[1:]][corners[:,inputs['VERTEX'][0]]];n=src[inputs['NORMAL'][1]][corners[:,inputs['NORMAL'][0]]];uv=src[inputs['TEXCOORD'][1]][corners[:,inputs['TEXCOORD'][0]],:2].copy();uv[:,1]=1-uv[:,1]
    triangles=[];offset=0
    for c in np.fromstring(poly.findtext('{*}vcount'),dtype=int,sep=' '):
        v=xyz[offset:offset+c];normal=np.cross(v,np.roll(v,-1,axis=0)).sum(0);keep=np.arange(3)!=np.argmax(abs(normal));flat=v[:,keep];area=np.sum(flat[:,0]*np.roll(flat[:,1],-1)-flat[:,1]*np.roll(flat[:,0],-1));tris=list(ears(flat))
        for t in tris:triangles.append([offset+i for i in (t if area>0 else t[::-1])])
        offset+=c
    f=np.array(triangles);tiles=np.floor(uv[f,0].mean(1));u=uv[f].copy();u[:,:,0]-=tiles[:,None];assert u.min()>-1e-5 and u.max()<1+1e-5
    return compact(xyz[f].reshape(-1,3),n[f].reshape(-1,3),u.reshape(-1,2),np.arange(f.size).reshape(-1,3))


def zephyr():
    a=Art('zephyr','loiter-delta','Loiter',['NATO','China','Russia','Iran'],"Zephyr civilian RC flying wing; common fixed-wing class proxy, not a Switchblade 600, CH-901, Lancet-3 or Meraj-521 replica.")
    base=a.image((RAW/'zephyr/wing.png').read_bytes());a.materials=[{'name':'Zephyr silver and ochre','pbrMetallicRoughness':{'baseColorTexture':base,'metallicFactor':0,'roughnessFactor':.72}}]
    tree=ET.parse(RAW/'zephyr/wing.dae');geos={g.get('id'):g.find('{*}mesh') for g in tree.findall('.//{*}library_geometries/{*}geometry')};basis=np.array([[1.,0,0],[0,0,1],[0,-1,0]])
    bones={}
    def walk(node,parent):
        world=parent@dae_matrix(node);name=node.get('name','')
        if name.endswith('_Bone'):bones[name]=world
        el=node.find('{*}instance_geometry')
        if el is not None:
            key=el.get('url')[1:];p,n,uv,f=collada_mesh(geos[key]);p=(p@world[:3,:3].T+world[:3,3])@basis.T;n=n@np.linalg.inv(world[:3,:3])@basis.T
            if key=='geom-Wing':name='Delta shell';a.part(name,'body')
            elif key=='geom-Prop':name='Pusher propeller';a.part(name,'prop',center(p),[0,0,1])
            else:
                bone=bones[name+'_Bone'];pos=basis@bone[:3,3];axis=basis@bone[:3,0];name='Elevon '+('R' if pos[0]>0 else 'L');a.part(name,'control',pos,axis,np.sign(pos[0]))
            a.add(name,p,n,uv,f,0,1500)
        for child in node.findall('{*}node'):walk(child,world)
    for node in tree.findall('.//{*}library_visual_scenes/{*}visual_scene/{*}node'):walk(node,np.eye(4))
    return a.save(.98,.035)


def repeat_chart(im,uv):
    # Retain the source repeat sampling exactly, including UV islands partly
    # across a texture edge. Crop at integral texel boundaries, not UV modulo.
    w,h=im.size;wh=np.array([w,h]);lo=np.minimum(np.floor(uv.min(0)*wh).astype(int),[0,0]);hi=np.maximum(np.ceil(uv.max(0)*wh).astype(int),wh)
    x=np.arange(lo[0],hi[0])%w;y=np.arange(lo[1],hi[1])%h
    extent=hi-lo;return Image.fromarray(np.asarray(im)[y[:,None],x]),(lo,extent,wh)


def racer(second):
    stem='ember' if second else 'violet';a=Art('racing-duo','fpv-'+stem,'FPV',['China','Iran'] if second else ['NATO','Russia'],
        "Pedro B. Goulart's civilian FPV racing quad, "+stem+' factory artwork; shared sport-class proxy, no attachments or claim of national manufacture.')
    g=Glb(RAW/a.key/'original.glb');w=g.doc['nodes'];ids=[10,11,13] if second else [4,5,7];parents=[9,9,12] if second else [3,3,6]
    # Each half of the artist's display is posed separately. Invert only its
    # parent display transform; retain the relative fit of asymmetric details.
    inv=np.linalg.inv(g.matrix(w[parents[0]]));groups=[]
    for j,parent_id in zip(ids,parents):
        prim=g.doc['meshes'][w[j]['mesh']]['primitives'][0];attr=prim['attributes'];m=inv@g.matrix(w[parent_id]);raw=g.accessor(attr['POSITION']);p=raw@m[:3,:3].T+m[:3,3];n=g.accessor(attr['NORMAL'])@np.linalg.inv(m[:3,:3]);uv=g.accessor(attr['TEXCOORD_0']);f=g.accessor(prim['indices']).reshape(-1,3);labels=components(raw,f);mat=int(j==ids[1])
        groups.append((p,n,uv,f,labels,mat))
    charts=[]
    for mat,key in enumerate([4 if second else 0,2]):
        coords=np.concatenate([u for _,_,u,_,_,k in groups if k==mat]);im,chart=repeat_chart(g.picture({'index':key}).convert('RGB'),coords);charts.append(chart)
        a.materials.append({'name':'Racer paint' if mat==0 else 'Carbon weave','pbrMetallicRoughness':{'baseColorTexture':a.image(rgba_png(im)),'metallicFactor':.08,'roughnessFactor':.64}})
    a.part('Racer frame','body')
    for j,(p,n,uv,f,labels,mat) in enumerate(groups):
        lo,extent,wh=charts[mat];uv=(uv*wh-lo)/extent;static=[];rotors=defaultdict(list);hubs={}
        for k in np.unique(labels):
            faces=f[labels==k];v=p[faces.ravel()];c=center(v);span=np.ptp(v,axis=0);motor=(int(np.sign(c[0])),int(np.sign(c[2])))
            if j==0 and len(faces) in (302,110):
                rotors[motor].append(faces)
                if len(faces)==110:hubs[motor]=c
            elif span.max()>=40 or j==1:static.append(faces) # subpixel fasteners and enclosed electronics do not mark the frame outline
        a.add('Racer frame',p,n,uv,np.concatenate(static),mat,[550,220,730][j])
        if j==0:
            if len(rotors)!=4 or len(hubs)!=4:raise ValueError('source rotor selections changed')
            for (sx,sz),blades in sorted(rotors.items()):
                name=('Forward' if sz>0 else 'Rear')+' rotor '+('L' if sx<0 else 'R');a.part(name,'rotor',hubs[sx,sz],[0,sx*sz,0],sx);a.add(name,p,n,uv,np.concatenate(blades),mat,125)
    # Omit only the six-triangle translucent cover: the modeled, textured
    # camera remains. Nothing translucent is converted into an opaque blocker.
    return a.save(.63,.025)


def main():
    for path,want in PIN.items():
        if hashlib.sha256((RAW/path).read_bytes()).hexdigest()!=want:raise ValueError('source hash mismatch: '+path)
    rigs=[scout(),wildfire(),zephyr(),racer(False),racer(True)]
    (SHELF/'rigs.json').write_text(json.dumps(rigs,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    files=sorted([*RAW.rglob('*'),*SHELF.glob('*.glb'),SHELF/'rigs.json',SHELF/'sources.json',*SHELF.glob('*.txt')])
    (SHELF/'SHA256SUMS').write_text(''.join(hashlib.sha256(p.read_bytes()).hexdigest()+'  '+p.relative_to(SHELF).as_posix()+'\n' for p in files if p.is_file()),encoding='ascii')


if __name__=='__main__':main()
