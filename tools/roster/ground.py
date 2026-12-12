"""Rebuild all ground GLBs/rigs offline. Run python -B tools/roster/ground.py
from any directory (Python + NumPy/SciPy/Pillow + Node, vendored meshoptimizer).
Then python -B tools/roster/ground_review.py for the source inspection sheet.
"""
from ground_fits import *
from import_atlas import pipe
from import_treads import BeltPath
from PIL import Image
from functools import lru_cache
import copy, hashlib, io, json, struct
# Current game units, calibrated against the existing M1's 1.94-unit hull.
GAME_SCALE = 1.94 / 3.8

# These descriptions ship with the playable editions, including the workshop
# and ground_finish passes applied after these intermediate GLBs are prepared.
ASSIGNMENTS={
 'type98':[('Tank','China','type98','Risama’s T98 exterior with faded olive paint, a rear travel trunk and a strapped bedroll. Chinese family stand-in, not a Type 99A reconstruction.')],
 't90':[('Tank','Russia','t90','T-90 family workshop exterior with aged enamel and paired rear luggage. Not a verified T-90A subvariant.')],
 't72':[('Tank','Iran','t72','T-72 family exterior with weathered sandstone paint, ribbed travel cases and linen. Family proxy for Karrar, not a Karrar model.')],
 'lys':[
     ('Artillery','NATO','lys','Belgian Lys memorial scan with blue-grey paint, hard panniers and a single tan roll. M109 class proxy, variant unverified. Repainted rolling gear from the T-90 art.'),
     ('Artillery','Iran','lys-ochre','Belgian Lys memorial scan with sun-faded ochre paint, long canvas side bundles and mixed front luggage. Raad-2 class proxy, not an Iranian scan. Repainted rolling gear from the T-90 art.'),
 ],
 'msta':[
     ('Artillery','Russia','msta','2S19 Msta-S exterior with muted earth mottling, twin russet bedrolls and brass-edged trim. Fictional Fieldglass finish.'),
     ('Artillery','China','msta-olive','2S19 Msta-S exterior with jade-green paint, paired ivory-striped travel trunks and a crosswise rear roll. Class proxy for PLZ-05, not a Chinese vehicle model.'),
 ],
 'humvee':[('Jammer','NATO','humvee-signal','Humvee-family light truck in dusty sand with smoked glazing, door steps and a sloping luggage rack. Fictional NATO signal carrier with a separately licensed dish.')],
 'komodo':[('Jammer','China','komodo-signal','Pindad Komodo 4×4 in muted green with a two-piece bonnet finish, roof luggage and smoked glass. Indonesian class proxy with a separately licensed dish, not a PLA variant.')],
 'ural':[('Jammer','Russia','ural-signal','Ural-4320-31 6×6 with sage enamel, strapped canvas and a bedroll above the cab. Fictional Russian signal carrier with a separately licensed dish.')],
 'gaz':[('Jammer','Iran','gaz-signal','GAZ-66 4×4 cab-over with warm canvas, cool glazing and a chestnut roof trunk. Class proxy with a separately licensed dish, not an Iranian equipment variant.')],
}

@lru_cache(None)
def original(k):return Glb(SHELF/'originals'/f'{k}.glb')

def merge(ss):
    verts=[];faces=[];start=0
    for s in ss:
        v=np.column_stack([s.position,s.normal,s.uv]);verts.append(v);faces.append(s.faces+start);start+=len(v)
    v,ii=np.unique(np.round(np.vstack(verts),8),axis=0,return_inverse=True);f=ii.ravel()[np.vstack(faces)];ok=np.linalg.norm(np.cross(v[f[:,1],:3]-v[f[:,0],:3],v[f[:,2],:3]-v[f[:,0],:3]),axis=1)>1e-12
    return Surface(v[:,:3],v[:,3:6],v[:,6:],f[ok],ss[0].material)

