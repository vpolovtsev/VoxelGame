"""Offline aircraft finish. The donor's UVs sample its existing albedo, normal,
roughness, metal and AO first. A secondary chart separates formerly overlapping
flat swatches so paint lines stay on their own panel. No mesh shape is changed.
"""
from collections import defaultdict
from copy import copy
from hashlib import sha256
from pathlib import Path
import argparse

import cv2
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
from aviation_geometry import DOMAIN, GLB, Model

TARGETS=('falcon','chengdu','phantom','tiger')
R=1024
# Artwork coordinates in the fitted donor, x mirrored about its spine. The paths
# follow the visible skin at a few large panel transitions, not a technical plan.
WINGS={
 'falcon':([( .30,-.12),(.66,-.31),(1.02,-.55)],[(.32,-.49),(.66,-.53),(1.01,-.59)],(.52,.77),(.49,-.36)),
 'chengdu':([(.14,.081),(.4,-.246),(.738,-.662)],[(.17,-.675),(.45,-.68),(.736,-.686)],(.345,.567),(.272,-.43)),
 'phantom':([(.21,.35),(.44,.10),(.76,-.27)],[(.19,-.31),(.52,-.38),(.80,-.48)],(.35,.58),(.35,-.19)),
}
BODY_SEAMS={'falcon':[-.94,-.46,.06,.76], 'chengdu':[-1.085,-.72,-.36,.105,.407,1.036], 'phantom':[-1.05,-.45,.16,1.08], 'tiger':[-1.01,-.75,-.30,.13,.88]}
CANOPIES={'falcon':(.17,.68,.36,.507,.076,[.21,.87]), 'chengdu':(.447,.916,.273,.393,.066,[.026,.695]), 'phantom':(.307,1.043,.234,.423,.094,[.11,.46,.79]),'tiger':(.327,.807,.309,.60,.115,[.09,.48,.89])}


def base_data(model):
    data={'count':len(model.surfaces)};h=sha256()
    for i,s in enumerate(model.surfaces):
        for key,array,dtype in [('p',s.pos,'<f4'),('n',s.norm,'<f4'),('t',s.tri,'<u4')]:
            a=np.asarray(array,dtype=dtype,order='C');data[key+str(i)]=a;h.update(a.tobytes())
    data['mesh_digest']=h.hexdigest();return data


def soft(d,w):return np.exp(-np.square(d/w))


def smooth(a,b,x):
    t=np.clip((x-a)/(b-a),0,1);return t*t*(3-2*t)


def line(x,z,a,b,w):
    dx,dz=b[0]-a[0],b[1]-a[1];t=np.clip(((x-a[0])*dx+(z-a[1])*dz)/(dx*dx+dz*dz),0,1)
    return np.exp(-((x-a[0]-t*dx)**2+(z-a[1]-t*dz)**2)/(w*w))


def hatch(x,z,cx,cz,w,h,angle=0.):
    # Rounded access cover with four recessed fasteners, all painted not modeled.
    cs,sn=np.cos(angle),np.sin(angle);a=(x-cx)*cs+(z-cz)*sn;b=-(x-cx)*sn+(z-cz)*cs
    q=np.column_stack((abs(a)-w+.012,abs(b)-h+.012));dist=np.linalg.norm(np.maximum(q,0),axis=1)+np.minimum(q.max(1),0)-.012
    seam=soft(dist,.006);bolts=soft(np.hypot(abs(a)-(w-.013),abs(b)-(h-.014)),.0055)
    return seam,bolts


