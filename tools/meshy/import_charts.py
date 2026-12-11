"""Pack only UV islands actually used by one moving block, not the entire
vehicle sheet repeatedly at quarter density. Charts are never rotated: tangent
normal components and authored seams retain their directions. Adjacent charts
have independent gutters sampled from the actual source image.
"""
import cv2
import numpy as np
from PIL import Image
from import_glb import linear,srgb


def pages(surfaces,paint,detail,page_count,edge=512):
    side=256;mask=np.zeros((side,side),np.uint8);points=[]
    for s in surfaces:
        uv=np.clip(np.rint(s.uv*(side-1)).astype(np.int32),0,side-1);points.append(uv)
        for tri in uv[s.faces]:cv2.fillConvexPoly(mask,tri,1)
    mask=cv2.dilate(mask,np.ones((3,3),np.uint8));count,labels,stats,_=cv2.connectedComponentsWithStats(mask,8)
    scale=paint.shape[0];charts={}
    for k in range(1,count):
        x,y,w,h,_=stats[k];lo=np.maximum(0,np.floor((np.array([x,y])-1)*scale/(side-1)).astype(int));hi=np.minimum(scale,np.ceil((np.array([x+w,y+h])+1)*scale/(side-1)).astype(int))
        charts[k]=(lo,hi)
    bins=[[] for _ in range(min(page_count,count-1))];used=np.zeros(len(bins));gutter=3
    for k in sorted(charts,key=lambda k:-np.prod(charts[k][1]-charts[k][0])):
        b=np.argmin(used);bins[b].append(k);used[b]+=np.prod(charts[k][1]-charts[k][0])
    def layout(keys,factor):
        rects=[]
        for k in keys:
            w,h=np.maximum(2,np.ceil((charts[k][1]-charts[k][0])*factor).astype(int));rects.append((k,w,h))
        x=y=row=0;placed={}
        for k,w,h in sorted(rects,key=lambda a:(-a[2],-a[1],a[0])):
            a,b=w+2*gutter,h+2*gutter
            if x+a>edge:x=0;y+=row;row=0
            if a>edge or y+b>edge:return None
            placed[k]=(x+gutter,y+gutter,w,h);x+=a;row=max(row,b)
        return placed
    pbr=[];table={};lut=linear(np.arange(256,dtype=np.float32)/255)
    for group in bins:
        lo=0.;hi=2.;best=layout(group,.001)
        for _ in range(14):
            mid=.5*(lo+hi);placed=layout(group,mid)
            if placed is None:hi=mid
            else:lo=mid;best=placed
        if best is None:raise ValueError('too many UV islands for page with gutters')
        dest=np.zeros((edge,edge,4),np.uint8);dst=np.empty_like(dest);dst[:]=[128,128,0,255]
        for k,(x,y,w,h) in best.items():
            a,b=charts[k];src=paint[a[1]:b[1],a[0]:b[0]];norm=detail[a[1]:b[1],a[0]:b[0]];page=np.empty((h,w,4),np.uint8)
            for c in range(3):
                values=Image.fromarray(lut[src[:,:,c]]).resize((w,h),Image.Resampling.LANCZOS)
                page[:,:,c]=np.rint(255*np.clip(srgb(np.asarray(values)),0,1)).astype(np.uint8)
            page[:,:,3]=np.asarray(Image.fromarray(src[:,:,3]).resize((w,h),Image.Resampling.LANCZOS))
            # PBR channels are independent scalar data; do not let Pillow treat
            # occlusion as opacity and premultiply normals/metalness by it.
            ds=np.stack([np.asarray(Image.fromarray(norm[:,:,c]).resize((w,h),Image.Resampling.LANCZOS)) for c in range(4)],axis=2)
            for target,data in ((dest,page),(dst,ds)):
                target[y-gutter:y+h+gutter,x-gutter:x+w+gutter]=np.pad(data,((gutter,gutter),(gutter,gutter),(0,0)),mode='edge')
            table[k]=(len(pbr),a,b,x,y,w,h)
        pbr.append((dest,dst))
    per_surface=[]
    for s,coords in zip(surfaces,points):
        tags=labels[coords[:,1],coords[:,0]];new_uv=np.zeros_like(s.uv);layer=np.full(len(s.uv),-1,np.int32)
        for k in np.unique(tags[s.faces]):
            subset=tags==k;lid,a,b,x,y,w,h=table[k];new_uv[subset]=((s.uv[subset]*scale-a)/(b-a)*[w,h]+[x,y])/edge;layer[subset]=lid
        per_surface.append((new_uv,layer))
    return pbr,per_surface
