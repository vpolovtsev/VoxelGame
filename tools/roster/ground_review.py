"""Local textured orthographic reviewer. Source plates, not in-game captures."""
from ground_source import *
from PIL import Image, ImageDraw
import json


def render(surfs, mats, view, size, fit=None):
    w,h=size; bg=[40,46,49]; out=np.full((h,w,3),bg,'u1')
    v=np.array(view,float);v/=np.linalg.norm(v);up=[0,0,-1] if abs(v[1])>.9999 else [0,1,0];x=np.cross(up,v);x/=np.linalg.norm(x);y=np.cross(v,x)
    basis=np.stack([x,-y,v],1)
    cat=lambda getter:np.concatenate([getter(s) for s in surfs]);p=cat(lambda s:s.position[s.faces])@basis; n=cat(lambda s:s.normal[s.faces]);uv=cat(lambda s:s.uv[s.faces]);m=cat(lambda s:np.full(len(s.faces),s.material))
    lo=p[:,:,:2].min((0,1));hi=p[:,:,:2].max((0,1));scale=min((w-12)/(hi[0]-lo[0]),(h-12)/(hi[1]-lo[1])) if fit is None else fit
    p[:,:,:2]=(p[:,:,:2]-(lo+hi)*.5)*scale+[w/2,h/2];low=p[:,:,:2].min(1);high=p[:,:,:2].max(1);a,b,c=p.transpose(1,0,2);e=b-a;f=c-a;den=e[:,0]*f[:,1]-e[:,1]*f[:,0];light=np.array([-.35,.83,.42]);pixs=np.arange(12)+.5
    for j in range(0,h,12):
        ys=j+pixs[:min(h-j,12)];rows=np.flatnonzero((high[:,1]>=j)&(low[:,1]<j+12)&(abs(den)>1e-8))
        for i in range(0,w,12):
            ids=rows[(high[rows,0]>=i)&(low[rows,0]<i+12)];xs=i+pixs[:min(w-i,12)];
            if not len(ids):continue
            ox=(xs[None,:,None]-a[ids,0])/den[ids]; oy=(ys[:,None,None]-a[ids,1])/den[ids];u=ox*f[ids,1]-oy*f[ids,0];t=oy*e[ids,0]-ox*e[ids,1];dep=a[ids,2]+u*e[ids,2]+t*f[ids,2];ins=(u>=-1e-6)&(t>=-1e-6)&(u+t<=1.000001);dep[~ins]=-1e20;q=dep.argmax(2);cy,cx=np.where(ins.any(2));key=q[cy,cx];tri=ids[key];weights=np.stack([1-u[cy,cx,key]-t[cy,cx,key],u[cy,cx,key],t[cy,cx,key]],1);tex=(weights[:,:,None]*uv[tri]).sum(1);norm=(weights[:,:,None]*n[tri]).sum(1);br=.58+.46*np.maximum(0,norm@light/np.maximum(np.linalg.norm(norm,axis=1),1e-8))
            for material in np.unique(m[tri]):
                sel=m[tri]==material;img,color=mats[material];tx=(tex[sel]%1)*[img.shape[1],img.shape[0]]; tx=tx.astype(int);rgb=img[tx[:,1],tx[:,0],:3]*color*br[sel,None];out[j+cy[sel],i+cx[sel]]=np.clip(rgb,0,255).astype('u1')
    return Image.fromarray(out)


def materials(g):
    ret={}
    for i,m in enumerate(g.doc['materials']):
        p=m.get('pbrMetallicRoughness',{}); t=p.get('baseColorTexture');img=np.asarray(g.picture(t).convert('RGB')) if t else np.full((1,1,3),255,'u1');fac=np.asarray(p.get('baseColorFactor',[1]*4)[:3]);ret[i]=(img,np.where(fac<=.0031308,fac*12.92,1.055*fac**(1/2.4)-.055))
    return ret


def yaw(pts,ang):
    a=np.radians(ang);return pts@np.array([[np.cos(a),0,-np.sin(a)],[0,1,0],[np.sin(a),0,np.cos(a)]])


