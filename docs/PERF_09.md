# PERF-09 · 短循环回归与长时验证方案

**本页给出可复现步骤，不是长稳通过记录。** 短循环用独立测试进程反复检查关闭、失焦、换代和恢复。它能发现可重复的故障，却不能证明同一进程运行数小时后没有泄漏，也不替代 [PERF-01 常驻基线](PERF_01.md) 或 [Windows 实机验收](WINDOWS_VALIDATION.md)。

另见[同进程 20 轮基线](PERF_06B_09B.md)和[基础／FF14 各 60 轮资源观察](PERF_06C_09C.md)，独立于本页真实应用清单。

## 第一层：离线短循环

默认串行两轮，每轮八项。每个测试在新进程中启动，表内的故障与恢复在各自夹具内验证，**不是**同一应用连续执行八个阶段。

| CTest 名 | 每轮核对 |
| --- | --- |
| [shift_toggle](../Windows/tests/ShiftToggleTests.cpp)、[tsf_focus_cancel](../Windows/tests/ServiceFocusTests.cpp)、[tsf_focus_engine_on](../Windows/tests/test_service_focus_engine.py) | 组合键与单独 Shift 区分；模拟 TSF 失焦、重新输入、选中文字保留、应用开关与翻页。两条焦点路径分别在进程内和直连真实测试宿主上运行。 |
| [theme_hot_reload](../Windows/tests/ThemeReloadTests.cpp) | 主题启停、损坏或缺失的更新保留上次有效结果、恢复后换代；重复发布不重复插入，服务销毁后后台任务能收尾。 |
| [engine_host](../Windows/tests/EngineHostTests.cpp) | 请求取消、断连、超时与过载；空闲端点回收保护活跃请求，宿主能停止。 |
| [engine_handoff](../Windows/tests/EngineHandoffTests.cpp) | 使用隔离的实际所有者和宿主；竞争接入、交接时异常退出、重新接入。单个已预热所有者内连续 24 次接入和检查，比较前后所有者、客户端句柄数，原测试分别允许最多增加 6。这个容差只适用于该断言。 |
| [renderer_handoff](../Windows/tests/RendererHandoffTests.cpp) | 渲染器换代状态机：等待超时、连续拒绝、冷却、回退、空组字边界恢复与关闭。模拟时钟与渲染器，不是实际桌面换代。 |
| [engine_cn02_benchmark](../Windows/tests/test_engine_cn02_benchmark.py) | 强制 `direct`。微型基础词库、完整 FF14、1／2 活跃客户端（2 活跃组另加 2 待机）、深页及合成学习表。核对候选哈希、分项内存合计、无非预期回退及学习落后；不测 Explorer 常驻冷启动。 |

### 复现

普通权限 Windows x64、PowerShell 7、CTest ≥3.21，按 [Windows 构建说明](../Windows/README.md) 配置并构建 MSVC Release，配置时指定完整的 `MEOWPUUT_LEXICON_DIR`。先结束同构建树的其他 CTest 和性能计时，避免改写日志或相互影响。测试只使用仓库词库、合成个人表、测试键和隔离目录；CN-02 会由[既有校验器](../scripts/benchmark-cn02.py)自动处理评测子集，独立集只看汇总，不检查样本或据此调参。

将下方代码保存为 `.build/phase3-verify/run-soak.ps1`，从仓库根执行 `pwsh -NoProfile -File .build/phase3-verify/run-soak.ps1`。可传 `-Rounds 1` 先检查环境。每轮强制精确匹配八项，失败即停。没有显式时限的测试默认限时 90 秒，已配置的单项时限仍有效。

