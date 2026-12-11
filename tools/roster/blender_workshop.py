"""Blender-side art recipe. Run using blender_finish.py for isolated offline I/O."""
import json
import math
from collections import Counter
from pathlib import Path
import sys

import bmesh
import bpy
from mathutils import Vector

HERE=Path(__file__).resolve().parent;sys.path.insert(0,str(HERE))
from finish_inputs import FINISH, derivative, notice
from common import ROOT, SOURCE, digest_file

WORK=ROOT/'.cache/roster/blender-finish'


def blender(p):return Vector((p[0],-p[2],p[1]))
def game(p):return Vector((p.x,p.z,-p.y))


def paint(name,rgb,rough,metal=0.):
    mat=bpy.data.materials.new(name);mat.use_nodes=True;mat.use_backface_culling=True
    shader=mat.node_tree.nodes.get('Principled BSDF');c=[v/255 for v in rgb]
    rgba=[x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4 for x in c]+[1]
    mat.diffuse_color=rgba;shader.inputs['Base Color'].default_value=rgba
    shader.inputs['Metallic'].default_value=metal;shader.inputs['Roughness'].default_value=rough
    return mat


def geometry(label,parent,points,faces,material,smooth=False):
    """Editable parts stay separate in the .blend. Export joins to existing rig nodes."""
    mesh=bpy.data.meshes.new(label);mesh.from_pydata([blender(p) for p in points],[],faces);mesh.update()
    bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces));bm.to_mesh(mesh);bm.free()
    ob=bpy.data.objects.new(label,mesh);bpy.context.scene.collection.objects.link(ob);ob.data.materials.append(material)
    if smooth:
        for face in mesh.polygons:face.use_smooth=True
    ob.parent=parent;ob.matrix_parent_inverse=parent.matrix_world.inverted()
    return ob


def pipe(label,parent,path,radius,mat,sides=8,loop=False):
    """Editable section rings, with parallel transported axes around bends."""
    p=list(map(Vector,path));points=[];faces=[];prev=None
    for i,c in enumerate(p):
        a=p[i-1] if i or loop else c;b=p[(i+1)%len(p)] if i+1<len(p) or loop else c
        tangent=((c-a).normalized()+(b-c).normalized()).normalized()
        ref=prev if prev is not None else (Vector((1,0,0)) if abs(tangent.x)<.85 else Vector((0,0,1)))
        u=(ref-ref.dot(tangent)*tangent).normalized();v=tangent.cross(u);prev=u
        for j in range(sides):
            t=2*math.pi*j/sides;points.append(c+radius*(u*math.cos(t)+v*math.sin(t)))
    for i in range(len(p) if loop else len(p)-1):
        for j in range(sides):
            a=i*sides+j;b=i*sides+(j+1)%sides;c=(b+sides)%len(points);d=(a+sides)%len(points);faces.append((a,b,c,d))
    if not loop:faces.extend((tuple(range(sides-1,-1,-1)),tuple(range(len(points)-sides,len(points)))))
    return geometry(label,parent,points,faces,mat,True)


def deck(ob,x,z):
    inv=ob.matrix_world.inverted();origin=inv@blender((x,2,z));direction=(inv.to_3x3()@Vector((0,0,-1))).normalized()
    hit,p,*_=ob.ray_cast(origin,direction)
    if not hit:raise ValueError(f'{ob.name}: finish misses donor at {x,z}')
    return (ob.matrix_world@p).z


def rim(label,ob,x,z,w,d,r,height,mat):
    # Pressed, radiused perimeter with a real turned edge (not an ink rectangle).
    outline=[]
    for sx,sz,angle in [(1,1,0),(-1,1,90),(-1,-1,180),(1,-1,270)]:
        for i in range(4):
            t=math.radians(angle+30*i);outline.append((sx*(w/2-r)+r*math.cos(t),sz*(d/2-r)+r*math.sin(t)))
    points=[];faces=[];n=len(outline)
    for scale,h in [(1.,-.003),(1.,height*.65),(.96,height)]:
        for dx,dz in outline:
            xx,zz=x+dx*scale,z+dz*scale;points.append((xx,deck(ob,xx,zz)+h,zz))
    for i in range(2):
        for j in range(n):
            a=i*n+j;b=i*n+(j+1)%n;faces.append((a,b,b+n,a+n))
    faces.extend((tuple(reversed(range(n))),tuple(range(2*n,3*n))))
    return geometry(label,ob,points,faces,mat)


