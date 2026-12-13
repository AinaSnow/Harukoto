# PERF-05d · 只在新词库中省去一条辅助索引

**先保留生产默认。** 实验版 B2 不建 `lexicon_bare`，其余表、列、约束、索引及加载代码不变。普通宿主的 8 对冷进程首键都变快，但 B2 达到 800 ms 目标的是 **0/8**。基础最快 801.94 ms，FF14 最快 992.18 ms。未改共享生成器、旧快照、配置、安装或发布物。

## 首键与内存

2026-12-13 08:47:32–08:47:52（UTC+8），Windows x64 Release，源 `7601ff0`。A 为重新生成的标准词库，B2 只少一个索引；两者同版本字符串，各自用真实文件哈希和代号。先基础、后 FF14 0.5.0，各 **A / B2 / B2 / A × 2**，每臂 4 发。分组内取第 2−1、第 3−4 发，两轮共四对；不混用历史结果。

| 配置 | 初始化＋首键中位 A → B2（ms） | 中位变化 | B2 最小–最大（ms） | 宿主工作集峰值中位 A → B2（MiB） | 宿主终点私有内存中位 A → B2（MiB） |
| --- | ---: | ---: | ---: | ---: | ---: |
| 基础 | 1082.37 → 804.97 | −25.63% | 801.94–805.37 | 193.42 → 193.45 | 130.23 → 130.30 |
| FF14 | 1270.70 → 1018.76 | −19.83% | 992.18–1020.62 | 209.50 → 209.45 | 206.48 → 206.47 |

- 逐对少等 249.38–281.69 ms。基础 B2 客户端初始化、首键各自中位 0.42、804.55 ms；FF14 为 0.42、1018.34 ms。总数直接取每发总时长的中位，不能用不同列的中位相加。B2 宿主工作集峰值最大 193.48 / 209.51 MiB，含后续四键；不是私有内存峰值或整机内存。
- 同一套新编二进制，普通权限，Explorer 逐发启动测试所有者及常规并行宿主；无个人表、无学习文件，不清系统文件缓存。按 `Windows/tests/EngineCn02Benchmark.cpp:416–462`，`init_ms` 从构造瘦客户端前到挂接常驻工厂后；`first_key_ms` 从 `mpn_key(n)` 前开始，含等待异步答复及 `formatVisiblePage`，不含屏幕呈现。`total_to_first_ms` 是同一发两段之和，不包括其间的内存采样与此前驱动进程创建；续键 `ihao` 参与可见页组合摘要、后续延迟及内存采样。16 发均为薄客户端、回退 0，组内摘要一致。普通路径不单报连接就绪、完整校验耗时和学习落后次数，这些项**未测**，不把总差归因于某一段。
- [逐发数据](benchmarks/engine-perf05-b2.json)含组内配对差、输入与二进制哈希。样本较小，未覆盖冷磁盘、真实应用、大个人表、全部旧包、外部 Helper 和其他平台，不能据此更新生产基线或宣布兼容。

## 为什么不同时省掉两条索引

SQLite 的 `reading` 是去调拼音；`phonetic` 是注音键码；`bare` 则是去掉空格和 6/3/4/7 调键的注音键码。现有 Windows 热查按 `reading` 查，不等于其他查询也不需要索引。

| 产物 | SQLite 字节数 | `check-lexicon.py:21` 的两次查询（扫描步数；VM 步数） |
| --- | ---: | --- |
| A，原三条二级索引 | 90,390,528 | 0 / 0；618 / 146 |
| B，省去 `phonetic` 及 `bare` 两条索引 | 51,728,384 | 410,624 / 410,624；1,231,891 / 1,231,891 |
| B2，仅省 `bare` 索引 | 69,541,888 | 0 / 0；618 / 146 |

这是用系统 WinSQLite 3.53.4 重放 CLI 的两个真实谓词所得的语句计数，**不是毫秒**。Python SQLite 3.50.4 也核了查询计划和脚本结果。B 使 `hans=? AND phonetic=?` 从覆盖索引定位变为全索引扫描；结果虽一样，但因此否决，**没给 B 计时**。B2 保住该查询计划。

系统 `dbstat` 与只读 B 树逐页核对：A 的 `lexicon_phonetic` 为 4,349 页，`lexicon_bare` 为 5,090 页（每页 4096 字节，后者占 19.88 MiB），空闲页为零。当前源码中两索引名只在建索引处出现，未发现运行时具名按 `bare` 筛选的 SQL，但不能排除动态 SQL 或旧客户。实验额外的 `WHERE bare=?` 阳性对照在 B2 会全表扫描，不能把这条人工查询说成项目实际调用。

## 等价与拒绝路径

[两套对照证据](benchmarks/engine-perf05-index-fixtures.json)分别记录 A/B 与 A/B2，二者共用已验证 A：