def wrap_uv(s):
    # Move complete islands by integer repeat first. Split only genuine boundary
    # crossings; interpolating modulo UVs would paint stripes across the hull.
    if s.uv.min()>=-1e-6 and s.uv.max()<=1.000001:s.uv=np.clip(s.uv,0,1);return s
    verts=np.column_stack((s.position,s.normal,s.uv));vt=[];ft=[];start=0
    for face in s.faces:
        v=verts[face];lo=np.floor(v[:,6:].min(0)+1e-6).astype(int);hi=np.maximum(lo,np.ceil(v[:,6:].max(0)-1e-6).astype(int)-1)
        for y in range(lo[1],hi[1]+1):
            for x in range(lo[0],hi[0]+1):
                p=list(v)
                for j,d,edge in ((6,1,x),(6,-1,x+1),(7,1,y),(7,-1,y+1)):
                    if not p:break
                    a=p[-1];q=[]
                    for b in p:
                        da=(a[j]-edge)*d;db=(b[j]-edge)*d
                        if (da<0)!=(db<0):q.append(a+(b-a)*da/(da-db))
                        if db>=0:q.append(b)
                        a=b
                    p=q
                if len(p)>=3:
                    p=np.array(p);p[:,6:]=np.clip(p[:,6:]-[x,y],0,1);vt.append(p);ft.extend([[start,start+j,start+j+1] for j in range(1,len(p)-1)]);start+=len(p)
    v=np.vstack(vt);return Surface(v[:,:3],v[:,3:6],v[:,6:],np.array(ft),s.material)

def deck_y(group,x,z):
    heights=[]
    for _,s in group:
        q=s.position[s.faces];a,b,c=q.transpose(1,0,2);b=b-a;c=c-a;dx=x-a[:,0];dz=z-a[:,2];cross=b[:,0]*c[:,2]-b[:,2]*c[:,0];ok=abs(cross)>1e-12;den=np.where(ok,cross,1);u=(dx*c[:,2]-dz*c[:,0])/den;v=(dz*b[:,0]-dx*b[:,2])/den;inside=ok&(u>=0)&(v>=0)&(u+v<=1)
        if inside.any():heights.extend((a[:,1]+b[:,1]*u+c[:,1]*v)[inside])
    return max(heights)

class PathFit(BeltPath):
    def __init__(self,s):
        # The outer envelope interpolates gaps BETWEEN actual individual shoes.
        # Sampling a bare ray in such gaps is not a measurement of zero thickness.
        yz=s.position[:,1:];self.center=(yz.max(0)+yz.min(0))*.5;hull=yz[ConvexHull(yz).vertices]-self.center;self.count=512
        angle=np.arctan2(hull[:,1],hull[:,0]);order=angle.argsort();theta=np.arange(self.count)*2*np.pi/self.count;angles=np.r_[angle[order]-2*np.pi,angle[order],angle[order]+2*np.pi];points=np.tile(hull[order],(3,1));j=np.searchsorted(angles,theta);a=points[j-1];b=points[j];e=b-a;ray=np.stack((np.cos(theta),np.sin(theta)),1);cross=lambda a,b:a[:,0]*b[:,1]-a[:,1]*b[:,0];r=cross(a,e)/cross(ray,e);self.path=self.center+ray*r[:,None];self.arc=np.r_[0,np.cumsum(np.linalg.norm(np.roll(self.path,-1,0)-self.path,axis=1))];self.length=self.arc[-1];t=np.roll(self.path,-1,0)-np.roll(self.path,1,0);self.tangent=t/np.linalg.norm(t,axis=1,keepdims=True)

