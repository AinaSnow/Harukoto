"""FF14-03：只在临时快照中试打第一批建议读音，不批准读音、不写入修订表。"""
import argparse
from collections import Counter
from pathlib import Path
import re
import runpy
import subprocess
import tempfile
from typing import NamedTuple

import base_dictionary
from japanese_dictionary import trigger
from japanese_packages import load_package, write_state

ROOT = Path(__file__).resolve().parents[1]
BUNDLE = ROOT / 'Resources/DictionaryPackages/ff14/full'
# Exact IDs; never fan out by shared Chinese text or a pinyin substring.
PROPOSALS = {
    'placename-516': ('水晶都', 'shuijingdou', 'shuijingdu'),
    'placename-2951': ('水晶都', 'shuijingdou', 'shuijingdu'),
    'mount-8': ('长须豹', 'zhangxubao', 'changxubao'),
    'item-24146': ('唱诗班长袍', 'changshibanzhangpao', 'changshibanchangpao'),
    'item-36842': ('校园长裙', 'xiaoyuanzhangqun', 'xiaoyuanchangqun'),
    'item-22040': ('七狱长靴', 'qiyuzhangxue', 'qiyuchangxue'),
    'item-29228': ('水晶都治愈长袍', 'shuijingdouzhiyuchangpao', 'shuijingduzhiyuchangpao'),
    'item-43838': ('长须鱼', 'zhangxuyu', 'changxuyu'),
    'item-36418': ('长耳太阳鱼', 'zhangertaiyangyu', 'changertaiyangyu'),
    'item-776': ('过期帆布长外衣', 'guoqifanbuzhangwaiyi', 'guoqifanbuchangwaiyi'),
}
FIRST = ('placename-516', 'placename-2951', 'mount-8', 'item-24146')
CONTROLS = {
    'item-41507': ('宗长耳环', 'zongzhangerhuan', None),
    'bnpcname-11276': ('帝国千夫长', 'diguoqianfuzhang', None),
    'placename-2824': ('兄长桥', 'xiongzhangqiao', None),
    'item-22035': ('七天长靴', 'qitianchangxue', None),
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def fixtures(package, selected):
    diff = runpy.run_path(str(ROOT / 'scripts/check-ff14-reading-diff.py'))
    records = diff['audit'](BUNDLE)['entries']
    diff['check_words'](BUNDLE, package['manifest'], records)
    cases = {**PROPOSALS, **CONTROLS}
    rows = {r['id']: r for r in records if r['id'] in cases}
    require(rows.keys() == cases.keys() and len({r['id'] for r in records}) == len(records), '缺少或重复 ID')
    # These same-name locations have distinct spellings; never substitute one for the other.
    require(rows['placename-516']['ja'] == 'クリスタリウム市街' and rows['placename-2951']['ja'] == 'クリスタリウム',
            '水晶都日文表记变化')
    targets, queries = {}, {}
    for eid, (zh, old, new) in cases.items():
        row = rows[eid]
        require(row['zh_cn'] == zh and row['triggers']['pinyin'] == [old], '基线已变：' + eid)
        if new:
            require(row['pinyin_review'] == 'auto' and not row.get('input_aliases'), '不再适合试打：' + eid)
        ja = row['ja']
        for key in (old, new) if new else (old,):
            queries[eid, key] = zh, ja
        if eid in selected:
            target = (old, ja, row['kana'], 'pinyin', zh)
            # Exported rows have no ID. A shared full tuple cannot be changed independently.
            require(target not in targets, '无法单独定位：' + eid)
            targets[target] = new
    # Require unique ownership even if only one of two indistinguishable rows is requested.
    owners = Counter((trigger(key), r['ja'], r['kana'], 'pinyin', r['zh_cn'])
                     for r in records for key in r['triggers']['pinyin'])
    require(all(owners[t] == 1 for t in targets), '审计中有无法独立替换的同名同键记录')
    edits = {}
    new_keys = set(targets.values())
    for index, entry in enumerate(package['entries']):
        key, ja, _, kana, kind, zh = entry
        require(key not in new_keys, '建议键与已发布主题触发冲突：' + key)
        if (key, ja, kana, kind, zh) in targets:
            edits[index] = [targets[key, ja, kana, kind, zh], *entry[1:]]
    require(len(edits) == len(targets), '未定位全部试打项')
    # Near misses should not gain the new or old theme candidate. Test a
    # shorter prefix, a longer input and the same ID's English triggers when
    # present. A nearby input that is a full test key is already covered.
    full = {key for _, key in queries}
    nearby = {}
    for eid in selected:
        row = rows[eid]
        _, old, new = PROPOSALS[eid]
        for key in [old[:-1], new[:-1], old + 'a', new + 'a',
                    *(trigger(k) for k in row['triggers'].get('english', []))]:
            if key not in full:
                nearby.setdefault(('', key), (row['zh_cn'], row['ja']))
    return queries, edits, nearby


class Result(NamedTuple):
    zh: int
    ja: int
    fresh: str
    locked: str


def measure(probe, base, theme, queries):
    data = ''.join(f'{key}\t{zh}\t{ja}\n' for (_, key), (zh, ja) in queries.items())
    proc = subprocess.run([probe, base, theme or '-', '--ff14-preview'], input=data,
                          encoding='utf-8', capture_output=True, timeout=120)
    require(not proc.returncode, '探针失败：' + proc.stderr.strip())
    result = {}
    for query, line in zip(queries, proc.stdout.splitlines(), strict=True):
        key, zh, ja, fresh, locked = line.split('\t')
        require(key == query[1] and all(re.fullmatch('[0-9a-f]{64}', h) for h in (fresh, locked))
                and all(0 <= int(n) <= 128 for n in (zh, ja)), '探针返回格式错：' + query[0])
        result[query] = Result(int(zh), int(ja), fresh, locked)
    return result


def check(queries, selected, off, current, trial, dual):
    changed_keys = {k for eid in selected for k in PROPOSALS[eid][1:]}
    added_keys = {PROPOSALS[eid][2] for eid in selected}
    for query in queries:
        eid, key = query
        a, b, c = off[query], current[query], trial[query]
        # Compare *all* candidates (including their IDs, order and flags)
        # and both selections. With split IDs the same key is queried twice
        # for distinct Japanese spellings: choose the reference by key, not ID.
        reference = c if key in added_keys else b
        require(dual[query] == reference, '双键试打改变预期响应：' + eid + '/' + key)
        require(a.locked == b.locked == c.locked, '中文锁定段受主题影响：' + key)
        if key not in changed_keys:
            require(b == c, '未试改的键发生变化：' + key)
        if not eid:  # Nearby keys may already have Chinese or Japanese candidates.
            continue
        require(not a.ja, '无主题时也命中了日文直出：' + key)
        _, old, new = PROPOSALS.get(eid) or CONTROLS[eid]
        for actual, expected in ((b, old), (c, new if eid in selected else old)):
            if key == expected:
                require(0 < actual.zh <= 7 and 0 < actual.ja <= 7, '前七项缺少整键中文或日文直出：' + eid + '/' + key)
            else:
                # A same-name Chinese alternative may remain, e.g. only one location changed.
                require(not actual.ja, '未预期的日文直出：' + eid + '/' + key)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', type=Path, required=True)
    parser.add_argument('--lexicon', type=Path, default=ROOT / '.build/windows/ime')
    parser.add_argument('--trial', action='append', choices=PROPOSALS, help='可重复，默认只试前四个 ID')
    args = parser.parse_args()
    selected = args.trial or FIRST
    if len(selected) != len(set(selected)):
        parser.error('试打 ID 重复')
    probe = args.probe.resolve(strict=True)
    package = load_package(BUNDLE / 'manifest.json')
    require(package['manifest']['id'] == 'harukoto-ff14' and package['manifest']['version'] == '0.5.0', '需 0.5.0 全量包')
    targets, edits, nearby = fixtures(package, selected)
    queries = {**targets, **nearby}
    with tempfile.TemporaryDirectory(prefix='harukoto-ff14-preview-') as folder:
        base = Path(folder) / 'base'
        base_dictionary.create(args.lexicon, base, '1.0.0-preview')
        off = measure(probe, base, None, queries)

        def enabled(name, entries):
            path = Path(folder) / name
            path.mkdir()
            item = dict(enabled=True, current=dict(package, entries=entries), previous=None)
            write_state(path, dict(format=1, packages={'harukoto-ff14': item}))
            return measure(probe, base, path, queries)

        original = package['entries']
        current = enabled('current', original)
        trial = enabled('trial', [edits.get(i, row) for i, row in enumerate(original)])
        dual = enabled('dual', [*original, *edits.values()])
        check(queries, selected, off, current, trial, dual)

    print('临时试打，未批准读音。名次为引擎首批整键选择（中/直出日），0 表示本批未命中。')
    print('范围\t精确 ID\t中文\t日文\t输入\t关闭\t原包\t替换\t双键')
    selected_names = {PROPOSALS[eid][0] for eid in selected}
    for query, (zh, ja) in targets.items():
        eid, key = query
        if zh in selected_names:
            ranks = [f'{r[query].zh}/{r[query].ja}' for r in (off, current, trial, dual)]
            print('试改' if eid in selected else '同名未改', eid, zh, ja, key, *ranks, sep='\t')
    print(f'通过：{len(selected)} 个试改 ID，{len(targets)} 组目标与 {len(nearby)} 组附加对照，各测四种配置；锁定和双键对照一致。')


if __name__ == '__main__':
    main()