def louvers(ob,x,z,w,d,n,well,lip,label):
    rim(label+' | inset surround',ob,x,z,w,d,min(w,d)*.085,.006,well)
    # Folded metal section; dark gaps are open to the well, not alpha or a stripe map.
    points=[];faces=[];step=(d*.83)/n
    for j in range(n):
        zz=z+(j+.5-n*.5)*step;offset=len(points)
        for side in (-1,1):
            xx=x+side*w*.432
            for dz,h in [(-.33*step,.006),(-.30*step,.008),(.02*step,.017),(.31*step,.017),(.31*step,.012)]:
                points.append((xx,deck(ob,xx,zz+dz)+h,zz+dz))
        for k in range(5):
            a=offset+k;b=offset+(k+1)%5;faces.append((a,b,b+5,a+5))
        faces.extend(tuple(offset+i+t for i in range(5)) for t in (0,5))
    geometry(label+' | folded vanes',ob,points,faces,lip)


def canvas_roll(turret):
    cloth=paint('Waxed canvas | faded olive drab',(127,122,89),.92)
    hem=paint('Canvas selvage',(104,99,74),.94);leather=paint('Dark saddle web',(67,61,46),.78)
    keep=paint('Strap keepers | dull nickel',(132,131,105),.51,.34)
    # Two narrow strap indents divide a softly sagged, folded roll. Elliptical
    # section, broken ends and nonuniform loft are visible from rear/overhead.
    zz=-.373;yy=deck(turret,0,zz)+.025;n=20
    stations=[-.186,-.182,-.17,-.145,-.115,-.108,-.099,-.090,-.083,-.055,0,.061,.085,.092,.100,.109,.118,.15,.17,.182,.186]
    def surface(x,a,extra=0.):
        pinch=.20*math.exp(-((abs(x)-.100)/.012)**2);t=x/.186
        wrinkle=.032*math.cos(5*a+7*t)+.041*math.sin(3*a-4*t)+.022*math.sin(2*a+10*t)
        k=(1-pinch)*(1+wrinkle)*(1-.11*abs(t)**6)
        return (x,yy+(.041*k+extra)*math.sin(a)+.004*t*t,zz+(.063*k+extra)*math.cos(a)+.003*math.sin(4*t))
    def rings(label,xs,extra,mat):
        points=[surface(x,2*math.pi*j/n,extra) for x in xs for j in range(n)];faces=[]
        for i in range(len(xs)-1):
            for j in range(n):
                a=i*n+j;b=i*n+(j+1)%n;faces.append((a,b,b+n,a+n))
        faces.extend((tuple(reversed(range(n))),tuple(range(len(points)-n,len(points)))))
        ob=geometry(label,turret,points,faces,mat,True)
        for f in ob.data.polygons[-2:]:f.use_smooth=False
    rings('Cinched canvas roll',stations,0,cloth)
    for side in (-1,1):
        x=side*.100;rings('Woven strap',sorted([x-.010,x-.006,x,x+.006,x+.010]),.0025,leather)
        pipe('Buckle rim',turret,[surface(x+u,a,.0045) for u,a in [(-.011,.86),(.011,.86),(.011,1.18),(-.011,1.18)]],.0026,keep,6,True)
        # Spiral hem reads as a roll rather than a capped pipe when seen side-on.
        path=[]
        for j in range(32):
            a=(j/31)*2.9*math.pi;r=.19+.62*j/31;x,y,z=surface(.186*side,a)
            path.append((x+side*.001,yy+(y-yy)*r,zz+(z-zz)*r))
        pipe('Rolled selvage',turret,path,.002,hem,5)


def wheel_cap(ob,pts,cy,cz,r,mat):
    side=1 if pts[0].x>0 else -1
    # Position the cap on the *real* dished face, behind the outer tire lip.
    inv=ob.matrix_world.inverted()
    hit,p,*_=ob.ray_cast(inv@blender((1.5*side,cy,cz)),inv.to_3x3()@Vector((-side,0,0)))
    if not hit:return  # retain an open bore on the end wheels
    center=side*(ob.matrix_world@p).x
    depth=min(max(side*p.x for p in pts)-center,r*.19)
    if depth<.001:return
    points=[];faces=[];n=12
    for rad,offset in [(.3,-.015*r),(.29,.31*depth),(.224,.94*depth),(.174,depth)]:
        for j in range(n):
            a=2*math.pi*j/n;points.append((side*(center+offset),cy+rad*r*math.sin(a),cz+rad*r*math.cos(a)))
    for i in range(3):
        for j in range(n):
            a=i*n+j;b=i*n+(j+1)%n;faces.append((a,b,b+n,a+n))
    faces.extend((tuple(reversed(range(n))),tuple(range(3*n,4*n))))
    cap=geometry('Axle dust cap',ob,points,faces,mat,True)
    for face in cap.data.polygons[-2:]:face.use_smooth=False


