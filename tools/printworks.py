"""Assemble actual Fieldglass backbuffers and motion clips. No retouching or network access."""
import argparse
from html import escape
import os
from pathlib import Path
import shutil
import subprocess
from urllib.parse import quote

from PIL import Image, ImageDraw, ImageFont, ImageOps
from review_habitat import ROOT, encoder


def plates(before, after, media):
    """Compare locked native views. The detail gallery is a separate staged shoot."""
    face = ROOT/'tools/materials/printshop/type/DejaVuSans-Bold.ttf'
    title, small = (ImageFont.truetype(str(face), size) for size in (28, 19))
    bg, text, label = '#1d221f', '#edece3', '#bdc8ba'

    def put(canvas, file, xy, size, crop=None):
        with Image.open(file) as image:
            photo = image.crop(crop) if crop else image
            canvas.paste(ImageOps.fit(photo, size, method=Image.Resampling.LANCZOS), xy)

    cases = (
        ('City block', 'street-study/block-face', (360, 0, 1512, 612)),
        ('Village home', 'art/surface-intact', (246, 100, 1110, 559)),
        ('At the curb', 'street-study/parked-car', (332, 221, 1132, 646)),
        ('End of construction', 'siteworks/06-handover', None),
        ('Squad in motion', 'field-photos/stride-69', (162, 128, 866, 502)),
    )
    w, h = 800, 425
    canvas = Image.new('RGB', (2*w+44, 80+len(cases)*(h+42)), bg)
    pen = ImageDraw.Draw(canvas)
    for i, (folder, header) in enumerate(((before, 'Before'), (after, 'Current'))):
        x = 16+i*(w+12)
        pen.text((x, 14), header, font=title, fill=text)
        for j, (name, case, crop) in enumerate(cases):
            y = 54+j*(h+42)
            if not i:
                pen.text((x, y), name, font=small, fill=label)
            put(canvas, folder/(case+'.bmp'), (x, y+30), (w, h), crop)
    canvas.save(media/'atelier.jpg', quality=95, subsampling=0)

    forces = ('nato', 'china', 'russia', 'iran')
    lineup = ((0, 'Field team'), (9, 'Communications'), (4, 'Survey'), (7, 'Fixed wing'), (8, 'Rotary wing'))
    w, h = 548, 365
    canvas = Image.new('RGB', (4*(w+10)+22, 72+len(lineup)*(h+43)), bg)
    pen = ImageDraw.Draw(canvas)
    for i, force in enumerate(forces):
        x = 16+i*(w+10)
        pen.text((x, 12), force.upper() if not i else force.title(), font=title, fill=text)
        for j, (kind, name) in enumerate(lineup):
            y = 55+j*(h+43)
            if not i:
                pen.text((x, y), name, font=small, fill=label)
            put(canvas, after/f'art/detail-{force}-{kind}.bmp', (x, y+30), (w, h))
    canvas.save(media/'roster-detail.jpg', quality=95, subsampling=0)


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
    # The older street-only study does not include a staged lineup or siteworks.
    atelier = (after/'art/detail-nato-0.bmp').is_file() and (before/'siteworks/06-handover.bmp').is_file()
    if atelier:
        plates(before, after, media)
        street += '<h2>Field details</h2>'+pair(photo(media/'atelier.jpg', 'Before and current, matched cameras.'),
                                               photo(media/'roster-detail.jpg', 'Inspection cameras · staged lineup in the city.'))
        street += pair(photo(after/'street-study/upper-windows.bmp', 'Upper storey, daylight.'),
                       photo(after/'street-study/upper-windows-evening.bmp', 'Same windows at 19:00.'))
        street += pair(photo(after/'street-study/parked-car.bmp', 'Parked hatchback.'),
                       photo(after/'street-study/curb-reverse.bmp', 'Van at the far end of the block.'))
        street += pair(photo(after/'siteworks/command-house.bmp', 'Command house at deployment.'),
                       photo(after/'siteworks/barracks.bmp', 'Barracks at deployment.'))
        for force in ('nato', 'china', 'russia', 'iran'):
            street += '<details><summary>'+force.upper()+' · Full resolution</summary>'
            cards = [photo(after/f'art/detail-{force}-{i}.bmp', title) for i, title in enumerate(
                ('Squad', '', 'Armor', 'Support', 'Survey', 'Loiter', 'FPV', 'Fixed wing', 'Rotary wing', 'Communications')) if title]
            cards.extend(photo(after/f'art/reverse-{force}-{i}.bmp', name) for i, name in ((0, 'Packs'), (9, 'Cargo')))
            street += pair(*cards)+'</details>'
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
        if atelier:
            for name in ('atelier.jpg', 'roster-detail.jpg'):
                shutil.copyfile(media/name, ROOT/'preview'/name)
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
