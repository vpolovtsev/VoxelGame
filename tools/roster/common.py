"""Validation and traceable inputs shared by the offline Fieldglass roster cook."""
import hashlib
import json
import re
import struct
from pathlib import Path
from urllib.parse import urlparse
from finish_inputs import FINISH, derivative

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'references/asset-library/roster'
OUT = ROOT / 'assets/models'
DOMAINS = ('ground', 'aviation', 'drones', 'infantry')
KINDS = ('Rifle','AntiTank','Tank','Artillery','Recon','Loiter','FPV','Plane','Heli','Jammer')
FACTIONS = ('NATO','China','Russia','Iran')
JOINTS = ('body','turret','gun','wheel','steer','track','aerial','rotor','tailrotor','prop','dish','control',
          'pelvis','spine','head','upperarm','forearm','hand','thigh','shin','foot','gear','bearing','secondary')
STUDIO = ('Tank', 'NATO')
INFANTRY_RECIPES = ('infantry_cook.py','infantry_drape.py','infantry_finish.py')


def load(path):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f'{path}: duplicate JSON key {key!r}')
            result[key] = value
        return result
    return json.loads(path.read_text('utf-8-sig'), object_pairs_hook=unique)


def asset_path(value, domain):
    if not isinstance(value, str) or not value.strip() or Path(value).is_absolute():
        raise ValueError(f'{domain}: expected a repository-relative source path, got {value!r}')
    p = (ROOT / value).resolve()
    if not p.is_relative_to(SOURCE / domain) or not p.is_file():
        raise ValueError(f'{value}: missing local file in roster/{domain}')
    return p


