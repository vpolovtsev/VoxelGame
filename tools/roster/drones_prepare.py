"""Fit licensed exterior art to the Fieldglass rigid-part interchange.

From the repo root: python -B tools/roster/drones_prepare.py
Requires Python, NumPy, Pillow, and Node. Uses only retained originals and the
repo's MIT meshoptimizer. No simulator, network, modeling service, or animation
clip download. Input positions are visual art coordinates, not physical data.
"""
from collections import defaultdict
from pathlib import Path
import hashlib
import json
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET

import numpy as np
from PIL import Image

import drones_finish as finish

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
    # Retain the oriented donor shell. Flipping a whole triangle to match a
    # displaced shading normal opens pinholes in the thin wing and arm edges.
    # Reface only the dissenting corners, preserving adjacent smooth fans.
    a,b,c=p[f].transpose(1,0,2)
    face=norm(np.cross(b-a,c-a))
    valid=np.any(face!=0,axis=1)
    f=f[valid];face=face[valid]
    t,k=np.nonzero(np.einsum('ijk,ik->ij',n[f],face)<.02)
    if len(t):
        old=f[t,k]
        f[t,k]=len(p)+np.arange(len(old))
        p=np.vstack((p,p[old]));n=np.vstack((n,face[t]));uv=np.vstack((uv,uv[old]))
    return p,n,uv,f


class Art:
    def __init__(self,key,subject,kind,factions,depiction):
        self.key,self.subject,self.kind,self.factions,self.depiction = key,subject,kind,factions,depiction
        self.mesh = defaultdict(list);self.parts={}

    def part(self, name, joint, pivot=None, axis=None, side=None):
        self.parts[name] = dict(node=name,joint=joint)
        if pivot is not None:self.parts[name]['pivot'] = np.array(pivot)
        if axis is not None:self.parts[name]['axis'] = norm(np.array(axis))
        if side is not None:self.parts[name]['side'] = int(side)

    def add(self,name,p,n,uv,f,target):
        self.mesh[name].append(reduce_mesh(p,n,uv,f,target))

    def fit(self,width,base):
        # Uniform radius fit; no individual node AABB scaling. Pivots and normals
        # stay in the common neutral world basis consumed by the rigid renderer.
        v=np.concatenate([s[0] for group in self.mesh.values() for s in group]);o=center(v);o[1]=v[:,1].min();scale=width/np.ptp(v[:,0]);lift=[0,base,0]
        for name,group in self.mesh.items():
            for i,(p,n,uv,f) in enumerate(group):
                group[i]=((p-o)*scale+lift,n,uv,f)
            j=self.parts[name]
            if 'pivot' in j:j['pivot']=((j['pivot']-o)*scale+lift).round(8).tolist()
            if 'axis' in j:j['axis']=j['axis'].round(8).tolist()

    def save(self,images):
        material={'name':'Fieldglass '+self.subject,'pbrMetallicRoughness':{
            'baseColorTexture':{'index':0},'metallicRoughnessTexture':{'index':1}},
            'occlusionTexture':{'index':1},'normalTexture':{'index':2}}
        attrs=Glb(RAW/self.key/'original.glb').doc['asset']['extras'] if self.key!='zephyr' else {
            'author':'Cole Biesemeyer and Nate Koenig / Open Robotics','title':'Zephyr Delta Wing',
            'source':'https://app.gazebosim.org/OpenRobotics/fuel/models/Zephyr%20Delta%20Wing','license':'CC0-1.0'}
        d={'asset':{'version':'2.0','generator':'Fieldglass offline drone donor fit','extras':attrs},'scene':0,
           'scenes':[{'nodes':[]}],'nodes':[],'meshes':[],'materials':[material],'bufferViews':[],'accessors':[]}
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
        d['images']=[{'bufferView':view(data),'mimeType':'image/png'} for data in images]
        d['textures']=[{'source':i} for i in range(len(images))]
        for name in self.parts:
            prims=[]
            for p,n,uv,f in self.mesh[name]:
                attr={'POSITION':acc(p,'VEC3',5126,True),'NORMAL':acc(n,'VEC3',5126),'TEXCOORD_0':acc(uv,'VEC2',5126)}
                prims.append({'attributes':attr,'material':0,'indices':acc(f.ravel(),'SCALAR',5123)})
            d['scenes'][0]['nodes'].append(len(d['nodes']));d['nodes'].append({'mesh':len(d['meshes']),'name':name});d['meshes'].append({'name':name,'primitives':prims})
        d['buffers']=[{'byteLength':len(buf)}];buf.extend(bytes((-len(buf))%4));jc=json.dumps(d,separators=(',',':')).encode();jc+=b' '*((-len(jc))%4)
        dest=SHELF/(self.subject+'.glb');dest.write_bytes(struct.pack('<4sII',b'glTF',2,28+len(jc)+len(buf))+struct.pack('<I4s',len(jc),b'JSON')+jc+struct.pack('<I4s',len(buf),b'BIN\0')+buf)
        print(f'{dest.name}: {sum(len(s[3]) for g in self.mesh.values() for s in g)} triangles')
        return {'kind':self.kind,'factions':self.factions,'asset':dest.relative_to(ROOT).as_posix(),'credit':self.key,'depiction':self.depiction,'parts':list(self.parts.values())}


