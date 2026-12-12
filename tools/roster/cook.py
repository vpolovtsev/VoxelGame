"""Build assets/models/roster.fga and its redistributable credits offline.

    python -B tools/roster/cook.py                  # full, requires every slot
    python -B tools/roster/cook.py --doctor ground  # cook one domain in memory

Requires Python 3.10+, NumPy, SciPy (ground islands), Pillow and Node (vendored
meshoptimizer). No network access, generation, per-player codecs or source GLBs at runtime. Run
source owners' preparation recipes before this command to regenerate the GLBs.
"""
import argparse
from collections import defaultdict
import hashlib
import json
import os
import struct

import numpy as np
from common import ROOT,OUT,DOMAINS,KINDS,FACTIONS,JOINTS,STUDIO,catalog,digest_file
from formats import EDGE,ENTRY,HEADER,RIG,MOUNT,Pages,source_nodes,pack_node,exterior_cue,vec
from formats_badge import mark_socket


def slot(k,f):return KINDS.index(k)*len(FACTIONS)+FACTIONS.index(f)


class Geometry:
    def __init__(self):
        self.records=[];self.keys={};self.shared={};self.vertices=0;self.indices=0

    def add(self,layer,vertices,indices):
        h=hashlib.sha256(struct.pack('<II',len(vertices),len(indices)));h.update(vertices);h.update(indices);surface=h.digest();key=(surface,layer)
        if key not in self.keys:
            if len(self.records)>=1024:raise ValueError('roster exceeds range budget')
            self.keys[key]=len(self.records)
            if surface in self.shared:
                payload=ENTRY.pack(b'Alias',0,self.shared[surface])+struct.pack('<I',layer)
            else:
                self.shared[surface]=len(self.records)
                head=ENTRY.pack(b'Roster',len(vertices),len(indices))+struct.pack('<I',layer)
                payload=b''.join((head,vertices,indices));self.vertices+=len(vertices);self.indices+=len(indices)
            self.records.append(payload)
            if self.vertices>550000 or self.indices>1200000:raise ValueError('roster exceeds immutable geometry budget')
        return self.keys[key]


def integer(v,lo,hi,what):
    if type(v)!=int or not lo<=v<=hi:raise ValueError(f'{what}: expected integer in {lo}..{hi}, got {v!r}')
    return v


