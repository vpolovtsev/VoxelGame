"""Publish a matched native before/after study; use review_habitat.py films to record each build."""
import argparse
from html import escape
import os
from pathlib import Path
import subprocess
from urllib.parse import quote

from PIL import Image
from review_habitat import ROOT, encoder


def publish(out, previous):
    old, new = out/'before', out/'after'
    media = out/'review'
    media.mkdir(exist_ok=True)
    def url(p):
        return quote(Path(os.path.relpath(p, out)).as_posix())
    def link(p, text):
        return f'<a href="{url(p)}">{escape(text)}</a>'
    def card(src, label, thumb=None, credit=''):
        image = src
        if thumb:
            image = media/(thumb+'.jpg')
            with Image.open(src) as original:
                original.thumbnail((864,560), Image.Resampling.LANCZOS)
                original.convert('RGB').save(image, quality=94, subsampling=0)
        return (f'<figure><a href="{url(src)}"><img src="{url(image)}" alt="{escape(label)}" loading="lazy"></a>'
                f'<figcaption>{escape(label)}{credit}</figcaption></figure>')
    def pair(a, b):
        return '<div class="pair">'+a+b+'</div>'
    def matched(file, caption, archive=False):
        rel = Path(file+'.bmp'); slug=rel.stem
        return '<h3>'+escape(caption)+'</h3>'+pair(card((previous if archive else old)/rel,'Previous build',slug+'-before'),
                                                     card(new/rel,'Current build',slug+'-after'))
    def video(path, poster, label):
        return (f'<figure><video controls muted playsinline preload="metadata" poster="{url(poster)}" aria-label="{escape(label)}">'
                f'<source src="{url(path)}" type="video/mp4"></video><figcaption>{escape(label)} · {link(path,"MP4")}</figcaption></figure>')
    # Both native films have exactly 144 ordered backbuffers at 24 Hz. Rescale each
    # equally for the side-by-side; the full 1280x720 files are linked separately.
    film=media/'gait-side-by-side.mp4'
    subprocess.run([str(encoder()), '-v','error','-y','-i',str(old/'gait.mp4'),'-i',str(new/'gait.mp4'),
                    '-filter_complex','[0:v]scale=768:432[a];[1:v]scale=768:432[b];[a][b]hstack=inputs=2',
                    '-an','-c:v','libx264','-crf','16','-preset','fast','-pix_fmt','yuv420p','-movflags','+faststart',str(film)],check=True)
    poster=media/'gait-pair.jpg'
    with Image.open(old/'field-photos/stride-18.bmp') as a,Image.open(new/'field-photos/stride-18.bmp') as b:
        sheet=Image.new('RGB',(1536,432));sheet.paste(a.resize((768,432),Image.Resampling.LANCZOS));sheet.paste(b.resize((768,432),Image.Resampling.LANCZOS),(768,0));sheet.save(poster,quality=94)
    shots=ROOT/'references/field-realism'
    def photo(group, file, title, source, author, rights, license_url):
        credit=f' · {escape(author)} · <a href="{license_url}">{escape(rights)}</a> · <a href="{source}">Original record</a>'
        return card(shots/group/file,title,credit=credit)
    patrol=photo('infantry','130812-A-ZR192-157.jpg','Foot patrol, Zangabad, 2013','https://www.dvidshub.net/image/998011/foot-patrol','Spc. Joshua Edwards, U.S. Army','Public domain','https://www.dvidshub.net/about/copyright')
    runner=photo('infantry','150702-A-NJ230-999.jpg','Deployed training exercise, Gamberi, 2015 (not an engagement)','https://www.dvidshub.net/image/2047277/platoon-live-fire-training-eastern-afghanistan','Capt. Charles Emmons','Public domain','https://www.dvidshub.net/about/copyright')
    patrol_rear=photo('infantry','091215-F-2405V-399.jpg','Combat patrol on foot, Arghandab River Valley, 2009','https://www.dvidshub.net/image/236698/combat-patrol-arghandab-river-valley','Master Sgt. Juan Valdes, U.S. Air Force','Public domain','https://www.dvidshub.net/about/copyright')
    halted=photo('infantry','130812-A-ZR192-086.jpg','Shoulder and kit at rest, Zangabad, 2013','https://www.dvidshub.net/image/997999/foot-patrol','Spc. Joshua Edwards, U.S. Army','Public domain','https://www.dvidshub.net/about/copyright')
    kinglake=photo('wrecks','kinglake-10659.jpg','Kinglake after the Black Saturday bushfires, 2009','https://commons.wikimedia.org/wiki/File:CSIRO_ScienceImage_10659_A_burntout_car_at_Kinglake_after_the_Black_Saturday_bushfires.jpg','Nick Pitsas / CSIRO','CC BY 3.0','https://creativecommons.org/licenses/by/3.0/')
    sedan=photo('wrecks','burnedcar-frontright.jpg','BurnedCar-frontright, 2005 (cause undocumented)','https://www.flickr.com/photos/53332339@N00/38414843/','Beige Alert','CC BY-SA 2.0','https://creativecommons.org/licenses/by-sa/2.0/')
    motion=video(film,poster,'Previous on the left / current on the right · six seconds, synchronized')
    motion+='<p>Full native frames: '+link(old/'gait.mp4','Previous clip')+' · '+link(new/'gait.mp4','Current clip')+' · '+link(new/'field-photos/track.csv','Member position and game time by frame')+'.</p>'
    motion+=matched('field-photos/stride-69','Same person, elapsed presentation and tracking lens')+pair(patrol,patrol_rear)
    motion+='<details><summary>Recovered leg and halted posture</summary>'+pair(runner,halted)+'</details>'
    motion+='<p>'+link(shots/'infantry/CREDITS.md','All four movement plates and their original captions')+'. Stills informed posing; this is not motion-capture data. No endorsement implied.</p>'
    wreck=matched('field-photos/wreck-711','Street shell · first side')+matched('field-photos/wreck-reverse','Same shell · opposite side')
    wreck+='<details><summary>Two other shells, same lens and light</summary>'+matched('field-photos/wreck-712','Seed 712')+matched('field-photos/wreck-713','Seed 713')+'</details>'
    wreck+='<h3>The same shell before and after a hit</h3>'+pair(card(new/'field-photos/roof-before-cut.bmp','Current shell, undisturbed','intact'),card(new/'field-photos/roof-after-cut.bmp','Same scene after removal of the roof backing','cut'))
    wreck+=pair(kinglake,sedan)+'<p>'+link(shots/'wrecks/SOURCES.md','Five original photographs, including the rim and stripped interior')+'. The body finish uses a de-lit crop of Kinglake sheet metal; the roadside series was used for reference only. '+link(ROOT/'assets/materials/CREDITS.txt','Shipping material credits')+'.</p>'
    field=video(new/'squad-on-the-street.mp4',new/'fieldwalk/03-first-strides.bmp','Fresh 1v1 · the selected section walks as the player camera orbits')
    field+='<p>'+link(new/'fieldwalk/01-street-order.bmp','Player order before the clip')+' · '+link(new/'fieldwalk/05-paused-half-speed.bmp','Stopped and paused afterward')+' · '+link(new/'fieldwalk.txt','Map, commands and measured travel')+' · '+link(old/'squad-on-the-street.mp4','Previous skirmish clip')+'</p>'
    field+=matched('field-photos/section-at-play-distance','The controlled block from a normal command distance')
    for key,title in [('street-study/city-in-context','Generated city near the bus stop'),('contact/05-secondary','Player tank and a staged opposing patrol'),('street-study/cafe-intact','Shopfront in the rain'),('deployment-light/03-midnight','Midnight · in-game intensifier and full-color interface')]:
        field+=matched(key,title,archive=True)
    field+='<p>'+link(shots/'optics/marjah-compound.jpg','Soft field light: Marjah, USMC / Lance Cpl. Tommy Bellegarde')+' · '+link(shots/'optics/badula-qulp.jpg','Direct light: Badula Qulp, USAF / Tech. Sgt. Efren Lopez')+' · '+link(shots/'optics/SOURCES.md','Original publications, rights and observations')+'.</p>'
    style='''*{box-sizing:border-box}html{color-scheme:dark}body{max-width:1160px;margin:2.1rem auto;padding:0 20px 60px;font:16px/1.5 system-ui,sans-serif;color:#e7e6de;background:#191d1b}h1{font-size:clamp(2rem,5vw,3.7rem);line-height:1.06;margin:.4em 0}h2{border-top:1px solid #616861;padding-top:.5em;margin:1.5em 0 .6em}h3{margin:.8em 0 .35em}a{color:#bfdfdd}nav{display:flex;gap:1.3em;flex-wrap:wrap}figure{margin:0}figcaption{color:#c7ccbb;margin:.4em 0 1em}.pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px;align-items:start}img,video{width:100%;height:auto;display:block}details{margin-bottom:1.5em}summary{cursor:pointer;padding:.6em 0}.eyebrow{letter-spacing:.14em;text-transform:uppercase;color:#b3c5b1;font-size:.85rem}@media(max-width:720px){.pair{grid-template-columns:1fr}}'''
    page=('<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Fieldglass · photographic study</title><style>'+style+'</style><main>'
          '<div class="eyebrow">Fieldglass / native capture</div><h1>People and metal in the field</h1><p>The street study follows an actual Move order past three civilian wrecks on a controlled block. The separate skirmish uses the normal field, camera and controls. No film grain, color grade or frame interpolation was added to these captures.</p>'
          '<nav><a href="#movement">Moving section</a><a href="#wrecks">Burned cars</a><a href="#field">In play and under other light</a></nav>'
          '<section id="movement"><h2>Moving section</h2>'+motion+'</section><section id="wrecks"><h2>Burned cars</h2>'+wreck+'</section>'
          '<section id="field"><h2>In play and under other light</h2>'+field+'</section></main></html>')
    target=out/'index.html';target.write_text(page,encoding='utf-8');print(target)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('output',type=Path,nargs='?',default=ROOT/'captures/field-realism')
    parser.add_argument('--previous',type=Path,default=ROOT/'captures/relief',help='Same-camera city, weather and night backbuffers from the previous release')
    args=parser.parse_args();directory=args.output.resolve();directory.relative_to(ROOT/'captures');publish(directory,args.previous.resolve())
