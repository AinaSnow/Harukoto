"""只读比较同一批 FF14 全量包；白名单仅适用于单一自动拼音的人工替换。"""
import argparse
from collections import Counter
from pathlib import Path
import re

from japanese_dictionary import trigger
from japanese_packages import read_json, validate_manifest


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def member(root, name):
    path = root / name
    require(path.resolve().parent == root.resolve(), '包文件不能指向目录外：' + name)
    return path


def audit(root):
    obj = read_json(member(root, 'reviewed-source.json'))
    require(obj['format'] == 'ff14-bulk-audit-v1' and isinstance(obj['entries'], list), '审计格式错误')
    return obj


def check_words(root, manifest, records):
    # IDs aren't in the exported text. Check by source order, not a set:
    # otherwise two different IDs can collapse to the same exported tuple.
    with member(root, manifest['words']).open(encoding='utf-8-sig') as words:
        require(words.readline().rstrip('\n') == '# ' + manifest['name'], '词表名称不匹配')
        for row in records:
            parts = [row['ja'], row['kana'] or '-', 'chinese: ' + row['zh_cn']]
            for kind, keys in row['triggers'].items():
                parts.extend(kind + ': ' + trigger(k) for k in keys)
            require(words.readline().rstrip('\n') == ' | '.join(parts), '词表与预期不符：' + row['id'])
        require(not words.readline(), '词表有额外行')


def compare(before, after, approvals):
    allowed = {}
    for eid, text, old, new in approvals:
        require(re.fullmatch('[a-z]+-[0-9]+', eid) and eid not in allowed and text, '需唯一的精确 ID 和中文名')
        require(old != new and trigger(old) == old and trigger(new) == new, '需不同的规范拼音键')
        allowed[eid] = text, old, new
    require(allowed, '须独立提供本批允许的变更')

    def manifest(root):
        return validate_manifest(read_json(member(root, 'manifest.json'), 64 * 1024))

    original = manifest(before)
    require(original['id'] == 'harukoto-ff14' and original['words'] == 'ff14-words.txt' and
            original == manifest(after), '清单不一致，需同版 FF14 全量包')
    require(read_json(member(before, 'source-checks.json')) ==
            read_json(member(after, 'source-checks.json')), '来源或构建依赖有变')

    expected = audit(before)
    records = expected['entries']
    check_words(before, original, records)
    coverage = read_json(member(before, 'coverage.json'))
    require(coverage['total_records'] == len(records) and
            coverage['pinyin_review'] == dict(Counter(r['pinyin_review'] for r in records)), '原包覆盖统计错误')

    # Derive the sole permitted result from the baseline, never from candidate overrides.
    ids = set()
    for row in records:
        eid = row['id']
        require(eid not in ids, '原包 ID 重复：' + eid)
        ids.add(eid)
        if eid not in allowed:
            continue
        text, old, new = allowed[eid]
        require(row['zh_cn'] == text and row['pinyin_review'] == 'auto' and not row.get('input_aliases') and
                row['triggers']['pinyin'] == [old], '名称、状态或原触发不适用：' + eid)
        row['triggers']['pinyin'] = [new]
        row['pinyin_review'] = 'reviewed'
    require(allowed.keys() <= ids, '白名单含未命中的 ID')
    actual = audit(after)
    require(len(actual['entries']) == len(records), '审计记录有增删')
    for old, current in zip(records, actual['entries']):
        require(old == current, '审计记录越界或未按批准项修改：' + old['id'])
    # Compare the audit header separately; the entries were checked above.
    del expected['entries'], actual['entries']
    require(expected == actual, '审计元数据已变')
    coverage['reading_overrides'] += len(allowed)
    coverage['pinyin_review'] = dict(Counter(r['pinyin_review'] for r in records))
    require(read_json(member(after, 'coverage.json')) == coverage, '覆盖统计、排除项或触发数有变')
    check_words(after, original, records)
    return len(allowed)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--allow', nargs=4, action='append', required=True, metavar=('ID', 'TEXT', 'OLD', 'NEW'))
    args = parser.parse_args()
    try:
        count = compare(args.baseline, args.candidate, args.allow)
    except (ValueError, OSError, KeyError, TypeError, AttributeError) as exc:
        parser.exit(1, f'读音差分拒绝：{exc}\n')
    print(f'仅有 {count} 个指定 ID 按预期改变读音；仍需人工复核、完整包验证及应用测试。')
