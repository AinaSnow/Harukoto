"""CN-09 split, accounting and opt-in probe regression tests. Synthetic rows only in assertions."""
import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / 'scripts/evaluate-cn09.py'
spec = importlib.util.spec_from_file_location('cn09', SCRIPT)
cn09 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cn09)
PROBE = LEXICON = None
if '--probe' in sys.argv:
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument('--probe', required=True)
    parser.add_argument('--lexicon', required=True)
    args, sys.argv[1:] = parser.parse_known_args()
    PROBE, LEXICON = args.probe, args.lexicon


def compose():
    return dict(type='compose', input='nihao', expected='你好', ok=True, cost=4, steps=[
        dict(text='你', rank=7, candidates=15, consumed=2, typo=False),
        dict(text='好', rank=15, candidates=15, consumed=3, typo=True)])


class Cn09Tests(unittest.TestCase):
    def test_frozen_splits_and_cli(self):
        # The CLI checks the LF digests, counts, schema and split isolation.
        output = subprocess.check_output([sys.executable, '-X', 'utf8', str(SCRIPT), '--validate-only'],
                                         text=True, encoding='utf-8', timeout=30)
        counts = json.loads(output.removeprefix('CN-09 '))
        self.assertEqual({s: sum(c.values()) for s, c in counts.items()}, {'dev': 800, 'holdout': 200})
        with tempfile.TemporaryDirectory() as temp:
            (Path(temp) / 'chinese-cn09-dev.tsv').write_text('changed', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, '冻结'):
                cn09.load(Path(temp))

    def test_invalid_segments_and_leakage(self):
        for row in ('a\tchat\tni|hao\t你|好', 'a\tchat\tNihao\t你好', 'a\tchat\tnihao\t你好|。',
                    'a\tmixed\tnihao|CPU\t你好|GPU', 'a\tmixed\tnihao\t你好', 'a\tchat\t你\t你',
                    'a\tlong\tnihao\t你好', 'a\tchat\t' + 'a' * 257 + '\t你'):
            with self.assertRaises(ValueError):
                cn09.parse(row)
        dev = cn09.parse('a\tmixed\tni|CPU。\t你|CPU。')
        for row in ('a\tchat\thao\t好', 'b\tmixed\tni|cpu!\t泥|cpu!', 'b\tmixed\tnihao|cpu\t你|cpu'):
            with self.assertRaises(ValueError):
                cn09.validate({'dev': dev, 'holdout': cn09.parse(row)})
        with self.assertRaises(ValueError):
            cn09.validate({'dev': dev + dev})

    def test_page_boundaries_extra_selections_and_typo(self):
        path = cn09.cost(('nihao', '你好'), compose())
        self.assertEqual(dict(path), dict(pinyin_keys=5, selections=2, extra_selections=1, nonfirst_selections=2,
                                         corrections=1, page_downs=2, keystrokes=9))
        data = compose()
        data['steps'][1]['rank'] = 8
        data['cost'] = 3
        self.assertEqual(cn09.cost(('nihao', '你好'), data)['page_downs'], 1)
        for field, value in [('consumed', 3), ('typo', 1), ('rank', 0), ('rank', 16), ('text', '错')]:
            broken = compose()
            broken['steps'][0][field] = value
            with self.assertRaises(ValueError):
                cn09.cost(('nihao', '你好'), broken)
        for field, value in [('cost', 5), ('ok', False), ('input', 'changed'), ('expected', '错')]:
            with self.assertRaises(ValueError):
                cn09.cost(('nihao', '你好'), {**compose(), field: value})

    def test_literal_cost_missing_whole_rows_and_aggregate_only(self):
        rows = cn09.parse('secret-a\tmixed\tnihao|GPU。|nihao\t你好|GPU。|你好\n'
                          'secret-b\tmixed\tnihao|OS|hao\t你好|OS|好')
        path = cn09.cost(('nihao', '你好'), compose())
        with patch.object(cn09, 'measure', return_value={('nihao', '你好'): path, ('hao', '好'): None}):
            report = cn09.evaluate(None, None, rows)
        summary = report['summary']
        self.assertEqual(summary, report['by_category']['mixed'])
        self.assertEqual((summary['reachable'], summary['unreachable'], summary['counted_chars'],
                          summary['excluded_chars']), (1, 1, 8, 5))
        self.assertEqual(summary['per_100_chars'], dict(extra_selections=25, nonfirst_selections=50,
                                                       page_downs=50, corrections=25, keystrokes=275))
        for private in ('secret-', 'nihao', '你好', 'GPU'):
            self.assertNotIn(private, json.dumps(report, ensure_ascii=False))
        none = cn09.summarize(rows, {('nihao', '你好'): None, ('hao', '好'): None})
        self.assertTrue(all(v is None for v in none['per_100_chars'].values()))

    def test_probe_failures_do_not_echo_private_rows(self):
        with patch.object(subprocess, 'run', return_value=subprocess.CompletedProcess(
                [], 1, stdout='secret-sample', stderr='secret-error')):
            with self.assertRaises(ValueError) as failure:
                cn09.measure('probe', 'lexicon', [('nihao', '你好')])
            self.assertNotIn('secret', str(failure.exception))
        with patch.object(subprocess, 'run', return_value=subprocess.CompletedProcess(
                [], 1, stdout='', stderr='Compose search exceeded its bound')):
            with self.assertRaisesRegex(ValueError, 'exceeded its bound'):
                cn09.measure('probe', 'lexicon', [('nihao', '你好')])

    @unittest.skipUnless(PROBE, 'production probe not supplied')
    def test_production_workers_and_literal_cost(self):
        rows = cn09.parse('a\tchat\tnihao\t你好\nb\tmixed\tnihao|API|nihoa\t你好|API|你好')
        serial = cn09.evaluate(PROBE, LEXICON, rows)
        self.assertEqual(serial, cn09.evaluate(PROBE, LEXICON, rows, jobs=2))
        self.assertEqual(serial['summary']['counted_chars'], 9)
        self.assertEqual(serial['summary']['totals']['literal_keys'], 3)
        self.assertEqual(serial['summary']['totals']['corrections'], 1)

    @unittest.skipUnless(PROBE, 'production probe not supplied')
    def test_production_probe_opt_in_and_legacy_equivalence(self):
        spans = [('nihao', '你好'), ('nihoa', '你好'), ('nh', '你好'),
                 ('nihaozhongguo', '你好中国'), ('nihaoma', '泥豪马'), ('nihao', '龘龘')]
        def run(*flags):
            output = subprocess.check_output([PROBE, LEXICON, 'hans', *flags], text=True, encoding='utf-8',
                                             input=''.join(f'{k}\t{v}\n' for k, v in spans), timeout=30)
            return [json.loads(line) for line in output.splitlines()]
        legacy, detail = run(), run('--compose-details')
        self.assertNotIn('compose_details', legacy[0])
        self.assertEqual(detail[0]['compose_details'], 1)
        self.assertEqual(len(detail), len(spans) + 1)
        costs = [cn09.cost(s, r) for s, r in zip(spans, detail[1:])]
        self.assertEqual([c['corrections'] for c in costs[:3]], [0, 1, 0])
        self.assertGreater(costs[-2]['extra_selections'], 0)
        self.assertGreater(costs[-2]['page_downs'], 0)
        self.assertIsNone(costs[-1])
        for record in detail[1:]:
            for step in record['steps']:
                del step['consumed'], step['typo']
        self.assertEqual(detail[1:], legacy[1:])


if __name__ == '__main__':
    unittest.main()
