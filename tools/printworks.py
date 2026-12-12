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
    bg, text, label = '#07111f', '#eef7ff', '#81defa'

    def put(canvas, file, xy, size, crop=None):
        with Image.open(file) as image:
            photo = image.crop(crop) if crop else image
            canvas.paste(ImageOps.fit(photo, size, method=Image.Resampling.LANCZOS), xy)

    def comparison(filename, cases, size):
        w, h = size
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
        canvas.save(media/filename, quality=95, subsampling=0)

    comparison('atelier.jpg', (
        ('City block', 'street-study/block-face', (360, 0, 1512, 612)),
        ('Village home', 'art/surface-intact', (246, 100, 1110, 559)),
        ('At the curb', 'street-study/parked-car', (332, 221, 1132, 646)),
        ('End of construction', 'siteworks/06-handover', None),
        ('Squad in motion', 'field-photos/stride-69', (162, 128, 866, 502)),
    ), (800, 425))
    if (before/'01-briefing.bmp').is_file() and (after/'01-briefing.bmp').is_file():
        comparison('field-display.jpg', (
            ('Briefing', '01-briefing', None),
            ('Field command', '04-command', None),
            ('Compact display', '05-compact', None),
        ), (960, 600))
        comparison('terrain-pairs.jpg', (
            ('Village · headland and wheel tracks', 'art/village-ground', (0, 216, 1440, 1116)),
            ('Street · verge', 'street-study/verge', None),
            ('Woodland floor', 'art/forest-ground', None),
            ('Desert · graded tracks', 'art/desert-ground', None),
            ('Tundra · outcrop', 'art/tundra-ground', None),
        ), (864, 540))

    forces = ('nato', 'china', 'russia', 'iran')
    if (before/'art/detail-nato-0.bmp').is_file():
        # Native crops: don't shrink a whole inspection yard over the detail.
        subjects = (
            ('Cloth, helmet and shoulder fit', 'art/detail-nato-0', (478, 248, 1258, 684)),
            ('Field packs and helmet backs', 'art/reverse-iran-0', (472, 140, 1252, 576)),
            ('Loaded team · shoulder and collar', 'art/detail-russia-1', (478, 248, 1258, 684)),
            ('Side stowage and rear deck', 'art/reverse-china-2', (491, 412, 1271, 848)),
            ('Canvas and cargo fittings', 'art/reverse-nato-3', (499, 365, 1279, 801)),
            ('Cab, wheel arches and glazing', 'art/detail-china-9', (503, 416, 1283, 852)),
            ('Visor and cab trim', 'art/detail-iran-9', (515, 395, 1295, 831)),
            ('Survey airframe', 'art/detail-nato-4', (390, 331, 1170, 767)),
            ('Wing fabric and markings', 'art/detail-nato-5', (355, 262, 1135, 698)),
            ('Quad · body and lens', 'art/detail-china-6', (535, 348, 1315, 784)),
            ('Canopy and panel finish', 'art/detail-russia-7', (473, 483, 1253, 919)),
            ('Rotary wing · cockpit', 'art/detail-iran-8', (495, 477, 1275, 913)),
        )
        # Early shoots combined the teams and only recorded two reverse views.
        matched = [row for row in subjects if all((folder/(row[1]+'.bmp')).is_file() for folder in (before, after))]
        comparison('model-pairs.jpg', matched, (780, 436))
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
            crop = (391, 104, 1405, 780) if kind==9 else (206, 47, 1586, 967)
            put(canvas, after/f'art/detail-{force}-{kind}.bmp', (x, y+30), (w, h), crop)
    canvas.save(media/'roster-detail.jpg', quality=95, subsampling=0)