def scout():
    a=Art('twinboom','scout-twinboom','Recon',['NATO','Iran'],
          "Shivansh Singh's twin-boom artwork with its black wing bands, a sculpted cover and weathered double cuffs (NATO) or clay chevrons (Iran). Fictional survey editions, not national airframes.")
    g=Glb(RAW/a.key/'original.glb')
    a.part('Scout shell','body')
    for s in g.surfaces():
        name='Scout shell'
        if s.node==6:
            name='Rear propeller';labels=components(s.position,s.faces);hub=s.position[s.faces[labels==1].ravel()];a.part(name,'prop',center(hub),[0,0,1])
        a.add(name,s.position,s.normal,s.uv,s.faces,1000)
    a.fit(1.07,.035)
    maps=[g.picture({'index':i}) for i in range(3)]
    return a.save(finish.twin(a.mesh['Scout shell'],a.mesh['Rear propeller'],maps))


def wildfire():
    a=Art('wildfire','scout-vtail','Recon',['China','Russia'],
          "Amadaraju's civilian wildfire survey glider with a jade wedge and narrow crest (China) or frost panels and a raised saddle (Russia). Fictional V-tail editions; the source depicts no exposed propeller.")
    g=Glb(RAW/a.key/'original.glb');prim=g.doc['meshes'][0]['primitives'][0]
    tint=g.accessor(prim['attributes'].pop('COLOR_0'));assert np.all(tint==tint[0])
    a.part('V-tail survey glider','body');g.doc['nodes'][0].pop('matrix')  # remove display tilt
    for s in g.surfaces():
        # Raw lateral axis Z; the long V tail is at +X, nose at -X.
        basis=np.array([[0,0,1],[0,1,0],[-1,0,0]])
        labels=components(s.position,s.faces)
        for part,target in enumerate((980,680,205,205)):
            f=s.faces[labels==part]
            if part==0:
                # Closed CAD segments meet at two duplicated internal disks.
                # Strip both walls before decimation, not the exposed end cap.
                station=s.position[f,0]
                f=f[(np.ptp(station,axis=1)>0)|(station[:,0]>1500)]
            used,idx=np.unique(f,return_inverse=True)
            p=s.position[used]@basis.T;n=s.normal[used]@basis.T
            if part==0:
                # At player scale the rear strip is thinner than one pixel.
                # Widen its profile toward the tail so the V reads as attached.
                t=np.clip((-p[:,2]-805)/135,0,1)
                width=1+.56*t
                n[:,0]/=width
                n[:,2]+=np.where((t>0)&(t<1),.56/135*p[:,0]*n[:,0],0)
                p[:,0]*=width
            elif part==1:
                # Roll up and narrow the original squared outer tips. Apply
                # the inverse transpose of the same bend to the smooth normals.
                x=p[:,0]/1143
                roll=x**4; slope=4*x**3/1143
                sweep=.23*(p[:,2]+240)+20
                p[:,2]-=sweep*roll;p[:,1]+=24*roll
                n[:,2]/=1-.23*roll
                n[:,0]+=slope*(sweep*n[:,2]-24*n[:,1])
            elif part>=2:
                # The two V leaves in the display scene are offset laterally
                # and vertically. Seat their common seam on the boom.
                p[:,0]+=5.312
                p[:,1]+=2.324 if part==2 else -2.324
            a.add('V-tail survey glider',p,n,s.uv[used],idx.reshape(-1,3),target)
    a.fit(1.10,.035)
    return a.save(finish.survey(a.mesh['V-tail survey glider']))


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
    xyz=src[mesh.find('{*}vertices/{*}input').get('source')[1:]][corners[:,inputs['VERTEX'][0]]]
    n=src[inputs['NORMAL'][1]][corners[:,inputs['NORMAL'][0]]]
    triangles=[];offset=0
    for c in np.fromstring(poly.findtext('{*}vcount'),dtype=int,sep=' '):
        v=xyz[offset:offset+c];normal=np.cross(v,np.roll(v,-1,axis=0)).sum(0);keep=np.arange(3)!=np.argmax(abs(normal));flat=v[:,keep];area=np.sum(flat[:,0]*np.roll(flat[:,1],-1)-flat[:,1]*np.roll(flat[:,0],-1));tris=list(ears(flat))
        for t in tris:triangles.append([offset+i for i in (t if area>0 else t[::-1])])
        offset+=c
    # The racing chevrons and their repeated islands are superseded by the
    # skin projection after the whole model is in its common rest space.
    return xyz,n,np.zeros((len(xyz),2)),np.array(triangles)