def plate():
    rows=json.loads((SHELF/'rigs.json').read_text()); unique={r['asset']:r for r in rows};w,h=1130,146;out=Image.new('RGB',(w,46+len(unique)*h),(27,34,37));d=ImageDraw.Draw(out);d.text((12,10),'GROUND EXTERIOR ART   /   Source GLB inspection; not a game screenshot',fill='white')
    for x,s in [(15,'DONOR'),(190,'FRONT QUARTER'),(425,'REAR QUARTER'),(656,'HULL / WHEELS'),(877,'STAGED YAW'),(1049,'80px')]:d.text((x,28),s,fill=(171,194,192))
    for j,(path,r) in enumerate(unique.items()):
        g=Glb(ROOT/path);m=materials(g);meta={v['node']:v for v in r['parts']};pieces=[(meta[g.doc['nodes'][s.node]['name']],s) for _,s in surfaces(g) if not meta[g.doc['nodes'][s.node]['name']].get('frame',0)];y=44+j*h;s=[p for _,p in pieces];base=[p for a,p in pieces if a['joint'] not in ('turret','gun','aerial','dish')];pivot=next((np.array(a['pivot']) for a,_ in pieces if a['joint'] in ('turret','dish')),np.zeros(3));st=[]
        for a,q in pieces:
            mov=a['joint'] in ('turret','gun','dish') or a.get('parent')=='Turret';st.append(Surface(yaw(q.position-pivot,58)+pivot,yaw(q.normal,58),q.uv,q.faces,q.material) if mov else q)
        title=Path(path).stem;d.text((12,y+42),title,fill='white');d.text((12,y+60),r['kind'],fill=(159,184,181));
        for x,ss,v,sz in [(147,s,(.8,.51,1),(225,140)),(380,s,(-1,.58,-1),(225,140)),(612,base,(1,.8,-1),(210,140)),(831,st,(1,.63,1),(203,140)),(1040,s,(1,.78,1),(84,70))]:out.paste(render(ss,m,v,sz),(x,y+(140-sz[1])//2))
    out.save(SHELF/'source-turntable.jpg',quality=93)

def orbit():
    """One fixed source-camera scale: 42 px/game unit, roughly 81 px per MBT hull broadside."""
    models=[]
    for row in json.loads((SHELF/'rigs.json').read_text(encoding='utf8')):
        g=Glb(ROOT/row['asset']);meta={a['node']:a for a in row['parts']}
        src=[(meta[g.doc['nodes'][s.node]['name']],s) for _,s in surfaces(g)]
        pivot=next((np.array(a['pivot']) for a in row['parts'] if a['joint']=='turret'),None)
        radii={}
        for a,s in src:
            if a['joint'] in ('wheel','steer'):
                r=np.linalg.norm((s.position-a['pivot'])[:,1:],axis=1).max()
                radii[a['node']]=max(radii.get(a['node'],0),r)
        models.append((row,materials(g),src,pivot,radii))
    frames=[];cols=4;cellw,cellh=186,125
    for frame in range(32):
        turn=2*np.pi*frame/32;view=[np.cos(turn),.59,np.sin(turn)]
        bare=24<=frame<29;travel=frame*.024
        im=Image.new('RGB',(cellw*cols,3*cellh+30),(28,34,37));draw=ImageDraw.Draw(im)
        draw.text((8,6),'SOURCE ORBIT   /   '+('BARE CHASSIS' if bare else 'STAGED RIGID JOINTS')+'   /   42 px per game unit, not a native capture',fill='white')
        for i,(row,mats,src,pivot,radii) in enumerate(models):
            pose=[]
            for a,s in src:
                j=a['joint']
                if bare and j in ('turret','aerial','gun','dish'):continue
                if j=='track' and a['frame']!=int(travel/a['cycle']*a['frames'])%a['frames']:continue
                p,n=s.position,s.normal;root=np.array(a['pivot'])
                if j in ('wheel','steer','gun'):
                    ang=travel/radii[a['node']] if j!='gun' else -.23*(.5-.5*np.cos(turn))
                    c,t=np.cos(ang),np.sin(ang);rot=np.array([[1,0,0],[0,c,t],[0,-t,c]])
                    p=(p-root)@rot+root;n=n@rot
                if j in ('turret','gun') or a.get('parent')=='Turret':
                    angle=48*np.sin(turn);p=yaw(p-pivot,angle)+pivot;n=yaw(n,angle)
                if j=='dish':
                    angle=-90*np.sin(turn);p=yaw(p-root,angle)+root;n=yaw(n,angle)
                pose.append(Surface(p,n,s.uv,s.faces,s.material))
            x=i%cols*cellw;y=30+(i//cols)*cellh
            im.paste(render(pose,mats,view,(cellw-2,cellh-22),42),(x,y))
            draw.text((x+4,y+cellh-19),row['factions'][0]+' / '+Path(row['asset']).stem,fill=(199,211,207))
        frames.append(im)
    frames[0].save(SHELF/'source-orbit.webp',save_all=True,append_images=frames[1:],
                   duration=135,loop=0,quality=84,method=4)


if __name__=='__main__':
    plate()
    orbit()
