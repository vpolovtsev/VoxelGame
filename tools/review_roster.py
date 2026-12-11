"""Make a review gallery from native backbuffers; optionally record a player-driven skirmish clip."""
import argparse
import hashlib
import html
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from urllib.parse import quote
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / 'captures/realism/art'
ORDER = ('Tank', 'Artillery', 'Plane', 'Heli', 'Rifle', 'AntiTank', 'Jammer', 'Recon', 'Loiter', 'FPV')
NAMES = {'Plane': 'Fixed wing', 'Heli': 'Helicopter', 'Jammer': 'Signals', 'Rifle': 'Rifle squad',
         'AntiTank': 'Support squad', 'FPV': 'Quad flight', 'Loiter': 'Loitering drone', 'Recon': 'Reconnaissance'}


def film(out):
    # Read actual presented game frames, never interpolate motion or move the subjects in post.
    local = ROOT / '.cache/audio-tools/imageio_ffmpeg/binaries'
    encoder = shutil.which('ffmpeg') or next(local.glob('ffmpeg*.exe'), None)
    if not encoder:
        raise FileNotFoundError('Install ffmpeg on F: or add its executable to PATH to encode the optional clip.')
    exe = ROOT / 'build/bin/FieldglassCheck.exe'
    with tempfile.TemporaryDirectory(prefix='walk-frames-', dir=out) as tmp:
        env = dict(os.environ, FIELDGLASS_WALK_FRAMES=tmp, TEMP=tmp, TMP=tmp)
        result = subprocess.run([str(exe), 'fieldwalk', str(out)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
        (out/'fieldwalk.txt').write_bytes(result.stdout)
        print(result.stdout.decode('utf-8', errors='replace'), end='', flush=True)
        result.check_returncode()
        subprocess.run([str(encoder), '-v', 'error', '-y', '-framerate', '24', '-i', str(Path(tmp)/'%04d.bmp'),
                        '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-preset', 'fast', '-crf', '18', '-movflags', '+faststart',
                        str(out/'squad-street.mp4')], env=env, check=True)


def gallery(out):
    thumbs = out/'gallery'
    thumbs.mkdir(exist_ok=True)
    esc = html.escape
    def local(p):
        return quote(os.path.relpath(p, out).replace('\\', '/'), safe='/')
    def preview(path, name):
        thumb = thumbs/(name+'.jpg')
        with Image.open(path) as source:
            source.thumbnail((880, 560), Image.Resampling.LANCZOS)
            source.convert('RGB').save(thumb, quality=91, subsampling=0)
        return local(thumb)
    def card(path, name, caption):
        thumb = preview(path, name)
        return (f'<figure><a href="{local(path)}"><img loading="lazy" src="{thumb}" '
                f'alt="{esc(caption)}"></a><figcaption>{esc(caption)}</figcaption></figure>')
    # Read the *cooked* assignments, including every donor in a combined
    # vehicle (cab + dish, etc.). The gallery must describe the package drawn.
    models=ROOT/'build/bin/assets/models'
    receipt=json.loads((models/'roster.sources.json').read_text(encoding='utf-8'))
    with (models/'roster.fga').open('rb') as packed:
        if hashlib.file_digest(packed,'sha256').hexdigest()!=receipt['sha256']:
            raise ValueError('Packaged art and attribution receipt do not match')
    slots={}
    for r in receipt['assignments']:
        slots[r['faction'],r['kind']]=(r['depiction'],[receipt['credits'][k] for k in r['credits']])
    slots['NATO','Tank']=('M1 Abrams family exterior (not an authenticated SEP variant).',[{
        'source':'https://sketchfab.com/3d-models/m1-abrams-2577a4eccbc74b2da6dba5bfd09b7511',
        'author':'Artem Goyko','license':'CC BY 4.0','license_url':'https://creativecommons.org/licenses/by/4.0/'}])
    sections=[]
    for faction in ('NATO','China','Russia','Iran'):
        pictures=[]
        for family,label in [('motorpool','Armor and aircraft'),('field-team','Infantry, signals and drones')]:
            file = family+'-'+faction.lower()+'.bmp'
            pictures.append(card(BASE/file,'prior-'+file[:-4],'Previous • '+label))
            pictures.append(card(out/'art'/file,'new-'+file[:-4],'Current • '+label))
        rows=[]
        for kind in ORDER:
            desc,credits=slots[faction,kind]
            links='<br>'.join(f'<a href="{esc(c["source"])}">{esc(c["author"])}</a> · <a href="{esc(c["license_url"])}">{esc(c["license"])}</a>' for c in credits)
            rows.append(f'<tr><th>{esc(NAMES.get(kind,kind))}</th><td>{esc(desc)}</td><td>{links}</td></tr>')
        sections.append(f'<section id="{faction}"><h2>{faction}</h2><div class="grid">'+''.join(pictures)+'</div><details><summary>What is actually depicted? Artists, substitutions and licenses</summary><table>'+''.join(rows)+'</table></details></section>')
    comparison = out/'art/comparison'
    mapcards=''.join('<div>'+card(out/'art'/(name+'-ground.bmp'),'region-'+name,label)+
                     f'<a href="{local(comparison/(name+"-changes.jpg"))}">Compare at the previous camera</a></div>'
                     for name,label in [('city','City'),('desert','Dry washes'),('forest','Forest'),('tundra','Tundra'),('village','Village')])
    landscape=('<section id="maps"><h2>Five landscapes</h2><p><a href="'+local(comparison/'matched-footprints.jpg')+'">Real aerial photographs beside the same-scale surveys</a> · '
               '<a href="'+local(comparison/'all-regions.jpg')+'">All player cameras and photo sources</a></p><div class="grid">'+mapcards+'</div></section>')
    movie=out/'squad-street.mp4'
    walk=(f'<section id="walk"><h2>A squad on the move</h2><video controls preload="metadata" poster="{preview(out/"fieldwalk/04-turning-camera.bmp","squad-inspection")}" src="squad-street.mp4"></video>'
          '<p>Native player window, half speed. Right-click on the street, zoom in, orbit, then select a squad member. '
          '<a href="fieldwalk/people.csv">Member positions and stride trace</a> · <a href="fieldwalk.txt">Input and timing record</a> · '
          '<a href="squad-walk/soles.csv">Controlled gate and cover test</a>.</p></section>') if movie.is_file() else ''
    banks=('generated','library')
    sound=''
    if all((out/'mix'/f'native-{b}.wav').is_file() for b in banks):
        audio=''.join(f'<figure><figcaption>{b.title()} bank</figcaption><audio controls preload="metadata" src="mix/native-{b}.wav"></audio></figure>' for b in banks)
        sound=('<section id="mix"><h2>Battlefield sound mix</h2><p>Listen for footsteps at 1.2 s, the engine taking load at 4.2 s, a rifle at 6.2 s and an impact at 7.6 s. '
               'From 8.5 s the same scene repeats without the approaching footsteps, orders or shots. Both clips are direct stereo captures of the game at its own mix level.</p><div class="grid">'+audio+'</div></section>')
    page='''<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Fieldglass — roster and field studies</title><style>html{color-scheme:dark}body{max-width:1150px;margin:32px auto;padding:0 14px;font:16px/1.5 system-ui,sans-serif}h2{border-top:1px solid;padding-top:1.2em}a{color:#9edace}figure{margin:0}.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px}img,video{display:block;width:100%;height:auto}figcaption,summary,td,th{padding:.3em .25em}details{margin:.8em 0}summary{cursor:pointer}td,th{text-align:left;vertical-align:top;border-bottom:1px solid #465250}nav a{margin-right:1em}@media(max-width:660px){.grid{grid-template-columns:1fr}}</style>
<h1>Fieldglass / roster and field studies</h1><nav><a href="#walk">Play the walk</a><a href="#maps">Maps</a><a href="#NATO">NATO</a><a href="#China">China</a><a href="#Russia">Russia</a><a href="#Iran">Iran</a></nav>
<p>Captured with the shipping renderer. The roster cards are posed on an outdoor hardstand using the same survey seed and light; framing adapts to the fitted models and available ground. Click a still to open its full-resolution backbuffer. The film is a played match, not a posed scene.</p>'''
    if sound:page=page.replace('<nav>','<nav><a href="#mix">Hear the mix</a>',1)
    (out/'index.html').write_text(page+sound+walk+''.join(sections)+landscape+'</html>',encoding='utf-8')
    print(out/'index.html')

if __name__ == '__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('action',choices=['film','gallery'])
    cli.add_argument('output',nargs='?',type=Path,default=ROOT/'captures/roster')
    opt=cli.parse_args(); out=opt.output.resolve();out.relative_to(ROOT/'captures');out.mkdir(parents=True,exist_ok=True)
    (film if opt.action=='film' else gallery)(out)