def style(air,name,node,p,n,col,rough,metal):
    x,y,z=p.T;ax=abs(x);wingup=abs(n[:,1]);upper=smooth(-.35,.75,n[:,1]);
    pigment=(.48*np.sin(8.1*z+3.4*x+.44*np.cos(12*y))+.30*np.sin(15.1*x-5.3*z+9*y)+.22*np.sin(18.2*y+10*z-4*x));mark=np.zeros(len(p));join=mark.copy();bolts=mark.copy();
    # This field is deliberately broad, matte and low contrast. It is pigment variation, not a baked lighting direction.
    col*=1+.035*pigment[:,None];rough=np.clip(rough*.72+.18+.045*pigment,.24,.94)
    glazing=name in ('Canopy','OpaqueGlazing') or (air=='falcon' and name=='Material.001')
    if glazing:
        lo,hi,bottom,top,half,frames=CANOPIES[air];t=np.clip((z-lo)/(hi-lo),0,1);v=np.clip((y-bottom)/(top-bottom),0,1)
        sel=(z>=lo-.003)&(z<=hi+.003)&(y>=bottom-.01)&(ax<half*1.12)
        if name=='Canopy' and air=='phantom':sel&=v>.15
        crown=np.clip(1-ax/half,0,1);bar=np.maximum.reduce([soft(t+.034*(1-crown)-f,.019 if air!='tiger' else .034) for f in frames]);gasket=soft(v-.15,.054)*smooth(.05,.50,ax/half)
        # Curved grey-blue glass and a broad, soft horizon reflection rather than a light spot.
        pal={'falcon':((61,58,54),(139,136,120)), 'chengdu':((22,39,50),(104,139,152)), 'phantom':((43,66,68),(114,147,138)), 'tiger':((35,56,56),(111,139,130))}[air]
        refl=.23+.50*crown+.24*soft(v-.58-.09*np.cos(4*t),.17)
        glass=np.array(pal[0])+(np.array(pal[1])-pal[0])*refl[:,None]
        if air=='falcon':glass+=np.array([22,11,-6])*(.4+.6*t[:,None])
        frame=np.clip(np.maximum(bar,gasket),0,1);metal_frame={'falcon':[81,85,85],'chengdu':[90,101,109],'phantom':[115,115,88],'tiger':[58,62,51]}[air]
        glass=glass*(1-frame[:,None])+np.array(metal_frame)*frame[:,None];col[sel]=glass[sel];rough[sel]=.23+.43*frame[sel];metal[sel]=.13+.04*frame[sel]
    if air=='chengdu' and name=='Trim':
        # Tint only the rear metal strip, leaving the raised glass frames intact.
        strip=smooth(1.08,1.16,-z)
        rim=soft(z+1.26,.009)
        col*=1-(.48*strip)[:,None]
        col+=np.array([6.,12.,17.])*strip[:,None]+39*rim[:,None]
        metal=np.maximum(metal,.55*strip)
        rough=rough*(1-strip)+(.54+.07*pigment-.16*rim)*strip
    if air=='chengdu' and name=='Lining':
        # Occluded recess fading back to the open lip.
        col*=.24+.64*smooth(.54,.713,z[:,None])
    if air in WINGS:
        skin=(name in {'Grey','LightGrey','Airframe','Radome','Fin','Main_Body','Wing_Tips','Tail','IntakePanels'})
        if skin:
            lead,back,partitions,access=WINGS[air]; spanmask=smooth(.11,.29,ax)*smooth(.20,.65,wingup)
            def path(points,width):return np.maximum.reduce([line(ax,z,a,b,width) for a,b in zip(points,points[1:])])
            edge=path(lead,.008);trail=path(back,.008)
            for xx in partitions:
                z1=np.interp(xx,*zip(*lead));z0=np.interp(xx,*zip(*back));edge=np.maximum(edge,line(ax,z,(xx,z0),(xx+.026,z1),.0065))
            hs,bo=hatch(ax,z,*access,.066,.036,-.25);mark=(np.maximum.reduce([edge,.82*trail,.78*hs]))*spanmask;bolts=bo*spanmask
            center=1-smooth(.135,.245,ax);ring=np.maximum.reduce([soft(z-a-.018*np.sin(19*y),.008) for a in BODY_SEAMS[air]])
            # Longitudinal seals stop before the radome. Two aft service covers have an identifiable outline.
            join=np.maximum(ring*.85,soft(ax-(.064+.021*np.sin(3*z)),.006)*smooth(-1.12,-.78,z)*(1-smooth(-.27,-.1,z)))*center
            spine,bolt=hatch(x,z,0.,-.34,.049,.103);join=np.maximum(join,spine*upper);bolts=np.maximum(bolts,bolt*upper)
            if name in ('Tail','Fin') or (air=='falcon' and name=='LightGrey'):
                # A short fin skin break and the trailing plate, restricted to the real vertical fin.
                top={'falcon':.52,'chengdu':.36,'phantom':.42}[air];fm=(ax<.08)*smooth(top,top+.04,y)
                finline=line(y,z,(top+.025,-1.06),(top+.20,-1.15),.007)+line(y,z,(top+.12,-1.20),(top+.12,-.78),.006)
                mark=np.maximum(mark,np.clip(finline,0,1)*fm)
            if node.startswith(('Stabilator','Canard')):
                breaks={'falcon':((.27,-1.01),(.61,-1.21)),'phantom':((.09,-.96),(.38,-1.22)),'chengdu':((.12,.492),(.344,.18))}
                a,b=breaks[air];mark=np.maximum(mark,.74*line(ax,z,a,b,.0065))
            if air=='chengdu':
                # A pearl-grey field that keeps the original dark nose and side paint.
                # Broad, swept slate panels and clipped tips are legible near map scale.
                pearl=smooth(95.,130.,col[:,1])
                col+=np.array([29.,26.,22.])*pearl[:,None]
                sweep=ax+.31*z-.014*pigment
                band=smooth(.21,.222,sweep)*(1-smooth(.38,.397,sweep))
                field=np.maximum(band*.42,smooth(.638,.654,ax)) * smooth(.14,.23,ax)*upper
                cap=smooth(.541,.554,y-.23*(z+1.08))
                slate=np.maximum(field,cap)
                col-=np.array([52.,45.,36.])*slate[:,None]
                # Straw pinstripe on the fin and a narrow tape return on each tip.
                stripe=soft(y-.23*(z+1.08)-.578,.010)*smooth(.44,.49,y)
                tape=soft(ax-.689,.012)*upper
                accent=.88*np.maximum(stripe,tape)
                col+= (np.array([211.,178.,117.])-col)*accent[:,None]
                rough=np.clip(rough+.083*field-.048*accent,0,1)
                # Keep the side joins off the fin and moving patches. A seal is
                # a fine paint break on this pale skin, not a black contour.
                if node!='Body':join.fill(0)
                else:join*=1-smooth(.29,.39,y)
                join*=.62;mark*=.74
            if air=='phantom' and name in ('Main_Body','Wing_Tips','IntakePanels','Tail'):
                # Earth/olive areas cross the existing ochre finish, leaving source lettering/details intact.
                field=smooth(-.18,.17,np.sin(5*z+3.3*x)+.60*np.sin(8.7*x-2.7*z)+.36*np.cos(7*z+4*x)+.20)
                blend=(.21+.50*upper)*field;target=col@np.array([.26,.57,.17]);olive=np.column_stack((target*.78,target*.86,target*.66));col=col*(1-blend[:,None])+olive*blend[:,None]
            if air=='falcon' and name in ('Grey','LightGrey'):
                field=smooth(-.22,.20,np.cos(4*z-3*x)+.47*np.sin(7*x+3*z)-.14);col*=1+(.084*(field-.52)*upper)[:,None]
    elif name=='Heli_Paint':
        # Keep Dreyx's actual hand-painted camouflage shapes and original UV lookup. Soften the almost-black pigment.
        lum=col@np.array([.25,.60,.15]);col=col*.70+lum[:,None]*.19+np.array([22.,25.,22.]);side=smooth(.25,.68,abs(n[:,0]));
        hatch1,b1=hatch(z,y,.03,.405,.144,.074,-.015);hatch2,b2=hatch(z,y,-.25,.45,.082,.043,.10)
        doors=np.maximum.reduce([line(z,y,(.21,.23),(.23,.46),.006),line(z,y,(.24,.47),(.47,.49),.006),line(z,y,(.45,.23),(.48,.48),.006)])
        hoops=np.maximum.reduce([soft(z-a-.035*np.sin(10*y),.006) for a in BODY_SEAMS[air]])
        mark=np.maximum.reduce([hatch1,hatch2,doors])*side;join=hoops*.72;bolts=np.maximum(b1,b2)*side
    elif name in ('Material','Missile') and node=='Body':
        # The source also uses the tire-black swatch on rigid outer fairings.
        # Lift only the elevated/tapered shell; keep rubber and the underside dark.
        shell=smooth(.20,.37,y)*(1-smooth(.17,.32,ax))
        col+=(np.array([25.,29.,27.])*(.91+.09*pigment[:,None]))*shell[:,None]
        join=np.maximum(soft(z-.92,.006),soft(z+.14,.009))*shell
    geometry=np.maximum(mark,join)
    col*=1-(.27*geometry+.30*bolts)[:,None];rough=np.clip(rough+.11*geometry+.09*bolts,0,1)
    return np.clip(col,0,255),rough,metal,geometry


