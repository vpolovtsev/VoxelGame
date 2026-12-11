"""Rebuild museum photo cutouts and review board locally (Pillow, NumPy, OpenCV).

No downloader, model weights, synthesis, compositing over occlusions or inpainting.
The source pixels are used as-is. Adjust polygons in selections.json to revise a mask.
"""
import json
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
SIDE = 1536


def extract(source, view):
    # Fit edges on a 1600-wide copy. Fixed inner/outer seeds constrain GrabCut to a
    # narrow band around the authored outlines; it cannot invent a new silhouette.
    w = 1600
    h = round(w * source.height / source.width)
    fit = np.asarray(source.resize((w, h), Image.Resampling.LANCZOS))
    mask = np.zeros((h, w), np.uint8)
    for line, color in [(view['boundary'], 255), *((p, 0) for p in view['holes'])]:
        cv2.fillPoly(mask, [np.int32(line) * 2], color)
    nearby = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (13, 13))
    core = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (9, 9))
    labels = np.zeros(mask.shape, np.uint8)
    labels[cv2.dilate(mask, nearby) != 0] = cv2.GC_PR_BGD
    labels[mask != 0] = cv2.GC_PR_FGD
    labels[cv2.erode(mask, core) != 0] = cv2.GC_FGD
    # Samples inside hand-marked holes must remain background even in dark mesh.
    for p in view['holes']:
        hole = np.zeros(mask.shape, np.uint8)
        cv2.fillPoly(hole, [np.int32(p) * 2], 255)
        labels[cv2.erode(hole, core) != 0] = cv2.GC_BGD
    cv2.setRNGSeed(7)
    cv2.grabCut(cv2.cvtColor(fit, cv2.COLOR_RGB2BGR), labels, None,
                np.zeros((1, 65), np.float64), np.zeros((1, 65), np.float64),
                3, cv2.GC_INIT_WITH_MASK)
    binary = np.uint8(labels % 2 * 255)
    # Keep the connected vehicle, not fragments of trees or incidental signs.
    _, comps, stats, _ = cv2.connectedComponentsWithStats(binary, connectivity=8)
    binary = np.uint8(comps == (1 + stats[1:, cv2.CC_STAT_AREA].argmax())) * 255
    return Image.fromarray(binary).resize(source.size, Image.Resampling.BILINEAR)


def cutout(source, mask):
    box = mask.getbbox()
    rgba = source.crop(box).convert('RGBA')
    rgba.putalpha(mask.crop(box))
    rgba.thumbnail((SIDE - 96, SIDE - 96), Image.Resampling.LANCZOS)
    result = Image.new('RGBA', (SIDE, SIDE))
    result.paste(rgba, ((SIDE - rgba.width) // 2, (SIDE - rgba.height) // 2))
    return result


def fit_into(board, image, box, bg=None):
    x, y, w, h = box
    if bg:
        ImageDraw.Draw(board).rectangle((x, y, x + w - 1, y + h - 1), fill=bg)
    thumb = image.copy()
    thumb.thumbnail((w, h), Image.Resampling.LANCZOS)
    pos = (x + (w - thumb.width) // 2, y + (h - thumb.height) // 2)
    board.paste(thumb, pos, thumb.getchannel('A') if thumb.mode == 'RGBA' else None)


def main():
    for folder in ['masks', 'inputs']:
        (ROOT / folder).mkdir(exist_ok=True)
    board = Image.new('RGB', (1512, 925), '#171d24')
    d = ImageDraw.Draw(board)
    def text(x, y, value, size, fill='#ffffff'):
        d.text((x, y), value, fill=fill, font=ImageFont.load_default(size=size))
    text(24, 16, 'THUNDERBOLT  /  Aberdeen Ordnance Museum', 33)
    text(24, 59, 'One early Abrams display, three exposures in 2009. Family reference only: not an M1A2 SEP.', 21, '#c5d1dd')
    for col, view in enumerate(json.loads((ROOT / 'selections.json').read_text())['views']):
        name = view['id']
        x = 24 + 496 * col
        source = Image.open(ROOT / 'originals' / (name + '.jpg')).convert('RGB')
        matte = extract(source, view)
        matte.save(ROOT / 'masks' / (name + '.png'))
        result = cutout(source, matte)
        result.save(ROOT / 'inputs' / (name + '.png'))
        text(x, 107, f"0{col + 1}   {view['label']}", 25)
        fit_into(board, source, (x, 149, 472, 288), '#242c36')
        text(x, 444, f'Original  /  {source.width} x {source.height}', 17, '#c5d1dd')
        fit_into(board, result, (x, 481, 472, 330), '#a6acb1')
        text(x, 819, 'Isolated input  /  alpha on gray for review', 17, '#c5d1dd')
    text(24, 859, 'Coverage: front and opposite front quarters. No broadside, direct rear, roof or hidden underside view.', 20)
    text(24, 889, 'Photos: DZGuymed (01/02), Yvonne Johnson / APG News / U.S. Army (03). See manifest.json for rights and source links.', 16, '#c5d1dd')
    board.save(ROOT / 'contact-sheet.jpg', quality=94, subsampling=0)


if __name__ == '__main__':
    main()
