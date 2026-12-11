"""Bake redistributable Poly Haven HDR photographs into roughness-filtered D3D cubemaps.
Run from any directory with Python 3 and numpy. All downloads and outputs stay in the project.
This is an asset-authoring tool; the game/build never downloads or processes a panorama.
"""
import hashlib
import io
import math
from pathlib import Path
import struct
import urllib.request
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / '.cache' / 'sky'
OUT = ROOT / 'assets' / 'sky'
SOURCES = [('kloofendal_48d_partly_cloudy_puresky', 'c69498687e876bf68d2a8b8a62234eb9'),
           ('overcast_soil_puresky', '7fbca6264f4618a787092b9e1679a578')]
EDGE = 128
LEVELS = EDGE.bit_length()


def radiance(name, digest):
    path = CACHE / (name + '.hdr')
    if not path.exists():
        url = 'https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/1k/' + name + '_1k.hdr'
        with urllib.request.urlopen(url, timeout=50) as response:
            path.write_bytes(response.read())
    raw = path.read_bytes()
    if hashlib.md5(raw).hexdigest() != digest:
        raise ValueError(f'Poly Haven source fingerprint differs for {name}')
    data = io.BytesIO(raw)
    while line := data.readline():
        if line.startswith(b'-Y '):
            break
    a,h,b,w = line.split()
    if (a,b) != (b'-Y',b'+X'):
        raise ValueError('Expected a top-down Radiance panorama')
    h,w = int(h),int(w)
    rgbe = np.empty((h,4,w), dtype=np.uint8)
    for row in rgbe:
        if data.read(4) != bytes([2,2,w >> 8,w & 255]):
            raise ValueError('Expected Radiance per-channel RLE')
        for ch in row:
            pos = 0
            while pos < w:
                n, = data.read(1)
                if n == 0:
                    raise ValueError('Empty Radiance packet')
                if n > 128:
                    n -= 128
                    ch[pos:pos+n] = data.read(1)[0]
                else:
                    ch[pos:pos+n] = np.frombuffer(data.read(n),np.uint8)
                pos += n
            if pos != w:
                raise ValueError('Radiance scanline overflow')
    rgbe = np.moveaxis(rgbe,1,2)
    rgb = np.ldexp(rgbe[:,:,:3].astype(np.float32),rgbe[:,:,3:4].astype(np.int16)-136)
    lum = rgb @ np.array([.2126,.7152,.0722],dtype=np.float32)
    upper = lum[:h//2]
    _, peak = np.unravel_index(upper.argmax(),upper.shape)
    brightest = ((peak+.5)/w-.5)*2*np.pi
    # The direct solar lobe is budgeted separately by the traced key light.
    rgb *= np.minimum(1,np.percentile(upper,97.5)/np.maximum(lum,1.e-10))[:,:,None]
    theta = (np.arange(h//2)+.5)*np.pi/h
    weights = np.sin(theta)*np.cos(theta)
    white = np.average((rgb[:h//2] @ [.2126,.7152,.0722]).mean(axis=1),weights=weights)
    rgb /= white
    turn = brightest - math.atan2(.39,-.62)
    def lookup(d):
        u = ((np.arctan2(d[...,2],d[...,0])+turn)/(2*np.pi)+.5)*w-.5
        v = np.clip(np.arccos(np.clip(d[...,1],-1,1))/np.pi*h-.5,0,h//2-1)
        x,y = np.floor(u).astype(int),np.floor(v).astype(int)
        fx,fz = (u-x)[...,None],(v-y)[...,None]
        x1,y1 = (x+1)%w,np.minimum(y+1,h//2-1); x %= w
        sky = ((1-fx)*rgb[y,x]+fx*rgb[y,x1])*(1-fz)+((1-fx)*rgb[y1,x]+fx*rgb[y1,x1])*fz
        # Sky-only source: no mirrored clouds below the horizon. Earth bounce is local neutral ground.
        f = np.clip((d[...,1]+.13)/.16,0,1)[...,None]; f=f*f*(3-2*f)
        return sky*f + np.array([.14,.13,.105])*(1-f)
    return lookup


def normalized(v):
    return v/np.linalg.norm(v,axis=-1,keepdims=True)


def face_dirs(i,size):
    q = (np.arange(size)+.5)*2/size-1
    x,y = np.meshgrid(q,q); one = np.ones_like(x)
    dirs = [(one,-y,-x),(-one,-y,x),(x,one,y),(x,-one,-y),(x,-y,one),(-x,-y,-one)]
    return normalized(np.stack(dirs[i],-1))


def filter_ggx(normal, roughness, lookup):
    if roughness == 0:
        return lookup(normal)
    helper = np.where((abs(normal[...,1])<.999)[...,None],np.array([0,1.,0]),np.array([1.,0,0]))
    t = normalized(np.cross(helper,normal)); b = np.cross(normal,t)
    acc = np.zeros_like(normal); weight=0.
    # Low-discrepancy Hammersley sequence, N=V; cosine-weighted reflected directions.
    samples = 128
    a4 = roughness**4
    for i in range(samples):
        v = int(f'{i:07b}'[::-1],2)/samples
        phi = 2*np.pi*(i+.5)/samples; c=math.sqrt((1-v)/(1+(a4-1)*v)); s=math.sqrt(1-c*c)
        n_dot_l=2*c*c-1
        if n_dot_l<=0: continue
        d = n_dot_l*normal + (2*c*s)*(t*math.cos(phi)+b*math.sin(phi))
        acc += lookup(d)*n_dot_l; weight += n_dot_l
    return acc/weight


def rgb9e5(rgb):
    rgb=np.clip(rgb,0,65408); hi=np.maximum(rgb.max(axis=-1),2**-16)
    e=np.clip(np.floor(np.log2(hi)).astype(int)+16,0,31)
    e=np.minimum(e+(np.floor(np.ldexp(hi,24-e)+.5)>=512),31)
    mant=np.minimum(np.floor(np.ldexp(rgb,(24-e)[...,None])+.5),511).astype(np.uint32)
    return (mant[...,0]|(mant[...,1]<<9)|(mant[...,2]<<18)|(e.astype(np.uint32)<<27)).astype('<u4').tobytes()


def main():
    CACHE.mkdir(parents=True,exist_ok=True); OUT.mkdir(parents=True,exist_ok=True)
    destination = OUT / 'weather.fgs'
    # Fetch and validate all sources before replacing the distributable pack.
    probes=[radiance(*source) for source in SOURCES]
    with destination.with_suffix('.partial').open('wb') as f:
        f.write(struct.pack('<4sIII',b'FGS1',EDGE,LEVELS,len(probes)))
        for lookup in probes:
            for face in range(6):
                for level in range(LEVELS):
                    f.write(rgb9e5(filter_ggx(face_dirs(face,EDGE>>level),level/(LEVELS-1),lookup)))
    destination.with_suffix('.partial').replace(destination)
    print(f'{destination.name}: {destination.stat().st_size:,} bytes; 2 x 6 faces x {LEVELS} GGX levels')

if __name__=='__main__':
    main()
