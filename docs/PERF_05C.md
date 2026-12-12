# PERF-05c · 冷进程首键的并行路径

后续隔离对照见[临时映射实验](PERF_05C_MAPPED.md)，尚未改变生产默认值。

**本轮只定位耗时，不改生产代码。** 四次探针里，拼音准备的完成标记都比 SQLite 全库校验结束早 548.59～558.42 ms。拼音确实花了约 391～402 ms，但没有形成可见的等待尾部，不能把这段直接当作预编译索引能省下的时间。下一步先做**保留同一完整校验**的读页方式对照。800 ms 目标仍未达到。

## 样本与边界

2026-12-13 03:34:45～03:35:02（UTC+8），Windows x64 Release，隔离源 `a3ef546` 加测试探针。基础和 FF14 0.5.0 各一轮 A/B/B/A，均用常驻模式，每次从 Explorer 新起测试所有者和宿主，不清操作系统文件缓存。无个人词库或学习表。首键为 `n`，计初始化加首键至首屏候选组装，不含屏幕呈现；续键 `ihao` 只参加候选指纹、后续延迟及内存采样。

- A：`--perf03-control`，普通并行宿主，只看总耗时。
- B：隔离副本的 `--perf03`，启用与普通宿主相同的并行准备，增加四个时点。仓库原 PERF-03 探针刻意串行，不能混用。A、B **均未调整 SQLite**。
- 四个基础文件、两个主题文件 SHA-256 与[阶段三](PERF_01_REFRESH.md)相同。各配置内四次可见候选页组合指纹一致，8 次均为薄客户端，回退和学习落后均为 0。指纹不是全词库或异常路径等价证明。

| 配置 | A 两次（ms） | A 中位（ms） | B 两次（ms） | B 中位（ms） |
| --- | ---: | ---: | ---: | ---: |
| 基础 | 1079.87、1051.84 | 1065.86 | 1041.69、1053.66 | 1047.67 |
| FF14 | 1260.26、1294.17 | 1277.22 | 1241.22、1272.05 | 1256.64 |

每种配置普通宿主**仅两次**，探针也仅两次。差值不代表性能改善或测量开销，不替代阶段三每组五次的正式基线，也不推断冷磁盘、真实输入或长时表现。

## 两支分别计时

所有数字单位 ms；每行来自同一发 B，不相加不同样本的中位数。前两列从清单、文件锁及尺寸检查完成的 `guarded` 算起。主分支含发起工作线程、数据库头及 SHA、日文词和活用、打开只读库及完整校验；拼音分支含调度、读文件及 SHA、解析、建索引和统计。

| B 样本 | 主分支至校验结束 | 拼音至建表结束 | 其中与完整校验重叠 | 完整校验本身 | 拼音提前 | 汇合及侧车复核 | 基础完成至摘要 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 基础 1 | 940.70 | 392.11 | 326.42 | 875.01 | 548.59 | 0.1049 | 0.16 |
| 基础 2 | 940.15 | 390.64 | 325.35 | 874.85 | 549.50 | 0.1130 | 0.16 |
| FF14 1 | 946.42 | 396.71 | 330.70 | 880.41 | 549.71 | 0.1097 | 196.24 |
| FF14 2 | 960.41 | 401.99 | 333.60 | 892.02 | 558.42 | 0.1067 | 203.36 |

- **重叠的是整个主分支，不只是 SQLite。** 从持锁就绪到开始完整校验还有 65.29～68.40 ms，包含数据库文件哈希等。拼音的 `statistics` 在 `mpn_lexicon_create` 成功后、返回前打点，未单测临时对象销毁。校验结束到 `pending.get()` 和侧车复核完成合计约 0.11 ms。这不是线程零成本证明，减少争用仍可能间接影响主分支。
- **校验单段已超过 800 ms。** 如果只有校验时长变化，其余时段和重叠关系完全不动，要使这四次各自不超过 800 ms，给该段的预算为基础 621～633 ms、FF14 420～439 ms（逐次按 `完整校验 + 800 − 首键总时长` 计算）。这是条件估算，不是可节省量或映射收益预测。主题打开后，基础完成至摘要另有约 196～203 ms，包含主题载入、归并、读音表和摘要。