def digest_file(p):
    h = hashlib.sha256()
    with p.open('rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def infantry_receipt(rows,hash_file=digest_file):
    """Bind the fitted meshes and rig to one run of the separate tailoring step."""
    scripts=[ROOT/'tools/roster'/name for name in INFANTRY_RECIPES]
    rigs=SOURCE/'infantry/rigs.json'
    # The same checkout may use CRLF or LF. Never translate binary GLB bytes.
    def text_hash(p):
        return hashlib.sha256(p.read_bytes().replace(b'\r\n',b'\n')).hexdigest()
    return {'recipes':{p.relative_to(ROOT).as_posix():text_hash(p) for p in scripts},
            'rigs_sha256':text_hash(rigs),
            'glb_sha256':{asset:hash_file(ROOT/asset) for asset in sorted({r['asset'] for r in rows})}}


def retained_evidence(p,value,hash_file):
    """Cross-check attribution against the publisher snapshot, plus the
    original GLB's own embedded grant where present. No network lookups."""
    source=urlparse(value['source']);license_path=urlparse(value['license_url']).path.rstrip('/')
    evidence={};files={}
    if p.suffix.lower()=='.glb':
        with p.open('rb') as f:
            magic,version,total,n,kind=struct.unpack('<4s4I',f.read(20))
            if magic!=b'glTF' or version!=2 or kind!=0x4E4F534A or n>total-20:
                raise ValueError(f'{p}: invalid original GLB')
            asset=json.loads(f.read(n)).get('asset',{})
        embedded=asset.get('extras',{})
        if isinstance(embedded,dict):
            for k in ('author','source','license','title'):
                if embedded.get(k):evidence[k]=embedded[k]
        if asset.get('copyright'):evidence['copyright']=asset['copyright']
        if evidence.get('license') and ('creativecommons.org' in evidence['license'] and license_path+'/' not in evidence['license'].rstrip(')')+'/' or
            any(token in evidence['license'].lower() for token in ('-nc','-nd','noncommercial','all rights reserved'))):
            raise ValueError(f'{p}: embedded license conflicts with published grant')
    if source.hostname in ('sketchfab.com','www.sketchfab.com','api.sketchfab.com'):
        uid=re.search(r'[a-fA-F0-9]{32}',source.path)
        if not uid:raise ValueError(f'{p}: source URL does not identify a Sketchfab model')
        uid=uid.group().lower()
        if evidence.get('source') and uid not in evidence['source'].lower():raise ValueError(f'{p}: source GLB is a different publication')
        for path in sorted(p.parent.glob('*.json')):
            snap=load(path)
            if not isinstance(snap,dict) or snap.get('uid')!=uid:continue
            grant=snap.get('license') or {}
            if urlparse(grant.get('url','')).path.rstrip('/')!=license_path:raise ValueError(f'{p}: asset listing license mismatch')
            user=snap['user']
            if not any(s and s.casefold() in value['author'].casefold() for s in (user.get('displayName'),user.get('username'))):
                raise ValueError(f'{p}: attribution omits publisher artist {user.get("displayName")}')
            files[path.relative_to(ROOT).as_posix()]=hash_file(path);break
        else:raise ValueError(f'{p}: missing retained asset-specific listing for {uid}')
    else:
        # Non-GLB author bundles may include separately stored textures and
        # artist/rights metadata. Pin them too, not merely a Collada mesh.
        for path in sorted(p.parent.rglob('*')):
            if path.is_file() and path!=p:files[path.relative_to(ROOT).as_posix()]=hash_file(path)
        listing=p.parent/'listing.json'
        if listing.is_file():
            grant=load(listing).get('license_url')
            if grant and urlparse(grant).path.rstrip('/')!=license_path:raise ValueError(f'{p}: listing license mismatch')
    return {'embedded_notice':evidence,'supporting_files_sha256':files}


def credit_record(key, value, domain, hash_file):
    for field in ('title','author','source','license','license_url','changes','original'):
        if not isinstance(value.get(field),str) or not value[field].strip():
            raise ValueError(f'{domain}/{key}: missing {field}')
    label = value['license'].lower()
    url = urlparse(value['license_url'])
    code = url.path.strip('/').split('/')
    cc = (url.hostname in ('creativecommons.org','www.creativecommons.org') and
          len(code)>=3 and (code[:2] == ['licenses','by'] and code[2] in ('2.0','2.5','3.0','4.0') or
                            code[:2] in (['publicdomain','zero'],['publicdomain','mark']) and code[2]=='1.0'))
    public = ('public domain' in label and url.hostname and url.hostname.endswith('.gov'))
    if url.scheme not in ('http','https') or not (cc or public) or any(x in label for x in ('noncommercial','editorial','-nc','-nd','no derivatives')):
        raise ValueError(f'{domain}/{key}: unsupported commercial derivative/redistribution license: {label} ({url.geturl()})')
    if not urlparse(value['source']).hostname:
        raise ValueError(f'{domain}/{key}: missing original publication URL')
    p = asset_path(value['original'],domain)
    actual = hash_file(p)
    if value.get('original_sha256',actual).lower()!=actual:
        raise ValueError(f'{domain}/{key}: original SHA-256 mismatch')
    return {**value,'original_sha256':actual,**retained_evidence(p,value,hash_file)}


def catalog(domains=DOMAINS):
    # Partial doctor runs never publish a partial player catalog.
    from functools import lru_cache
    hash_file = lru_cache(maxsize=None)(digest_file)
    rows,credits,inputs,slots=[],{}, {},set()
    for domain in domains:
        directory=SOURCE/domain
        rigs,source=directory/'rigs.json',directory/'sources.json'
        for path in (rigs,source): inputs[path.relative_to(ROOT).as_posix()]=hash_file(path)
        records=load(source)
        for key, value in records.items(): credits[f'{domain}/{key}']=credit_record(key,value,domain,hash_file)
        declared=load(rigs)
        if not isinstance(declared,list) or not declared: raise ValueError(f'{rigs}: expected nonempty rig array')
        for row in declared:
            kind=row['kind']; factions=row['factions']; depiction=row['depiction']
            if kind not in KINDS or not isinstance(factions,list) or not factions or not isinstance(depiction,str) or not depiction.strip():
                raise ValueError(f'{rigs}: invalid kind, faction list or depiction')
            for faction in factions:
                slot=(kind,faction)
                if faction not in FACTIONS or slot in slots or slot==STUDIO: raise ValueError(f'{rigs}: invalid/duplicate slot {slot}')
                slots.add(slot)
            keys=[row['credit'],*row.get('additionalCredits',[])]
            names=[f'{domain}/{k}' for k in keys]
            if any(k not in credits for k in names): raise ValueError(f'{rigs}: missing provenance {keys}')
            p=asset_path(row['asset'],domain)
            if p.suffix.lower()!='.glb': raise ValueError(f'{p}: expected embedded rigid GLB')
            inputs[p.relative_to(ROOT).as_posix()]=hash_file(p)
            edition=FINISH.get(p.relative_to(SOURCE).as_posix())
            if edition:
                key,changes=edition
                source_hash=inputs[p.relative_to(ROOT).as_posix()]
                p=asset_path(derivative(p).relative_to(ROOT).as_posix(),domain)
                receipt=p.with_suffix('.receipt.json')
                proof=load(receipt);actual=hash_file(p)
                if proof['source_sha256']!=source_hash or proof['glb_sha256']!=actual or key!=row['credit']:
                    raise ValueError(f'{p}: stale workshop edition; rerun blender_finish.py')
                inputs[p.relative_to(ROOT).as_posix()]=actual
                inputs[receipt.relative_to(ROOT).as_posix()]=hash_file(receipt)
                credits[names[0]]['changes']+=' '+changes
                row={**row,'asset':p.relative_to(ROOT).as_posix()}
            rows.append({**row,'keys':names,'domain':domain,'path':p})
        if domain=='infantry':
            receipt=directory/'field.receipt.json'
            if not receipt.is_file() or load(receipt)!=infantry_receipt(declared,hash_file):
                raise ValueError('Stale fitted infantry; rerun python -B tools/roster/infantry_cook.py')
            for path in (receipt,*(ROOT/'tools/roster'/name for name in INFANTRY_RECIPES)):
                inputs[path.relative_to(ROOT).as_posix()]=hash_file(path)
    if tuple(domains)==DOMAINS:
        missing={(k,f) for k in KINDS for f in FACTIONS}-{STUDIO}-slots
        if missing: raise ValueError(f'missing playable roster slots: {sorted(missing)}')
    used={k for row in rows for k in row['keys']}
    return rows,{k:credits[k] for k in sorted(used)},inputs
