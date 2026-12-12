# PERF-07a · 消除候选栏宽度的重复变化

2026-12-13，Windows x64，源提交 `a3ef546` 与本批修改对照。**在同一棵离屏 WPF 视觉树上，96 次不改变几何尺寸的高亮更新，候选栏的额外宽度变化由 192 次降到 0 次。** 长短行切换需要的 16 次变化全部保留。

| 同一测试夹具 | 修改前 | 修改后 |
| --- | ---: | ---: |
| 96 次固定短行、交替高亮时的 `WrapPanel.Width` 变化次数 | 192 | 0 |
| 8 组短行 → 长行 → 短行的宽度变化次数 | 16 | 16 |

[CandidateLayout.Apply](../Windows/CandidateLayout.cs) 原先既设置最大宽度 `MaxWidth`，又让候选栏的 `Width` 暂时等于上限。[CandidateView.Render](../Windows/CandidateView.cs) 随后按内容重新确定行宽。即使同一短行只改选中项，宽度也会先扩大再缩回。现在前者只提供上限，后者仍负责最终行宽。正式候选窗和设置预览共用此路径，未改变选词或窗口定位。消息调度另见 [PERF-07b](PERF_07B.md)。

## 复现

在 Windows 仓库根用 PowerShell 7 运行：

```powershell
pwsh -NoProfile -File Windows/tests/Perf07LayoutTests.ps1 -Only Layout
```

[脚本](../Windows/tests/Perf07LayoutTests.ps1) 在独立临时目录用 .NET Framework 编译[夹具](../Windows/tests/Perf07LayoutTests.cs)和生产依赖，嵌入原始 `CandidateWindow.xaml`，退出时清理。对应 CTest 为 `perf07_layout`。要复查负控，在另一个 `a3ef546` 检出中只加入这两个测试文件再运行。旧代码会先打印计数，再因中间宽度变化而返回失败。

- 同一窗口对象不调用 `Show`，固定胶囊浅色配置，不读取用户的候选窗设置。模拟负坐标工作区按 96／120／144／192 DPI 转换到逻辑坐标，各跑最大宽度 480 和 1000 两组。
- 每组先排一行两个短词，随后交替高亮 12 次，再换成七个长词，最后恢复两个短词。复用生产消息解析、布局、适配及位置计算；检查窗口不越界、候选索引和内容、高亮、控件非空、恢复尺寸，以及依赖属性变化次数。不设机器相关的耗时门槛。
- 测到的是 **WPF 属性变化，不是实际布局次数、闪烁帧数或节省的毫秒数**。WPF 可能已将多次失效合并。此项不经过 WM_COPYDATA 或真实键盘，不证明突发消息不乱序。实屏呈现、混合 DPI 跨屏定位和应用自绘仍按[实机清单](WINDOWS_VALIDATION.md)复核。参见 [PERF-02b 计时边界](PERF_02B.md)。
