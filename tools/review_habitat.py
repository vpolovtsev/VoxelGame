"""Review the played skirmish and matched street, terrain and weather studies. No network dependencies."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import nullcontext
import html
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from threading import Lock
from urllib.parse import quote

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
PRIOR = ROOT / 'captures/roster/art'
MOVIES = (
    ('street-study', 'FIELDGLASS_PAPER_FRAMES', 'wind-at-the-curb', 'Newspaper in a gust', 'street-study/paper-on-curb.bmp'),
    ('fieldwalk', 'FIELDGLASS_WALK_FRAMES', 'squad-on-the-street', 'An infantry section on the move', 'fieldwalk/03-first-strides.bmp'),
    ('field-contact', 'FIELDGLASS_CONTACT_FRAMES', 'tank-contact', 'Player tank closing on a staged opposing patrol', 'contact/05-secondary.bmp'),
    ('field-photos', 'FIELDGLASS_PHOTO_FRAMES', 'gait', 'One accepted section move at inspection distance', 'field-photos/stride-69.bmp'),
    ('kinetic', 'FIELDGLASS_RUNNING_GEAR_FRAMES', 'running-gear', 'Laden track travel and rotor departure in the motion yard', 'kinetic/rotor-3.bmp'),
)


def encoder():
    return shutil.which('ffmpeg') or next((ROOT / '.cache/audio-tools/imageio_ffmpeg/binaries').glob('ffmpeg*.exe'))


def films(out, selected, jobs):
    # Lossless captures are temporary; only the actual backbuffer is encoded,
    # with the native test clock and no cross-fades, interpolation or retiming.
    enc = encoder()
    clips = [clip for clip in MOVIES if not selected or clip[0] in selected]
    # Each process owns its D3D window, clock, environment and output folder.
    # Keep the GPU fed while other workers load their maps or encode on CPU.
    workers = min(jobs, len(clips))
    threads = max(1, min(12, (os.cpu_count() or 1) // workers))
    # Both player recordings hold keys across frames. Activating another
    # window clears those keys; offscreen cameras and encoders don't.
    foreground = Lock()
    clips.sort(key=lambda clip: clip[0] == 'field-contact')

    def record(clip):
        check, setting, filename, _, _ = clip
        window = foreground if check in ('fieldwalk', 'field-contact') else nullcontext()
        with tempfile.TemporaryDirectory(dir=out, prefix=check + '-frames-') as working:
            env = dict(os.environ, TEMP=working, TMP=working, **{setting: working})
            with window:
                print('Recording', check, flush=True)
                result = subprocess.run([str(ROOT/'build/bin/FieldglassCheck.exe'), check, str(out)], env=env,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            (out / (check + '.txt')).write_bytes(result.stdout)
            print(result.stdout.decode('utf-8', errors='replace'), end='', flush=True)
            result.check_returncode()
            subprocess.run([str(enc), '-v', 'error', '-y', '-framerate', '24', '-start_number', '0',
                            '-i', str(Path(working)/'%04d.bmp'), '-c:v', 'libx264', '-threads', str(threads), '-crf', '17',
                            '-preset', 'fast', '-pix_fmt', 'yuv420p', '-movflags', '+faststart',
                            str(out/(filename+'.mp4'))], env=env, check=True)

    with ThreadPoolExecutor(max_workers=workers) as pool:
        # Propagate failures after the per-clip diagnostic log is closed.
        for capture in [pool.submit(record, clip) for clip in clips]:
            capture.result()


def gallery(out):
    review = out / 'review'
    review.mkdir(exist_ok=True)

    def url(p):
        return quote(os.path.relpath(p, out).replace('\\', '/'))

    def thumbnail(src, name, crop=None, width=840):
        tgt = review / (name + '.jpg')
        with Image.open(src) as photo:
            if crop:
                photo = photo.crop(tuple(int(c * length) for c, length in zip(crop, photo.size * 2)))
            photo.thumbnail((width, 620), Image.Resampling.LANCZOS)
            photo.convert('RGB').save(tgt, quality=93, subsampling=0, optimize=True)
        return tgt

    def card(src, name, caption, crop=None):
        img = thumbnail(src, name, crop)
        caption = html.escape(caption)
        return (f'<figure><a href="{url(src)}"><img loading="lazy" src="{url(img)}" alt="{caption}"></a>'
                f'<figcaption>{caption}</figcaption></figure>')

    def pair(filename, slug, label, crop=None):
        return ('<article><h3>'+html.escape(label)+'</h3><div class="pair">'+
                card(PRIOR/filename, 'prior-'+slug, 'Previous build', crop)+
                card(out/'art'/filename, 'now-'+slug, 'Current build', crop)+'</div></article>')

    scenes = out/'street-study'
    city = [('city-in-context','Generated city: neighborhood around a transit stop'),
            ('city-at-the-stop','Same stop, viewed from the street'),
            ('village-in-context','Generated village: local service along a country road'),
            ('village-at-the-stop','Same village stop at inspection zoom')]
    close = [('shelter','Shelter, bench and transit sign'),('parked-car','Intact abandoned civilian car'),
             ('burned-shell','Burned-out civilian shell'),('refuse','Back-of-pavement refuse'),
             ('verge','Change of material at the verge'),('paper-after-rain','Same tracked newspaper after rain')]
    placed = ''.join(card(scenes/(slug+'.bmp'), slug, caption) for slug, caption in city)
    details = ''.join(card(scenes/(slug+'.bmp'), slug, caption) for slug, caption in close)
    regions = [('city','City'),('village','Village'),('forest','Forest'),('desert','Desert'),('tundra','Tundra')]
    plates = ''.join(pair(region+'-matched.bmp', region, label) for region,label in regions)
    weather = card(scenes/'paper-on-curb.bmp', 'paper-start', 'Start: dry curb')+card(scenes/'paper-in-wind.bmp', 'paper-aloft', 'Two simulated seconds into the gust')
    media = []
    aerial=out/'art/comparison/matched-footprints.jpg'
    analogues=('<p><a href=\"'+url(aerial)+'\">Actual aerial photographs and the five game maps at matching map scales</a>'
               ' · <a href=\"art/comparison/CREDITS.txt\">Imagery sources</a>. The game maps are original, not replicas.</p>') if aerial.is_file() else ''
    for check, _, name, label, poster in MOVIES:
        film = out/(name+'.mp4')
        if not film.is_file():
            continue
        previous = PRIOR.parent/'squad-street.mp4'
        reference = (' · <a href="'+url(previous)+'">previous build, same player sequence</a>') if check=='fieldwalk' and previous.is_file() else ''
        cover = '' if poster is None else ' poster="'+url(thumbnail(out/poster, name+'-poster'))+'"'
        media.append(f'<figure><video controls preload="metadata"{cover} src="{url(film)}"></video>'
                     f'<figcaption>{html.escape(label)} · <a href="{check}.txt">capture conditions</a>{reference}</figcaption></figure>')

    # One portable still overview in addition to raw, individually inspectable
    # backbuffers. Tiles are resized only; the native exposure is not retouched.
    montage = [('city-at-the-stop','Generated city'),('village-at-the-stop','Generated village'),
               ('parked-car','Parked'),('burned-shell','Burned'),('verge','Road edge'),('paper-in-wind','Wind')]
    sheet = Image.new('RGB',(1380,620),'#19201f'); draw=ImageDraw.Draw(sheet)
    font = ImageFont.load_default(size=17)
    for i,(slug,title) in enumerate(montage):
        with Image.open(scenes/(slug+'.bmp')) as source:
            source.thumbnail((452,273), Image.Resampling.LANCZOS)
            x=(i%3)*460+(460-source.width)//2;y=(i//3)*310+4
            sheet.paste(source,(x,y));draw.text(((i%3)*460+7,y+276),title,fill='#f3f1e6',font=font)
    sheet.save(review/'streets.jpg', quality=94, subsampling=0)

    css='''html{color-scheme:dark}*{box-sizing:border-box}body{max-width:1240px;margin:2.5rem auto;padding:0 18px;font:16px/1.45 system-ui,sans-serif;color:#eff0e7;background:#171d1c}h1{font-size:clamp(1.9rem,5vw,3.3rem);line-height:1.1;margin:.4em 0}.k{letter-spacing:.14em;font-size:.8rem;text-transform:uppercase;color:#c2d6bd}h2{margin-top:2em;border-top:1px solid #63706b;padding-top:.7em}h3{margin:1.3rem 0 .4rem}a{color:#b6dfed}nav{display:flex;flex-wrap:wrap;gap:.8em 1.3em}.pair,.tiles{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px 14px}.tiles{grid-template-columns:repeat(3,minmax(0,1fr))}figure{margin:0}figcaption{margin:3px 0 13px}img,video{width:100%;display:block;background:#151918}small{color:#c3cbc6}@media(max-width:730px){.tiles,.pair{grid-template-columns:1fr}}'''
    page = ('<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">'
            f'<title>Fieldglass · life at street level</title><style>{css}</style><main><span class="k">Fieldglass / environment studies</span>'
            '<h1>Life at street level</h1><nav><a href="#streets">Generated streets</a><a href="#ground">Before and after</a>'
            '<a href="#weather">Weather and damage</a><a href="#motion">Motion</a></nav>'
            '<section id="streets"><h2>Out on the map</h2><p>Production 1v1 maps, seed 17091. Two distances from the same frontage in each region. Select any still for its full-resolution backbuffer.</p>'
            f'<div class="pair">{placed}</div></section><h2>At the curb</h2><p>Controlled street corner built from the same editable pieces. No set dressing was moved for the individual shots.</p>'
            +card(scenes/'block-face.bmp','block-face','The complete inspection block')+f'<div class="tiles">{details}</div>'
            '<section id="ground"><h2>Same camera, different build</h2><p>Previous roster build on the left; this build on the right. Identical seed, lighting, camera, resolution and region, including local changes to what was built there.</p>'
            +pair('surface-intact.bmp','house','House, paving and lawn at inspection zoom')
            +pair('surface-intact.bmp','verge-crop','Unretouched crop of the same road and grass edge',(.025,.66,.43,.965))
            +plates+analogues+'</section><section id=\"weather\"><h2>Wind, rain and a breach</h2>'
            '<p>The wind pair follows one dry-curb scene with a fixed camera. After the rain the inspection camera returns to the wet sheet. The damage pair below is one house in the current build, before and after two game impacts.</p>'
            f'<div class="pair">{weather}'+card(out/'art/surface-intact.bmp','intact','Intact roof and verge')
            +card(out/'art/surface-breached.bmp','breached','Four simulation seconds after impact')
            +card(scenes/'cafe-intact.bmp','cafe','Transit café, before impact in rain')
            +card(scenes/'cafe-breached.bmp','cafe-cut','Same camera, after the roof settles')
            +card(scenes/'hedgerow.bmp','hedge','Hedge along a property boundary')
            +'</div></section><section id="motion"><h2>Native motion captures</h2>'
            +'<div class="pair">'+''.join(media)+'</div></section></main></html>')
    (out/'index.html').write_text(page, encoding='utf-8');print(out/'index.html')


if __name__ == '__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('action', choices=('films','gallery'))
    ap.add_argument('output',nargs='?',type=Path,default=ROOT/'captures/habitat')
    ap.add_argument('--clip',choices=[m[0] for m in MOVIES],action='append',help='Render only this native film; repeatable.')
    ap.add_argument('--jobs', type=int, choices=range(1, len(MOVIES)+1),
                    default=min(3, max(1, (os.cpu_count() or 1)//4)),
                    help='Concurrent recording and encoding jobs. Use 1 for isolated captures.')
    args=ap.parse_args()
    out=args.output.resolve();out.relative_to(ROOT/'captures');out.mkdir(parents=True,exist_ok=True)
    if args.action=='films': films(out,args.clip,args.jobs)
    else: gallery(out)
