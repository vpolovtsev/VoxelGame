"""Assemble actual Fieldglass backbuffers and motion clips. No retouching or network access."""
import argparse
from html import escape
import os
from pathlib import Path
import shutil
import subprocess
from urllib.parse import quote

from PIL import Image
from review_habitat import ROOT, encoder


def assemble(out, previous, publish):
    before, after, media = out/'before', out/'after', out/'review'
    media.mkdir(parents=True, exist_ok=True)

    def url(path):
        return quote(Path(os.path.relpath(path, out)).as_posix())

    def jpeg(src, dst, size=None):
        with Image.open(src) as frame:
            if size:
                frame.thumbnail(size, Image.Resampling.LANCZOS)
            frame.convert('RGB').save(dst, quality=94, subsampling=0)

    def photo(path, label):
        thumb = media/('-'.join(path.relative_to(out).with_suffix('').parts)+'.jpg')
        jpeg(path, thumb, (880, 580))
        return f'<figure><a href="{url(path)}"><img loading="lazy" src="{url(thumb)}" alt="{escape(label)}"></a><figcaption>{escape(label)}</figcaption></figure>'

    def movie(path, label):
        return f'<figure><video controls preload="metadata" src="{url(path)}"></video><figcaption>{escape(label)}</figcaption></figure>'

    def pair(*cards):
        return '<div class="pair">'+''.join(cards)+'</div>'

    comparison = media/'gait-side-by-side.mp4'
    subprocess.run([str(encoder()), '-v', 'error', '-y', '-i', str(previous/'gait.mp4'), '-i', str(after/'gait.mp4'),
                    '-filter_complex', '[0:v]scale=768:432[a];[1:v]scale=768:432[b];[a][b]hstack=inputs=2',
                    '-an', '-c:v', 'libx264', '-crf', '16', '-preset', 'fast', '-pix_fmt', 'yuv420p', '-movflags', '+faststart', str(comparison)], check=True)
    hero = after/'street-study/city-printed-frontage-4k.bmp'
    street = photo(hero, 'Native 3840 × 2160, deployed city, allied vision on. Select any still for the original framebuffer.')
    for setting, name in [('shelter', 'Mounted print and separate wayfinding'), ('cafe-intact', 'Shop front during rain'), ('block-face', 'The same block at neighborhood distance')]:
        street += '<h3>'+name+'</h3>'+pair(photo(before/'street-study'/(setting+'.bmp'), 'Published baseline'), photo(after/'street-study'/(setting+'.bmp'), 'Current pass · same camera'))
    street += pair(photo(after/'street-study/after-the-shower.bmp', 'Wet road under the shelter'), photo(after/'street-study/cafe-breached.bmp', 'Same café after a physical breach'))
    ref = ROOT/'references'
    optics = f'<p><a href="{url(ref/"field-realism/optics/SOURCES.md")}">Real thaw-road photograph and rights</a> · <a href="{url(after/"specular-study.txt")}">Optical experiment and measured pixels</a>.</p>'
    study = after/'specular-study'
    optics += pair(photo(study/'02-water-intact.bmp', 'Water reflects a red wall outside the camera view.'), photo(study/'03-water-through-cut.bmp', 'Same water, same camera. The cut now reveals blue backing.'))
    optics += pair(photo(study/'12-crossing-next-pose.bmp', 'Aircraft at the second position, with its reflection.'), photo(study/'16-crossing-behind-quay-wall.bmp', 'Adding a quay wall interrupts the reflected path.'))
    footage = movie(comparison, 'Same moving person, lens, clock and street. Baseline on the left; current on the right. Default half speed.')
    footage += pair(movie(after/'running-gear.mp4', 'Controlled yard: tank and helicopter, each resting, moving, turning and stopping.'), movie(after/'squad-on-the-street.mp4', 'Played 1v1: select, issue a Move, orbit and pause.'))
    links = [('Original artwork and typography', ref/'printshop/CREDITS.md'), ('Real shelter and storefront photographs', ref/'streetfabric/SOURCES.md'), ('Track and rotor footage', ref/'motion/CREDITS.md'), ('Loaded-walk reference', ref/'gait-study/CREDITS.txt'), ('4K measurement', after/'perf-4k-performance.txt')]
    links = ' · '.join(f'<a href="{url(p)}">{escape(text)}</a>' for text,p in links)
    css = 'html{color-scheme:dark}body{max-width:1140px;margin:2rem auto;padding:0 18px 3rem;font:16px/1.5 system-ui;color:#e9eee6;background:#191e1b}h2{margin-top:2.4rem;border-top:1px solid #627066;padding-top:.7rem}figure{margin:4px 0 1.2rem}img,video{display:block;width:100%;height:auto}figcaption{margin-top:.35rem;color:#c4cfc2}.pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}a{color:#b5e2cc}@media(max-width:720px){.pair{grid-template-columns:1fr}}'
    (out/'index.html').write_text('<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Fieldglass · Streets after rain</title><style>'+css+'</style><main><h1>Streets after rain</h1><p>Native game frames. No added grading, sharpening or simulated film grain.</p>'+links+'<h2>In the neighborhood</h2>'+street+'<h2>Light transport</h2>'+optics+'<h2>Movement</h2>'+footage+'</main></html>', encoding='utf-8')
    if publish:
        for frame in ('section-at-play-distance','wreck-711'):
            jpeg(after/'field-photos'/(frame+'.bmp'), ROOT/'preview'/(frame+'-after.jpg'))
        jpeg(hero, ROOT/'preview/printworks-4k.jpg')
        jpeg(after/'street-study/after-the-shower.bmp', ROOT/'preview/wet-street-4k.jpg')
        for source in (comparison, after/'squad-on-the-street.mp4', after/'running-gear.mp4'):
            shutil.copyfile(source, ROOT/'preview'/source.name)
    print(out/'index.html')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--output', type=Path, default=ROOT/'captures/streetlight')
    cli.add_argument('--baseline-film', type=Path, default=ROOT/'captures/field-realism/after')
    cli.add_argument('--publish', action='store_true', help='Copy the native 4K still and reviewed films into preview/.')
    args = cli.parse_args()
    assemble(args.output.resolve(), args.baseline_film.resolve(), args.publish)
