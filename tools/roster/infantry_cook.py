"""Offline rigid fit of britdawgmasterfunk's RTS Mercenaries 1. Python 3, NumPy, Pillow.
Run from any directory: python -B tools/roster/infantry_cook.py . No web/Blender/runtime dependencies.
Source coordinates are measured on the garment (Y-up, +Z front). The GLB's X offsets just lay
four men side by side on the author's gallery shelf, so start from their shared local coordinates.
"""
import hashlib
import io
import json
import struct
from pathlib import Path
import numpy as np
from PIL import Image
import infantry_finish as finish
import infantry_drape as drape
from common import infantry_receipt

ROOT = Path(__file__).resolve().parents[2]
DOMAIN = ROOT / 'references/asset-library/roster/infantry'
ORIGINAL = DOMAIN / 'original/rts-mercenaries-1.glb'
SHA = '27c42335d4f9288ea4a3bc676d4082230015d7b8760d32977eb426a50db6821b'
KEY = 'britdawgmasterfunk-rts-mercenaries-1'
PACK_KEY = 'liam3d-rucksack'
PACK_SHA = '0d0932c9bb48092f1659bdaa88d505650976990ab52226da133febcfb5d37080'
SCALE = .074
FLOOR = -.06058502197265625
# Anatomical hinge centers, not bounding box centers, in the author's neutral A pose.
SOCKET = {'pelvis': (0,4.70,.10), 'spine': (0,4.85,.10), 'head': (0,7.84,.1),
          'thigh': (.52,4.37,.10), 'shin': (.76,2.76,.10), 'foot': (.89,.49,-.29),
          'upperarm': (.99,7.22,-.04), 'forearm': (1.94,6.40,-.25), 'hand': (2.82,5.72,.05)}
# Keep the artist's four different hand-painted outfits; none is a national uniform claim.
# Pack dimensions, scene-linear cloth dye and fictional garment cut.
VARIANTS = [('NATO',5,(.136,.166,.077),(.388,.311,.183),'sand-washed canvas, taped crown, staggered bellows pockets and a low turned collar'),
            ('China',6,(.120,.172,.072),(.211,.319,.158),'fern print, close-cut cover, stand collar and box-pleated pockets'),
            ('Russia',7,(.150,.148,.084),(.274,.297,.321),'slate twill, broad padded cover, deep storm collar and wide pocket flaps'),
            ('Iran',4,(.132,.160,.080),(.498,.336,.192),'wind-streaked ochre, long nape, diagonal neck folds and slanted pocket flaps')]

def game(p):
    return (np.asarray(p) - [0,FLOOR,0]) * SCALE

def parse(raw):
    assert raw[:4] == b'glTF'; n = struct.unpack_from('<I', raw, 12)[0]
    return json.loads(raw[20:20+n]), raw[n+28:]

def array(g,b,i):
    a = g['accessors'][i]; v = g['bufferViews'][a['bufferView']]
    dtype = np.dtype({5123:'<u2',5125:'<u4',5121:'u1',5126:'<f4'}[a['componentType']]); n = {'SCALAR':1,'VEC2':2,'VEC3':3}[a['type']]
    return np.ndarray((a['count'],n),dtype,b,a.get('byteOffset',0)+v.get('byteOffset',0),strides=(v.get('byteStride',dtype.itemsize*n),dtype.itemsize))

def mesh(g,b,j):
    q = g['meshes'][j]['primitives'][0]; a = q['attributes']
    row = np.column_stack([array(g,b,a[x]) for x in ['POSITION','NORMAL','TEXCOORD_0']]).astype(float)
    return row,array(g,b,q['indices']).reshape(-1,3).astype(np.int32)

