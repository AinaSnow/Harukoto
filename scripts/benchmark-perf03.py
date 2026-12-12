"""PERF-03: Explorer-launched cold engine, through first candidate assembly."""
import argparse
from datetime import datetime
import hashlib
import json
from pathlib import Path
import runpy
import statistics
import subprocess
import tempfile

import base_dictionary
from japanese_packages import change

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / '.build/windows/msvc/Release'
# Host marks in Perf03Stages.h. Each duration ends at the named boundary.
HOST = ('host_entry sources mirror pinyin_file rows order abbrev indexes statistics '
        'database_file japanese sqlite_open integrity base_finish personal '
        'theme_file theme_rows theme_parse theme_unicode theme_copy '
        'sort readings digest ready query learning replay evidence answer').split()


def sample(event, profile):
    client = event['client']
    if (event['kind'] != 'engine-cold' or not client['thin'] or client['fallbacks']
            or event['host']['private'] <= 0):
        raise ValueError('unexpected startup path')
    row = dict(client_init=client['init_ms'], total=client['total_to_first_ms'])
    if profile:
        stamps = dict(zip(HOST, client['stages_ms'], strict=True))
        stamps = dict(owner_created=client['owner_ms'], host_created=client['host_ms'], **stamps)
        # The worker observes link readiness between host initialization and
        # submission of the deferred first key.
        ordered = list(stamps.items())
        ordered.insert(list(stamps).index('query'), ('connected', client['connected_ms']))
        ordered.append(('client_reply', client['first_key_ms']))
        previous = 0
        for name, stamp in ordered:
            if stamp < previous:
                raise ValueError(f'non-monotonic startup timestamp at {name}: {stamp} after {previous}')
            row[name] = round(stamp-previous, 4)
            previous = stamp
        if abs(sum(v for k, v in row.items() if k != 'total') - row['total']) > .001:
            raise ValueError('startup stages do not reconcile')
    return row


def measure(binaries, base, themes, personal, count, profile):
    command = [binaries / 'harukoto_engine_cn02_benchmark.exe',
               '--perf03' if profile else '--perf03-control',
               binaries / 'harukoto_engine_owner_test.exe', base, themes or '-',
               personal / 'japanese-custom.tsv' if personal else '-',
               personal / 'selection-memory.tsv' if personal else '-', str(count)]
    proc = subprocess.run(command, stdout=subprocess.PIPE, text=True, check=True, timeout=150*count)
    events = [json.loads(line) for line in proc.stdout.splitlines() if line.strip()]
    if [e['run'] for e in events] != list(range(count)):
        raise ValueError('missing startup samples')
    return [sample(e, profile) for e in events]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bin', type=Path, default=BIN)
    parser.add_argument('--lexicon', type=Path, default=ROOT / '.build/windows/ime')
    parser.add_argument('--runs', type=int, default=5, choices=range(1, 51))
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    binaries = args.bin.resolve()
    hashes = {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
              for p in (binaries / ('harukoto_' + n + '.exe') for n in
                        ['engine_cn02_benchmark', 'engine_owner_test', 'engine_host', 'perf03_host'])}
    report = dict(format=1, timestamp=datetime.now().astimezone().isoformat(), mode='resident',
                  unit='ms', binaries=hashes, groups={})
    with tempfile.TemporaryDirectory(prefix='harukoto-perf03-') as folder:
        base, themes, personal = [Path(folder) / n for n in ('base', 'themes', 'personal')]
        base_dictionary.create(args.lexicon.resolve(), base, '1.0.0-perf03')
        manifest = ROOT / 'Resources/DictionaryPackages/ff14/full/manifest.json'
        report['ff14_version'] = json.loads(manifest.read_text(encoding='utf-8'))['version']
        change(themes, 'import', manifest)
        change(themes, 'enable', 'harukoto-ff14')
        fixture = runpy.run_path(str(ROOT / 'scripts/benchmark-cn02.py'))
        report['large'] = fixture['write_large_personal'](personal)
        for name, theme, learned in [('base', None, None), ('ff14', themes, None),
                                     ('ff14_large', themes, personal)]:
            group = report['groups'][name] = {}
            for label in ('control', 'profile'):
                rows = measure(binaries, base, theme, learned, args.runs, label == 'profile')
                medians = {k: statistics.median(r[k] for r in rows) for k in rows[0]}
                group[label] = dict(samples=rows, median=medians)
                print(name, label, medians, flush=True)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