```powershell
#requires -Version 7.0
param([ValidateRange(1,10)][int]$Rounds = 2)
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path -LiteralPath '.build/windows/msvc').Path
$cache = Select-String -LiteralPath "$build/CMakeCache.txt" -Pattern '^CMAKE_CTEST_COMMAND:[^=]+=(.+)$'
$ctest = $cache.Matches[0].Groups[1].Value
$tests = 'shift_toggle','tsf_focus_cancel','tsf_focus_engine_on','theme_hot_reload',
         'engine_host','renderer_handoff','engine_handoff','engine_cn02_benchmark'
$pattern = '^(' + ($tests -join '|') + ')$'
$id = [guid]::NewGuid().ToString('N')
$out = [IO.Directory]::CreateDirectory("$PWD/.build/perf09/$id").FullName
Write-Host "PERF-09: $out"
$head = git rev-parse HEAD
if ($LASTEXITCODE) { throw 'git rev-parse failed' }
$dirty = [bool](git status --porcelain)
if ($LASTEXITCODE) { throw 'git status failed' }
$hashes = [ordered]@{}
foreach ($part in 'shift_toggle_test','focus_test','theme_reload_test','engine_host_test',
        'renderer_handoff_test','engine_handoff_test','engine_cn02_benchmark','engine_owner','engine_host') {
    $hashes[$part] = (Get-FileHash -LiteralPath "$build/Release/harukoto_$part.exe").Hash
}
@{revision=$head; dirty=$dirty; config='Release'; mode='direct'; rounds=$Rounds; tests=$tests
  os=[Environment]::OSVersion.VersionString; pwsh="$($PSVersionTable.PSVersion)"; sha256=$hashes
} | ConvertTo-Json | Set-Content -LiteralPath "$out/run.json" -Encoding utf8
$prior = $env:TEMP,$env:TMP,$env:TMPDIR,$env:HARUKOTO_CN02_MODE
$tmpRoot = [IO.Path]::GetTempPath()
try {
    $env:HARUKOTO_CN02_MODE = 'direct'
    foreach ($n in 1..$Rounds) {
        $tmp = [IO.Directory]::CreateDirectory((Join-Path $tmpRoot "hk09-$id-$n")).FullName
        $env:TEMP = $env:TMP = $env:TMPDIR = $tmp
        $file = "$out/round-$n"
        $start = [DateTimeOffset]::UtcNow
        $timer = [Diagnostics.Stopwatch]::StartNew()
        & $ctest --test-dir $build -C Release -j 1 -R $pattern --no-tests=error --stop-on-failure --timeout 90 --test-output-size-passed 65536 --output-junit "$file.xml"
        $code = $LASTEXITCODE
        $timer.Stop()
        $left = @(Get-ChildItem -LiteralPath $tmp -Force).Count
        if (!$left) { [IO.Directory]::Delete($tmp, $false) }
        $suite = ([xml](Get-Content -LiteralPath "$file.xml" -Raw -Encoding utf8)).testsuite
        $cases = @($suite.testcase)
        $bad = @($cases | Where-Object { $_.status -ne 'run' -or $_.failure -or $_.skipped -or $_.error })
        $handles = $null
        $log = ($cases | Where-Object name -eq 'engine_handoff').InnerText
        if ($log -match 'handles owner (\d+)->(\d+), client (\d+)->(\d+)') {
            $handles = @{owner=@([int]$Matches[1],[int]$Matches[2]); client=@([int]$Matches[3],[int]$Matches[4])}
        }
        $ok = !$code -and !$left -and !$bad.Count -and $cases.Count -eq $tests.Count -and
              !(Compare-Object $tests $cases.name -CaseSensitive) -and $null -ne $handles
        $record = [ordered]@{round=$n; startUtc=$start.ToString('o'); elapsedMs=$timer.ElapsedMilliseconds
            exit=$code; cases=$cases.Count; nonPass=$bad.Count; tempEntries=$left; handles=$handles; ok=$ok}
        $record | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$file.json" -Encoding utf8
        if (!$ok) { throw "Review $file.xml and $file.json; temp: $tmp" }
    }
} finally {
    $env:TEMP,$env:TMP,$env:TMPDIR,$env:HARUKOTO_CN02_MODE = $prior
}
```

### 如何读证据

- `.build/perf09/<本次编号>/run.json` 记录源提交、工作区是否有修改、环境、轮数、测试清单和二进制 SHA-256。工作区有修改时，不能只用提交号说明被测版本。
- `round-N.xml` 保留 CTest 逐项结果；`round-N.json` 记录 UTC 起点、整轮毫秒、退出码、实际条数、未通过数、专用临时目录顶层残留数和交接前后两组句柄。两轮预期 **16 项次、2 组独立的 24 次交接**。不把两轮混算为同一 PID 的 48 次连续交接。计时含夹具、文件读写及进程启动，不是按键延迟。
- 必须每轮 `ok=true`，无跳过、缺项、超时或残留。XML 缺失、句柄行缺失或未生成全部轮次也算证据不足。异常先保留现场，按失败的测试名用同一模式隔离复查。脚本只删除自己的空临时目录，不扫描或终止其他应用。测试键和进程由夹具负责收尾，目录为空不证明两者均清理干净。
- 这里的 CN-02 校验只返回成功或失败，**不保存内存时间序列**。一次句柄差、内存项求和正确或重复启动均不能排除长期增长。原始 XML 可能含本机路径，外发前仅提取必要计数与脱敏结论。

## 本次短循环（2026-12-13）

[记录](benchmarks/engine-phase3-perf09.json)以 `3883308` 为源码基准、含本批修改的 Release 构建。两轮各 8 项通过，用时 **30.91／31.30 秒**。各轮独立进行 24 次交接后，所有者句柄 **111→111、105→105**，客户端句柄 **101→101、95→95**，专用临时目录无残留。未跑同一 PID 的长时间循环或真实应用恢复。

## 第二层：同一会话的长时验证（待执行）

在获准、可恢复的测试系统和空白账户中，按[阶段三记录单](PHASE3_STABILITY.md)核对安装包、版本及回退方式。固定应用版本、主题和合成表，不用真实个人输入。先预热 5 分钟，再做三组各 10 分钟的观察：4 分钟重复组字、选词、退格与翻页，2 分钟跨应用失焦和恢复，3 分钟完全空闲，最后 1 分钟恢复输入并核对候选。首组不换代，第二组在空组字边界切换测试主题，第三组恢复原主题；另开一轮做批准的版本换代和锁屏恢复。**此处是建议的首轮负载，不是 Beta 长时验收门槛。**

每 30 秒及换代、恢复前后各记一次观察值。只跟踪测试会话中已确认的进程，按“角色＋PID＋启动时间”分段；跨 PID、换代重启或采样中断不得连接成一条曲线。应用、宿主、所有者、渲染器分开记录：

| 时间／阶段 | 角色／进程段 | 私有内存、工作集（MiB） | 句柄、线程 | 完成操作数／预期与异常回退次数 | 版本、恢复耗时、退出或残留 |
| --- | --- | --- | --- | --- | --- |
| 待测 | | | | | |

对照每轮相同空闲末点和恢复后首键，报告各段起点、峰值、空闲回落与末点变化。预期的故障注入回退单列，正常输入出现异常回退、卡死、候选串入其他窗口、选择重复提交或关闭后遗留测试进程时立即停止并保留脱敏证据。若同一进程多个等负载空闲末点仍上升，延长相同负载复查缓存是否达到平台，不凭单个峰值判定泄漏。真实应用切换、桌面呈现、游戏输入、安装升级与系统挂起恢复均需单独实测。