def trim(row,tri,target):
    # Half-edge contractions only inside continuous charts: do not merge across a
    # UV seam, sharp crease or fold-away silhouette. Keep source UVs at surviving endpoints.
    while len(tri)>target:
        ed = np.sort(tri[:,[0,1,1,2,2,0]].reshape(-1,2),axis=1)
        ed,counts = np.unique(ed,axis=0,return_counts=True); border = np.unique(ed[counts==1]); ed=ed[counts==2]
        a,b = ed.T; costs = np.sum((row[a,:3]-row[b,:3])**2,axis=1); mask=np.isin(a,border)|np.isin(b,border)|(np.sum(row[a,3:6]*row[b,3:6],axis=1)<.84)
        reduced=np.arange(len(row));used=set(); k=0
        for e in np.argsort(np.where(mask,np.inf,costs),kind='stable'):
            if mask[e]: break
            x,y=ed[e];
            if x in used or y in used: continue
            star=tri[np.any(tri==y,axis=1)&~np.any(tri==x,axis=1)]
            old=row[star,:3];new=row[np.where(star==y,x,star),:3];na=np.cross(old[:,1]-old[:,0],old[:,2]-old[:,0]);nb=np.cross(new[:,1]-new[:,0],new[:,2]-new[:,0]);
            if np.any((na*nb).sum(1)<=.04*(na*na).sum(1)): continue
            used.update(np.unique(tri[np.any((tri==x)|(tri==y),axis=1)]));reduced[y]=x;k+=1
            if len(tri)-2*k <= target: break
        if not k: break
        tri=reduced[tri];tri=tri[(tri[:,0]!=tri[:,1])&(tri[:,1]!=tri[:,2])&(tri[:,2]!=tri[:,0])]
    return row[tri]

def split(tris,normal,at,bulge,*,rolled=True,cloth=True):
    """Cut triangles and interpolate their original UV/normal. Rounded mating ends stay
    inside the neighbor at rest; when flexed they fill the sleeve/trouser opening.
    Each source face contributes to only its own side(s), never a duplicate shell."""
    n=np.asarray(normal,dtype=float); n/=np.linalg.norm(n); offset=np.dot(at,n)
    dist=tris[:,:,:3]@n-offset
    positive=list(tris[(dist>=0).all(1)]);negative=list(tris[(dist<0).all(1)]); rings=[]
    for t,v in zip(tris[(dist.min(1)<0)&(dist.max(1)>=0)],dist[(dist.min(1)<0)&(dist.max(1)>=0)]):
        pp=[];mm=[];seam=[]
        for i in range(3):
            j=(i+1)%3; (pp if v[i]>=0 else mm).append(t[i]);
            if (v[i]>=0)!=(v[j]>=0):
                c=t[i]+(t[j]-t[i])*(v[i]/(v[i]-v[j]));pp.append(c);mm.append(c);seam.append(c)
        for poly,bag in [(pp,positive),(mm,negative)]:
            bag.extend([[poly[0],poly[i],poly[i+1]] for i in range(1,len(poly)-1)])
        if bulge and len(seam)==2:
            # Positive polygon already contains the boundary; the cap must run in reverse.
            idx=next(k for k,p in enumerate(pp) if p is seam[0]); a,c=seam
            if pp[(idx+1)%len(pp)] is c: a,c=c,a
            rings.append((a,c))
    if rings:
        center=np.array(at,dtype=float);center-=(center@n-offset)*n
        rings=np.asarray(rings)
        if cloth:
            drape.inlay(rings,center,n)
        for bag,axis,flip in [(positive,-n,False),(negative,n,True)]:
            for a,b in rings:
                if flip: a,b=b,a
                def hood(v,ratio,depth):
                    w=v.copy()
                    w[:3]=center+ratio*(v[:3]-center)+axis*(depth*bulge)
                    w[3:6]=ratio*v[3:6]+(1-ratio)*axis
                    if cloth:
                        w[6:]=finish.INLAY+ratio*(v[6:]-finish.INLAY)
                    return w
                tip=hood(a,0,1)
                if rolled:
                    c,d=hood(a,.62,.72),hood(b,.62,.72)
                    bag.extend(((a,b,c),(b,d,c),(c,d,tip)))
                else:
                    bag.append((a,b,tip))
    return np.asarray(positive),np.asarray(negative)

