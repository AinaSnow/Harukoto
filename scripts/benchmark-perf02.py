"""PERF-02b: synthetic edits to offscreen WPF rasterization, no installation."""
import argparse
import ctypes
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

import base_dictionary
from japanese_packages import change

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / '.build/windows/msvc/Release'


def build_renderer(folder):
    framework = Path(os.environ['WINDIR']) / 'Microsoft.NET/Framework/v4.0.30319'
    exe = folder / 'Perf02Renderer.exe'
    refs = ['WindowsBase', 'PresentationCore', 'PresentationFramework', 'UIAutomationTypes']
    sources = ['tests/Perf02Renderer.cs', 'CandidateLayout.cs', 'LayoutOptions.cs',
               'CandidateTheme.cs', 'CandidatePayload.cs', 'CandidateView.cs']
    subprocess.run([framework / 'csc.exe', '/nologo', '/optimize+', '/out:' + str(exe),
                    '/resource:CandidateWindow.xaml,CandidateWindow.xaml', '/reference:System.Xaml.dll',
                    *['/reference:' + str(framework / 'WPF' / (ref + '.dll')) for ref in refs],
                    *map(Path, sources)], cwd=ROOT / 'Windows', check=True)
    return exe


def trace(folder, themes, binaries, lexicon):
    base = folder / 'base'
    base_dictionary.create(lexicon, base, '1.0.0-perf02')
    theme = folder / 'themes'
    if themes:
        change(theme, 'import', ROOT / 'Resources/DictionaryPackages/ff14/full/manifest.json')
        change(theme, 'enable', 'harukoto-ff14')
    server, client = folder / 'renderer.csv', folder / 'client.csv'
    exe = build_renderer(folder)
    with server.open('wb') as log, subprocess.Popen(
            [exe], stdout=log, creationflags=subprocess.CREATE_NO_WINDOW) as renderer:
        try:
            deadline = time.monotonic() + 15
            while not server.read_bytes().endswith(b'\n'):
                if renderer.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError('WPF receiver failed to start')
                time.sleep(.05)
            hwnd, frequency = map(int, server.read_text().strip().split(','))
            subprocess.run([binaries / 'harukoto_engine_cn02_benchmark.exe', '--perf02',
                            binaries / 'harukoto_engine_host.exe', base, theme if themes else '-',
                            str(hwnd), str(renderer.pid), client], check=True, timeout=180)
            owner = ctypes.c_ulong()
            user = ctypes.windll.user32
            user.GetWindowThreadProcessId(ctypes.c_void_p(hwnd), ctypes.byref(owner))
            if owner.value != renderer.pid or not user.PostMessageW(ctypes.c_void_p(hwnd), 0x10, 0, 0):
                raise RuntimeError('lost isolated receiver')
            if renderer.wait(15):
                raise RuntimeError('WPF renderer failed')
        finally:
            if renderer.poll() is None:
                renderer.kill()
    return summarize(client.read_text().splitlines(), server.read_text().splitlines()[1:], frequency)


def summarize(client, server, frequency):
    if int(client[0]) != frequency or frequency <= 0:
        raise ValueError('QPC frequency mismatch')
    frames = {}
    for row in server:
        seq, *values = map(int, row.split(','))
        if seq in frames:
            raise ValueError('duplicate frame')
        frames[seq] = values
    groups = {}
    # PERF-08 appends a call count. Older clients report elapsed ticks only.
    columns = None
    for expected, row in enumerate(client[1:], 1):
        seq, kind, *values = row.split(',')
        if int(seq) != expected or expected not in frames:
            raise ValueError('missing update')
        if columns is None:
            columns = len(values)
        if columns not in (6, 7) or len(values) != columns:
            raise ValueError('inconsistent client columns')
        calls = int(values.pop()) if columns == 7 else None
        start, collected, ready, sent, returned, fetch = map(int, values)
        expanding = kind.startswith('expand')
        if ((calls is not None and calls < 0) or (calls == 0 and fetch)
                or (not expanding and (fetch or calls))):
            raise ValueError('inconsistent fetch measurement')
        received, queued, begin, applied, layout, end = frames.pop(expected)
        if not (start <= (collected or ready) <= ready <= sent <= received <= queued <= begin <= applied
                and queued <= returned and 0 <= fetch <= ready-start
                and (applied <= layout <= end or layout == end == 0)):
            raise ValueError('non-monotonic timestamps')
        group = groups.setdefault(kind, {'updates': 0, 'superseded': 0, 'late_over_20ms': 0, 'ms': {}})
        group['updates'] += 1
        spans = dict(query=ready-start, payload=sent-ready, send=returned-sent, to_receiver=received-sent,
                     parse=queued-received, queue=begin-queued, apply=applied-begin)
        if collected:
            spans.update(through_collect=collected-start, merge=ready-collected)
        if expanding:
            # Pair spans within the same update before computing any percentiles.
            spans.update(fetch_more=fetch, query_outside_fetch=ready-start-fetch)
            if calls is not None:
                group['fetch_calls'] = group.get('fetch_calls', 0) + calls
                group['min_fetch_calls'] = min(group.get('min_fetch_calls', calls), calls)
                group['max_fetch_calls'] = max(group.get('max_fetch_calls', calls), calls)
        if end:
            spans.update(render_wait_layout=layout-applied, raster=end-layout, total=end-start)
            if expanding:  # Validated above: 0 <= fetch <= ready-start <= end-start.
                spans.update(offscreen_outside_fetch=end-start-fetch)
            group['late_over_20ms'] += (end-start)*1000 > 20*frequency
        else:
            if kind != 'burst':
                raise ValueError('paced draw missing')
            group['superseded'] += 1
        for name, ticks in spans.items():
            group['ms'].setdefault(name, []).append(ticks*1000/frequency)
    expected_counts = dict(warmup=1, first=12, edit=180, backspace=12, expand1=12,
                           expand2=12, expand3=12, burst=132)
    if (frames or set(groups) != set(expected_counts) | {'page'}
            or any(groups[k]['updates'] != n for k, n in expected_counts.items())
            or 'total' not in groups['burst']['ms']):
        raise ValueError('incomplete run')
    for group in groups.values():
        for name, samples in group['ms'].items():
            samples.sort()
            group['ms'][name] = dict(n=len(samples), median=round(statistics.median(samples), 4),
                                    p95=round(samples[math.ceil(.95*len(samples))-1], 4),
                                    maximum=round(samples[-1], 4))
    return groups


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--bin', type=Path, default=BIN)
    parser.add_argument('--lexicon', type=Path, default=ROOT / '.build/windows/ime')
    parser.add_argument('--ff14', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='harukoto-perf02-') as directory:
        results = trace(Path(directory), args.ff14, args.bin.resolve(), args.lexicon.resolve())
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        report = dict(format=1, mode='direct-offscreen', ff14=args.ff14, groups=results)
        args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    for name, group in results.items():
        print(name, group['updates'], group['superseded'], group['ms'].get('total'))