def assembly(row,glb,nodes,layer,geometry,mesh_cache):
    parts=row['parts'];name=row['asset'];names=[m['node'] for m in parts]
    if not 1<=len(parts)<=160 or len(set(names))!=len(parts) or set(names)!=nodes.keys():
        raise ValueError(f'{name}: every active mesh must have exactly one mount; unbound={nodes.keys()-set(names)}, unknown={set(names)-nodes.keys()}')
    kind=row['kind']
    budget=8000 if kind in ('Rifle','AntiTank') else 4000 if kind in ('FPV','Recon','Loiter') else 18000
    frames={};counts=[];joints=[];radii=defaultdict(float);mounts=[];triangles=[];fixed=[];total=0
    for m in parts:
        node=m['node'];joint=m['joint'];group=nodes[node]
        if joint not in JOINTS:raise ValueError(f'{name}/{node}: unknown joint {joint!r}')
        if 'material' in m:
            actual={glb.material(g.material).get('name') for g in group}
            if actual!={m['material']}:raise ValueError(f'{name}/{node}: expected material {m["material"]!r}, got {actual}')
        side=integer(m.get('side',0),-1,1,node)
        if joint in ('upperarm','forearm','hand','thigh','shin','foot') and not side:raise ValueError(f'{name}/{node}: missing limb side')
        n=integer(m.get('frames',1),1,64,node);f=integer(m.get('frame',0),0,n-1,node);cycle=float(m.get('cycle',0))
        if not np.isfinite(cycle) or (cycle!=0 if n==1 else (cycle<=0 or joint!='track' or not side)):
            raise ValueError(f'{name}/{node}: invalid frame selection')
        if n>1:frames.setdefault((side,n,cycle),set()).add(f)
        cnt=sum(len(g.faces)*(1+bool(glb.material(g.material).get('doubleSided'))) for g in group)
        counts.append(cnt);total+=cnt/n;joints.append(joint)
    if any(s!=set(range(n)) for (_,n,_),s in frames.items()):raise ValueError(f'{name}: broken track cycle')
    if not {'body','pelvis','spine'}.intersection(joints):raise ValueError(f'{name}: missing body assembly')
    figure=kind in ('Rifle','AntiTank')
    if figure:
        limbs=('upperarm','forearm','hand','thigh','shin','foot')
        expected={(j,0) for j in ('pelvis','spine','head','gear')}|{(j,s) for j in limbs for s in (-1,1)}
        declared={(m['joint'],m.get('side',0)) for m in parts}
        if declared!=expected:
            raise ValueError(f'{name}: missing figure sockets {sorted(expected-declared)}, invalid {sorted(declared-expected)}')
        sockets={}
    turret=tip=np.zeros(3);has_tip=False;neutral_count=0
    for m,joint,cnt in zip(parts,joints,counts):
        node=m['node'];group=nodes[node];n=m.get('frames',1);f=m.get('frame',0);side=m.get('side',0)
        target=min(cnt,max(8,round(budget*cnt/max(1,total))))
        key=(node,target)
        if key not in mesh_cache:
            v,idx,c,size,world=pack_node(glb,node,group,target)
            mesh_cache[key]=(geometry.add(layer,v,idx),c,size,world,idx.reshape(-1,3))
        mesh,c,size,p,idx=mesh_cache[key];pivot=vec(m.get('pivot',c),node)
        if figure:
            last=sockets.setdefault((joint,side),pivot)
            if np.linalg.norm(last-pivot)>1e-5:raise ValueError(f'{name}: conflicting {joint},{side} rest pivots')
        default=[0,1,0] if joint in ('body','turret','rotor','dish','aerial') else ([0,0,1] if joint=='prop' else [1,0,0])
        axis=vec(m.get('axis',default),node);length=np.linalg.norm(axis)
        if length<1e-6: raise ValueError(f'{name}/{node}: zero rotation axis')
        axis/=length
        parent=m.get('parent','body').lower()
        if parent not in ('body','turret') or (parent=='turret' and 'turret' not in joints):
            raise ValueError(f'{name}/{node}: unknown parent {parent}')
        if f==0:
            triangles.append(p[idx]);fixed.append(joint=='body' and parent=='body');neutral_count+=len(idx)
            if joint=='turret':turret=pivot
            if joint=='gun' and (not has_tip or p[:,2].max()>tip[2]):
                tip=p[np.argmax(p[:,2])];has_tip=True
        key=None
        if joint in ('wheel','steer'):
            key=tuple(np.round(pivot,4));delta=p-pivot
            rr=np.max(np.linalg.norm(delta-(delta@axis)[:,None]*axis,axis=1))
            radii[key]=max(radii[key],rr)
        mounts.append((mesh,JOINTS.index(joint),side,int(parent=='turret' and joint not in ('turret','gun')),0,
                       *c,*size,*pivot,*axis,f,n,m.get('cycle',0),key))
    if figure:
        for a,b in (('upperarm','forearm'),('forearm','hand'),('thigh','shin'),('shin','foot')):
            if any(np.linalg.norm(sockets[a,s]-sockets[b,s])<=.0001 for s in (-1,1)):
                raise ValueError(f'{name}: collapsed {a}/{b} segment')
    if neutral_count>budget*1.25:raise ValueError(f'{name}: {neutral_count} rest triangles exceed budget {budget}')
    xyz=np.concatenate(triangles).reshape(-1,3);lo,hi=xyz.min(0),xyz.max(0);vec(lo,name);vec(hi,name)
    if np.any(hi-lo<1e-4):raise ValueError(f'{name}: flat assembly')
    if figure:mark,normal,mark_size=np.zeros(3),(0.,1.,0.),0.
    else:
        skin=np.repeat(fixed,[len(t) for t in triangles])
        mark,normal,mark_size=mark_socket(xyz.reshape(-1,3,3),skin)
    if kind in ('Plane','Heli'):
        body=np.concatenate([t for t,is_body in zip(triangles,fixed) if is_body])
        nose,wing=(exterior_cue(body,vec(row[key],key),max((hi-lo).max()*.012,.005),key) for key in ('noseCue','wingCue'))
    else:nose=wing=np.zeros(3)
    record=RIG.pack(len(mounts),*lo,*hi,*mark,*turret,*tip,*nose,*wing,*normal,mark_size)
    return record+b''.join(MOUNT.pack(*m[:-1],radii[m[-1]] if m[-1] is not None else 0.) for m in mounts),neutral_count