class Writer:
    def __init__(self):
        self.b=bytearray();self.d={'asset':{'version':'2.0','generator':'Fieldglass offline exterior art cook'},'scene':0,'scenes':[{'nodes':[]}],'nodes':[],'meshes':[],'materials':[],'textures':[],'images':[],'buffers':[{}],'bufferViews':[],'accessors':[]};self.mat={};self.pics={}
    def view(self,data):
        self.b+=b'\0'*(-len(self.b)%4);start=len(self.b);self.b.extend(data);a=self.d['bufferViews'];a.append({'buffer':0,'byteOffset':start,'byteLength':len(data)});return len(a)-1
    def accessor(self,array,dtype,kind,code,limits=False):
        a=np.ascontiguousarray(array,dtype);acc={'bufferView':self.view(a.tobytes()),'componentType':code,'count':len(a),'type':kind}
        if limits:acc.update(min=a.min(0).tolist(),max=a.max(0).tolist())
        self.d['accessors'].append(acc);return len(self.d['accessors'])-1
    def picture(self,k,t,which,m):
        key=(k,t['index'],which);g=original(k)
        if key not in self.pics:
            im=g.picture(t).convert('RGB');im.thumbnail((1024,1024),Image.Resampling.LANCZOS)
            if which=='base' and m.get('emissiveTexture'):
                e=np.array(g.picture(m['emissiveTexture']).convert('RGB').resize(im.size),float)/255;rgb=np.array(im,float)/255;im=Image.fromarray(np.uint8(np.clip((rgb**2.2+e**2.2*np.array(m.get('emissiveFactor',[0,0,0])))**(1/2.2),0,1)*255))
            f=io.BytesIO();im.save(f,'PNG',compress_level=6);data=f.getvalue();self.d['images'].append({'mimeType':'image/png','bufferView':self.view(data)});self.pics[key]=len(self.d['textures']);self.d['textures'].append({'source':len(self.d['images'])-1})
        return {**{a:v for a,v in t.items() if a not in ('index','extensions','texCoord')},'index':self.pics[key]}
    def material(self,k,i):
        if (k,i) not in self.mat:
            src=original(k).material(i);m={'name':k+'_'+src.get('name',str(i))};p=copy.deepcopy(src.get('pbrMetallicRoughness',{}));
            for field,kind in [('baseColorTexture','base'),('metallicRoughnessTexture','orm')]:
                if field in p:p[field]=self.picture(k,p[field],kind,src)
            if src.get('alphaMode')=='BLEND':
                # Opaque exterior glazing; interior/emissive rendering is not part of the game art brief.
                p['baseColorFactor']=[.12,.16,.18,1] if k in ('gaz','komodo','ural') else [*p.get('baseColorFactor',[1]*4)[:3],1]
            if k=='t72':
                # The original maps encode shaded neutral plaster. Retain the
                # painted surface variation and give the game adaptation an olive-sand finish.
                p['baseColorFactor']=[.42,.40,.22,1]
            if k=='t90' and i==2:
                # Authored zero-reflectance rims also cover the wheel hubs:
                # raise to dark rubber just enough to reveal their modeled relief.
                p['baseColorFactor']=[.047,.050,.042,1]
            m['pbrMetallicRoughness']=p
            for field,kind in [('normalTexture','normal'),('occlusionTexture','orm')]:
                if field in src:m[field]=self.picture(k,src[field],kind,src)
            self.mat[k,i]=len(self.d['materials']);self.d['materials'].append(m)
        return self.mat[k,i]
    def node(self,name,pieces):
        prim=[]
        for mat,s in pieces:
            f=s.faces.ravel();idx=self.accessor(f,'<u4' if f.max()>65535 else '<u2','SCALAR',5125 if f.max()>65535 else 5123);norm=s.normal/np.maximum(np.linalg.norm(s.normal,axis=1,keepdims=True),1e-12)
            a={'POSITION':self.accessor(s.position,'<f4','VEC3',5126,True),'NORMAL':self.accessor(norm,'<f4','VEC3',5126),'TEXCOORD_0':self.accessor(s.uv,'<f4','VEC2',5126)};prim.append({'attributes':a,'indices':idx,'material':mat})
        i=len(self.d['nodes']);self.d['scenes'][0]['nodes'].append(i);self.d['nodes'].append({'name':name,'mesh':i});self.d['meshes'].append({'name':name,'primitives':prim})
    def save(self,path,tint):
        d=copy.deepcopy(self.d);d['buffers'][0]['byteLength']=len(self.b)
        for m in d['materials']:
            if tint and m['name'].startswith(('lys_','msta_Tex_0030')):
                p=m['pbrMetallicRoughness'];p['baseColorFactor']=list(np.asarray(p.get('baseColorFactor',[1]*4))*[*tint,1])
        j=json.dumps(d,separators=(',',':')).encode();j+=b' '*(-len(j)%4);b=bytes(self.b)+b'\0'*(-len(self.b)%4);path.write_bytes(struct.pack('<4sII',b'glTF',2,28+len(j)+len(b))+struct.pack('<I4s',len(j),b'JSON')+j+struct.pack('<I4s',len(b),b'BIN\0')+b)


