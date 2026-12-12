#requires -Version 7.0
# WIN-01: use the production copy/link helpers with a synthetic package and
# Programs tree. No installer, UAC, registry access or shortcut execution.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../InstallSupport.ps1')
function Assert-True($condition, $message) { if (!$condition) { throw $message } }
function Assert-Rejected([scriptblock]$action, $message) {
    try { & $action | Out-Null } catch { return }
    throw $message
}
function Assert-Shortcut($path, $directory) {
    Assert-True (Test-Path -LiteralPath $path -PathType Leaf) 'Missing diagnosis shortcut'
    $saved = (New-Object -ComObject WScript.Shell).CreateShortcut($path)
    Assert-True ($saved.TargetPath -eq (Join-Path $directory 'Diagnose.cmd')) 'Stale shortcut target'
    Assert-True ($saved.WorkingDirectory -eq $directory) 'Wrong working directory'
    Assert-True (!$saved.Arguments) 'Shortcut inherited arguments'
    Assert-True ($saved.IconLocation -notlike '*old-icon.exe*') 'Shortcut inherited an old icon'
}

$temp = (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).ProviderPath.TrimEnd('\')
$name = 'harukoto-menu-' + [guid]::NewGuid().ToString('N')
$sandbox = Join-Path $temp $name
$source = Join-Path $sandbox '解压目录 [ZIP]'
$root = Join-Path $sandbox '诊断工具 [版本]'
$programs = Join-Path $sandbox '开始菜单 [程序]'
$menu = Join-Path $programs '晴词 Harukoto'
$link = Join-Path $menu '晴词诊断.lnk'
$files = 'Diagnose.cmd','diagnose-ime.ps1','DiagnosisSupport.ps1','RuntimeStatusReader.cs'
$engine = 'harukoto_engine_diagnose.exe'
[IO.Directory]::CreateDirectory($sandbox) | Out-Null
try {
    [IO.Directory]::CreateDirectory($source) | Out-Null
    foreach ($file in $files) { Set-Content -LiteralPath (Join-Path $source $file) -Value "fixture $file" }
    foreach ($file in $files) {
        $path = Join-Path $source $file
        Remove-Item -LiteralPath $path
        Assert-Rejected { Copy-HarukotoDiagnosis -Source $source -Root $root } "Accepted missing $file"
        Set-Content -LiteralPath $path -Value "fixture $file"
    }
    $first = Copy-HarukotoDiagnosis -Source $source -Root $root
    Assert-True ((Split-Path -LiteralPath $first) -eq $root) 'Copy escaped the diagnostic root'
    Assert-True ((Copy-HarukotoDiagnosis -Source $source -Root $root) -eq $first) 'Reinstall did not reuse identical files'
    Assert-True (!(Test-Path -LiteralPath (Join-Path $first $engine))) 'Unexpected optional diagnostic'
    Set-Content -LiteralPath (Join-Path $source $engine) -Value 'fixture engine'
    $second = Copy-HarukotoDiagnosis -Source $source -Root $root
    Assert-True ($second -ne $first) 'Adding the optional diagnostic reused the old directory'
    Set-Content -LiteralPath (Join-Path $source 'DiagnosisSupport.ps1') -Value 'revised'
    $latest = Copy-HarukotoDiagnosis -Source $source -Root $root
    Assert-True ($latest -ne $second) 'Changed content reused the old directory'
    foreach ($file in $files + $engine) {
        $path = Join-Path $source $file
        $copy = Join-Path $latest $file
        Assert-True ((Get-FileHash -LiteralPath $copy).Hash -eq (Get-FileHash -LiteralPath $path).Hash) "Wrong copy: $file"
    }
    $damaged = Join-Path $second 'Diagnose.cmd'
    Set-Content -LiteralPath $damaged -Value 'damaged'
    Set-Content -LiteralPath (Join-Path $source 'DiagnosisSupport.ps1') -Value 'fixture DiagnosisSupport.ps1'
    Assert-Rejected { Copy-HarukotoDiagnosis -Source $source -Root $root } 'Accepted damaged installed files'
    Assert-True ((Get-Content -LiteralPath $damaged) -eq 'damaged') 'Overwrote damaged installed files'
    foreach ($file in $files + $engine) { Remove-Item -LiteralPath (Join-Path $source $file) }
    Write-Host 'PASS: immutable diagnosis copy, required and optional files, corruption refusal'

    Set-HarukotoDiagnosisShortcut -Programs $programs -Directory $first
    Assert-Shortcut $link $first
    Set-HarukotoDiagnosisShortcut -Programs $programs -Directory $first
    Assert-Shortcut $link $first
    Assert-Rejected { Set-HarukotoDiagnosisShortcut -Programs $programs -Directory $source } 'Accepted missing launcher'
    $lock = [IO.File]::Open($link, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        Assert-Rejected { Set-HarukotoDiagnosisShortcut -Programs $programs -Directory $latest } 'Replaced a locked link'
    } finally { $lock.Dispose() }
    Assert-Shortcut $link $first
    $old = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
    $old.Arguments = '--stale'
    $old.IconLocation = (Join-Path $sandbox 'old-icon.exe') + ',0'
    $old.Save()
    $saved = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
    Assert-True ($saved.Arguments -eq '--stale' -and $saved.IconLocation -like '*old-icon.exe*') 'Stale link fixture not saved'
    Set-HarukotoDiagnosisShortcut -Programs $programs -Directory $latest
    Assert-Shortcut $link $latest
    Assert-True (@(Get-ChildItem -LiteralPath $menu -Force).Count -eq 1) 'A temporary or duplicate shortcut was left behind'
    Write-Host 'PASS: fresh install, repair, invalid target refusal and upgrade of a real isolated shortcut'

    $keep = Join-Path $menu '我的文件.txt'
    Set-Content -LiteralPath $keep -Value 'keep'
    Remove-HarukotoDiagnosisShortcut -Programs $programs
    Remove-HarukotoDiagnosisShortcut -Programs $programs
    Assert-True (!(Test-Path -LiteralPath $link)) 'Uninstall left a diagnosis shortcut'
    [IO.Directory]::CreateDirectory($link) | Out-Null
    $sentinel = Join-Path $link 'user.txt'
    Set-Content -LiteralPath $sentinel -Value 'preserve'
    Assert-Rejected { Set-HarukotoDiagnosisShortcut -Programs $programs -Directory $first } 'Accepted a directory as a shortcut'
    Remove-HarukotoDiagnosisShortcut -Programs $programs
    Assert-True ((Get-Content -LiteralPath $sentinel) -eq 'preserve' -and (Get-Content -LiteralPath $keep) -eq 'keep') 'Unrelated files modified'
    Assert-True (@(Get-ChildItem -LiteralPath $menu -Force).Count -eq 2) 'Failed publication leaked a temporary file'
    Write-Host 'PASS: uninstall is idempotent and preserves siblings and same-name directories'
} finally {
    $resolved = (Resolve-Path -LiteralPath $sandbox).ProviderPath
    if ([IO.Path]::GetDirectoryName($resolved) -eq $temp -and [IO.Path]::GetFileName($resolved) -eq $name) {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}
