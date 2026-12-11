"""Build review sheets from completed native FieldglassCheck runs; no color correction."""
from pathlib import Path
import argparse
from PIL import Image, ImageDraw, ImageFont, ImageOps

ROOT = Path(__file__).resolve().parents[1]


def font(size, bold=False):
    return ImageFont.truetype('segoeuib.ttf' if bold else 'segoeui.ttf', size)


def sheet(path, plates, columns, cell, title):
    w, h = cell
    canvas = Image.new('RGB', (columns*w, 58+((len(plates)+columns-1)//columns)*h), (24, 31, 31))
    ink = ImageDraw.Draw(canvas)
    ink.text((16, 9), title, font=font(27, True), fill=(239, 235, 219))
    for i, (source, caption) in enumerate(plates):
        x, y = (i % columns)*w, 58+(i//columns)*h
        with Image.open(source) as img:
            image = ImageOps.contain(img.convert('RGB'), (w-12, h-38), Image.Resampling.LANCZOS)
        canvas.paste(image, (x+(w-image.width)//2, y+(h-38-image.height)//2))
        ink.text((x+10, y+h-33), caption, font=font(16), fill=(221, 228, 221))
    canvas.save(path, quality=92, subsampling=0, optimize=True)
    print(path)


def main(root):
    needed = ('art','kinetic','aftermath','siteworks','deploymentlight','lightspill')
    for name in needed:
        log = (root/(name+'.txt')).read_text(encoding='utf-8-sig').splitlines()
        if not log or log[-1].strip() != 'PASS':
            raise SystemExit(f'No successful {name} run under {root}')
    pairs = lambda rows: [(root/p, label) for p, label in rows]
    sheet(root/'overview.jpg', pairs([
        ('art/motorpool-nato.bmp', 'Art study: armor, artillery and aviation'),
        ('art/field-team-nato.bmp', 'Art study: infantry, signals and drones'),
        ('siteworks/04-masonry-and-working-lift.bmp', 'Live build order: walls and working crane'),
        ('deployment-light/03-midnight.bmp', 'Player deployment: midnight, native HUD')
    ]), 2, (690, 425), 'FIELDGLASS   /   From the native renderer')
    sheet(root/'firing.jpg', pairs([
        ('aftermath/rifle.bmp', 'Rifle squad'),('aftermath/support.bmp','Support squad'),
        ('aftermath/tank.bmp','Tank'),('aftermath/battery.bmp','Artillery'),
        ('aftermath/jet.bmp','Fixed wing'),('aftermath/rotor.bmp','Helicopter'),
        ('aftermath/wing-drone.bmp','Loitering drone departs'),('aftermath/quad.bmp','Quadcopter departs'),
    ]), 4,(445,295),'Discharges and departures   /   Actual orders, isolated range')
    sheet(root/'construction.jpg', pairs([
        ('siteworks/03-first-pour.bmp','Foundation'),('siteworks/04-masonry-and-working-lift.bmp','Wall lifts'),
        ('siteworks/06-handover.bmp','Completed facility'),('siteworks/08-stripped-site.bmp','Alternate outcome: destroyed mid-build')
    ]),2,(605,370),'Construction and interruption   /   Same plot and camera')
    sheet(root/'light.jpg', pairs([
        ('deployment-light/02-daylight.bmp','Afternoon deployment'),('deployment-light/03-midnight.bmp','Midnight deployment'),
        ('deployment-light/04-sunset.bmp','Sunset deployment'),('deployment-light/05-after-sunset.bmp','Same match, after nightfall'),
    ]),2,(640,400),'Battlefield light   /   Unmodified player view')
    with Image.open(root/'kinetic/kinetic-strip.bmp') as strip:
        strip.convert('RGB').save(root/'motion.jpg',quality=94,subsampling=0)
    print(root/'motion.jpg')


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture_root',nargs='?',type=Path,default=ROOT/'captures/realism')
    main(parser.parse_args().capture_root.resolve())