def assemble(out, previous, publish, baseline=None):
    before, after, media = baseline or out/'before', out/'after', out/'review'
    media.mkdir(parents=True, exist_ok=True)

    def url(path):
        return quote(Path(os.path.relpath(path, out)).as_posix())

    def jpeg(src, dst, size=None):
        with Image.open(src) as frame:
            if size:
                frame.thumbnail(size, Image.Resampling.LANCZOS)
            frame.convert('RGB').save(dst, quality=94, subsampling=0)

    def photo(path, label):
        rel = Path('before')/path.relative_to(before) if path.is_relative_to(before) else path.relative_to(out)
        thumb = media/('-'.join(rel.with_suffix('').parts)+'.jpg')
        jpeg(path, thumb, (880, 580))
        return f'<figure><a href="{url(path)}"><img loading="lazy" src="{url(thumb)}" alt="{escape(label)}"></a><figcaption>{escape(label)}</figcaption></figure>'

    def movie(path, label):
        return f'<figure><video controls preload="metadata" src="{url(path)}"></video><figcaption>{escape(label)}</figcaption></figure>'

    def pair(*cards):
        return '<div class="pair">'+''.join(cards)+'</div>'

    def split(name):
        comparison = media/(name+'-side-by-side.mp4')
        subprocess.run([str(encoder()), '-v', 'error', '-y', '-i', str(previous/(name+'.mp4')), '-i', str(after/(name+'.mp4')),
                        '-filter_complex', '[0:v]scale=768:432[a];[1:v]scale=768:432[b];[a][b]hstack=inputs=2',
                        '-an', '-c:v', 'libx264', '-crf', '16', '-preset', 'fast', '-pix_fmt', 'yuv420p', '-movflags', '+faststart', str(comparison)], check=True)
        return comparison

    comparison = split('gait')
    hero = after/'street-study/city-printed-frontage-4k.bmp'
    street = photo(hero, 'Native 3840 × 2160, deployed city, allied vision on. Select any still for the original framebuffer.')
    for setting, name in [('shelter', 'Mounted print and separate wayfinding'), ('cafe-intact', 'Shop front during rain'), ('block-face', 'The same block at neighborhood distance')]:
        street += '<h3>'+name+'</h3>'+pair(photo(before/'street-study'/(setting+'.bmp'), 'Previous build'), photo(after/'street-study'/(setting+'.bmp'), 'Current build · same camera'))
    street += pair(photo(after/'street-study/after-the-shower.bmp', 'Wet road under the shelter'), photo(after/'street-study/cafe-breached.bmp', 'Same café after a physical breach'))
    ref = ROOT/'references'
    # The older street-only study does not include a staged lineup or siteworks.
    atelier = (after/'art/detail-nato-0.bmp').is_file() and (before/'siteworks/06-handover.bmp').is_file()
    display = atelier and (before/'01-briefing.bmp').is_file() and (after/'01-briefing.bmp').is_file()
    cockpit = ''
    prior_high = before/'display-perf/single/4k-realtime/4k-realtime.bmp'
    if display:
        native = after/'display-perf/single/4k-realtime/4k-realtime.bmp'
        if native.is_file():
            cockpit += '<h2 id="native">Full-resolution visibility</h2>'
            cockpit += '<p>3840 × 2160 · moving camera, forest rain, five commanders a side. Matched frames at the same point in the battle. Select either for the full image.</p>'
            prior = (prior_high, 'Previous build · Native High') if prior_high.is_file() else (
                out/'before/display-perf/single/4k-native/4k-native.bmp', 'Previous native renderer · full trace')
            cockpit += pair(photo(*prior),
                            photo(native, 'Native High · current default'))
            cockpit += pair(photo(after/'console/native-controls.bmp', 'Player window · F5 for graphics options'),
                            photo(after/'console/compact-controls.bmp', 'Same controls · 960 × 600'))
            cockpit += pair(photo(after/'console/02-command.bmp', 'Deployed headquarters · native 4K'),
                            photo(after/'console/03-heading.bmp', 'Camera pan and tilt · native 4K'))
        cockpit += '<h2 id="console">Command display</h2>'
        for case, label in [('01-briefing','Deployment'),('04-command','Selected building'),('05-compact','Compact · 960 × 600')]:
            cockpit += pair(photo(before/(case+'.bmp'), label+' · before'), photo(after/(case+'.bmp'), label+' · current'))
        cockpit += '<h2 id="terrain">Field surface</h2>'
        for case in ('art/village-ground', 'street-study/verge', 'art/forest-ground', 'art/desert-ground', 'art/tundra-ground', 'art/city-ground'):
            label = case.split('/')[-1].split('-')[0].title()
            cockpit += pair(photo(before/(case+'.bmp'), label+' · before'), photo(after/(case+'.bmp'), label+' · current'))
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
        street += '<h2 id="roster">Model inspection</h2><p>Staged in the same city yard, using the game renderer. Select a faction to see each fitted rig from both sides.</p>'
        if (before/'art/detail-nato-0.bmp').is_file():
            street += photo(media/'model-pairs.jpg', 'Matched crops · previous and current. Select to inspect at 1:1.')
        roles = ('Squad', 'Loaded team', 'Armor', 'Support', 'Survey', 'Loiter', 'FPV', 'Fixed wing', 'Rotary wing', 'Communications')
        for force in ('nato', 'china', 'russia', 'iran'):
            street += '<details><summary>'+force.upper()+' · Full resolution</summary>'
            for i, title in enumerate(roles):
                front = after/f'art/detail-{force}-{i}.bmp'
                back = after/f'art/reverse-{force}-{i}.bmp'
                if not front.is_file() and i == 1:
                    continue  # First-generation sheets combined the infantry roles.
                card = photo(front, title)
                street += pair(card, photo(back, title+' · reverse')) if back.is_file() else card
            street += '</details>'
    optics = f'<p><a href="{url(ref/"field-realism/optics/SOURCES.md")}">Real thaw-road photograph and rights</a> · <a href="{url(after/"specular-study.txt")}">Optical experiment and measured pixels</a>.</p>'
    study = after/'specular-study'
    optics += pair(photo(study/'02-water-intact.bmp', 'Water reflects a red wall outside the camera view.'), photo(study/'03-water-through-cut.bmp', 'Same water, same camera. The cut now reveals blue backing.'))
    optics += pair(photo(study/'12-crossing-next-pose.bmp', 'Aircraft at the second position, with its reflection.'), photo(study/'16-crossing-behind-quay-wall.bmp', 'Adding a quay wall interrupts the reflected path.'))
    footage = movie(comparison, 'Same moving person, lens, clock and street. Baseline on the left; current on the right. Default half speed.')
    if (previous/'running-gear.mp4').is_file():
        footage += movie(split('running-gear'), 'Same yard and orders. Before on the left, current on the right.')
    footage += pair(movie(after/'running-gear.mp4', 'Controlled yard: tank and helicopter, each resting, moving, turning and stopping.'), movie(after/'squad-on-the-street.mp4', 'Played 1v1: select, issue a Move, orbit and pause.'))
    links = [('Original artwork and typography', ref/'printshop/CREDITS.md'), ('Real shelter and storefront photographs', ref/'streetfabric/SOURCES.md'), ('Track and rotor footage', ref/'motion/CREDITS.md'), ('Loaded-walk reference', ref/'gait-study/CREDITS.txt')]
    if (after/'perf-4k-realtime.txt').is_file():
        if prior_high.is_file():
            links.extend((('Previous 4K High', before/'perf-4k-realtime.txt'), ('Previous 4K Fast', before/'perf-4k-fast.txt')))
        else:
            links.append(('Previous native 4K', out/'before/perf-4k-native.txt'))
        for title, case in [('4K High', '4k-realtime'), ('4K Fast', '4k-fast'), ('1440p High', '1440p-realtime'), ('1080p High', '1080p-realtime')]:
            links.append((title, after/f'perf-{case}.txt'))
    else:
        links.append(('4K measurement', after/'perf-4k-performance.txt'))
    links = ' · '.join(f'<a href="{url(p)}">{escape(text)}</a>' for text,p in links)
    css = '''html{color-scheme:dark;background:#07111f}
body{max-width:1340px;margin:1.5rem auto;padding:0 18px 3rem;font:16px/1.5 system-ui;color:#eef7ff}
h1,h2,h3,summary{font-family:Bahnschrift,system-ui,sans-serif;letter-spacing:.035em}
h1{margin:0}h2{margin-top:2.4rem;border-top:1px solid #384c60;padding-top:.7rem}
nav{font:600 1em Consolas,monospace;display:flex;gap:1.5rem;flex-wrap:wrap;margin:1rem 0}
nav a,summary{color:#ffbf61}summary{cursor:pointer;padding:.6rem 0}
figure{margin:4px 0 1.2rem}img,video{display:block;width:100%;height:auto}
figcaption{margin-top:.35rem;color:#bed2e4}.pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}
a{color:#81defa}@media(max-width:720px){.pair{grid-template-columns:1fr}}'''
    sections = ([('console','Display'),('terrain','Terrain')] if display else []) + [
        ('motion','Motion'),('street','Street'),('optics','Reflections'),('sources','Sources')]
    if atelier:
        sections.insert(0, ('roster','3D models'))
    if 'id="native"' in cockpit:
        sections.insert(0, ('native','Native 4K'))
    navigation = '<nav>'+''.join(f'<a href="#{key}">{name}</a>' for key,name in sections)+'</nav>'
    page = ('<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'
            '<title>Fieldglass · Visual review</title><style>'+css+'</style><main><h1>FIELDGLASS</h1>'+navigation+
            '<p>Game captures. Select a still for full resolution. No grading, sharpening or retiming after capture. The optical study uses the full-trace profile.</p>'+
            cockpit+'<h2 id="motion">Motion</h2>'+footage+'<h2 id="street">On the street</h2>'+street+
            '<h2 id="optics">Reflections · full trace</h2>'+optics+'<h2 id="sources">Sources and measurements</h2>'+links+'</main></html>')
    (out/'index.html').write_text(page, encoding='utf-8')
    if publish:
        if atelier:
            for name in ('atelier.jpg', 'roster-detail.jpg'):
                shutil.copyfile(media/name, ROOT/'preview'/name)
            if (before/'art/detail-nato-0.bmp').is_file():
                shutil.copyfile(media/'model-pairs.jpg', ROOT/'preview/model-pairs.jpg')
        if display:
            for name in ('field-display.jpg','terrain-pairs.jpg'):
                shutil.copyfile(media/name, ROOT/'preview'/name)
            if native.is_file():
                jpeg(native, ROOT/'preview/native-4k.jpg')
                jpeg(after/'console/native-controls.bmp', ROOT/'preview/graphics.jpg', (1920,1080))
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
    cli.add_argument('--baseline', type=Path, help='Use an archived capture folder instead of copying it to OUTPUT/before.')
    cli.add_argument('--publish', action='store_true', help='Copy the native 4K still and reviewed films into preview/.')
    args = cli.parse_args()
    assemble(args.output.resolve(), args.baseline_film.resolve(), args.publish, args.baseline.resolve() if args.baseline else None)
