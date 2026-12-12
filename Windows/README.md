# 晴词 · Harukoto 0.4.4-alpha.37 · Windows x64

开发产物清理：使用 PowerShell 7 运行 `Windows/clean-build.ps1` 预览，添加 `-Apply` 执行。只清理脚本固定匹配的旧产物，保留最新两个 0.4.4-alpha 版本、最新 FF14 包、当前 MSVC／ime／tools 与源数据；未知文件保留。请在构建／打包结束后运行。

开发中的[独立查询宿主](../docs/ENGINE_HOST.md)已连接认证管道、真实词库与有界执行器，并加入[受控启动与退出监督](../docs/ENGINE_PROCESS.md)、[可选动态端点和私有只读状态](../docs/ENGINE_CONTROL.md)，相关回归通过。[测量报告](../docs/ENGINE_IPC_PERFORMANCE.md)保留三模式、线程、长短负载与按页扩展前后结果；最新四客户端 FF14 4 线程请求中位／最大约 1.23／7.60 ms。按页扩展保留完整候选列表与编号，延后当前页之外的计算，深页性能仍待测。尚未接跨应用服务发现、TSF 或热换代，不随当前安装包启动；接口、复现入口与接手顺序见文档。

新开发接口支持[独立所有者进程](../docs/ENGINE_OWNER.md)监督共享宿主，可信交接宿主对象，三个独立客户端验证退出／重新接入和实际选词。[可选单实例竞争](../docs/ENGINE_INSTANCE.md)按登录身份和部署标识拒绝重复启动，占位持续到旧宿主实际退出。[受控接入](../docs/ENGINE_REGISTRATION.md)允许客户端自行申请端点，覆盖并发、容量满和坏请求隔离；可绑定可信客户端进程对象监测退出或主动撤销，回收对应控制端口并丢弃旧回复，已有查询连接可继续使用。默认模式只消费预分配槽，正式常驻、可信发现和应用自助注册尚未实现，原测量也不包含新增所有者的成本。

2026-11-11 增加[运行中创建与补充接入槽](../docs/ENGINE_ADMISSION.md)：可信启动方显式开启后，退出／撤销释放的位置可装入新能力，最多同时 8 个，不受累计接入数限制；旧编号、对象和迟到回复隔离。微型／全量词库回归覆盖 24 轮补充、句柄数不增长、容量满和动态接入失败，实际客户端自行查询及选词保持。安装版仍为 alpha.22，正式常驻、可信发现和 TSF 继续按开发计划推进。

2026-11-11 增加[实验引擎只读诊断](../docs/ENGINE_DIAGNOSTICS.md)：启动方显式开启后，可用 `harukoto_engine_diagnose.exe --process <根进程PID> --json` 查看状态、接入计数及最后一次已领取 Inspect 的容量。文本输出为简体中文，记录包含发布／轮询年龄；工具不记录输入或候选，不消费控制回复，不作为可信发现。它与安装版 Diagnose.cmd 分开，尚未进入安装包。

2026-11-11 增加[可选部署身份校验](../docs/ENGINE_DEPLOYMENT.md)：可信启动方提供宿主／所有者的预期 SHA-256，固定实际文件及父目录，在恢复进程主线程前核对映像；外层 Ready 前再次检查私有交接的宿主。诊断显示是否要求校验和是否已通过，身份不符拒绝交出能力。普通应用可信发现／实例交接和正式常驻仍待实现。

alpha.25 改进中文候选排序：组句时参考公开句子语料的相邻词搭配和词频（只存统计，不含句子），修正登录、公式、售后、预约等同音词的先后，没有简体来源的繁体字形词（如复甦、煞车）在简体模式下排到常用写法之后，并补充约 90 条游戏组队、网络和口语用语。词库格式随之变化，须整体更新。真实应用中的效果尚待实机确认，见[中文评测](../docs/CHINESE_EVALUATION.md)。

alpha.24 增加[选词记忆](../docs/SELECTION_MEMORY.md)：选过的候选下次排在最前，分段选出的句子下次整句出现；记录只保存在本机当前用户，可用 `manage-selection-memory.ps1` 查看、导出、清除或关闭。真实应用中的效果尚待实机确认。

alpha.23 增加逐段兜底候选：整句候选都不对时，第二页起给出句首的词和首音节的常用字，继续翻页列出该读音的全部单字；选中后剩余拼音继续组句。首页内容和顺序不变，说明与评测见[中文评测](../docs/CHINESE_EVALUATION.md)。真实应用中的翻页尚待实机确认。

