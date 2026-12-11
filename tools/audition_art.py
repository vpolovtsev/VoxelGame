"""Capture alternative unit atlases with the same Fieldglass binary, pose, light and lenses."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from review_realism import sheet

ROOT = Path(__file__).resolve().parents[1]


def audition(packages, subjects, out):
    release = ROOT / 'build/bin'
    work = ROOT / 'build/comparisons'
    work.mkdir(parents=True, exist_ok=True)
    names = [label for label, _ in packages]
    if len(set(names)) != len(names) or any(not re.fullmatch(r'[a-zA-Z0-9][a-zA-Z0-9_-]*', n) for n in names):
        raise ValueError('Each package needs a distinct filename-safe label')
    out.mkdir(parents=True, exist_ok=True)
    textures = Path('assets/models/atlas.fga')
    with tempfile.TemporaryDirectory(prefix='audition-', dir=work) as tmp:
        run = Path(tmp)
        # The runtime resolves resources beside its executable, never against a build-wide selector.
        exe = run / 'FieldglassCheck.exe'
        shutil.copyfile(release / exe.name, exe)
        for src in (release / 'assets').rglob('*'):
            rel = src.relative_to(release)
            if rel == textures or rel == Path('assets/models/roster.fga') or not src.is_file():
                continue
            dst = run / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            os.link(src, dst)
        selected = run / textures
        selected.parent.mkdir(parents=True, exist_ok=True)
        for name, file in packages:
            if selected.exists():
                selected.unlink()
            os.link(Path(file).resolve(), selected)
            capture = out / name
            capture.mkdir(exist_ok=True)
            # Explicit per-child selection: the installed player and its
            # geometry, material pages and pose dispatch are never changed.
            result = subprocess.run([str(exe), 'audition', str(capture)], cwd=run, capture_output=True,
                                    env={**os.environ,'FIELDGLASS_ATLAS_AUDITION':'1'})
            (capture / 'run.txt').write_bytes(result.stdout + result.stderr)
            result.check_returncode()
            with selected.open('rb') as src:
                digest = hashlib.file_digest(src, 'sha256').hexdigest()
            (capture / 'atlas.sha256').write_text(digest + '\n', encoding='ascii')
    for subject in subjects:
        shots = [(out / name / 'audition' / f'{subject}-{view}.bmp', f'{name}   /   {label}')
                 for name in names for view, label in [('field','play distance'), ('front','front quarter'), ('rear','rear quarter')]]
        sheet(out / f'{subject}-comparison.jpg', shots, 3, (530, 330), f'FIELDGLASS   /   {subject.upper()}   /   Matched in-engine views')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--candidate', nargs=2, action='append', required=True, metavar=('LABEL','ATLAS'))
    parser.add_argument('--subject', choices=('tank','plane','heli'), action='append', required=True)
    parser.add_argument('--out', type=Path, default=ROOT / 'captures/model-audition')
    args = parser.parse_args()
    audition(args.candidate, args.subject, args.out.resolve())