def unit(v):return v/np.linalg.norm(v,axis=-1,keepdims=True).clip(1e-10)


def basis(p,uv,n,idx):
    dp=p[:,1:]-p[:,:1];dt=uv[:,1:]-uv[:,:1];det=dt[:,0,0]*dt[:,1,1]-dt[:,0,1]*dt[:,1,0];safe=np.abs(det)>1e-11;den=np.where(safe,det,1)[:,None]
    t=((dp[:,0]*dt[:,1,1,None]-dp[:,1]*dt[:,0,1,None])/den)[idx];b=((dp[:,1]*dt[:,0,0,None]-dp[:,0]*dt[:,1,0,None])/den)[idx];t=unit(t-(t*n).sum(1)[:,None]*n);perp=np.cross(n,t);return t,perp*np.sign((perp*b).sum(1))[:,None],safe[idx]


def sample(im,uv):
    h,w=im.shape[:2];q=uv*[w,h]-.5;xy=np.floor(q).astype(int);frac=q-xy;x=xy[:,0];y=xy[:,1];u,v=frac[:,0:1],frac[:,1:2]
    return ((1-u)*im[y%h,x%w]+u*im[y%h,(x+1)%w])*(1-v)+((1-u)*im[(y+1)%h,x%w]+u*im[(y+1)%h,(x+1)%w])*v


