"""Rebuild the two source contact sheets with local Python + OpenCV; no runtime dependency.

Provide the two original WebM files here (source links and licenses in CREDITS.md).
Both sheets use decoded presentation timestamps, not web poster thumbnails.
"""
from pathlib import Path
import cv2
import numpy as np

HERE = Path(__file__).resolve().parent


def sheet(name, times, credit):
    cap = cv2.VideoCapture(str(HERE / (name + '.webm')))
    rows = []
    for t in times:
        cap.set(cv2.CAP_PROP_POS_MSEC, t * 1000)
        ok, image = cap.read()
        if not ok:
            raise RuntimeError(f'Cannot decode {name} at {t}s')
        stamp = cap.get(cv2.CAP_PROP_POS_MSEC) / 1000
        tile = cv2.resize(image, (384, 216), interpolation=cv2.INTER_AREA)
        tile = cv2.copyMakeBorder(tile, 0, 24, 0, 0, cv2.BORDER_CONSTANT, value=(29, 28, 27))
        cv2.putText(tile, f'{stamp:05.2f} s  |  {credit}  /  CC BY-SA 4.0', (8, 232),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.45, (225, 228, 232), 1, cv2.LINE_AA)
        rows.append(tile)
    cap.release()
    result = np.vstack([np.hstack(rows[i:i + 3]) for i in range(0, len(rows), 3)])
    if not cv2.imwrite(str(HERE / (name + '-strip.jpg')), result, [cv2.IMWRITE_JPEG_QUALITY, 91]):
        raise RuntimeError('Cannot save reference strip')


if __name__ == '__main__':
    sheet('matilda', (0.2, 1.4, 2.6, 4.0, 5.6, 7.7), 'Geni')
    sheet('takeoff', (1.0, 8.0, 16.0, 17.5, 18.5, 19.5, 20.5, 21.5, 22.5), 'Oyoyoy')
