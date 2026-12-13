# FF14-03 第一批读音复核卡：先看「水晶都」「长须豹」

**首批三名、四个 ID 的读音和保留旧键已获维护者确认。** 2026-12-13 12:37（UTC+8）记录。原始比对基线 4b5dcb5，FF14 全量包 0.5.0。只读比对词库源及交付文本，未改词库、未打包、未试装、未录入 reviewed。建议来自语义与词典，不等于国服官方给出的汉语拼音或游戏录音。每项可分别确认、保留或暂缓。

## 哪些已确定，哪些仍要拍板

**确定的是词库事实**：旧键、词条 ID、同名范围、同 ID 日英名称和下方完整键比对。词典给的是通用字义；国服坐骑页支持命名缘由，国际服页面只支持地点、任务或物品身份。**没有一个链接直接为这九个国服专名注出拼音**。下列首批已获人工确认，第二批未确认。

- **先核 3 名／4 ID**：水晶都（两个地名）、长须豹（坐骑）、唱诗班长袍（物品）。分别有城市、命名说明、固定服装词语义支持。第一轮确认仅适用于这 4 个精确 ID，其他词条留原值。
- **第二批 6 名／6 ID 待判断**：其余项由同 ID 多语言文本及中文分词推断。地名经确认不代表装备也获准，衣物与鱼名不从同类直接批量继承。尤其 Dated Canvas Gown 没有直接标出形容词读音。

## 首批维护者确认

维护者确认下列新读音，并同意按 ID 保留旧键。本轮只记录决定，没有新跑测试，也未更改正式词库或机器可读的 reviewed 状态。国服资料和辞典能支持语义与通用读法，未找到给这三个国服专名直接注音的官方来源。