def tank():
    body=bpy.data.objects['Body'];turret=bpy.data.objects['Turret']
    wells=paint('Inset grille wells',(46,48,42),.87,.06);lip=paint('Deck grille enamel',(115,118,92),.63,.13)
    lids=paint('Fender pressed covers',(99,104,82),.76);grip=paint('Galvanised loops',(134,134,105),.61,.25)
    for side in (-1,1):
        louvers(body,.13*side,-.644,.204,.12,7,wells,lip,'Engine deck')
        for z in (.47,.683):
            x=side*.355;rim('Fender locker lid',body,x,z,.132,.167,.014,.008,lids)
            path=[]
            for dz,h in [(-.036,.007),(-.033,.023),(-.026,.027),(.026,.027),(.033,.023),(.036,.007)]:
                zz=z+dz;path.append((x,deck(body,x,zz)+h,zz))
            pipe('Locker bail',body,path,.0045,grip)
    canvas_roll(turret)
    hubs=paint('Pressed steel hubs',(103,108,81),.67,.15);rings=paint('Wheel flange',(83,85,72),.56,.29)
    caps=paint('Axle caps | olive enamel',(126,126,101),.57,.18)
    shader=hubs.node_tree.nodes.get('Principled BSDF')
    for normal,file in [(False,'pressing.png'),(True,'pressing-normal.png')]:
        tex=hubs.node_tree.nodes.new('ShaderNodeTexImage');tex.image=bpy.data.images.load(str(WORK/file))
        if normal:
            tex.image.colorspace_settings.name='Non-Color';decode=hubs.node_tree.nodes.new('ShaderNodeNormalMap')
            hubs.node_tree.links.new(tex.outputs['Color'],decode.inputs['Color']);hubs.node_tree.links.new(decode.outputs['Normal'],shader.inputs['Normal'])
        else:hubs.node_tree.links.new(tex.outputs['Color'],shader.inputs['Base Color'])
        tex.image.pack()
    # Tint existing pressed faces using the individual axle centre. Do not
    # round a sprocket, inflate a tire or change any tread frame/radius.
    for ob in [o for o in bpy.context.scene.objects if o.name.startswith('Wheel')]:
        pts=[game(ob.matrix_world@v.co) for v in ob.data.vertices]
        lo=[min(v[i] for v in pts) for i in range(3)];hi=[max(v[i] for v in pts) for i in range(3)]
        cy,cz=(lo[1]+hi[1])/2,(lo[2]+hi[2])/2;r=(hi[1]-lo[1])/2
        h=len(ob.data.materials);ob.data.materials.append(hubs);ob.data.materials.append(rings)
        uv=ob.data.uv_layers.active or ob.data.uv_layers.new(name='Wheel press tool')
        for f in ob.data.polygons:
            if abs(f.normal.x)<.30:continue
            p=game(ob.matrix_world@f.center);rho=math.hypot(p.y-cy,p.z-cz)/r
            if rho<.69:
                f.material_index=h
                for i in f.loop_indices:
                    p=pts[ob.data.loops[i].vertex_index]
                    uv.data[i].uv=(.5+.49*(p.z-cz)/r,.5+.49*(p.y-cy)/r)
            elif rho<.83:f.material_index=h+1
        wheel_cap(ob,pts,cy,cz,r,caps)


def helicopter():
    body=bpy.data.objects['Body'];mesh=body.data
    glass=bpy.data.materials['OpaqueGlazing'];rubber=paint('Canopy compressed seals',(49,56,51),.86)
    well=paint('Nacelle openings',(47,53,46),.88);lip=paint('Nacelle vent enamel',(118,126,104),.66,.1)
    handle=paint('Cabin boarding stirrups',(115,120,99),.62,.24)
    layer=mesh.uv_layers.active;edges=Counter();geo={};normals={}
    for f in mesh.polygons:
        if mesh.materials[f.material_index]!=glass:continue
        corners=[]
        for i in f.loop_indices:
            p=body.matrix_world@mesh.vertices[mesh.loops[i].vertex_index].co;gp=game(p)
            # The old material was a uniform factor. Map just the panes, keeping all other loop UVs.
            layer.data[i].uv=(.01+.98*max(0,min(1,(gp.z-.638)/.435)),.01+.98*max(0,min(1,(gp.y-.29)/.24)))
            key=tuple(round(v,5) for v in gp);geo[key]=gp;corners.append(key)
            normals[key]=normals.get(key,Vector((0,0,0)))+game(body.matrix_world.to_3x3()@f.normal)
        for a,b in zip(corners,corners[1:]+corners[:1]):edges[tuple(sorted((a,b)))]+=1
    shader=glass.node_tree.nodes.get('Principled BSDF');shader.inputs['Roughness'].default_value=.235
    image=glass.node_tree.nodes.new('ShaderNodeTexImage');image.image=bpy.data.images.load(str(WORK/'smoked-glass.png'));image.image.pack()
    glass.node_tree.links.new(image.outputs['Color'],shader.inputs['Base Color'])
    # Trace the real separate panes, not the diagonal triangulation lines.
    adj={}
    for (a,b),n in edges.items():
        if n==1:adj.setdefault(a,set()).add(b);adj.setdefault(b,set()).add(a)
    while adj:
        first=min(adj);key=first;path=[]
        while key in adj:
            path.append(geo[key]+normals[key].normalized()*.002);nxt=min(adj[key])
            adj[key].remove(nxt);adj[nxt].remove(key)
            for k in (key,nxt):
                if not adj[k]:del adj[k]
            key=nxt
        if key!=first:raise ValueError('Open donor pane perimeter')
        pipe('Tandem pane | extruded gasket',body,path,.0048,rubber,8,True)
    for side in (-1,1):
        x=side*.156;louvers(body,x,.158,.098,.171,7,well,lip,'Nacelle access bank')
        for start,end in [(.58,.71),(.79,.92)]:
            path=[]
            for z,xx,h in [(start,.145,-.006),(start+.008,.169,.009),(start+.024,.181,.012),(end-.022,.181,.012),(end-.006,.169,.009),(end,.145,-.006)]:
                path.append((side*xx,deck(body,side*.138,z)+h,z))
            pipe('Cabin step rail',body,path,.005,handle,8)