def cook(key,assn):
    groups,basis,target,ring,hinge=assign(key)
    w=Writer();parts=[];body=np.vstack([s.position@basis for _,s in groups['Body']])
    lo,hi=body.min(0),body.max(0);scale=target*GAME_SCALE/(hi[2]-lo[2])
    bottom=min(s.position[:,1].min() for group in groups.values() for _,s in group)
    origin=(lo+hi)*.5;origin[1]=bottom
    fit=lambda p:(np.asarray(p)@basis-origin)*scale
    for n,ss in groups.items():groups[n]=[(k,transform(s,basis*scale,-origin*scale)) for k,s in ss]
    vehicle=assn[0][0]=='Jammer'
    if vehicle:
        z={'humvee':-.35,'komodo':-.51,'gaz':-.65,'ural':-.72}[key]*GAME_SCALE
        mount=np.array([0,deck_y(groups['Body'],0,z),z])
        s=list(surfaces(original('dish')))[0][1]
        q={'humvee':.0091,'komodo':.0102,'gaz':.0113,'ural':.0119}[key]*GAME_SCALE
        orientation=spin({'humvee':-54,'komodo':-8,'gaz':-25,'ural':-38}[key])
        groups['Dish']=[('dish',transform(s,orientation*q,mount-np.array([11.,-.092,-5.8])@orientation*q))]
    front=max(max(bounds(s)[1,2] for _,s in v) for n,v in groups.items() if n.startswith('Wheel'))
    for name,ss in groups.items():
        sourcepoints=np.vstack([s.position for _,s in ss]);lo=sourcepoints.min(0);hi=sourcepoints.max(0);p=(lo+hi)*.5;side=-1 if p[0]<0 else 1;joint='steer' if vehicle and name.startswith('Wheel') and abs(hi[2]-front)<.04 else 'wheel' if name.startswith('Wheel') else 'track' if name.startswith('Track') else 'aerial' if name.startswith('Aerial') else name.lower()
        if joint=='body':p=np.zeros(3)
        if joint=='dish':p=mount
        if joint=='aerial':p=sourcepoints[sourcepoints[:,1].argmin()].copy()
        if joint=='turret':p=fit(ring)
        if joint=='gun':p=fit(hinge)
        info={'node':name,'joint':joint,'pivot':np.round(p,6).tolist()}
        if joint in ('track','wheel','steer'):info['side']=side
        if joint=='aerial':info['parent']='Turret';info['axis']=[1,0,0]
        if joint=='gun':info['parent']='Turret'
        bymat=defaultdict(list)
        for k,s in ss:
            src=original(k).material(s.material);pt=src.get('pbrMetallicRoughness',{});is_map=any(x in pt for x in ('baseColorTexture','metallicRoughnessTexture')) or 'normalTexture' in src
            if not is_map:s.uv=np.zeros_like(s.uv)
            bymat[w.material(k,s.material)].append(wrap_uv(s))
        budget={'body':4300,'turret':3800,'gun':1000,'dish':1450,'steer':490,'wheel':205 if not vehicle else 490,'aerial':90,'track':1300}[joint];pieces=[];total=sum(len(s.faces) for v in bymat.values() for s in v)
        for mat,group in bymat.items():
            s=merge(group);lim=max(12,round(budget*len(s.faces)/total));
            if len(s.faces)>lim:
                idx=np.frombuffer(pipe('simplify',s.position,s.normal,s.uv,s.faces,lim),'<u4').reshape(-1,3);s=part(Surface(s.position,s.normal,s.uv,idx,mat),slice(None))
            if len(s.faces):pieces.append((mat,s))
        if not pieces:raise ValueError(f'Empty art selection {key} {name}')
        if joint=='track':
            path=PathFit(merge([s for _,s in pieces]));cycle={'type98':.092,'t90':.330,'t72':1.41,'msta':.17,'lys':.33*.865}[key]*scale
            for frame in range(4):
                id=name+str(frame);posed=[]
                for mat,s in pieces:
                    pos,norm=path.pose(s.position,s.normal,frame*cycle/4);pos[:,1]=np.maximum(0,pos[:,1]);posed.append((mat,Surface(pos,norm,s.uv,s.faces,s.material)))
                w.node(id,posed);parts.append({**info,'node':id,'frame':frame,'frames':4,'cycle':round(cycle,7)})
        else:w.node(name,pieces);parts.append(info)
    rows=[]
    for kind,faction,stem,depiction in assn:
        path=SHELF/'rigs'/(stem+'.glb');tints={'lys-ochre':[1,.80,.58],'msta-olive':[.73,.94,.70]};w.save(path,tints.get(stem));extra=['dish'] if vehicle else ['t90'] if key=='lys' else []
        rows.append(dict(kind=kind,factions=[faction],asset=path.relative_to(ROOT).as_posix(),depiction=depiction,credit=key,additionalCredits=extra,parts=parts));print(stem,len(parts),path.stat().st_size,flush=True)
    return rows

if __name__=='__main__':
    src=json.loads((SHELF/'sources.json').read_text(encoding='utf8'));rows=[]
    for key in set(ASSIGNMENTS)|{'dish'}:
        rec=src[key];assert hashlib.sha256((ROOT/rec['original']).read_bytes()).hexdigest()==rec['sha256'] and hashlib.sha256((ROOT/rec['record']).read_bytes()).hexdigest()==rec['record_sha256'],key
    for key,items in ASSIGNMENTS.items():rows.extend(cook(key,items))
    (SHELF/'rigs.json').write_text(json.dumps(rows,indent=2,ensure_ascii=False)+'\n',encoding='utf8')
