"""CN-09: frozen Simplified Chinese composition costs, never per-row holdout output.

TSV: id, category, input, hans. The last two columns use | to align contiguous
Chinese spans and verbatim literals. A literal is counted, not sent to the IME.
The probe searches complete Chinese spans independently, without user data.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import subprocess
import unicodedata


ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'Windows/tests/data'
PLAN = dict(chat=300, game=200, work=200, net=100, long=100, mixed=100)
# Freeze both splits before looking at candidates. Normalize checkout line endings.
FROZEN = {
    'dev': '8d8ad91895905cc7b770eb24563e0131faf0e7d16c4626ae0034f7ad774266f3',
    'holdout': '70465266ba5b334f683e9dbf8acedcdad38ee8c2ea23f2b7b99a8725354f63d0',
}
HAN = re.compile(r'[\u3400-\u4dbf\u4e00-\u9fff]+')
METRICS = ('extra_selections', 'nonfirst_selections', 'page_downs', 'corrections', 'keystrokes')
POLICY = {
    'script': 'hans', 'theme': False, 'fuzzy': 0, 'typo': 1, 'page_size': 7,
    'strategy': '各中文段独立，展开全部候选，选择和翻页各计 1，总代价最小；同价优先靠前的候选。',
    'selections': '每个中文段第一笔选择为基准，额外选词为其余选择。非首选另计每次名次大于 1 的选择。',
    'corrections': '仅统计实际选中带 mpn_candidate_typo 标志的候选；不是手动回删或所有拼写错误，不另加键。',
    'keystrokes': '拼音字母＋字面段码点＋选择＋翻页。不模拟大小写、模式切换、标点组合键或应用呈现。',
    'denominator': '仅计整行可达样本的全部目标码点（含字面段）。不可达行与字数单列，不当作零代价。',
}


def normalized(text):
    return ''.join(c for c in unicodedata.normalize('NFKC', text).casefold() if c.isalnum())


def parse(text):
    rows = []
    for line in text.split('\n'):
        if not line or line.startswith('#'):
            continue
        fields = line.split('\t')
        if len(fields) != 4:
            raise ValueError('CN-09 语料须为四列 TSV')
        key, category, reading, target = fields
        if not re.fullmatch('[a-zA-Z0-9_-]+', key) or category not in PLAN:
            raise ValueError('CN-09 编号或分类无效')
        inputs, outputs = reading.split('|'), target.split('|')
        if len(inputs) != len(outputs):
            raise ValueError('CN-09 输入、目标分段未对齐')
        spans, literal = [], ''
        previous = None
        for keys, value in zip(inputs, outputs):
            chinese = bool(HAN.fullmatch(value))
            if not value or chinese == previous:
                raise ValueError('CN-09 不允许空段或人为拆开连续片段')
            previous = chinese
            if chinese:
                if not re.fullmatch('[a-z]{1,256}', keys):
                    raise ValueError('CN-09 拼音段必须为 1～256 个小写字母')
                spans.append((keys, value))
            else:
                if keys != value or not all(' ' <= c <= '~' or unicodedata.category(c).startswith('P') for c in value):
                    raise ValueError('CN-09 字面段仅允许原样直通的英文、数字、空格或标点')
                literal += value
        if not spans or bool(re.search('[a-zA-Z]', literal)) != (category == 'mixed'):
            raise ValueError('CN-09 每行须含中文，且仅中英混输类须含英文直通段')
        if category == 'long' and sum(len(v) for _, v in spans) < 20:
            raise ValueError('CN-09 长句不足 20 个汉字')
        rows.append(dict(id=key, category=category, input=reading, target=target,
                         spans=spans, literal_chars=len(literal)))
    if not rows:
        raise ValueError('CN-09 语料为空')
    return rows


def validate(splits):
    seen = {field: set() for field in ('id', 'input', 'target')}
    for rows in splits.values():
        for row in rows:
            for field, values in seen.items():
                value = row[field] if field == 'id' else normalized(row[field])
                if value in values:
                    raise ValueError(f'CN-09 集内或跨集重复：{field}')
                values.add(value)


def load(data=DATA):
    splits = {}
    for name, digest in FROZEN.items():
        text = (data / f'chinese-cn09-{name}.tsv').read_text(encoding='utf-8')
        if hashlib.sha256(text.encode('utf-8')).hexdigest() != digest:
            raise ValueError(f'CN-09 {name} 冻结校验失败；请勿修改现有样本')
        rows = parse(text)
        expected = {c: n * (4 if name == 'dev' else 1) // 5 for c, n in PLAN.items()}
        if Counter(r['category'] for r in rows) != expected:
            raise ValueError(f'CN-09 {name} 样本分类数量不符')
        splits[name] = rows
    validate(splits)
    return splits


def cost(span, record):
    reading, expected = span
    if (record.get('type') != 'compose' or record.get('input') != reading or record.get('expected') != expected
            or type(record.get('ok')) is not bool or type(record.get('cost')) is not int
            or not isinstance(record.get('steps'), list)):
        raise ValueError('CN-09 探针返回的样本或类型不符')
    steps = record['steps']
    if not record['ok']:
        if steps or record['cost']:
            raise ValueError('CN-09 不可达样本不应带有成功路径')
        return None
    total = Counter(pinyin_keys=len(reading), selections=len(steps), extra_selections=len(steps)-1)
    consumed, text = 0, ''
    for step in steps:
        if (not isinstance(step, dict)
                or any(type(step.get(f)) is not int or step[f] <= 0 for f in ('rank', 'candidates', 'consumed'))
                or step['rank'] > step['candidates'] or type(step.get('typo')) is not bool
                or not isinstance(step.get('text'), str) or not step['text']):
            raise ValueError('CN-09 选词步骤无效')
        consumed += step['consumed']
        text += step['text']
        total['page_downs'] += (step['rank'] - 1) // POLICY['page_size']
        total['nonfirst_selections'] += step['rank'] > 1
        total['corrections'] += step['typo']
    if text != expected or consumed != len(reading) or record['cost'] != len(steps) + total['page_downs']:
        raise ValueError('CN-09 目标、消耗长度或翻页代价不符')
    total['keystrokes'] = len(reading) + record['cost']
    return total


def measure(probe, lexicon, spans):
    # The C++ probe resets context between requests. Repeated spans have one
    # cost, counted again at every occurrence by summarize().
    payload = ''.join(f'{k}\t{v}\n' for k, v in spans)
    proc = subprocess.run([str(probe), str(lexicon), 'hans', '--compose-details'],
                          input=payload, text=True, encoding='utf-8', capture_output=True, timeout=3600)
    if proc.returncode:
        # Do not echo arbitrary child output, which could include holdout text.
        reason = proc.stderr.strip()
        if reason not in {'Compose search exceeded its bound', 'Key rejected', 'Missing conjugations',
                          'Missing Japanese dictionary', 'Chinese evidence unavailable', 'Missing native dictionary',
                          'Invalid native dictionary', 'Cannot create session', 'Cannot query process memory'}:
            reason = '请检查词库并重编 harukoto_candidate_probe'
        raise ValueError(f'CN-09 探针失败（退出码 {proc.returncode}）：{reason}')
    records = [json.loads(line) for line in proc.stdout.splitlines()]
    if len(records) != len(spans) + 1 or any(not isinstance(r, dict) for r in records):
        raise ValueError('CN-09 探针返回条数或类型不符')
    start = records[0]
    if (start.get('type') != 'startup' or start.get('compose_details') != 1 or start.get('theme_rows') != 0
            or start.get('fuzzy', 0) or start.get('typo', 1) != 1 or 'personal_words' in start or 'user_words' in start):
        raise ValueError('CN-09 探针配置不符')
    return {span: cost(span, r) for span, r in zip(spans, records[1:])}


def summarize(rows, costs):
    total = Counter({f: 0 for f in (*METRICS, 'pinyin_keys', 'literal_keys', 'selections')})
    reachable = counted = excluded = 0
    for row in rows:
        length = len(row['target'].replace('|', ''))
        parts = [costs[span] for span in row['spans']]
        if None in parts:
            excluded += length
            continue
        reachable += 1
        counted += length
        for part in parts:
            total.update(part)
        total['literal_keys'] += row['literal_chars']
        total['keystrokes'] += row['literal_chars']
    return dict(samples=len(rows), reachable=reachable, unreachable=len(rows)-reachable,
                counted_chars=counted, excluded_chars=excluded, totals=dict(total),
                per_100_chars={k: round(total[k] * 100 / counted, 4) if counted else None for k in METRICS})


def evaluate(probe, lexicon, rows, jobs=1):
    spans = list(dict.fromkeys(s for r in rows for s in r['spans']))
    jobs = min(jobs, len(spans))
    if jobs == 1:
        costs = measure(probe, lexicon, spans)
    else:
        # Stripe adjacent samples (especially long sentences) across independent
        # probe processes. Aggregate strictly in corpus order, not completion order.
        costs = {}
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            tasks = [pool.submit(measure, probe, lexicon, spans[i::jobs]) for i in range(jobs)]
            for task in tasks:
                costs.update(task.result())
    return dict(summary=summarize(rows, costs),
                by_category={c: summarize([r for r in rows if r['category'] == c], costs) for c in PLAN})


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description='CN-09 中文分段选词成本；仅输出整体与分类汇总，不导出独立样本')
    parser.add_argument('--probe', type=Path, default=ROOT / '.build/windows/msvc/Release/harukoto_candidate_probe.exe')
    parser.add_argument('--lexicon', type=Path, default=ROOT / '.build/windows/ime')
    parser.add_argument('--set', choices=('dev', 'holdout', 'both'), default='both')
    parser.add_argument('--jobs', type=int, choices=range(1, 5), default=1, help='并发探针上限，默认 1')
    parser.add_argument('--output', type=Path, help='汇总 JSON（非 --validate-only 时必填）')
    parser.add_argument('--validate-only', action='store_true', help='仅校验冻结摘要、划分与去重，不运行引擎')
    args = parser.parse_args()
    if not args.output and not args.validate_only:
        parser.error('请用 --output 指定报告路径')
    try:
        splits = load()
        counts = {s: dict(Counter(r['category'] for r in rows)) for s, rows in splits.items()}
        print('CN-09', json.dumps(counts), flush=True)
        if args.validate_only:
            return
        paths = [args.probe, Path(__file__), ROOT / 'Windows/tests/CandidateProbe.cpp']
        paths += [args.lexicon / f for f in ('native-pinyin.tsv', 'japanese.tsv', 'language-evidence.sqlite',
                                             'japanese-conjugations.bin')]
        report = dict(format='harukoto-cn09-v1', policy=POLICY, split_sha256_lf=FROZEN, counts=counts, jobs=args.jobs,
                      revision=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
                      dirty=bool(subprocess.check_output(['git', 'status', '--porcelain'], cwd=ROOT)),
                      hashes={p.name: sha(p) for p in paths}, runs={})
        for name, rows in splits.items():
            if args.set in (name, 'both'):
                report['runs'][name] = evaluate(args.probe.resolve(), args.lexicon.resolve(), rows, args.jobs)
                print(name, json.dumps(report['runs'][name]['summary']), flush=True)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