## 复算与复现

[逐次记录、输入和二进制哈希、隔离补丁与驱动](benchmarks/engine-perf05c-parallel.json)保留全部 8 发。候选指纹为十进制字符串，避免 64 位整数精度丢失。时间戳索引见 `audit.stage_order_for_client_stages_ms`，并行两支各自单调，不按数组顺序求差。以下代码离线复算，不启动引擎：

```python
import json, pathlib
d = json.loads(pathlib.Path("docs/benchmarks/engine-perf05c-parallel.json").read_text("utf-8"))
for name, g in d["groups"].items():
    for row in g["samples"]:
        if row["path"] != "probe":
            continue
        c = row["raw"]["client"]
        t = dict(zip(d["audit"]["stage_order_for_client_stages_ms"], c["stages_ms"], strict=True))
        assert t["worker"] < t["sqlite_open"] < t["statistics"] < t["integrity"] <= t["joined"]
        p, m = (t[k] - t["guarded"] for k in ("statistics", "integrity"))
        join = t["joined"] - max(t["statistics"], t["integrity"])
        wall = c["init_ms"] + t["guarded"] + max(p, m) + join + c["first_key_ms"] - t["joined"]
        assert abs(wall - row["wall"]) < 0.001
        print(name, round(p, 4), round(t["integrity"] - t["sqlite_open"], 4),
              round(m - p, 4), round(max(0, p - m), 4), round(join, 4))
```

重建时在临时目录中使用 `metadata.source` 的独立检出 `src`。审阅 `reproduction` 的两个文本后，按 UTF-8、LF 写至临时目录并核对 `metadata.overlay`（补丁）和 `metadata.script`（驱动）的 SHA-256。用 `git -C src apply ../parallel-only.patch`，按 `cmake -S src/Windows -B build -G "Visual Studio 18 2026" -A x64` 配置，`cmake --build build --config Release --target harukoto_engine_cn02_benchmark harukoto_perf03_host --parallel 2` 构建。驱动默认从该临时目录的同级 `phase3-verify/src/.build/windows/ime` 读取四个固定基础文件，主题来自独立检出；输入哈希不符即拒绝。使用可启动 Explorer 的交互式 PowerShell，空闲时单独执行 `python -X utf8 measure.py --run --output new-profile.json`，不要覆盖已有文件。只在测试检出操作，不能把补丁套到串行基准上再与历史记录混比。

## 下一步的最小证据

1. 同一隔离探针、相同文件和锁、同一连接的原始 `PRAGMA integrity_check`（单行 `ok` 后必须结束）。A 保持默认，B 只在校验期间试设连接级 `mmap_size`，记录原值、回读、恢复值，确认无残留映射和侧车。若未支持、读回 0、未恢复或加载错误，必须单列失败，不归为成功样本。不得改用快速检查、跳过索引校验或先发布后检查。
2. 基础与 FF14 各至少两轮 A/B/B/A；记录校验段、总时长、内存终点和工作集高水位、指纹与回退。损坏索引、错误哈希、WAL／journal、失败换代保留旧视图等必须仍拒绝或恢复正确。无稳定收益或安全、内存不合格，直接保留原路径。候选方案需另做无探针普通宿主复测。
3. 独立微型只读库仅验证本机系统 SQLite 3.53.4 的参数可从 0 设为 96 MiB 后恢复，哈希未变。**未证明实际映射、整库提速或其他系统支持。** 本轮未动生产默认值。拼音预编译可另为 CPU／内存验证，不应先按 391～402 ms 抵扣启动预算。
