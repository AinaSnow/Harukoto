"""CN-10: synthetic session isolation and a local context × FF14 contrast."""
import argparse
import json
import math
from pathlib import Path
import statistics
import subprocess
import tempfile

import base_dictionary
from japanese_packages import change

ROOT = Path(__file__).resolve().parents[1]
CASES = ('teacher', 'exam', 'soldier', 'knight', 'warrior', 'potion')
THEME_CASES = ('soldier', 'knight', 'warrior', 'potion')


def require(ok, message):
    if not ok:
        raise ValueError(message)


def measure(probe, base, themes, context, runs):
    proc = subprocess.run([str(probe), str(base), str(themes) if themes else '-', str(int(context)), str(runs)],
                          check=True, stdout=subprocess.PIPE, timeout=120)
    group = json.loads(proc.stdout)
    rows = group.pop('cases')
    require(len(rows) == 2 * len(CASES) and group['private_bytes'] > 0, 'incomplete probe')
    for locked, name in ((True, 'continuation'), (False, 'fresh')):
        cases = {row['id']: row for row in rows if row['locked'] is locked}
        require(set(cases) == set(CASES), f'missing {name} case')
        times = sorted(t for row in cases.values() for t in row['us'])
        require(all(len(row['us']) == runs for row in cases.values()), 'missing samples')
        group[name] = dict(samples=len(times), median_us=round(statistics.median(times), 3),
                           p95_us=times[math.ceil(len(times) * .95) - 1], cases=cases)
    return group


def compare(groups):
    for context in ('off', 'on'):
        without = groups[f'base_{context}']
        with_ff14 = groups[f'ff14_{context}']
        for key in CASES:
            a = without['continuation']['cases'][key]
            b = with_ff14['continuation']['cases'][key]
            require(a['sha256'] == b['sha256'], f'FF14 changed a locked continuation: {key}')
            if key in THEME_CASES:
                # The FF14 spelling must really appear, not merely an identical native character.
                require(not b['theme_rank'] and with_ff14['fresh']['cases'][key]['theme_rank'] and
                        not without['fresh']['cases'][key]['theme_rank'], f'ineffective theme control: {key}')
            else:
                require(without['fresh']['cases'][key]['sha256'] == with_ff14['fresh']['cases'][key]['sha256'],
                        f'FF14 changed an unrelated reading: {key}')
        # These two full Chinese names already rank ahead of the FF14 direct
        # choices. Promoting them must not demote them, or cost a Japanese slot.
        for key in ('warrior', 'knight'):
            base = without['fresh']['cases'][key]
            themed = with_ff14['fresh']['cases'][key]
            require(0 < themed['rank'] <= base['rank'] <= 7,
                    f'FF14 lost or demoted an existing Chinese name: {key}')
            require(0 < themed['theme_rank'] <= 7, f'FF14 direct choice left page one: {key}')
    for theme in ('base', 'ff14'):
        off, on = groups[f'{theme}_off'], groups[f'{theme}_on']
        for key in CASES:
            require(off['fresh']['cases'][key]['sha256'] == on['fresh']['cases'][key]['sha256'],
                    f'fresh query carried a prefix: {key}')
        require(any(0 < on['continuation']['cases'][key]['rank'] < off['continuation']['cases'][key]['rank']
                    for key in ('teacher', 'exam', 'soldier')), 'production prefix control had no effect')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', required=True, type=Path)
    parser.add_argument('--lexicon', type=Path, default=ROOT / '.build/windows/ime')
    parser.add_argument('--runs', type=int, default=30)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if not 1 <= args.runs <= 1000:
        parser.error('--runs must be 1..1000')
    probe = args.probe.resolve(strict=True)
    manifest = ROOT / 'Resources/DictionaryPackages/ff14/full/manifest.json'
    groups = {}
    with tempfile.TemporaryDirectory(prefix='harukoto-cn10-') as folder:
        base, theme = Path(folder) / 'base', Path(folder) / 'theme'
        generation = base_dictionary.create(args.lexicon, base, '1.0.0-cn10')
        change(theme, 'import', manifest)
        change(theme, 'enable', 'harukoto-ff14')
        enabled = theme / (theme / 'CURRENT').read_text(encoding='ascii') / 'enabled.tsv'
        report = dict(format=1, query='WindowsDictionary::query', runs=args.runs,
                      probe_sha256=base_dictionary.digest(probe), base_generation=generation,
                      ff14_version=json.loads(manifest.read_text(encoding='utf-8'))['version'],
                      ff14_sha256=base_dictionary.digest(enabled), groups=groups)
        for name, path, context in (('base_off', None, False), ('base_on', None, True),
                                    ('ff14_on', theme, True), ('ff14_off', theme, False)):
            group = groups[name] = measure(probe, base, path, context, args.runs)
            timed = group['continuation']
            print(f"{name}: {timed['samples']} continuation queries, median {timed['median_us']} us, "
                  f"P95 {timed['p95_us']} us, private {group['private_bytes'] / 2**20:.2f} MiB")
        compare(groups)
    if args.output:
        args.output.parent.mkdir(exist_ok=True, parents=True)
        args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print('PASS: controlled homophones, interleaved clients, reset, FF14 controls and locked continuation parity')


if __name__ == '__main__':
    main()