def bake(air,src,dst):
    m=Model(src);packed=np.load(DOMAIN/'finish-charts'/(air+'.npz'));assert base_data(m)['mesh_digest']==packed['mesh_digest'].item();ids=np.full((R,R),-1,np.int32);group=[];start=0
    for i,s in enumerate(m.surfaces):
        ix=packed[f'v{i}'].astype(int);tri=packed[f't{i}'].astype(int);uv=packed[f'u{i}'];pix=uv[tri]*R-.5
        for k,t in enumerate(np.rint(pix*16).astype('i4')):cv2.fillConvexPoly(ids,t,start+k,lineType=cv2.LINE_8,shift=4)
        group.append((s,ix,tri,uv,pix,start));start+=len(tri)
    albedo=np.zeros((R,R,3),'u1');orm=np.full_like(albedo,255);normal=np.empty_like(albedo);normal[:]=[128,128,255];height=np.zeros((R,R),'f4');cache={};out=GLB(m.g['asset']['extras'],[]);nodes=defaultdict(list)
    for s,ix,tri,uv,pix,start in group:
        rows,cols=np.nonzero((ids>=start)&(ids<start+len(tri)));fi=ids[rows,cols]-start
        geom=copy(s);geom.pos=s.pos[ix];geom.norm=s.norm[ix];geom.source_uv=s.uv[ix];geom.uv=uv;nodes[s.name].append((geom,tri))
        if not len(fi):continue
        a,b,c=pix[fi].transpose(1,0,2);e=b-a;f=c-a;q=np.column_stack((cols,rows))-a;den=e[:,0]*f[:,1]-e[:,1]*f[:,0];valid=abs(den)>1e-8;den=np.where(valid,den,1);u=(q[:,0]*f[:,1]-q[:,1]*f[:,0])/den;v=(q[:,1]*e[:,0]-q[:,0]*e[:,1])/den;w=np.column_stack((1-u-v,u,v)).clip(0,1);w/=w.sum(1,keepdims=True).clip(1e-8);w=w[:,:,None]
        faces=s.tri[fi];p=(s.pos[faces]*w).sum(1);n=unit((s.norm[faces]*w).sum(1));old=(s.uv[faces]*w).sum(1)
        mat=m.g['materials'][s.mat];pm=mat.get('pbrMetallicRoughness',{});rgb=np.asarray(pm.get('baseColorFactor',[1]*4)[:3]);fac=np.where(rgb<=.0031308,rgb*12.92,1.055*rgb**(1/2.4)-.055)
        def tex(desc):
            idx=desc['index'];
            if idx not in cache:cache[idx]=np.asarray(m.image(idx)).astype('f4')
            return sample(cache[idx],old)
        col=(tex(pm['baseColorTexture']) if 'baseColorTexture' in pm else np.full((len(p),3),255.))*fac
        ro=np.full(len(p),pm.get('roughnessFactor',1.),float);me=np.full(len(p),pm.get('metallicFactor',1.),float);ao=np.ones(len(p))
        if 'metallicRoughnessTexture' in pm:
            mr=tex(pm['metallicRoughnessTexture'])/255.;ro*=mr[:,1];me*=mr[:,2]
        if 'occlusionTexture' in mat:ao=tex(mat['occlusionTexture'])[:,0]/255.
        if 'normalTexture' in mat:
            oldn=unit(tex(mat['normalTexture'])/127.5-1.);t,b,ok=basis(s.pos[s.tri],s.uv[s.tri],n,fi);world=unit(t*oldn[:,0:1]+b*oldn[:,1:2]+n*oldn[:,2:3]);t,b,ok2=basis(s.pos[s.tri],uv[tri],n,fi);mb=unit(np.stack([(world*t).sum(1),(world*b).sum(1),(world*n).sum(1)],1));mb[~(ok&ok2)]=[0,0,1];normal[rows,cols]=np.rint((mb+1)*127.5).clip(0,255)
        col,ro,me,edge=style(air,mat['name'],s.name,p,n,col,ro,me);albedo[rows,cols]=np.rint(col);orm[rows,cols]=np.rint(np.stack([ao,ro,me],1)*255);height[rows,cols]=edge
    missing=ids<0;nearest=distance_transform_edt(missing,return_distances=False,return_indices=True);yy,xx=nearest
    # Real tangent normals from the donor are kept; add only a shallow seam depression.
    gy,gx=np.gradient(height[yy,xx]);n=normal[yy,xx].astype('f4')/127.5-1.;n[:,:,0]+=.16*gx;n[:,:,1]+=.16*gy;n=unit(n)
    paint=out.image(Image.fromarray(albedo[yy,xx]));detail=out.image(Image.fromarray(orm[yy,xx]));nm=out.image(Image.fromarray(np.uint8(np.rint((n+1)*127.5))))
    out.g['materials']=[{'name':'Finished exterior','doubleSided':True,'pbrMetallicRoughness':{'baseColorTexture':{'index':paint},'metallicRoughnessTexture':{'index':detail},'metallicFactor':1.,'roughnessFactor':1.},'normalTexture':{'index':nm},'occlusionTexture':{'index':detail}}]
    for node,parts in nodes.items():out.node(node,{0:parts})
    out.write(dst)


if __name__=='__main__':
    pa=argparse.ArgumentParser(description=__doc__);pa.add_argument('aircraft',choices=TARGETS);pa.add_argument('input',type=Path);pa.add_argument('output',type=Path);pa.add_argument('--chart-input',action='store_true');a=pa.parse_args()
    if a.chart_input:np.savez(a.output,**base_data(Model(a.input)))
    else:bake(a.aircraft,a.input,a.output)
