"""Render the actual quantized drone cook on a source-inspection sheet.

python -B tools/roster/drones_inspect.py  (from repo root, after drones_prepare.py)
Ortho geometry/UV/base color come from the production roster cook. No native
capture or simulation is claimed. Last two columns preserve Fieldglass 1080p
pixel scale exactly; the first two are independent closeups of the same rigs.
"""
from pathlib import Path
import json
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[2];SHELF=ROOT/'references/asset-library/roster/drones'
sys.path.insert(0,str(ROOT/'tools/roster'))
from formats import Pages,source_nodes,pack_node
from import_atlas import pipe


def turn(axis,a):
    x,y,z=axis;v=np.array([[0.,-z,y],[z,0.,-x],[-y,x,0.]])
    return np.eye(3)+np.sin(a)*v+(1-np.cos(a))*(v@v)


def snapshot(parts,page,yaw,elev,phase,span,sz):
    back=np.array([np.sin(yaw)*np.cos(elev),np.sin(elev),np.cos(yaw)*np.cos(elev)]);right=np.array([np.cos(yaw),0.,-np.sin(yaw)]);basis=np.column_stack([right,np.cross(back,right),back]);P=[];N=[];UV=[];F=[];base=0
    for joint,p,n,uv,f in parts:
        pivot=np.asarray(joint.get('pivot',[0,0,0]));a=phase if joint['joint'] in ('rotor','prop') else (.18*joint.get('side',0)*phase if joint['joint']=='control' else 0)
        if a:
            r=turn(joint['axis'],a);p=(p-pivot)@r.T+pivot;n=n@r.T
        P.append(p@basis);N.append(n@basis);UV.append(uv);F.append(f+base);base+=len(p)
    p=np.concatenate(P);extent=np.ptp(p[:,:2],axis=0);desired=1080./span;side=max(48,int(np.ceil(extent.max()*desired/.89*2)));pixels=pipe('render',p,np.concatenate(N),np.concatenate(UV),np.concatenate(F),side,page)
    im=Image.frombytes('RGB',(side,side),pixels[:3*side**2]);scale=side*.89/extent.max();dim=max(1,round(side*desired/scale));im=im.resize((dim,dim),Image.Resampling.LANCZOS)
    # Fix the camera on the neutral bounds; moving blades must not jiggle it.
    rest=np.concatenate([surf[1] for surf in parts]);focus=((rest.max(0)+rest.min(0))*.5)@basis
    mid=(p[:,:2].max(0)+p[:,:2].min(0))*.5-focus[:2];out=Image.new('RGB',sz,(47,47,47));cx=sz[0]*.5+mid[0]*desired;cy=sz[1]*.5-mid[1]*desired
    out.paste(im,(round(cx-dim*.5),round(cy-dim*.5)));return out


def main():
    rows=json.loads((SHELF/'rigs.json').read_text());widths=[188,235,235,174,145,126];h=174;x0=np.cumsum([0]+widths);out=Image.new('RGB',(sum(widths),h*len(rows)+100),(29,36,39));d=ImageDraw.Draw(out);font=ImageFont.load_default(size=15);small=ImageFont.load_default(size=13)
    def text(x,y,s,color='#eff2f1',f=font):d.text((int(x),int(y)),s,fill=color,font=f)
    text(14,12,'FIELDGLASS   /   LICENSED DRONE EXTERIORS');text(14,37,'Cooked mesh inspection   /   local orthographic render, not a game capture', '#a2b8bf')
    for i,s in enumerate(['Role / assignment','Rest / close','Second pose / close','Stopped / underside','1080p / span 12','1080p / span 39']):text(x0[i]+10,72,s,'#c8d9dd',small)
    for r,row in enumerate(rows):
        y=99+r*h;path=ROOT/row['asset'];pg=Pages();g,nodes,layer=source_nodes(path,pg,256);page=pg.layers[layer-1][0];parts=[];nf=0
        for m in row['parts']:
            v,idx,_,size,world=pack_node(g,m['node'],nodes[m['node']],4000);n=v['n'].astype(float)/size;n/=np.linalg.norm(n,axis=1)[:,None];parts.append((m,world,n,v['uv'].astype(float)/65535,idx.reshape(-1,3)));nf+=len(idx)//3
        text(12,y+20,row['kind'].upper());text(12,y+44,path.stem,'#b8d8df',small);text(12,y+72,' / '.join(row['factions'][:2]),'#eff2f1',small)
        if len(row['factions'])>2:text(12,y+90,' / '.join(row['factions'][2:]),'#eff2f1',small)
        text(12,y+125,f'{nf:,} cooked triangles','#9aafb2',small)
        close=4.7 if row['kind']=='FPV' else 6.35
        for col,span in enumerate([close,close,close*1.34,12,39],1):
            yaw,elev=.68,.87
            if col<=2 and path.stem=='scout-twinboom':yaw,elev=2.48,.41  # see the rear pusher between the booms
            if col==2 and len(parts)==1:yaw,elev=-.5,.45  # rigid glider, reverse quarter not a fictitious animation
            if col==3:yaw,elev=-.45,-.64
            out.paste(snapshot(parts,page,yaw,elev,1.27 if col==2 else 0.,span,(widths[col]-1,h-1)),(int(x0[col]),y))
    out.save(SHELF/'camera-inspection.png',optimize=True)


if __name__=='__main__':main()
