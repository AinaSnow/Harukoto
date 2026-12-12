"""PERF-08b/d: split a synthetic three-round query across a real, private host pipe."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics
import subprocess
import tempfile

import base_dictionary
from japanese_packages import change

ROOT = Path(__file__).resolve().parents[1]
NS = 1_000_000
ID = ('engine', 'connection', 'session', 'composition', 'request')
STAGES = ('setup', 'replay', 'sqlite', 'merge', 'expansion', 'conversion', 'cleanup')


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def split(client, trace, timing):
    """Subtractions and sums are per request; nested fields must not be added twice."""
    require(all(client[key] == trace[key] for key in ID) and trace['endpoint'] == 0 and
            timing['request'] == client['request'] and timing['page'] == client['page'], 'request mismatch')
    ticks = [client['start'], client['sent'],
             *(trace[k] for k in ('submitted', 'started', 'finished', 'published', 'taken', 'enqueued')),
             client['received'], client['end']]
    require(ticks == sorted(ticks), 'invalid cross-process clock order')
    result = {k: timing[k] for k in (*STAGES, 'query')}
    start, sent, submit, run, done, _, _, enqueue, received, end = ticks
    result.update(driver=(end-start)/NS, client=((sent-start)+(end-received))/NS,
                  ingress=(submit-sent)/NS, queue=(run-submit)/NS, worker=(done-run)/NS,
                  reply=(enqueue-done)/NS, egress=(received-enqueue)/NS)
    # The query includes the first validation encode. The other two are in
    # executor validation and ServerConnection::complete, respectively.
    a, b, c = timing['encode_ns']
    require(min(a, b, c) >= 0 and a/NS <= timing['conversion'] + 1e-6 and
            timing['query'] + b/NS <= result['worker'] + 1e-6 and c/NS <= result['reply'] + 1e-6,
            'encoding outside its parent stage')
    result.update(encode_query=a/NS, encode_executor=b/NS, encode_reply=c/NS, encode_total=(a+b+c)/NS)
    passes = timing['passes_ns']
    require(len(passes) == client['page'], 'wrong expansion depth')
    require(abs(sum(result[k] for k in STAGES)-result['query']) <= 1e-6, 'query stage mismatch')
    for index, row in enumerate(passes, 1):
        core, mixed, append, convert = row
        require(min(row) >= 0, 'negative pass')
        for name, value in zip(('core', 'mixed', 'append', 'convert'), row):
            result[f'pass{index}_{name}'] = value/NS
    if passes:
        # Every preceding pass in this fixture has already been returned by a
        # separate completed request. No inference from a different timing row.
        result.update(core=sum(p[0] for p in passes)/NS, repeated_core=sum(p[0] for p in passes[:-1])/NS,
                      new_core=passes[-1][0]/NS, mixed=sum(p[1] for p in passes)/NS,
                      append=sum(p[2] for p in passes)/NS, repeated_passes=sum(map(sum, passes[:-1]))/NS)
        require(result['core'] + result['mixed'] + result['append'] <= timing['expansion'] + 1e-6 and
                (sum(p[3] for p in passes) + a)/NS <= timing['conversion'] + 1e-6, 'pass outside query')
    require(all(math.isfinite(n) and n >= 0 for n in result.values()), 'invalid duration')
    return result


def core_stages(timing, sample, shapes):
    """Only the fixed 15-letter fixture. A skipped search here is a broken probe."""
    details = timing['core_detail']
    require(len(details) == len(timing['passes_ns']), 'missing core detail')
    for index, (detail, parent) in enumerate(zip(details, timing['passes_ns']), 1):
        ns = detail['ns']
        shape = {k: v for k, v in detail.items() if k != 'ns'}
        require(all(type(x) is int and x >= 0 for x in (*shape.values(), *ns.values())), 'invalid core value')
        require(shape['requested'] == shape['effective'] == 32 << (index-1) and shape['layers'] == 15 and
                0 < shape['peak'] <= shape['paths'] <= shape['peak'] * shape['layers'] and
                0 < shape['kept'] <= min(shape['paths'], shape['effective'] * shape['layers']) and
                shape['prior'] + shape['added'] == shape['after'] and
                (shape['prior'] == 24 if index == 1 else
                 (not ns['leading'] and shape['prior'] == details[index-2]['after'] and
                  shape['added'] <= shape['decoded'])) and (index != 3 or shape['after'] == 180),
                'core expansion shape')
        prefix = f'pass{index}'
        require(shapes.setdefault(prefix, shape) == shape, 'different synthetic expansion')
        # Residuals include instrumentation, loop and scope cleanup. None is a
        # standalone destructor timer; compute before converting or aggregating.
        stages = dict(ns)
        stages['layer_rest'] = ns['search'] - sum(ns[k] for k in ('build', 'sort', 'take'))
        stages['decode_rest'] = ns['decode'] - sum(ns[k] for k in ('pre', 'search', 'tail'))
        stages['core_rest'] = parent[0] - sum(ns[k] for k in ('decode', 'seed', 'leading', 'merge', 'insert'))
        require(min(stages.values()) >= 0 and ns['search'] and ns['decode'], 'core timing outside parent')
        for name, value in stages.items():
            sample[f'{prefix}_core_{name}'] = value/NS


def collect(client, host, mode, control_host=None, shapes=None):
    size = (2 if mode == 'smoke' else 7) * 4  # includes one warmup per process
    require(len(client) == 2*size and len(host) == 1+2*size, 'incomplete trace')
    status = host[0]
    require(status['type'] == 'trace_status' and status['threads'] == 1 and
            status['records'] == size and status['dropped'] == 0, 'host trace loss')
    if control_host is not None:
        require(len(control_host) == len(host) and control_host[0]['engine'] != status['engine'] and
                all(control_host[0][k] == status[k] for k in ('type', 'threads', 'records', 'dropped')),
                'control trace mismatch')
    profiled, plain = client[:size], client[size:]
    if mode != 'ba':
        profiled, plain = plain, profiled
    rows = []
    for i, (probe, control) in enumerate(zip(profiled, plain)):
        trace, detail = host[i+1], host[i+size+1]
        require(probe['profile'] == 1 and control['profile'] == 0 and trace['type'] == 'trace' and
                detail['type'] == 'perf08' and trace['engine'] == status['engine'], 'host/client mismatch')
        for stream in (profiled, plain):
            entry = stream[i]
            require((entry['sample'], entry['page']) == divmod(i, 4) and
                    entry['start'] <= entry['sent'] <= entry['received'] <= entry['end'] and
                    (not i or (entry['request'] == stream[i-1]['request'] + 1 and
                               entry['start'] >= stream[i-1]['end'])), 'invalid sample order')
        sample = split(probe, trace, detail)
        sample['control_driver'] = (control['end']-control['start'])/NS
        if shapes is not None:
            core_stages(detail, sample, shapes)
            sample['delta_driver'] = sample['driver'] - sample['control_driver']
        if control_host is not None:
            other, plain_detail = control_host[i+1], control_host[i+size+1]
            require(other['type'] == 'trace' and other['engine'] == control_host[0]['engine'] and
                    plain_detail['type'] == 'perf08' and 'core_detail' not in plain_detail,
                    'unexpected control profile')
            baseline = split(control, other, plain_detail)
            for key in ['query', *(f'pass{n+1}_core' for n in range(control['page']))]:
                sample['control_'+key] = baseline[key]
                sample['delta_'+key] = sample[key] - baseline[key]
        if i >= 4:
            rows.append(sample)
    return rows


def stats(samples):
    samples.sort()
    n = len(samples)
    return dict(n=n, median=round(statistics.median(samples), 6),
                p95=round(samples[math.ceil(n*.95)-1], 6), maximum=round(samples[-1], 6))


def run(args):
    control = getattr(args, 'core_control', None)
    shapes = {} if control else None
    control_exe = 'perf08_host' if control == 'host' else 'engine_host'
    probe_exe = 'perf08d_host' if control else 'perf08_host'
    binaries = [args.bin.resolve() / f'harukoto_{name}.exe'
                for name in ('perf08_benchmark', control_exe, probe_exe)]
    hashes = {exe.name: hashlib.sha256(exe.read_bytes()).hexdigest() for exe in binaries}
    rows = []
    with tempfile.TemporaryDirectory(prefix='harukoto-perf08-') as tmp:
        folder = Path(tmp).resolve()
        base, themes = folder/'base', folder/'themes'
        hashes['base'] = base_dictionary.create(args.lexicon.resolve(), base, '1.0.0-perf08')
        if args.ff14:
            change(themes, 'import', ROOT/'Resources/DictionaryPackages/ff14/full/manifest.json')
            change(themes, 'enable', 'harukoto-ff14')
            snapshot = themes/(themes/'CURRENT').read_text(encoding='ascii')/'enabled.tsv'
            hashes['theme'] = hashlib.sha256(snapshot.read_bytes()).hexdigest()
        for mode in (('smoke',) if args.smoke else ('ab', 'ba')):
            path = folder/f'{mode}.jsonl'
            extra = [folder/f'control-{mode}.jsonl'] if control == 'host' else []
            raw = subprocess.run([*binaries, base, themes if args.ff14 else '-', path, mode, *extra],
                                 stdout=subprocess.PIPE, check=True, timeout=120)
            rows.extend(collect([json.loads(line) for line in raw.stdout.splitlines()],
                                [json.loads(line) for line in path.read_bytes().splitlines()], mode,
                                [json.loads(line) for line in extra[0].read_bytes().splitlines()] if extra else None,
                                shapes))
    groups, paired = {}, {}
    for i, name in enumerate(('initial', 'expand1', 'expand2', 'expand3')):
        samples = rows[i::4]
        groups[name] = {key: stats([sample[key] for sample in samples]) for key in samples[0]}
        if control:
            # Preserve paired measurements in acquisition order, excluding warmup.
            # Each vector uses the same index: six forward, then six reversed.
            paired[name] = {}
            for key in samples[0]:
                if key.startswith('control_'):
                    other = key[len('control_'):]
                    for side in (key, other):
                        paired[name][side] = [round(sample[side], 6) for sample in samples]
    if control:
        order = 'BC' if control == 'host' else 'AC'
        return dict(format=2, mode='direct-pipe', ff14=args.ff14, order=order if args.smoke else order+order[::-1],
                    control=control_exe, probe=probe_exe, delta='probe minus paired control', core_counts=shapes,
                    hashes=hashes, page_parity=True, units='ms', groups=groups, paired_ms=paired)
    return dict(format=1, mode='direct-pipe', ff14=args.ff14, order='AB' if args.smoke else 'ABBA',
                hashes=hashes, page_parity=True, units='ms', groups=groups)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bin', type=Path, default=ROOT/'.build/windows/msvc/Release')
    parser.add_argument('--lexicon', type=Path, default=ROOT/'.build/windows/ime')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--ff14', action='store_true')
    parser.add_argument('--smoke', action='store_true')
    parser.add_argument('--core-control', choices=['plain', 'host'],
                        help='Measure PERF-08d against a plain host or a PERF-08b host')
    options = parser.parse_args()
    report = run(options)
    if options.output:
        options.output.parent.mkdir(parents=True, exist_ok=True)
        options.output.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    for group, values in report['groups'].items():
        print(group, {key: values[key]['median'] for key in ('control_driver', 'driver', 'query', 'replay', 'expansion')})