def zephyr():
    a=Art('zephyr','loiter-delta','Loiter',['NATO','China','Russia','Iran'],
          "Open Robotics' civilian Zephyr flying wing with a molded cover and worn double cuffs (NATO), jade wedges (China), frost panels (Russia) or clay chevrons (Iran). Fictional paint editions, not replicas.")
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
            a.add(name,p,n,uv,f,1500)
        for child in node.findall('{*}node'):walk(child,world)
    for node in tree.findall('.//{*}library_visual_scenes/{*}visual_scene/{*}node'):walk(node,np.eye(4))
    a.fit(.98,.035)
    return a.save(finish.delta(a.mesh))


def repeat_chart(im,uv):
    # Retain the source repeat sampling exactly, including UV islands partly
    # across a texture edge. Crop at integral texel boundaries, not UV modulo.
    w,h=im.size;wh=np.array([w,h]);lo=np.minimum(np.floor(uv.min(0)*wh).astype(int),[0,0]);hi=np.maximum(np.ceil(uv.max(0)*wh).astype(int),wh)
    x=np.arange(lo[0],hi[0])%w;y=np.arange(lo[1],hi[1])%h
    extent=hi-lo;return Image.fromarray(np.asarray(im)[y[:,None],x]),(lo,extent,wh)


def racer(g,second,charts,cover,images):
    stem='ember' if second else 'violet'
    skin=('a narrow jade crest (China) or arched sandstone cover (Iran)' if second else
          'a stepped blue-grey cover (NATO) or high shale-blue saddle (Russia)')
    a=Art('racing-duo','fpv-'+stem,'FPV',['China','Iran'] if second else ['NATO','Russia'],
          f"Pedro B. Goulart's civilian quad with worn webbing, inset enamel and {skin}. Fictional racing editions.")
    w=g.doc['nodes'];ids=[10,11,13] if second else [4,5,7];parents=[9,9,12] if second else [3,3,6]
    # Each half of the artist's display is posed separately. Invert only its
    # parent display transform; retain the relative fit of asymmetric details.
    inv=np.linalg.inv(g.matrix(w[parents[0]]));groups=[]
    for j,parent_id in zip(ids,parents):
        prim=g.doc['meshes'][w[j]['mesh']]['primitives'][0];attr=prim['attributes'];m=inv@g.matrix(w[parent_id]);raw=g.accessor(attr['POSITION']);p=raw@m[:3,:3].T+m[:3,3];n=g.accessor(attr['NORMAL'])@np.linalg.inv(m[:3,:3]);uv=g.accessor(attr['TEXCOORD_0']);f=g.accessor(prim['indices']).reshape(-1,3);labels=components(raw,f);mat=int(j==ids[1])
        groups.append((p,n,uv,f,labels,mat))
    # Identical UV extents in the staged pair; each gets its own painted
    # resin islands, and both draw the same repeating carbon weave.
    a.part('Racer frame','body')
    for j,(p,n,uv,f,labels,mat) in enumerate(groups):
        rect,(lo,extent,wh)=charts[2 if mat else second]
        uv=(rect[:2]+(uv*wh-lo)/extent*rect[2:])/finish.EDGE
        static=[];rotors=defaultdict(list);hubs={}
        for k in np.unique(labels):
            faces=f[labels==k];v=p[faces.ravel()];c=center(v);span=np.ptp(v,axis=0);motor=(int(np.sign(c[0])),int(np.sign(c[2])))
            if j==0 and len(faces) in (302,110):
                rotors[motor].append(faces)
                if len(faces)==110:hubs[motor]=c
            elif j==2 and k in (15,16,17,24,30,31,34,36):
                # Keep the full camera shell and the rear stem's narrow neck.
                a.add('Racer frame',p,n,uv,faces,80 if k==30 else len(faces))
            elif j==2 and k==32:
                a.add('Racer frame',p,n,uv,faces,56)
            elif span.max()>=40 or j==1:static.append(faces)
        a.add('Racer frame',p,n,uv,np.concatenate(static),[760,800,540][j])
        if j==0:
            if len(rotors)!=4 or len(hubs)!=4:raise ValueError('source rotor selections changed')
            for (sx,sz),blades in sorted(rotors.items()):
                name=('Forward' if sz>0 else 'Rear')+' rotor '+('L' if sx<0 else 'R')
                a.part(name,'rotor',hubs[sx,sz],[0,sx*sz,0],sx)
                a.add(name,p,n,uv,np.concatenate(blades),216)
    # Omit only the six-triangle translucent cover: the modeled, textured
    # camera remains. Nothing translucent is converted into an opaque blocker.
    a.fit(.63,.025)
    a.mesh['Racer frame'].append(cover)
    return a.save(images)