def tailor(row,tri,donor):
    chunks = {}
    # Keep the original whole-body reduction for the fitted lower body. The
    # dome's folded return and the face planes need their original contours;
    # give each sleeve its own allowance rather than losing the shoulder to
    # dense wrist detail. The contractions never move a panel's shared edge.
    t = trim(row,tri,2450)
    recut = drape.COVER+drape.SLEEVE[-1]+drape.SLEEVE[1]
    sleeves = [trim(row,tri[drape.panels(donor,boxes)],174) for boxes in drape.SLEEVE.values()]
    t = np.concatenate((t[~drape.panels(t,recut)],donor[drape.panels(donor,drape.COVER)],*sleeves))
    head,t,neck = drape.unpick(t,drape.PORTRAIT)
    chunks['head',0] = np.concatenate((head,drape.lining(neck,[0,7.55,.10],[0,-1,0],True)))
    # The waistband hides a shallow tuck. Keep the cut and both depths,
    # spending the buried intermediate rings on visible folds instead.
    chest,below = split(t,[0,1,0],SOCKET['spine'],.34,rolled=False)
    lining = [drape.lining(neck,[0,8.115,.12],[0,1,0])]
    for s in (-1,1):
        shoulder,elbow,wrist = (np.array(SOCKET[k])*[s,1,1] for k in ('upperarm','forearm','hand'))
        arm,chest,edges = drape.unpick(chest,drape.SLEEVE[s])
        hand,chest,cuff = drape.unpick(chest,drape.GLOVE[s])
        armhole = edges[abs(edges[:,0,0])<1.5]
        lining.append(drape.lining(armhole,shoulder+[s*.215,-.11,.046],[s,0,0],roll=True,cloth=True))
        drape.sleeve_ease(arm,s,elbow,wrist)
        fore,upper = split(arm,[s,-.80,0],elbow,.276)
        facing = drape.lining(armhole,shoulder-[s*.409,.11,-.046],[-s,0,0],cloth=True)
        chunks['upperarm',s] = np.concatenate((upper,facing))
        drape.armscye(chunks['upperarm',s],s)
        axis = finish.unit(wrist-elbow)
        chunks['forearm',s] = np.concatenate((fore,drape.lining(cuff,wrist+.139*axis,axis)))
        chunks['hand',s] = np.concatenate((hand,drape.lining(cuff,wrist-.176*axis,-axis)))
    chunks['spine',0] = np.concatenate((chest,*lining))
    # Split through the trouser crotch before cutting each hip. The crotch edge lies
    # inside the fabric; the outside of the hip and waistband remain continuous.
    right,left=split(below,[1,0,0],[.003,4.37,.10],0)
    hips=[]
    for s,half in [(-1,left),(1,right)]:
        hip,leg=split(half,[-s*.20,1,0],np.array(SOCKET['thigh'])*[s,1,1],.30);hips.extend(hip)
        thigh,shin=split(leg,[0,1,0],np.array(SOCKET['shin'])*[s,1,1],.34)
        shin,foot=split(shin,[0,1,0],np.array(SOCKET['foot'])*[s,1,1],.22,cloth=False)
        low,high = .785,2.035
        top,shin = split(shin,[0,1,0],[0,high,0],0)
        _,bottom = split(shin,[0,1,0],[0,low,0],0)
        chunks['thigh',s] = thigh
        chunks['shin',s] = drape.calf(bottom,top,s,low,high)
        chunks['foot',s] = foot
    chunks['pelvis',0]=np.asarray(hips)
    return chunks

def picture(g,b,field):
    image=g['images'][g['textures'][field['index']]['source']]
    v=g['bufferViews'][image['bufferView']]
    start=v['byteOffset']
    return Image.open(io.BytesIO(b[start:start+v['byteLength']])).convert('RGB')

def paint_source(g,b,j):
    mat=g['materials'][j];pbr=mat['pbrMetallicRoughness']
    return (picture(g,b,pbr['baseColorTexture']),picture(g,b,pbr['metallicRoughnessTexture']),
            picture(g,b,mat['normalTexture']))

