"""PERF-08d: deterministic accounting and rejection tests, without starting a host."""
import importlib
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
bench = importlib.import_module('benchmark-perf08')
NS = bench.NS


def stream(probe, mode):
    size = 8 if mode == 'smoke' else 28
    engine = 7 if probe else 8
    client, trace, details = [], [], []
    for i in range(size):
        sample, page = divmod(i, 4)
        ids = dict(engine=engine, connection=1, session=1, composition=1, request=i+3)
        start = i*20*NS
        client.append(dict(**ids, profile=int(probe), sample=sample, page=page, start=start, sent=start+100,
                           received=start+10*NS, end=start+11*NS+int(not probe)*NS))
        trace.append(dict(**ids, endpoint=0, type='trace', submitted=start+200, started=start+300,
                          finished=start+9*NS, published=start+9*NS+100, taken=start+9*NS+200, enqueued=start+9*NS+300))
        detail = dict(type='perf08', request=ids['request'], page=page, **dict.fromkeys(bench.STAGES, 1), query=7,
                      encode_ns=[100, 100, 100], passes_ns=[[20000+int(not probe), 100, 100, 10] for _ in range(page)])
        if probe:
            detail['core_detail'] = [
                dict(requested=32 << j, effective=32 << j, layers=15, paths=100, peak=40, kept=80,
                     prior=(24, 84, 116)[j], after=(84, 116, 180)[j], added=(60, 32, 64)[j], decoded=32 << j,
                     ns=dict(decode=15000, pre=100, search=14000, build=4000, sort=7000, take=1200, tail=110,
                             seed=260, leading=0 if j else 130, merge=2500, insert=330)) for j in range(page)]
        details.append(detail)
    status = dict(type='trace_status', threads=1, records=size, dropped=0, engine=engine)
    return client, [status, *trace, *details]


class Perf08CoreTests(unittest.TestCase):
    def test_controls_and_order(self):
        for mode in ('smoke', 'ab', 'ba'):
            c, ct = stream(True, mode)
            b, bt = stream(False, mode)
            client = c+b if mode == 'ba' else b+c
            shape = {}
            rows = bench.collect(client, ct, mode, bt, shape)
            self.assertEqual(len(rows), 4 if mode == 'smoke' else 24)
            self.assertEqual(len(shape), 3)
            self.assertEqual(rows[3]['pass3_core_layer_rest'], 1800/NS)
            self.assertEqual(rows[3]['delta_driver'], -1)
            self.assertLess(rows[3]['delta_pass3_core'], 0)
            self.assertNotIn('delta_query', bench.collect(client, ct, mode, None, {})[3])
            self.assertNotIn('delta_driver', bench.collect(client, ct, mode)[3])

    def test_bad_detail(self):
        c, ct = stream(True, 'smoke')
        b, bt = stream(False, 'smoke')
        # Mutate the first width-128 observation; a cross-sample disagreement
        # must not be the only thing protecting invalid counts or intervals.
        for key, value in [('sort', 9000), ('seed', 6260), ('pre', 1100), ('leading', 1),
                           ('effective', 5), ('prior', 0), ('peak', 1), ('peak', 101), ('kept', 101),
                           ('kept', 0), ('decoded', 63), ('after', 179), ('layers', 16)]:
            with self.subTest(key=key, value=value):
                bad = ct[12]['core_detail'][2]
                source = bad if key in bad else bad['ns']
                original = source[key]
                source[key] = value
                with self.assertRaisesRegex(ValueError, 'core expansion shape|core timing outside parent'):
                    bench.collect(b+c, ct, 'smoke', bt, {})
                source[key] = original

    def test_bad_control(self):
        c, ct = stream(True, 'smoke')
        b, bt = stream(False, 'smoke')
        bt[0]['dropped'] = 1
        with self.assertRaisesRegex(ValueError, 'control trace mismatch'):
            bench.collect(b+c, ct, 'smoke', bt, {})


if __name__ == '__main__':
    unittest.main()