def racing_pair():
    g=Glb(RAW/'racing-duo/original.glb')
    charts=[];tiles=[]
    for tex,nodes,rect in ((0,(4,7),(4,4,112,112)),(4,(10,13),(124,4,112,112)),(2,(5,11),(5,127,72,102))):
        coords=[]
        for j in nodes:
            attrs=g.doc['meshes'][g.doc['nodes'][j]['mesh']]['primitives'][0]['attributes']
            coords.append(g.accessor(attrs['TEXCOORD_0']))
        tile,bounds=repeat_chart(g.picture({'index':tex}).convert('RGB'),np.concatenate(coords))
        tiles.append(tile);charts.append((rect,bounds))
    chart=finish.quad_maps(tiles[:2],tiles[2])
    covers=[finish.quad_cover(chart,second) for second in (False,True)]
    images=chart.finish(317)
    return [racer(g,second,charts,covers[second],images) for second in (False,True)]


def main():
    for path,want in PIN.items():
        if hashlib.sha256((RAW/path).read_bytes()).hexdigest()!=want:raise ValueError('source hash mismatch: '+path)
    rigs=[scout(),wildfire(),zephyr(),*racing_pair()]
    (SHELF/'rigs.json').write_text(json.dumps(rigs,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    files=sorted([*RAW.rglob('*'),*SHELF.glob('*.glb'),SHELF/'rigs.json',SHELF/'sources.json',*SHELF.glob('*.txt')])
    (SHELF/'SHA256SUMS').write_text(''.join(hashlib.sha256(p.read_bytes()).hexdigest()+'  '+p.relative_to(SHELF).as_posix()+'\n' for p in files if p.is_file()),encoding='ascii')


if __name__=='__main__':main()