class Output:
    def __init__(self):
        self.g={'asset':{'version':'2.0','generator':'Fieldglass infantry_cook'},'scene':0,'scenes':[{'nodes':[]}],'nodes':[],'meshes':[],'accessors':[],'bufferViews':[],'images':[],'textures':[],'materials':[]}; self.b=bytearray()
    def view(self,raw):
        self.b.extend(b'\0'*(-len(self.b)%4)); self.g['bufferViews'].append({'buffer':0,'byteOffset':len(self.b),'byteLength':len(raw)});self.b.extend(raw);return len(self.g['bufferViews'])-1
    def acc(self,a,ty,kind):
        v=self.view(np.ascontiguousarray(a).tobytes());d={'bufferView':v,'componentType':ty,'type':kind,'count':len(a),'min':np.min(a,axis=0).reshape(-1).tolist(),'max':np.max(a,axis=0).reshape(-1).tolist()};self.g['accessors'].append(d);return len(self.g['accessors'])-1
    def texture(self,img):
        w=io.BytesIO();img.save(w,format='PNG',compress_level=9)
        idx=len(self.g['textures'])
        self.g['images'].append({'bufferView':self.view(w.getvalue()),'mimeType':'image/png'})
        self.g['textures'].append({'source':idx})
        return idx
    def painted(self,name,maps):
        color,orm,normal=({'index':self.texture(img)} for img in maps)
        self.g['materials'].append({'name':name,'normalTexture':normal,'occlusionTexture':orm,
            'pbrMetallicRoughness':{'baseColorTexture':color,'metallicRoughnessTexture':orm}})
    def material(self,name,g,b,j,edge):
        # Preserve authored cloth grain, roughness, occlusion, and subdued metal;
        # channels sampled through the same UV set stay registered after the cuts.
        src=g['materials'][j]; mat={'name':name}; image_map={}
        def channel(field):
            k=field['index']
            if k not in image_map:
                img=picture(g,b,field)
                img.thumbnail((edge,edge),Image.Resampling.LANCZOS)
                image_map[k]=self.texture(img)
            return {**field,'index':image_map[k]}
        mat['pbrMetallicRoughness']={k:(channel(v) if k.endswith('Texture') else v) for k,v in src['pbrMetallicRoughness'].items()}
        for key in ('normalTexture','occlusionTexture'):
            if key in src: mat[key]=channel(src[key])
        self.g['materials'].append(mat)
    def primitive(self,t,material):
        flat=t.reshape(-1,8).copy(); flat[:,3:6]/=np.maximum(np.linalg.norm(flat[:,3:6],axis=1)[:,None],1e-10);flat[:,6:8]=np.clip(flat[:,6:8],0,1);row,order=np.unique(flat.round(7).astype('<f4'),axis=0,return_inverse=True);assert len(row)<65536
        a,b,c=[self.acc(row[:,sl],5126,k) for sl,k in [(slice(3),'VEC3'),(slice(3,6),'VEC3'),(slice(6,8),'VEC2')]]
        return {'attributes':{'POSITION':a,'NORMAL':b,'TEXCOORD_0':c},'indices':self.acc(order.astype('<u2'),5123,'SCALAR'),'material':material}
    def node(self,name,t,material):
        idx=len(self.g['nodes']);self.g['meshes'].append({'name':name,'primitives':[self.primitive(t,material)]});self.g['nodes'].append({'name':name,'mesh':idx});self.g['scenes'][0]['nodes'].append(idx)
    def save(self,path):
        self.b.extend(b'\0'*(-len(self.b)%4));self.g['buffers']=[{'byteLength':len(self.b)}];j=json.dumps(self.g,separators=(',',':')).encode();j+=b' '*(-len(j)%4);path.write_bytes(struct.pack('<4sIIII',b'glTF',2,28+len(j)+len(self.b),len(j),0x4e4f534a)+j+struct.pack('<II',len(self.b),0x004e4942)+self.b)

