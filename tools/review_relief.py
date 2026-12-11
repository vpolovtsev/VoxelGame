"""Publish native Fieldglass terrain, street and theater captures without retouching the images."""
import argparse
import csv
import html
import os
from pathlib import Path
from urllib.parse import quote

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / 'captures/habitat'


def publish(out):
    scene = out/'relief-study'
    street = out/'street-study'
    review = out/'review'
    review.mkdir(exist_ok=True)

    def url(p):
        return quote(os.path.relpath(p, out).replace('\\', '/'))

    def link(src, caption):
        return '<a href="'+url(src)+'">'+html.escape(caption)+'</a>'

    def img(file, key, caption):
        thumb = review/(key+'.jpg')
        with Image.open(file) as source:
            source.thumbnail((880,660),Image.Resampling.LANCZOS)
            width,height=source.size
            source.convert('RGB').save(thumb,quality=93,subsampling=0,optimize=True)
        return (f'<figure><a href="{url(file)}"><img src="{url(thumb)}" width="{width}" height="{height}" loading="lazy" alt="{html.escape(caption)}"></a>'
                f'<figcaption>{html.escape(caption)}</figcaption></figure>')

    def pair(*cards):
        return '<div class="pair">'+''.join(cards)+'</div>'

    def shot(name, label):
        return img(scene/(name+'.bmp'), name, label)

    def block(key,title,body):
        return f'<section id="{key}"><h2>{html.escape(title)}</h2>{body}</section>'

    crater = pair(shot('01-headland','Before impact: compacted clay edge'),shot('02-crater','Immediately after impact, with transient debris cleared'))
    crater += pair(shot('03-crossing','The starting tank crossing the lip under a Move order'),shot('04-tactical','At ordinary play distance after the crossing'))
    crater += pair(shot('06-track-detail','Two separate vehicle contact paths'),shot('07-boot-detail','Individual heel and forefoot impressions'))
    profile = scene/'ground-section.csv'
    with profile.open(newline='') as f:
        rows = list(csv.DictReader(f))
    deltas = [float(row['live_soil_y'])-float(row['civilian_survey_y']) for row in rows]
    error = max(abs(float(row['live_soil_y'])-float(row['downward_contact_y'])) for row in rows)
    crater += ('<p>Same-camera transect: deepest cut <b>%.3f</b>, highest rim <b>%.3f</b> game units. Maximum support/ray difference <b>%.4f</b> across %d samples. ' % (-min(deltas),max(deltas),error,len(rows)))
    crater += link(profile,'Download the measured section')+'.</p>'
    crater += ('<details><summary>Independent viewing and Unreal Landscape import</summary><p>'
               +link(scene/'05-trail-and-rim.bmp','Whole crossing, rim and tracks')+' · '
               +link(scene/'08-same-soil-without-sole-detail.bmp','Control: identical soil and exposure, sole-detail layer disabled')
               +'</p><p>Two unsigned 16-bit little-endian Landscape heightmaps: '
               +link(scene/'headland-undisturbed.r16','before impact')+' / '+link(scene/'headland-driven.r16','after the convoy')
               +'. Import as 505 × 505, 63 quads per section, one section per component, 8 × 8 components; X/Y scale 18.75, Z scale 37.5. Both cover the same 31.5-unit square at the aerial review convention of 3 m per unit. These are native Fieldglass surface samples for an engine comparison, not an Unreal rendering or performance result.</p></details>')
    pavement = ''
    for slug,label in [('parked-car','Abandoned car'),('burned-shell','Burned shell'),('verge','Road shoulder and verge')]:
        pavement += '<h3>'+label+'</h3>'+pair(img(BASE/'street-study'/(slug+'.bmp'),'old-'+slug,'Previous build · same set and camera'),img(street/(slug+'.bmp'),slug,'Current build · same set and camera'))
    pavement += '<h3>Inside the generated theater</h3>'+pair(img(street/'city-in-context.bmp','city','City district near a transit stop'),img(street/'village-in-context.bmp','village','A village street in its surroundings'))
    pavement += pair(img(street/'cafe-intact.bmp','cafe','Before impact in rain'),img(street/'cafe-breached.bmp','breach','Same camera, after the structure settles'))
    maps = ''
    registry = out/'art/layouts.csv'
    if registry.is_file():
        with registry.open(newline='') as f:
            for row in csv.DictReader(f):
                slug = row['region']; title = slug.capitalize()+' · '+row['mapUnits']+' units per side'
                old=out/'pre-density'/(slug+'-overhead.bmp')
                current=img(out/'art'/(slug+'-overhead.bmp'),'full-'+slug,'Current playable map, north up')
                if old.is_file():
                    views=pair(img(old,'sparse-'+slug,'First expanded map · same seed, extent and camera'),current)
                else: views=current
                maps += '<h3>'+html.escape(title)+'</h3>'+views+'<details><summary>Inspect this district at the play camera</summary>'+img(out/'art'/(slug+'-ground.bmp'),'near-'+slug,row['groundTarget'])+'</details>'
        ref = out/'art/comparison/matched-footprints.jpg'
        if ref.is_file():
            maps += '<p>'+link(ref.parent/'all-regions.jpg','All five original photographs, whole maps and matching regional ground views')+'</p>'
            maps += '<p>'+link(ref,'Compare real aerial imagery with the map at the same ground scale')+' · '+link(ref.parent/'CREDITS.txt','Photo credits')+'</p>'
            previous=out/'pre-density/matched-footprints.jpg'
            if previous.is_file(): maps += '<p>'+link(previous,'Earlier sparse layouts against the same five photographs')+'</p>'
    overview = out/'scalepace/03-full-theater.bmp'
    if overview.is_file():
        maps += '<details><summary>See the rotated, full 5v5 theater on a player’s field chart</summary>'+img(overview,'max-scale','1280 × 1280: player overview at maximum zoom on a rotated field')+'</details>'
    workshop = pair(img(out/'models/t90-comparison.png','t90','Russian tank: original and finished packed mesh, fixed offline camera'),
                    img(out/'models/apache-comparison.png','apache','NATO helicopter: original and finished packed mesh, fixed offline camera'))
    workshop += '<p>'+link(ROOT/'references/asset-library/roster/WORKSHOP.md','Editable Blender files, credits and offline rebuild')+' · '+link(out/'models/measurements.json','Mesh and joint measurements')+'.</p>'
    played = out/'scalepace/02-helicopter-portrait.bmp'
    if played.is_file(): workshop += img(played,'played-helicopter','In the game: player-produced helicopter, selected and framed with the native orbit camera')
    other = []
    for p,title in [(out/'maps.txt','Physical map checks and deployment extents'),(out/'scenarios.txt','Played openings at all field sizes'),(out/'display-perf/single/4k-balanced/summary.txt','4K Balanced frame timings and GPU settings'),(out/'display-perf/single/4k-performance/summary.txt','4K Performance frame timings and GPU settings'),(out/'desktop-close-diagnostic.txt','Packaged game: loading, deploy, select headquarters, pause, manual and clean exit'),(out/'resolution.txt','Played 1v1 endgame and redeploy'),(out/'fieldwalk.txt','Player-driven moves and contacts'),(out/'fieldwalk/03-first-strides.bmp','Starting infantry in a played match'),(ROOT/'captures/model-audition/tank-comparison.jpg','Earlier native Meshy / artist model comparison')]:
        if p.is_file(): other.append(link(p,title))
    css = '''*{box-sizing:border-box}html{color-scheme:dark}body{margin:40px auto;max-width:1280px;padding:0 20px;background:#151b1b;color:#ebede3;font:16px/1.55 system-ui,sans-serif}header{max-width:900px}small{letter-spacing:.15em;color:#cfdbbb;text-transform:uppercase}h1{font-size:clamp(2em,6vw,3.7em);line-height:1.12;margin:.28em 0}h2{margin:2.4em 0 .55em;border-top:1px solid #455653;padding-top:.65em}h3{margin:1.1em 0 .4em}figure{margin:0}figcaption{padding:.3em 0 .8em}.pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px 16px}img{width:100%;display:block;height:auto}a{color:#aad9ea}summary{cursor:pointer}nav{display:flex;flex-wrap:wrap;gap:1.5em}p{max-width:100ch}@media(max-width:650px){.pair{grid-template-columns:1fr}}'''
    nav='<nav>'+('<a href="#fields">Five regions</a>' if maps else '')+'<a href="#terrain">Clay headland</a><a href="#street">Street fabric</a><a href="#models">Model workshop</a></nav>'
    page = ('<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'
            '<title>Fieldglass · larger theaters and live ground</title><style>'+css+'</style><main><header><small>Fieldglass / native capture book</small>'
            '<h1>Five larger battlefields</h1><p>Each team and free-for-all field is five times wider and five times deeper. The maps below use the same seed and camera before and after adding towns, cropland and forest stands. Select a frame for the original game backbuffer.</p>'+nav+'</header>'
            +(block('fields','The theaters, from above and at street level',maps) if maps else '')
            +block('terrain','A shell and a convoy on wet clay',crater)+block('street','Civilian bodywork, roads and buildings',pavement)
            +block('models','Finished exteriors',workshop)+('<h2>Capture conditions</h2><ul>'+''.join('<li>'+s+'</li>' for s in other)+'</ul>' if other else '')+'</main></html>')
    target=out/'index.html';target.write_text(page,encoding='utf-8');print(target)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('capture_root',nargs='?',type=Path,default=ROOT/'captures/relief')
    dest=parser.parse_args().capture_root.resolve();dest.relative_to(ROOT/'captures');publish(dest)
