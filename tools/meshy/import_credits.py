"""Render the atlas notice from the credits shipped with its source artwork."""
from pathlib import Path


BASE_CREDITS = Path(__file__).resolve().parents[2] / 'references/meshy/source/CREDITS.txt'


def atlas_credits(provenance=None):
    baseline = BASE_CREDITS.read_text(encoding='utf-8')
    if provenance is None:
        return baseline
    donor = '\n'.join(provenance[field] for field in ('credit', 'source_url', 'license', 'modifications'))
    return f'{donor}\n\n{baseline}'