def cook(domains,publish,preview=False):
    rows,credits,inputs=catalog(domains);pages=Pages();geom=Geometry();rigs=[];unique={};mount_count=0
    slots=[65535]*len(KINDS)*len(FACTIONS);assignments=[];groups=defaultdict(list)
    # Soldier roles share a uniform and skeleton. A shared drone airframe
    # instead receives a separate fitted paint chart per operator.
    for row in rows:
        if row['domain']=='drones':
            for faction in row['factions']:
                groups[row['path'],faction].append({**row,'factions':[faction]})
        else:groups[row['path'],None].append(row)
    for (path,_),group in groups.items():
        try:
            domain=group[0]['domain']
            glb,nodes,layer=source_nodes(path,pages,256 if domain=='drones' else 512);cache={}
            if domain=='ground':
                from ground_finish import finish
                finish(group[0],glb,nodes,pages,layer)
            elif domain in ('aviation','drones'):
                from air_finish import finish
                finish(group[0],glb,nodes,pages,layer)
            for row in group:
                fitted=nodes
                if row['kind']=='Tank':
                    from ground_source import roof_station
                    row,fitted=roof_station(row,nodes)
                record,triangles=assembly(row,glb,fitted,layer,geom,cache)
                if record not in unique:
                    unique[record]=len(rigs);rigs.append(record);mount_count+=len(row['parts'])
                index=unique[record]
                for faction in row['factions']:
                    slots[slot(row['kind'],faction)]=index
                    assignments.append({'kind':row['kind'],'faction':faction,'depiction':row['depiction'],'credits':row['keys'],
                                        'asset':row['asset'],'rig':index,'parts':len(row['parts']),'rest_triangles':triangles})
        except (ValueError,KeyError,TypeError,IndexError) as e:
            raise ValueError(f'{path.relative_to(ROOT)}: {e}') from e
    if mount_count>2048:raise ValueError('too many mounts')
    bindings=struct.pack('<'+'H'*len(slots),*slots)
    offset=HEADER.size+len(bindings)+sum(map(len,rigs))+sum(map(len,geom.records))
    header=HEADER.pack(b'FGR2',EDGE,len(pages.layers),len(geom.records),geom.vertices,geom.indices,len(rigs),mount_count,offset)
    stats={'rigs':len(rigs),'mounts':mount_count,'ranges':len(geom.records),'vertices':geom.vertices,
           'indices':geom.indices,'material_pages':len(pages.layers),'bytes':offset+len(pages.layers)*EDGE**2*8}
    print(json.dumps(stats));print(f'{len(assignments)} licensed playable assignments ({", ".join(domains)})')
    def binary():
        yield header;yield bindings;yield from rigs;yield from geom.records
        for channel in (0,1):
            for page in pages.layers:yield page[channel]
    if not publish:return b''.join(binary()) if preview else None
    if slots.count(65535)!=1 or slots[slot(*STUDIO)]!=65535:raise ValueError('refusing to ship an incomplete catalog')
    assignments.sort(key=lambda r:slot(r['kind'],r['faction']))
    # Stage outside assets/: CMake discovers the package with an assets glob,
    # so an interrupted or concurrent rebuild must never package .tmp files.
    stage=ROOT/'build/.tmp';stage.mkdir(exist_ok=True,parents=True)
    def write_temp(name,chunks):
        path=stage/(name+'.tmp');h=hashlib.sha256()
        with path.open('wb') as file:
            for chunk in chunks:file.write(chunk);h.update(chunk)
        return h.hexdigest()
    sha=write_temp('roster.fga',binary())
    for recipe in ('ground_finish.py','air_finish.py'):
        path=ROOT/'tools/roster'/recipe
        inputs[path.relative_to(ROOT).as_posix()]=digest_file(path)
    receipt={'format':'FGR2','sha256':sha,'resources':stats,'recipe':'python -B tools/roster/cook.py',
             'changes':'Fitted and quantized each articulated part; preserved outward-facing creases and separated turret and roof artwork. Fitted faction markings to the exposed skin. New portrait and equipment finishes, weathered vehicle exteriors, and separate operator liveries on shared airframes. These are fictional game depictions, not exact replicas. The Russian tank and NATO helicopter use editable Blender workshop exteriors.',
             'base_atlas':'NATO Tank remains the Goyko studio assembly. See atlas.CREDITS.txt.',
             'assignments':assignments,'credits':credits,'inputs_sha256':inputs}
    lines=['Fieldglass | exterior unit artwork','',receipt['base_atlas'],receipt['changes'],'', 'Playable depictions']
    for r in assignments:lines.append(f'{r["faction"]} {r["kind"]}: {r["depiction"]} [{", ".join(r["credits"])}]')
    for k,c in credits.items():
        lines.extend(('',f'[{k}] {c["title"]} — {c["author"]}',c['source'],f'{c["license"]}: {c["license_url"]}',f'Changes: {c["changes"]}'))
        for field in ('author','copyright'):
            entry=c.get('embedded_notice',{}).get(field)
            if entry:lines.append(f'Original {field}: {entry}')
        # Additional author/copyright notices supplied by the original creator.
        for field in ('notice','attribution','copyright'):
            if c.get(field):lines.append(str(c[field]))
    write_temp('roster.sources.json',[(json.dumps(receipt,indent=2,ensure_ascii=False)+'\n').encode()]);write_temp('roster.CREDITS.txt',[('\n'.join(lines)+'\n').encode()])
    for name in ('roster.sources.json','roster.CREDITS.txt','roster.fga'):os.replace(stage/(name+'.tmp'),OUT/name)
    print(f'{sha}  assets/models/roster.fga')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--doctor',nargs='+',choices=DOMAINS,help='cook and check specified domains without writing player assets')
    args=p.parse_args()
    cook(tuple(args.doctor) if args.doctor else DOMAINS,not args.doctor)