日常使用请先看[操作指南](../docs/USER_GUIDE.md)，包含选词、表记／假名二选一、F6 活用、繁简开关和常见问题。

2026-11-11 增加[客户端独立部署校验](../docs/ENGINE_VERIFIED_PEER.md)：接收私有进程与注册能力时，可用自己的可信预期值分别核对所有者和宿主；端点与连接继续保留文件／目录保护。预分配和动态注册自动传播已启用的策略，跨进程客户端单独核验。公开发现、竞争失败交接和正式常驻仍待推进。

alpha.15 改善“我们明天见”“组队时间”“我断线了”等组合句首选，避免 FF14 扩写抢在“辛苦了”“早上好”前面。固定评测、改动依据和未解决问题见[中文评测](../docs/CHINESE_EVALUATION.md)，FF14 仍为 0.3.0。

alpha.18 支持主题包后台热更新：组字期间候选不变，加载完成后新组字切换；坏快照继续用旧词库并提示。首次安装新 DLL 仍需重开应用；基础词库和引擎热替换尚未实现，见 [热更新计划](../docs/HOT_RELOAD.md)。

alpha.19 追加个人日语触发词表热更新，导入工具支持 `--clear` 显式清空；意外丢失或坏行不覆盖当前内存词库。个人表和主题一起在组字边界发布，首次升级后仍需重开应用加载新版 DLL。

alpha.12 设置页新增真实候选布局预览：字号／宽度实时更新，可切换六类示例并预览高亮和日语展开。恢复默认只重置布局，保存前不影响输入；详细范围见 [布局编辑器](../docs/UI_LAYOUT_EDITOR.md)。

alpha.13 在预览上加入横纵排列、读音字号、候选间距和内边距、拖动宽度与三种预设。整套布局一次保存，旧字号／宽度可迁移，默认外观保持。屏幕高度不足时暂时等比缩小显示全部候选。

alpha.14 改善窄工作区宽高限制、重复适配和首次窗口 DPI 获取；预览支持键盘高亮。192 组模拟缩放／边界和当前双屏隐藏窗口检查通过，真实混合 DPI／远程视觉仍见 [待验收项目](../docs/WINDOWS_VALIDATION.md)。

开发者入口：[中文质量与性能评测](../docs/CHINESE_EVALUATION.md)、[安装与旧进程诊断](../docs/WINDOWS_DIAGNOSIS.md)。这两项是当前源码工具，已有 alpha.11 安装包未包含诊断入口。

alpha.9 提供[主题包图形与命令行管理](../docs/DICTIONARY_PACKAGES.md)：预览、独立启停、更新和回退。开始菜单“晴词主题词库”、设置页和 ZIP 的 Dictionaries.cmd 均可打开。下一个试用包起（DICT-03）管理窗口内置在 MeowpuutGlassPreview.exe，不需要 Python，ZIP 的 `Dictionaries.cmd <命令>` 是命令行；当前附普通示例及 [FF14 首批词库](../docs/FF14_FULL_DICTIONARY.md)，含 57,672 条来源记录、113,463 组触发，默认关闭。

## 直接下载安装

本维护分支提供单文件安装向导 `Harukoto-0.4.4-alpha.37-Setup.exe`。双击后点击“安装 / 更新”，在 Windows UAC 中确认。内置官方 PowerShell 7.6.9，不需要先配置 PS7，也不修改系统默认 PowerShell。安装后可从 Windows“已安装的应用”找到“晴词 Harukoto 输入法”卸载。当前包尚未签名，尚未发布 Gitea Release。

卸载移除机器注册、当前用户语言列表条目及快捷方式，保留个人词表、外观设置、旧版本文件和安装缓存。其他 Windows 账户的语言列表需由对应账户清理。安装缓存位于 `%LOCALAPPDATA%/Meowpuut/Setup`，其中保存卸载入口，安装期间不要手动删除。

