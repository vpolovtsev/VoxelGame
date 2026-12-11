"""Bake the five Library tank layers. Offline once inputs are cached; no game dependency.

python -B tools/audio/bake_motors.py --ffmpeg path/to/ffmpeg
All raw masters stay in the project's .cache/audio-sources. The original DVIDS
master + its publisher record are shared with the shipped cannon recording.
"""
import argparse
from array import array
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import urllib.request
import wave

ROOT = Path(__file__).resolve().parents[2]
AUDIO = ROOT / 'assets' / 'audio'
CACHE = ROOT / '.cache' / 'audio-sources'
RATE = 32000
SOURCES = {
    '984276.mp4': json.loads((AUDIO / 'source-records.json').read_text(encoding='utf-8'))['sources']['broll'],
}
for ident, title, digest in [
    ('161897', 'WAR-TANK, LEOPARD-ENGINE STAND BY-Leopard 2A4 48000 cc diesel engine close by-0003.wav',
     'c86b98cb86ab14aa1b99b6ee8b88adf8970356ac667a30a7718e8326a42673d5'),
    ('161895', 'WAR-TANK-ENGINE RUNNING-Leopard 2A4 engine running-0001.wav',
     '79f3aeb2dcc328fb2429d7f39eac5aa48fda3bf8a251541347fd09f83b855aa4'),
]:
    SOURCES[f'{ident}.mp3'] = {
        'author': 'JoniHeinonen (recording devices: Into Hiltunen)', 'title': title,
        'source_page': f'https://freesound.org/people/JoniHeinonen/sounds/{ident}/',
        'license_text': 'Attribution 3.0', 'license_url': 'https://creativecommons.org/licenses/by/3.0/',
        'page_audio_url': f'https://cdn.freesound.org/previews/161/{ident}_2826383-hq.mp3',
        'source_audio_sha256': digest,
    }
# Cuts are artistic layers, not measurements or recordings of our simulation states.
LOOPS = [  # output, input, in, duration, overlap, colour, target RMS
    ('tank_fan',  '984276.mp4', 23.6, 4.52, .32, 'highpass=f=85,lowpass=f=4800', .205),
    ('tank_rush', '984276.mp4', 37.0, 4.80, .40, 'highpass=f=62,equalizer=f=1050:t=o:w=1.4:g=3,lowpass=f=7100', .22),
    ('tank_idle', '161897.mp3', 14.0, 5.55, .35, 'highpass=f=34,lowpass=f=2300', .205),
    ('tank_pull', '161895.mp3', 24.0, 5.22, .32, 'highpass=f=45,equalizer=f=340:t=o:w=1.35:g=3,lowpass=f=5300', .22),
]


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def samples(path, ffmpeg, start, seconds, colour):
    args = [ffmpeg, '-v', 'error', '-i', str(path), '-ss', str(start), '-t', str(seconds),
            '-map', '0:a:0', '-vn', '-af', colour, '-ar', str(RATE), '-ac', '1', '-f', 'f32le', '-']
    data = array('f', subprocess.check_output(args))
    if sys.byteorder != 'little':
        data.byteswap()
    if len(data) < round(seconds * RATE) - 1:
        raise ValueError(f'Short cut: {path} at {start}s')
    return data


def save(name, data, rms):
    gain = min(.91 / max(abs(v) for v in data), rms / math.sqrt(sum(v*v for v in data)/len(data)))
    pcm = array('h', (round(v * gain * 32767) for v in data))
    if sys.byteorder != 'little':
        pcm.byteswap()
    path = AUDIO / f'{name}.wav'
    with wave.open(str(path), 'wb') as w:
        w.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
        w.writeframes(pcm.tobytes())
    return {'frames': len(data), 'target_rms': rms, 'peak_limit': .91, 'file_sha256': digest(path)}


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--ffmpeg', default='ffmpeg')
    ffmpeg = args.parse_args().ffmpeg
    CACHE.mkdir(parents=True, exist_ok=True)
    for name, record in SOURCES.items():
        path = CACHE / name
        if not path.exists():
            part = path.with_suffix('.part')
            urllib.request.urlretrieve(record['page_audio_url'], part)
            if digest(part) != record['source_audio_sha256']:
                raise ValueError(f'Publisher digest changed: {name}')
            part.replace(path)
        if digest(path) != record['source_audio_sha256']:
            raise ValueError(f'Source digest mismatch: {name}')
    clips = {}
    for name, src, start, seconds, overlap, colour, rms in LOOPS:
        data = samples(CACHE / src, ffmpeg, start, seconds, colour)
        n = round(overlap * RATE)
        for i in range(n):
            a = .5 - .5 * math.cos(math.pi * i / n)
            data[i] = a * data[i] + (1-a) * data[-n+i]
        del data[-n:]
        clips[name+'.wav'] = dict(source=src, excerpt_start_s=start, excerpt_length_s=seconds,
                                  circular_overlap_s=overlap, filters=colour, **save(name, data, rms))
    # A short close chain bite plus a lighter follow-through from the recorded stamp.
    strikes = [('treads.wav', .793, .13, 0, .92), ('impact.wav', .015, .15, .066, .46)]
    release = [0.] * round(.216 * RATE)
    for src, start, seconds, onset, level in strikes:
        data = samples(AUDIO / src, ffmpeg, start, seconds, 'highpass=f=80,lowpass=f=4700')
        for i, v in enumerate(data):
            env = min(1, i/(.003*RATE), (len(data)-i-1)/(.055*RATE))
            release[round(onset*RATE)+i] += level * env * v
    clips['track_catch.wav'] = dict(derived_from='Shipped recordings; hashes and rights in source-records.json.',
                                    strikes_input_in_duration_onset_gain=strikes,
                                    filters='highpass=f=80,lowpass=f=4700; attack 3 ms, release 55 ms per strike',
                                    **save('track_catch', release, .22))
    manifest = {'format': 'Mono PCM16, 32000 Hz. Rebuild: tools/audio/bake_motors.py; see CREDITS.txt.',
                'decoder': subprocess.check_output([ffmpeg, '-version'], text=True).splitlines()[0],
                'sources': SOURCES, 'clips': clips}
    (AUDIO / 'motor-records.json').write_text(json.dumps(manifest, indent=2, ensure_ascii=False)+'\n', encoding='utf-8')
    for name, record in clips.items():
        print(name, record['frames'], record['file_sha256'])


if __name__ == '__main__':
    main()