1. 另建隔离生成器副本，只在建库前省对应非唯一索引的 DDL。无原库 DROP、就地迁移或跳检。除上述索引外，结构 SQL 一致；`lexicon` 410,625 行、`words` 331 行按主键逐字段比类型和值，12 个非数据库构建产物（含其余三份运行数据）逐字节一致。
2. 用系统 SQLite 逐条复用 `Windows/WordEvidence.h` 的简繁原始 SQL。繁体按主键后排序，简体按 `lexicon_reading_hans_weight`；每种各 291,752 个读音、410,625 个（词、权重、声调）按返回顺序零差异，含繁体 14,002 组、简体 14,791 组同权。真实库每组最多 455 种词；另造同权 4,110 行、2,055 个唯一词的合成组，两边完整 SQL 顺序一致。仅验证截断前的输入，不宣称实测引擎 2048 截断，也不担保未来 SQLite 的同权顺序。
3. 原生 `--snapshot`、`--production`、简繁 CandidateProbe 的 `nihao / zhidaole / chi / riben` 文字序列及原 CLI 通过。独立副本错代、错 SHA、等尺寸位翻转、三种侧车均拒绝。另按 `Windows/tests/test_base_dictionary_native.py` 加故意错序的 NOCASE 测试索引并重算哈希；快检通过，原生完整校验仍拒绝。并行加载该失败副本后，旧合成会话仍可用，重试接受下一合成代。A/B2 又用本轮新编工具复核。未运行调优集或独立集，不能据此宣称全候选等价。

## alpha.37 旧源码的只读兼容检查

仅在本机从 `d616a49` 原样重编 `harukoto_base_dictionary_check`、`harukoto_base_dictionary_test` 和 `harukoto_candidate_probe`。读取的 A、B2 就是本轮计时快照，前后核对代号、四文件哈希、主题指针及启用表。没有安装、注册、启动真实输入服务或读取个人设置。

- 旧版 `--snapshot` 和 `--production` 都接受两份正确快照。另对两份一次性副本分别制造 SHA 不符和错序 NOCASE 索引。前者以文件哈希不符拒绝；后者重算哈希、容器检查和快检通过，完整校验能指出测试索引，旧版原生加载器仍拒绝。只在副本上按标准排序规则重建该测试索引并刷新清单后，旧版又接受。
- 在**同一旧版**内用 `--scores` 对比两份库，14 个公开输入 × 简繁 × 基础/启用 FF14 共 56 组。两臂各 5,554 条输出候选，对文本、类型、消耗长度及可用的分值和错拼标记按顺序比对，变化 0 组。启用主题后读取 176,400 行，两种文字模式下 4 条主题触发都找到目标，关闭后均未出现。
- [旧版检查数据](benchmarks/engine-perf05-legacy37-checks.json)含公开输入和序列摘要。这不比较新旧版本之间的排序，不等于验证已发布的旧二进制、全部辅助程序、所有旧版本或其他平台，不能据此替换共享 v1。

## 复测方法

在干净 `7601ff0` 的独立临时工作区，用 VS 18 2026 的 CMake，`-S Windows -B build -G "Visual Studio 18 2026" -A x64`，再 `--build build --config Release --target harukoto_engine_cn02_benchmark harukoto_base_dictionary_check harukoto_base_dictionary_test harukoto_candidate_probe --parallel 2`。不改 C++，不在安装目录测试。

- 从同一提交准备三份独立公开词库源（`Windows/compile-lexicon.py`、其依赖脚本、`Resources/Lexicon`、`DataSources/{McBopomofo,MimoNormalization,PinyinPro,UniDic}`）。A 不改；B 只在其副本省去 `scripts/compile-native-lexicon.py:834–835` 两行，B2 仅省去 835 行。固定 `PYTHONHASHSEED=0`，分别运行 `python -s -B -X utf8 Windows/compile-lexicon.py <全新输出目录>`。禁止对任何已生成库删索引。先核对上述前置条件和归档哈希。
- 用 `scripts/base_dictionary.py` 的 `create(source, destination, '0.0.0-perf05b2')` 为 A、B2 各建一个新快照，清单除数据库尺寸及哈希外必须一致。用 `scripts/japanese_packages.py` 的 `change(testRoot, 'import', manifest)` 与 `change(testRoot, 'enable', 'harukoto-ff14')` 在全新隔离主题目录加载 `Resources/DictionaryPackages/ff14/full/manifest.json`。复核实际启用表哈希；随机主题代号不要求跨复测相同。
- 在空闲的普通权限交互式 PowerShell，每发执行 `harukoto_engine_cn02_benchmark.exe --perf03-control <同目录的harukoto_engine_owner_test.exe> <本发快照目录> <隔离主题目录或-> - - 1`。用完整路径，不重定向 TEMP；仅由原夹具创建并清理测试键和临时目录。不用串行 `--perf03`，也不退回 direct。任一输入漂移、回退、错误、候选摘要不一致或缺少内存样本即停，不挑样。
- 旧版兼容复测单用干净 `d616a49` 和上面三个目标。先跑 `harukoto_base_dictionary_check --snapshot <本发快照>` 与 `harukoto_base_dictionary_test --production <本发快照>`，然后用 `harukoto_candidate_probe <本发快照> hans|hant --scores [隔离主题目录]` 从标准输入逐行喂入旧版检查数据的 `public_inputs`，只比较 `candidates` 数组，不比较时长和内存。错误样本只在隔离副本构造，不碰原始或已安装词库。