构建安装器：先运行 MSVC 构建，再从 [PowerShell 官方发布](https://github.com/PowerShell/PowerShell/releases/tag/v7.6.9) 下载 `PowerShell-7.6.9-win-x64.zip`，执行 `Windows/build-setup.ps1 -PowerShellArchive <ZIP 路径>`。构建脚本校验固定 SHA-256、运行时签名并保留授权文件。EXE 和 `SETUP-SHA256SUMS.txt` 位于 `.build/windows/dist`，编译使用系统 .NET Framework，无需 Inno Setup。

运行 `Windows/test-setup.ps1 -Setup <EXE 路径>` 验证解包、内置 PS7、安装／卸载脚本预检和界面渲染。此检查不执行实际安装或卸载。完整 UAC 和应用列表卸载仍需实机验收。

本分支开发进度、验证记录和接手任务见[开发状态](../docs/DEVELOPMENT_STATUS.md)。源码和 ZIP 安装入口要求 PowerShell 7（`pwsh.exe`），EXE 安装向导已内置；提权安装沿用同一个 PS7，WPF 编译仍使用 Windows 内置 .NET Framework 编译器。

旧开发版升级沿用内部标识和数据路径，详见[品牌兼容说明](../docs/BRAND.md)。本分支不提供上游旧发行包作为晴词下载。

## 双猫玻璃候选窗预览

在仓库根目录用 PowerShell 构建并执行：

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File .\Windows\build-preview.ps1
& .\.build\windows\MeowpuutGlassPreview.exe
```

预览使用 Windows 内置的 .NET Framework 与 WPF。此独立预览保留上游双猫造型，不是当前输入法界面。玻璃会即时采样候选窗附近的桌面，在内部柔化背景，沿猫耳、弧角和尾部轮廓的法线偏移背景，折射由边缘向内逐渐消退。轮廓反光和内侧细光带叠在暖色玻璃之上。采样画面仅在内存内处理。Windows 10 2004 起支持将预览排除在屏幕捕获之外，以避免重复采样自身，因此部分截图或录屏工具可能看不到预览窗。无法采样时回退为半透明玻璃，高对比模式下候选区使用系统色。

可点选候选，或按数字键 1–5、7 与左右方向键切换高亮。按 Esc 关闭，也可拖动玻璃区移动窗口。预览使用固定候选词。

## Windows 系统输入法（x64 Alpha）

### 日语活用面板（首版）

输入 `chi`、`xie`、`qu`、`lai`、`xuexi` 或 `eat`、`write`、`go`、`come`、`study`，用方向键高亮对应日语词。看到“F6 活用”后按 F6，候选切换为辞书形、ます形、て形等，并显示读音和形式标签。数字 1–7 或 Enter 选词，Page Up／Page Down 翻页；F6、Esc 或退格返回原页及高亮，原始组字保留。

首版仅支持整段触发词。混合句、部分匹配和有歧义的词条不显示入口，避免错误消耗后续组字。面板中继续输入字母会返回正常组字；空格仍输出原始输入加空格。普通候选的 F4 展开不变，活用面板中 F4 不折叠。切换输入上下文退出面板。当前通过逻辑及离屏渲染测试，真实 TSF 按键和跨应用行为待验收。

### 候选字号与排版

候选与系统输入法一样单行横排，序号、词和读音同一行；窗口宽度随候选收窄，超过最大宽度才换行，长词可在词块内部换行。顶部显示组字和状态。UI-04 起提供“晴空 Fluent”和“晴空胶囊”两种风格，颜色可跟随系统、固定浅色或深色（设置页选择，保存在 `HKCU/Software/Meowpuut/CandidateWindow` 的 `AppearanceV1`）。默认正文为 18 个 WPF 逻辑像素，最大宽度 860；高 DPI 下由系统缩放。

在仓库根目录可调整字号或窗口宽度，无需管理员权限，下次按键更新候选时生效：

```powershell
.\Windows\set-candidate-appearance.ps1 -FontSize 22
.\Windows\set-candidate-appearance.ps1 -Width 800
.\Windows\set-candidate-appearance.ps1 -Reset
```

字号范围 14–32，最大宽度范围 480–1000；设置保存在当前用户的 `HKCU/Software/Meowpuut/CandidateWindow`。

图形设置入口：构建后执行 `.\.build\windows\MeowpuutGlassPreview.exe --settings`，或在新安装包中双击 `Settings.cmd`。使用新安装脚本安装后，开始菜单会提供 `晴词候选窗设置`。点击保存后生效；打开设置本身不会改变当前字号。安装包根目录也包含 `set-candidate-appearance.ps1`。

### 测试与打包

在 PowerShell 7 的仓库根目录执行：

```powershell
.\Windows\build-ime-msvc.ps1
python -m unittest discover -s Windows/tests -p test_japanese_dictionary.py
.\Windows\tests\InstallSupportTests.ps1
.\Windows\test-preview.ps1
.\Windows\install-ime.ps1 -VerifyOnly
.\Windows\package-ime.ps1 -MSVC -Version 0.4.4-alpha.37
```

`test-preview.ps1` 检查不同字号和宽度下的候选布局，并在 `.build/windows` 输出候选窗及设置页图片。打包脚本保留许可证，附带词表导入工具、设置入口、源提交和工作区状态；ZIP 和 SHA-256 位于 `.build/windows/dist`。LLVM-MinGW 构建应使用 `package-ime.ps1 -Compiler <编译器路径>` 打包。`-VerifyOnly` 只验证文件存在，不修改输入法注册。

### 更新失败与安装日志

普通安装和管理员注册分别在运行账户的 `%LOCALAPPDATA%/Meowpuut/Logs` 写入日志，文件名包含时间、阶段和随机标识。若 UAC 使用另一个管理员账户，注册日志位于该管理员账户下。`-VerifyOnly` 不创建日志，也不注册输入法。

安装会先复制到按文件内容区分的版本目录，并逐个校验 SHA-256，然后注册新 DLL。机器级注册失败或注册路径不符合预期时，会尝试重新注册安装前的旧 DLL；首次安装失败则尝试移除不完整注册。恢复失败会明确报错并保留版本文件以便诊断。原注册路径对应的 DLL 已丢失时，升级在注册前停止。

已有版本文件内容相同则复用，不覆盖被应用占用的文件；内容不同则停止。旧版本目录不会自动删除。注册阶段使用文件锁避免并发修改；这不代表完整安装过程具有事务隔离。用户语言配置、快捷方式或渲染器启动发生在机器注册之后，这些后续阶段失败时不会自动回滚注册，可保留日志并重试。注册恢复尚不等于通用卸载或完整系统状态还原。

`InstallSupportTests.ps1` 的 14 项检查使用模拟注册调用和临时文件，覆盖失败恢复、锁定文件与真实入口日志，不修改系统输入法。

MSVC 包另含实验引擎程序 `harukoto_engine_host.exe`、`harukoto_engine_owner.exe`，输入法不会启动它们。注册成功后，安装器把这两个文件的路径与 SHA-256 写入 `HKLM\SOFTWARE\Harukoto\EngineReleases`（只有管理员可写），作为日后接入引擎时唯一的批准来源；写入失败只警告，不影响输入。卸载时删除该键。格式与威胁模型见[可信发行元数据](../docs/ENGINE_RELEASE.md)，CTest `engine_release`／`engine_release_install` 只使用 HKCU 测试键。

完整 UAC、TSF 和应用兼容性验收按[Windows 验收记录](../docs/WINDOWS_VALIDATION.md)执行。

开发版支持拼音出日文汉字、英语出片假名、表记与假名分别选词及本地自定义词表导入。包含 41 组基础触发词和十条活用示例；F6 活用面板支持整段显式触发词。敬语、完整日语整句和生词本尚未实现，详见[日语辅助输入与分阶段计划](../docs/JAPANESE_INPUT_ROADMAP.md)。

已安装 Visual Studio C++ 工具、Windows SDK、CMake 和 Python 3 时，也可使用 MSVC 构建并运行测试：

```powershell
.\Windows\build-ime-msvc.ps1
.\Windows\install-ime.ps1
```

CMake 不在 PATH 中时，可用 `-CMake C:/path/to/cmake.exe` 指定。MSVC 构建会生成 TSF DLL、词库和渲染器；测试保留断言，即使使用 Release 配置也会实际检查结果。

实际输入法候选窗使用简洁矩形面板，不排除屏幕捕获，因此可在 Parsec、GameViewer 等远程或串流画面中显示。实时桌面采样和折射仅用于上方的独立预览。旧版渲染器会将候选窗排除在屏幕捕获之外，可能出现“数字键能选词，但远程画面看不到候选框”的情况；需要更新玻璃渲染器并重新启动。

在 Windows 10／11 x64 使用 Python 3 和 LLVM-MinGW 的 x64 编译器构建。默认构建产物未签名。安装时 Windows 会要求以系统管理员权限将输入服务安装至 Program Files 并注册 TSF。安装程序会在当前登录会话中启用输入法。

```powershell
.\Windows\build-ime.ps1 -Compiler C:\path\to\x86_64-w64-mingw32-clang++.exe
.\Windows\install-ime.ps1
```

在应用程序的文字区按 Win + 空格键，从简体中文切换到 **晴词 Harukoto**。数字 1–7 直接选词；方向键和 Tab 切换高亮，Enter 确认，空格键输出原始拼音加空格。Page Up／Page Down 翻页，Esc 取消，Backspace 修改。

中文默认输出简体。设置页新增“输出繁体中文”：开启输出繁体，关闭输出简体，点击保存后在下次输入按键时生效。设置按当前 Windows 用户保存，跨应用及重启后保留；日语词形不受此开关影响。Ctrl + 左 Alt + Shift + Q 仍可切换，并保存同一开关；右 Alt（AltGr）不会触发。设置位于 HKCU/Software/Meowpuut/Input 的 TraditionalOutput（DWORD，1 为繁体，0 为简体）。

美式键盘布局下，直接输入逗号、句号、分号、斜线、方括号与反斜线会输出 `，。；？「」、`；组字中会先上屏候选。按住 Shift 时交给应用程序输入英文标点。

可混打词库收录的日语罗马字，例如 `wosukini` 的候选包含「我好き你」。明确的拼音／英语触发词优先于普通罗马字日语候选，表记和假名分别编号并始终显示，例如 riben 可选择“日本”或“にほん”。普通罗马字日语候选在收起时保留一条，按 F4 查看同页其他候选。选取日语混合整句会直接上屏；选取局部中文词会保留后续组字。
此版本使用晴词的 C++ 中文引擎与实际词库，以 TSF 将文字送入应用程序。系统输入法会启动独立的候选渲染器，显示即时拼音与候选词。支持 TSF 文字坐标的应用程序会把候选窗贴近插入点；其余应用程序沿用 Windows 提供的光标位置。渲染器会随用户登录启动。若 Windows 应用程序控制政策阻止执行渲染器，输入服务会使用原生候选窗。两种候选窗都可用键盘选词。已开启的应用程序需重新启动才能加载新版输入服务。此构建适用于 x64 桌面应用程序。

### 安装已签名的版本

先构建输入服务及玻璃渲染器，再以受信任的 Authenticode 发行者证书签名 `.build/windows/ime/MeowpuutTip.dll` 和 `.build/windows/MeowpuutGlassPreview.exe`。执行 `.\Windows\install-ime.ps1 -Signed`，安装程序会验证两个签名并直接安装已签名的文件。

## 可移植会话层

本节介绍跨平台 C++ 核心的会话接口；它本身不是可安装或注册的 Windows 输入法。每个输入上下文应独立持有一个 `meowpuut::Session`，并只在所属线程使用。字典以 `std::filesystem::path` 读取；Windows 调用端可以传 UTF-16 路径。快照复制 UTF-8 组字、候选与上屏字符串；`takeSnapshot()` 读取后清除待提交文字，避免重复上屏。

`Keyboard.h` 提供键盘事件转换：拼音数字选词、Shift 加大千声调键输入拼音声调，拼音组字时空格保留原文并加入空格；注音的数字留给声调而 Shift 加数字选词。翻页与编辑键在组字时交给会话。调用端需传入当次事件的虚拟键、键盘配置产生的 ASCII 字符及修饰键状态，忽略 key-up 和死键，并自行处理单按 Shift 切换中英。Ctrl、Alt、Windows 组合键保留给系统或应用程序。这个转换层不会安装键盘拦截器或注册 TSF。

拼音会话可在输入前调用 `registerJapaneseWords(path)`，从生成的 mimo 词库目录加载 `native-japanese.tsv`；它使用共享合并数据。未调用时保持纯中文核心行为。混合中文与日语的完整句和前半段通过跨平台 C 核心产生，选取前半段后会保留未转换的输入。快照的 `japaneseCandidates` 与候选一一对应：每页最多一个中日混合候选，排在该页中文之后；额外候选放下一页。第一页可能有七个中文及一个额外的中日候选，拼音可用数字 1–8 选取。后续 Windows UI 需按快照实际数量显示并标示这些候选。

生成词库后，可执行 `python3 scripts/export-windows-lexicon.py <生成词库目录> <新的输出目录>` 导出 Windows 使用的三份数据表与 `Licenses` 声明目录。日后发布 Windows 二进制时须一并附上该目录；此会话层不会自行产生 Windows 安装包。

同一次组字中，选择中文前段后，会话会暂存短期上下文以协助后段排序；整句完成、取消、删除至空或清除时会移除。选中含日语的混合前段会作为语境边界，清除之前的中文上下文，并保留尚未转换的读音。上下文只存在于各自的会话，不写入个人词库。

单次组字达到核心容量时，下一个有效按键会先将原始读音加入待提交文字，再开始新的组字；注音保留显示的注音符号，拼音保留原文。待提交内容必须由调用端通过 `takeSnapshot()` 依序上屏；连续按键之间未取快照也不会覆盖前一次结果。

TSF 的 [`OnTestKeyDown`](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfkeyeventsink-ontestkeydown) 是按键意向查询；`canHandleKey` 不改变组字、候选或待提交文字，可用于此查询。实际处理另调用 `handleKey`。两者之间应使用同一输入上下文的会话与模式；模式必须与会话加载的词库一致。核心按键接受规则有变动时，要同步更新查询并执行回归：测试逐一比对拼音、注音在空输入和组字状态下所有 ASCII 可打印键的查询结果与核心行为。这组转换层是 TSF 接入准备；它尚未连接上方的 TSF 原型。

在已安装 CMake、Visual Studio C++ 开发工具和 Windows SDK 的机器上，使用已生成的 mimo 字典目录：

```powershell
cmake -S Windows -B build/windows -A x64 -DMEOWPUUT_LEXICON_DIR="C:/path/to/lexicons"
cmake --build build/windows --config Release
ctest --test-dir build/windows -C Release --output-on-failure
```

目录须包含 `native-pinyin.tsv`、`native-zhuyin.tsv` 和 `native-japanese.tsv`；它们由项目现有词库编译流程产生。`MEOWPUUT_LEXICON_DIR` 未指定时不注册集成测试。可用上方的 Windows 构建脚本产生词库，再指向其输出目录。

独立 TSF 原型见上方；它与此会话层尚未整合。会话层尚未接入个人词库、完整日语候选、中文标点和全部快捷键逻辑。可参阅 Microsoft 的 [TSF 文档](https://learn.microsoft.com/en-us/windows/win32/tsf/text-services-framework)、[composition](https://learn.microsoft.com/en-us/windows/win32/tsf/compositions) 和 [文字服务注册](https://learn.microsoft.com/en-us/windows/win32/tsf/text-service-registration)。

会话层已在 Windows MSVC x64 上编译并通过集成测试；完整 TSF 宿主生命周期仍需跨应用验证。

目前源代码包含焦点切换与待上屏文字的保护实验；仅通过跨平台队列测试与 Windows x64 交叉编译，尚未在 Windows 主机验证 TSF 生命周期、异步回调或应用程序兼容性。应用关闭、服务停用、宿主持续拒绝写入时，未完成文字仍可能遗失。

开发版已接入 TSF 字段移除通知，关闭字段时释放保存的会话；服务停用或字段关闭后，晚到的提交回调不再写入文字。alpha.17 起按维护者要求，线程失焦、输入法失去前台及字段切换时取消未选中的拼音、候选和活用面板；回到原字段从空组字开始。已选词的待上屏队列单独保留。新增测试直接调用 TSF 失焦回调验证取消与重新输入；QQ 等应用的真实焦点通知仍需实机验收。


目前源代码也会在焦点变更时暂停该字段的待上屏队列；已调度但尚未写入的异步编辑会先保留文字，回到原字段并收到下一次可处理按键后再重试。选词已清空读音、但前段还在等待上屏时，紧接的数字与空格也排入同一队列，避免跑到前段之前。此保护不涵盖所有直接交给宿主的命令，例如 Enter、删除和移动光标；完整宿主编辑生命周期仍待 Windows 实测。

新版注册到简体中文（zh-Hans-CN，0804）分类。升级只移除晴词旧繁体分类配置（0404），不删除用户其他输入法或语言；卸载清理两种晴词标识。语言分类和输出繁简开关相互独立。真实系统迁移尚待实机验收。

alpha.26 增加个人词频：开启选词记忆后，确认过的词会在之后的组句里优先（例如选过“公司”，下次输入“gongsihenda”首选“公司很大”）。加分有上限，约 14 天减半，误选后改选即可纠正；记录在 `%LOCALAPPDATA%\Meowpuut\selection-memory-words.tsv`，与原选词记忆共用开关、导出和清除，见[选词记忆](../docs/SELECTION_MEMORY.md)。从旧版升级前用旧管理脚本清除时，不会清掉这个新文件。

alpha.27 汇集中文输入的多项改进：可选模糊音（设置中按对开启）、简拼与混拼（nh→你好、zgren→中国人）、常见手误纠正（候选下方标“纠错”，可在设置中关闭）、个人中文词的添加与回退（管理脚本），以及便利功能：/ 原样输出与 Shift 层中文标点、Ctrl+. 切换中英文标点、单按 Shift 切换中英文、- = 翻页、[ ] 以词定字、Ctrl+Delete 忘记学到的词、v+数字与 vrq／vsj／vxq、可选的 Shift+空格全角。游戏内输入（如 FF14）改为通过系统候选接口提供候选，游戏关闭输入法不再把晴词永久切到英文；须重新安装才注册新接口。自查方法见[用户指南](../docs/USER_GUIDE.md)的“游戏中输入”。真实应用与游戏内效果尚待实机确认。

alpha.28 在 alpha.27 基础上：方向键／Tab 越过本页最后一个候选时自动翻页；新增只读的候选来源诊断 Explain.cmd（见[候选来源诊断](../docs/CANDIDATE_EXPLAIN.md)）；FF14 词库升至 0.4.0，修订约 800 个多音字读音（如长靴、马尾），新增技能、副本和 51 条玩家简称（绝欧、零式、日随等）。真实应用与游戏内效果尚待实机确认。

alpha.29 在 alpha.28 基础上增加常用符号：vbd 标点、vsx 数学、vjt 箭头、vxh 序号、vdw 单位／货币、vtx 图形、vxl 希腊字母、vkh 括号、vts 特殊，vfh 列出全部（见[用户指南](../docs/USER_GUIDE.md)）。FF14 词库 0.4.0 需在“晴词主题词库”中导入并启用后生效，安装器不会自动替换已启用的旧版。

alpha.30 在 alpha.29 基础上首次随包附带实验性独立引擎接入（WIN-03 第 1～6d 步与第 7 步前置优化）：默认关闭（HKCU\Software\Meowpuut\Input DWORD `StandaloneEngine` 为 0 或缺失），关闭时打字路径与 alpha.29 完全一致；安装器写入 HKLM 批准元数据、版本目录带 `base-dictionary.json`、Diagnose.cmd 显示独立引擎开关与常驻状态；开启开关后支持常驻按需启动、模糊音／纠错／选词记忆／个人词频／个人词／部分选词／F6／热更新与单次解码加速。实机验证清单见[Windows 验收记录](../docs/WINDOWS_VALIDATION.md)。FF14 词库 0.4.0 仍需在“晴词主题词库”中手动导入并启用。

alpha.31 在 alpha.30 基础上修复开启独立引擎实验开关后每次按键候选窗先闪空帧的问题：请求在途期间（约 1～2 ms）候选窗与游戏 UI 元素保持上一帧，回复到达后再整帧刷新；退格清空与选词补算照常立即响应。默认开关仍保持关闭。

alpha.32 在 alpha.31 基础上完成独立引擎第 7 步（WIN-03 7a～7d）：按发行序号隔离常驻 scope 并支持空组字边界无缝换代与旧所有者自动退场；失焦 15 秒／静置 180 秒空边界主动礼让释放连接槽，所有者与宿主均支持 8 槽满时按 LRU 回收空闲槽且被回收方零惩罚静默重连；协议升至 v2，引擎接管翻页扩展、选词／学习拆词与分段语境元数据；开启 `StandaloneEngine` 且满足条件的应用改为瘦客户端启动（以 35 字节占位词库替代启动期 ~185 MiB 本地词库加载，仅回退时懒加载兜底，Diagnose 标注“瘦客户端”）。注意：因协议由 v1 升至 v2，从 alpha.30／alpha.31 覆盖升级后，已打开的应用将提示“输入法已更新，请重开应用”，重开后即可切入新版瘦客户端；默认开关仍保持关闭。

alpha.33 在 alpha.32 基础上完成独立引擎第 8 步（CN-02）：开启 `StandaloneEngine` 后，扩展候选首页只取第一轮结果，翻页时才按需扩展到下一轮，长句逐键不再每次跑满 3 轮扩展；实测 12 个应用同时输入时逐键中位约 3.6 ms、总内存约 239 MiB（进程内路径约 29.5 ms、2,030 MiB），见[延迟与内存对比](../docs/ENGINE_CN02.md)。协议仍为 v2，从 alpha.32 覆盖升级无需重开应用；默认开关仍保持关闭。

alpha.34 在 alpha.33 基础上随附 FF14 词库 0.5.0：新增 NPC、怪物与 Boss、任务名、状态效果、特性、坐骑、情感动作、PvP 技能和职业，共 90,536 条记录；玩家简称与用语增至 71 条（如团辅、团本、幻卡、风脉、光呆、诗学、枪刃）。与常用词同音的触发已过滤，日常输入首选不变。FF14 词库需在“晴词主题词库”中导入 0.5.0 并启用后生效，安装器不会自动替换已启用的旧版。独立引擎改为**默认开启**：各应用共用一个后台引擎，词库只加载一份，多开应用时省内存、打字更快；引擎不可用时自动改用应用内输入，管理员或沙箱应用始终应用内输入。可在设置窗口“独立引擎”中关闭（写入 HKCU\Software\Meowpuut\Input DWORD `StandaloneEngine`=0）。之前手动设过 0 的保持关闭。

alpha.35 在 alpha.34 基础上重做候选窗：提供“晴空 Fluent”（跟随系统强调色）和“晴空胶囊”（每个候选为淡色胶囊、当前项实心蓝）两种风格，颜色可跟随系统、浅色或深色；候选改为与系统输入法类似的单行横排，窗口随内容收窄，超过最大宽度（默认 860）才换行，原纵向列表已取消。词库管理器内置在晴词里（DICT-03），导入、启用 FF14 等主题词库和个人词表不再需要 Python。已保存过布局的用户保留原间距，可在设置中“恢复默认布局”换成新默认。真实应用中的效果尚待实机确认。

alpha.36 在 alpha.35 基础上新增候选窗渲染器热换代（RENDERER_HANDOFF RH-1～RH-5），候选窗外观与 alpha.35 相同。安装器在 `HKLM\SOFTWARE\Harukoto\RendererReleases` 记录受信任的渲染器路径、SHA-256 与载荷版本范围（卸载时清除）；接入层在空组字边界后台校验批准记录并切换至新版桌面渲染器，或在沙箱等每进程场景预启动新版并在空边界平滑退场旧进程，失败或版本不兼容时自动冷却并回退至自带目录渲染器与原生兜底窗。默认开启（`HKCU\Software\Meowpuut\Input` DWORD `rendererHandoff = 0` 仅作排障关闭开关，不能指定路径），`Diagnose.cmd` 新增 `Renderer` 行区分 DLL 版本与渲染器版本序号。**过渡期说明**：首次安装含本功能的版本后，此前已打开的应用仍需再重开一次以加载新版 DLL；从那以后，仅改候选窗界面样式的更新无需重开应用。实机验收见 [Windows 验收记录](../docs/WINDOWS_VALIDATION.md)，设计见 [RENDERER_HANDOFF.md](../docs/RENDERER_HANDOFF.md)。

alpha.37 在 alpha.36 基础上新增检查更新（UPD-01）：“晴词候选窗设置”最下方可手动检查更新，另有“每天自动检查一次”开关（默认关闭，安装器首次安装时询问一次）。检查只向 GitHub 请求晴词的发布信息，不发送输入内容、个人词库或设备标识；有新版时显示版本号与更新说明并打开发布页，晴词不自动下载或安装。自动检查在登录 Windows 时进行，每天最多一次。本版也是候选窗渲染器热换代 RH-6 的 N+1 版：从 alpha.36 升级时，已打开的应用应在下一段输入前换上新版渲染器（候选窗外观不变，可在 `Diagnose.cmd` 的 `Renderer` 行确认）。真实应用中的效果待实机。

## 游戏中的 Shift（开发版，待实机）

如果在 Apex 等游戏中使用 Shift 操作时中英文状态发生变化，可在晴词设置里将“单按 Shift 切换中英文”设为“关闭”并保存，改用任务栏中英按钮。此选项对所有应用生效，测试完可恢复原设置。它只影响单按切换，无法保证解决游戏按键失效。

alpha.37 之后的开发版增加了组合键保护。按住移动键再按 Shift，或按住 Shift 时切换焦点，都不应在松开时切换语言。实机验收见[Windows 清单](../docs/WINDOWS_VALIDATION.md#perf-02a)。