def prepare(rel,asset,out,credits):
    bpy.ops.wm.read_factory_settings(use_empty=True);bpy.context.preferences.filepaths.save_version=0
    bpy.ops.import_scene.gltf(filepath=str(asset),merge_vertices=False)
    bpy.context.view_layer.update()
    source_mat='t90_Materiale' if asset.stem=='t90' else 'lambert2'
    mat=bpy.data.materials[source_mat];shader=mat.node_tree.nodes.get('Principled BSDF')
    tex=shader.inputs['Base Color'].links[0].from_node
    tex.image=bpy.data.images.load(str(WORK/(asset.stem+'-enamel.png')));tex.image.pack()
    tank() if asset.stem=='t90' else helicopter()
    scene=bpy.context.scene;scene['source_credit']=credits;scene['fitted_donor']=rel
    scene['fitted_donor_sha256']=digest_file(asset)
    for ob in scene.objects:
        if ob.name.startswith('Track') and ob.name[-1] in '123':ob.hide_set(True);ob.hide_render=True
    bpy.ops.file.pack_all();bpy.ops.object.select_all(action='DESELECT');bpy.context.view_layer.objects.active=bpy.data.objects['Body']
    for area in bpy.context.screen.areas:
        if area.type=='VIEW_3D':
            s=area.spaces.active;s.region_3d.view_distance=3.65;s.region_3d.view_location=(0,0,.34)
            s.region_3d.view_rotation=Vector((-.8,1,-.72)).to_track_quat('-Z','Y');s.overlay.show_floor=False;s.overlay.show_axis_x=False;s.overlay.show_axis_y=False
            s.shading.color_type='TEXTURE'
    text=bpy.data.texts.new('Attribution and export');text.write(credits+'\n\nThe alternate belt poses are hidden in this rest view only. Finish objects are parented to their rigid mount. To publish edits: python -B tools/roster/blender_finish.py --from-blend '+asset.stem+'\n')
    bpy.ops.wm.save_as_mainfile(filepath=str(out.with_suffix('.blend')),compress=True)


def publish(out,credits):
    obs=list(bpy.context.scene.objects)
    for ob in obs:ob.hide_set(False);ob.hide_render=False
    for parent in [ob for ob in obs if ob.parent is None and ob.type=='MESH' and ob.children]:
        bpy.ops.object.select_all(action='DESELECT');parent.select_set(True);bpy.context.view_layer.objects.active=parent
        for child in list(parent.children):child.select_set(True)
        bpy.ops.object.join()
    bpy.ops.export_scene.gltf(filepath=str(out),export_format='GLB',export_yup=True,export_materials='EXPORT',export_normals=True,
        export_texcoords=True,export_image_format='AUTO',export_copyright=credits.splitlines()[0],export_extras=True,export_animations=False)


rel,mode=sys.argv[sys.argv.index('--')+1:];asset=SOURCE/rel;out=derivative(asset);key,changes=FINISH[rel]
credit=json.loads((SOURCE/rel.split('/')[0]/'sources.json').read_text('utf8'))[key];credits=notice(credit,changes)
if mode=='prepare':prepare(rel,asset,out,credits)
elif bpy.context.scene.get('fitted_donor')!=rel or bpy.context.scene.get('fitted_donor_sha256')!=digest_file(asset):
    raise ValueError('Editable scene does not match the pinned prepared donor')
publish(out,credits)