def main():
    raw=ORIGINAL.read_bytes();assert hashlib.sha256(raw).hexdigest()==SHA
    g,b = parse(raw)
    p,tri = mesh(g,b,4)
    donor = p[tri]
    pieces = tailor(p,tri,donor)
    rows = []
    layout = finish.project(donor)
    # The crests, collar and lenses use the author's coordinates, not game
    # coordinates. Keep the neutral garment unmodified across all four cuts.
    cover = pieces['head',0]
    for t in pieces.values():
        if t is not cover:
            t[:,:,:3] = game(t[:,:,:3])
    raw_pack=(DOMAIN/'original/rucksack.glb').read_bytes();assert hashlib.sha256(raw_pack).hexdigest()==PACK_SHA
    pg,pb=parse(raw_pack);prow,pi=mesh(pg,pb,0);pack=trim(prow,pi,440)
    # Scan is Z-up with pockets facing -Y. Turn the pocketed side AWAY from the back.
    axes=np.array([[-1,0,0],[0,0,1],[0,1,0]])
    pack[:,:,:3]=pack[:,:,:3]@axes;pack[:,:,3:6]=pack[:,:,3:6]@axes
    bounds=pack[:,:,:3].reshape(-1,3);span=np.ptp(bounds,axis=0)
    pack[:,:,:3]-=.5*(bounds.max(0)+bounds.min(0))
    # Original exterior-only carried prop. Rotate gallery +X toward game +Z; the origin
    # on the prop is the dominant (positive-X) wrist's palm, not its bounding box center.
    prow,ptri=mesh(g,b,1);pt=prow[ptri]; rot=np.array([[0,0,1],[0,1,0],[-1,0,0]]);mount=np.array([.040,.483,.068]);pt[:,:,:3]=(pt[:,:,:3]-[-.49,-.47,0])@rot*.052+mount;pt[:,:,3:6]=pt[:,:,3:6]@rot
    pack_maps = finish.rucksack(paint_source(pg,pb,0),pack)
    for faction,j,pack_size,dye,cut in VARIANTS:
        head = cover.copy()
        head[:,:,:3] = game(finish.fit_shell(head[:,:,:3],faction))
        pieces['head',0] = head
        garment = finish.fittings(faction)
        for layer in garment.values():
            layer[:,:,:3] = game(layer[:,:,:3])
        out=Output();parts=[]
        out.painted(faction+' field cloth',finish.outfit(faction,paint_source(g,b,j),layout))
        out.material('Carried equipment',g,b,1,256)
        out.painted('Scanned rucksack fabric',pack_maps)
        out.g['materials'][2]['occlusionTexture']=dict(out.g['materials'][2]['occlusionTexture'],
            strength=pg['materials'][0]['occlusionTexture']['strength'])
        fabric=out.g['materials'][2]['pbrMetallicRoughness']
        fabric.update(baseColorFactor=[*dye,1.0],metallicFactor=0.)
        out.painted('Bound edges, sewn panels and smoke lenses',finish.accessories(faction))
        for (joint,s),t in pieces.items():
            name=joint+({-1:'_neg',0:'',1:'_pos'}[s]); src=SOCKET[joint];pivot=game([src[0]*(s if s else 1),src[1],src[2]])
            out.node(name,t,0)
            part={'node':name,'joint':joint,'pivot':pivot.round(7).tolist()}
            if (joint,s) in garment:
                out.g['meshes'][-1]['primitives'].append(out.primitive(garment[joint,s],3))
            if s: part['side']=s
            parts.append(part)
        t = pack.copy()
        straps = finish.pack_canvas(faction)
        fit = np.array(pack_size)/span
        anchor = [0,.552-pack_size[1]*.5,-.040-pack_size[2]*.5]
        t[:,:,:3] = t[:,:,:3]*fit+anchor
        t[:,:,3:6] /= fit
        out.node('rucksack',t,2)
        straps[:,:,:3] = straps[:,:,:3]*pack_size+anchor
        straps[:,:,3:6] /= pack_size
        out.g['meshes'][-1]['primitives'].append(out.primitive(straps,3))
        parts.append({'node':'rucksack','joint':'spine','pivot':game(SOCKET['spine']).round(7).tolist()})
        out.node('carry',pt,1);parts.append({'node':'carry','joint':'gear','pivot':mount.tolist()});path=DOMAIN/(faction.lower()+'-field.glb');out.save(path)
        for kind,role in [('Rifle','rifle team'),('AntiTank','support team')]:
            rows.append({'kind':kind,'factions':[faction],'asset':path.relative_to(ROOT).as_posix(),'credit':KEY,'additionalCredits':[PACK_KEY],'depiction':f'{faction} {role}: {cut}, bound head cover, smoke lenses, scanned pack and game equipment. Fictional clothing, not a national uniform replica.','parts':parts})
        count = sum(map(len,pieces.values()))+len(pt)+len(pack)+len(straps)+sum(map(len,garment.values()))
        print(faction,count,'triangles per figure',path.stat().st_size,'bytes')
    (DOMAIN/'rigs.json').write_text(json.dumps(rows,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    (DOMAIN/'field.receipt.json').write_text(json.dumps(infantry_receipt(rows),indent=2)+'\n',encoding='utf-8')
if __name__=='__main__': main()
