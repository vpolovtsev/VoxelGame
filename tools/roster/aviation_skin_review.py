"""Matched before/after donor renders, with identical geometry, lights and pixel scale."""
from pathlib import Path
import argparse
import json
import math
from PIL import Image, ImageDraw, ImageFont
from aviation_geometry import DOMAIN
from aviation_review import framed
from aviation_skin import TARGETS
from ground_review import Glb, materials, surfaces


def plate(air,before,after,output):
    meta=json.loads((DOMAIN/'sources.json').read_text('utf8'))['aviation-'+air];w,h=426,292
    canvas=Image.new('RGB',(2*w,437),(33,40,43));draw=ImageDraw.Draw(canvas);large=ImageFont.load_default(size=20);font=ImageFont.load_default(size=14);small=ImageFont.load_default(size=12)
    names={'falcon':'F-16 / NATO','chengdu':'Chengdu J-10 / China · fictional finish','phantom':'F-4 FGR.2 / Iran F-4 family depiction','tiger':'EC665 Tiger / China Z-10 class proxy'}
    title=meta['title'].replace('—','-')  # Pillow's default font lacks an em dash.
    draw.text((12,8),names[air],font=large,fill='#e4e8e2');draw.text((12,37),f'{title}  ·  {meta["author"]}  ·  {meta["license"]}',font=small,fill='#b3c5bd')
    for j,path in enumerate([before,after]):
        glb=Glb(path);mesh=[s for _,s in surfaces(glb)];m=materials(glb);x=j*w;draw.text((x+12,60),'EARLIER FITTED PAINT' if not j else 'FINISHED SKIN',font=font,fill='#c2b38d')
        view=(-.64,.72,1.01);canvas.paste(framed(mesh,m,view,(w-8,h),720/6),(x+4,84))
        yaw=.68;el=.87;cam=(math.sin(yaw)*math.cos(el),math.sin(el),math.cos(yaw)*math.cos(el));canvas.paste(framed(mesh,m,cam,(70,56),720/36),(x+4,374));draw.text((x+83,389),'Map footprint   /   720p, span 36',font=small,fill='#b5c3bf')
    draw.text((12,423),'Local render of actual fitted triangles  ·  matching near views at 720p, span 6  ·  not a native capture',font=small,fill='#bcc4c0');canvas.save(output,quality=95,subsampling=0)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('before',type=Path);p.add_argument('after',type=Path);p.add_argument('output',type=Path);p.add_argument('--only',nargs='+',choices=TARGETS);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
    for air in a.only or TARGETS:plate(air,a.before/(air+'.glb'),a.after/(air+'.glb'),a.output/(air+'.jpg'))