| 编号 | 精确范围及新旧键 | 为什么 | 当前结论 |
| --- | --- | --- | --- |
| 1 | 水晶都，placename-516（クリスタリウム市街）和 placename-2951（クリスタリウム）：都读 dū，新增 `shuijingdu`，保留 `shuijingdou` | [官方主线](https://na.finalfantasyxiv.com/lodestone/playguide/db/quest/7f4d35e058a/)指向城市；[辞典「都」](https://dict.revised.moe.edu.tw/dictView.jsp?ID=2280&q=1&word=1)的城市义读 dū。只审这两个地点，不覆盖含“水晶都”的装备、任务或其他 ID。 | 两个 ID 均确认，保留旧键 |
| 2 | 长须豹，mount-8：长读 cháng，新增 `changxubao`，保留 `zhangxubao` | [国服坐骑资料](https://ff.web.sdo.com/date/na/system/game_system.html)明确因须长而得名。直接替换会失去旧键的原中日候选。 | 已确认，保留旧键 |
| 3 | 唱诗班长袍，item-24146：唱诗班／长袍，新增 `changshibanchangpao`，保留 `changshibanzhangpao` | [官方物品](https://na.finalfantasyxiv.com/lodestone/playguide/db/item/a3286982746/)是 Choir Robe；[辞典「长袍」](https://dict.revised.moe.edu.tw/dictView.jsp?ID=123535&la=0&powerMode=0)读 cháng páo。“班长”不是这里的分词。 | 已确认，保留旧键 |

只确认上表，不批准其余六名或同名词批量改动。已有双键试打支持兼容方案，但现行正式生成和只读差分门槛还是整键替换；下一轮要先实现并验证精确 ID 的双键规则，不能把替换白名单当成双键验收。

## 为什么先审这批

- 正式包有 **218 条记录／217 个中文名**含「水晶都」，现有触发都含 shuijingdou。仅前缀为「水晶都」或「改良型水晶都」的是 213 条，另有任务名等 5 条。它们包含 6 条已做过其他字的 evidence 修订，不能重新对整串生成拼音。本批仅核地名两个 ID 与一个装备 ID。另有 50 条含「长须豹」的记录均含 zhangxubao，本批只核坐骑。
- 旧清单按多音字左右各一字聚合，如“晶都治”“晶都咏”分列；这不是按实体计数，也不能把同上下文全局替换。下表 **9 个中文名、10 个 ID**，均以完整中文名与 ID 为界，状态均为 auto，现有修订表里均无条目。地名同名两条保留各自的日文表记。
- 只核下表的「都／长」。dū 对应城市而非副词，cháng 表长短而非首领或生长，见[教育部《重編國語辭典修訂本》都](https://dict.revised.moe.edu.tw/dictView.jsp?ID=2280&q=1&word=1)、[長](https://dict.revised.moe.edu.tw/dictView.jsp?ID=8446&ver=4)。触发键沿用无声调小写。下表英文／日文为随包同 ID 的消歧线索，不替代中文复核。

| 中文名与精确 ID | 当前拼音键 → 建议试打键 | 复核依据与最小检查 |
| --- | --- | --- |
| 水晶都 · placename-516、placename-2951 | shuijingdou → shuijingdu | 同一城市的市街／地名，分别应保留「クリスタリウム市街」「クリスタリウム」。同库 quest-68993 名称有“安宁之城水晶都”，参看[官方主线 City of the First](https://na.finalfantasyxiv.com/lodestone/playguide/db/quest/7f4d35e058a/)。新键核两个表记，不按中文同名删其一。 |
| 长须豹 · mount-8 | zhangxubao → changxubao | [国服坐骑说明](https://ff.web.sdo.com/date/na/system/game_system.html)将名字解释为嘴边有长如鞭的须。应匹配クァール；不要连带修改同类魔物和物品。 |
| 唱诗班长袍 · item-24146 | changshibanzhangpao → changshibanchangpao | “唱诗班／长袍”，非“班长／袍”；[官方物品 Choir Robe](https://na.finalfantasyxiv.com/lodestone/playguide/db/item/a3286982746/)与[辞典長袍](https://dict.revised.moe.edu.tw/dictView.jsp?ID=123535&la=0&powerMode=0)互证。只改末段，保留开头 chang。 |
| 校园长裙 · item-36842 | xiaoyuanzhangqun → xiaoyuanchangqun | Varsity Skirt，拆为“校园／长裙”，不按“园长”；核同 ID 的服饰名称。 |
| 七狱长靴 · item-22040 | qiyuzhangxue → qiyuchangxue | Seventh Hell Thighboots，拆为“七狱／长靴”，不按“狱长”。只核无后缀版；+1、+2、常风与旧化版另列。 |
| 水晶都治愈长袍 · item-29228 | shuijingdouzhiyuchangpao → shuijingduzhiyuchangpao | Crystarium Robe of Healing，以城市名修饰装备；只换 dou，已有 changpao 不动，改良型不在范围。 |
| 长须鱼 · item-43838 | zhangxuyu → changxuyu | 长须表外形，同 ID 的「長髭魚」和 Longwhisker Lungfish 相符。核鱼类而非“生长胡须”动作。 |
| 长耳太阳鱼 · item-36418 | zhangertaiyangyu → changertaiyangyu | Longear Sunfish，拆“长耳／太阳鱼”。负控 item-41507 宗长耳环仍读 zongzhangerhuan，不能替换连续两字“长耳”。 |
| 过期帆布长外衣 · item-776 | guoqifanbuzhangwaiyi → guoqifanbuchangwaiyi | Dated Canvas Gown，按衣长解释，核无染色后缀版。系列中另 4 个含该词的不同 ID 不随本行处理。 |

## 已做的只读校验

- 用 Resources/DictionaryPackages/ff14/full/reviewed-source.json 的 entries 按精确中文名和 ID 匹配，取 triggers.pinyin、pinyin_review 和中日英名称；再核同目录 ff14-words.txt 的实际文本行与 DataSources/FF14/reading-audit.tsv 的多音字位置。10/10 记录及旧键一致。文件名 reviewed-source 不表示已经逐项人工复核。
- 9 个建议新键彼此不同；对照现有包所有英文／拼音触发和本地生成的 native-pinyin.tsv 第一列，**相同完整键匹配均为 0**。这不证明候选无冲突。下节补测完整键排序；旧键双触发见下节；简拼、模糊输入和实机上屏仍未测。
- 审查的源文件实际字节 SHA-256：reviewed-source.json 为 e4ea26c8aa0bad57d1dcc30644db74db91a96d8028b8bad3626f6646ad6251fc；ff14-words.txt 为 dcfc1a8e3bf179c9db2950d7ed948e8973ffcf429876baad37a8db3d9de76ddc；native-pinyin.tsv 为 2ddbee63379ecb88c511693a17af46eee848f627901458990551f960eb5d9d09。

## 批准前的隔离试打（2026-12-13）

**只预览键位影响，不判读音。** 基于 7c87f17 的 Windows x64 Release 测试探针，沿用上方三份文件。用[试打脚本](../scripts/preview-ff14-readings.py)对比关闭主题、正式 0.5.0、直接替换、保留旧键并添加新键（双键）四组。读入原包并核对审计记录及导出词表；只在内存里按精确 ID 定位到唯一的拼音记录，改键后将运行时快照写在临时目录，退出清理。不写修订表，不产生 reviewed 记录或可分发的新包。

在仓库根运行（已构建 Release 探针及基础词库）：

```powershell
python -B -X utf8 scripts/preview-ff14-readings.py --probe .build/windows/msvc/Release/harukoto_cn10_probe.exe --lexicon .build/windows/ime
```

默认只试首批 4 个 ID。命令末尾加 `--trial placename-516` 可只试一个；多个 ID 分别指定 `--trial`，仅允许上表 10 个精确 ID，不能重复。CTest 的 `ff14_reading_preview` 跑默认组。正式批准后若原包不再是这批自动读音，需要先核对并更新固定样本，不能把旧草案当成发布门槛。

下表为默认组的**中／日**名次。简体、纠错开、模糊音关，无个人词和选词记忆；对完整键调用 `WindowsDictionary::query`，仅统计消耗整键的中文和日文直出，并在独立测试会话中逐一 `Select` 核对返回文字与剩余键。0 表示首批引擎结果（最多 128 项）中没有命中该目标，不代表不能分段打出。

| ID 与试打键 | 新键：原包 → 替换 → 双键 | 旧键：原包 → 替换 → 双键 |
| --- | --- | --- |
| placename-516 · shuijingdu | 0/0 → 1/6 → 1/6 | 1/5 → 1/0 → 1/5 |
| placename-2951 · shuijingdu | 0/0 → 1/4 → 1/4 | 1/3 → 1/0 → 1/3 |
| mount-8 · changxubao | 0/0 → 1/4 → 1/4 | 1/4 → 0/0 → 1/4 |
| item-24146 · changshibanchangpao | 1/0 → 1/3 → 1/3 | 1/4 → 0/0 → 1/4 |

- **兼容性取舍**：只替换会让旧键 zhangxubao 和 changshibanzhangpao 失去原有中日目标；shuijingdou 仍能选到中文「水晶都」，但两种日文直出都丢失。双键可保留这些入口，代价是长期多维护一组有歧义的旧拼音。若确认新读音且希望旧用户继续能打，优先考虑按 ID 保留旧键；这不是已作出的词库决策。
- **双键对照**：不复用被改写的原包。两份临时快照分别替换精确的触发行、在原包后追加等权新行，其他字段不动。对每个目标，新键应与替换方案一致，旧键及其他输入应与原包一致，比较中日名次和首批完整响应摘要（含候选 ID、顺序和标志，不含词库身份）。前缀「使用」下的中文锁定响应要求四组一致。默认验 24 组目标（10 个 ID × 新旧键，加 4 个负控），另核 15 组去尾字母、末尾加 a 或原英文触发的去重对照，均通过。
- **同名与扩面**：分别仅试 placename-516、仅试 placename-2951（每次 24+5 组）。新键均只引入所选 ID 对应的日文表记。只替换 2951 时，未改 516 在旧键的日文名次从 5 变为 3；双键则保留原来第 5。另试全部 10 个 ID（24+45 组），双键保留所有旧键原响应，9 个新完整键中文均第 1，10 个日文表记第 3～6；所有对照通过。只针对这些输入和配置，不代表所有词无副作用。
- 这些是测试会话的引擎结果，不是候选窗实际显示、游戏上屏或发版验收。临时试改没有运行构建时的常用词过滤，获准后仍须按下方步骤重建与比对。

## 实现与验收待办

本批已确定保留旧键；以下旧替换流程只作对照，不能直接用于交付。正式实现需另设双键规则与差分门槛，确保旧键及其他 ID 未变、新键只加给这 4 个 ID，且不影响日英条目。

1. 只把获准的完整 (id, text) 与拼音写入 reading-overrides.tsv，并写明依据。自动清单由 scripts/audit-ff14-readings.py 生成，勿手改；该脚本的待审计数按自动结果重新计算，不能仅用清单行数减少判断人工确认是否生效。build-ff14-full.py 优先取精确 ID，再取同名 *；不建议对这些实体用 *。
2. 另建隔离输出目录重建并复核冲突表，尤其 mount 受常用词过滤。按 ID 比较新旧包，确保只改批准项的键与审查来源，中日英名称、假名、其余 ID 和人工简称不动。当前修订语义为替换，不自动保留旧拼音。双键若获准，须另核真实生成器的别名、触发计数、常用词过滤和差分规则；下文只读工具只校验单键替换，不应直接放宽以接受双键。
3. 用新／旧完整键和主题开／关分别查候选，不要求旧拼音下系统基础候选为空。地名核两种日文表记，检查“宗长耳环”“帝国千夫长”“兄长桥”均保留 zhang，七天长靴保留 chang；旧包普通中文与主题评测同时复跑，独立集只看汇总。正式键盘和游戏内上屏仍需另测。

### 正式候选包的隔离自动验收要点（本次未运行）

- 在独立副本上用已固定的来源和 pypinyin 0.55.0，先存原版结果；按实际获准 ID 建允许变更的列表。新输出必须是不存在的空目标名。脚本读取该副本的修订表。
- 首轮运行 python scripts/build-ff14-full.py .build/ff14-full-sources Resources/DictionaryPackages/ff14/catalog.json .build/ff14-candidate-1。再用 python scripts/audit-ff14-readings.py .build/ff14-full-sources .build/windows/ime/native-pinyin.tsv --write-overrides --bundle .build/ff14-candidate-1 检查常用词冲突、人工行保留；该步骤会重写审计表与文档，**不要在主树上试**。改用新输出名再构建，并做前后差分。
- 对两版 entries 按 id 关联，断言集合相同，未批准 ID 整条相同；批准 ID 仅允许 pinyin_review 与 triggers.pinyin 变动，新值等于表中已批准读音，不允许有意外 dropped_triggers，给两个水晶都 ID 各做一次断言。ff14-words.txt 对应行和完整包的直接触发逐条核对。若只批准首批 4 ID，应只见 4 条记录改变、3 个新拼音键、0 条增删。其他触发顺序和拼写不应变。
- 现有 ff14_full_production、cn10_context 读取源码相对路径 Resources/DictionaryPackages/ff14/full，不能只给旁路目录就称已测新版。须在**隔离副本内**把候选包置于该相对路径，核对候选文本哈希，再运行 ctest --test-dir .build/windows/msvc -C Release --no-tests=error -R "^(ff14_full_production|cn10_context|chinese_evaluation_probe)$"；此步骤不替代全量回归。对照评测可显式给 scripts/evaluate-chinese.py 的 --ff14 指定候选包 manifest.json，分 tuned、holdout 运行，逐条差分只由程序做，独立集不输出明细。

### 只读比对工具（不批准读音）

有了独立保存的基线包、候选包及维护者逐项确认的清单后，可运行 [check-ff14-reading-diff.py](../scripts/check-ff14-reading-diff.py)。每项单独提供 `--allow 精确ID 完整中文名 旧拼音键 新拼音键`，不要从候选包反推允许清单。以下为合成示例，不是对真实词条的批准：

```powershell
python -B -X utf8 scripts/check-ff14-reading-diff.py .build/before .build/after --allow item-1 石长 shizhang shichang
```

- 仅适用于同一清单、同版同源、每条只有一个自动拼音且没有别名的整键替换。一个读音涉及多个 ID 时，重复传入 `--allow`；不接受通配符。工具不改包、修订表或审查状态。
- 检查每条审计记录与导出词表行，要求仅批准 ID 的拼音键及其来源（auto → reviewed）改变；另核对修订数量和来源计数。其余同名词、触发顺序、其他字段与排除项不得变。失败会返回非零退出码。
- 用 `python -B -X utf8 Windows/tests/test_japanese_ff14_full.py ReadingDiffTests` 只运行合成回归。差分通过不证明读音已获批准，也不替代包格式、实际排名、实机或全量测试。
