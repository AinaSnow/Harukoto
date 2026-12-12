#requires -Version 7.0
# CN-11: known synthetic journal events, not live keystrokes or a real profile.
param([Parameter(Mandatory)][string]$Explain)
$ErrorActionPreference = 'Stop'
$manage = Join-Path (Split-Path $PSScriptRoot) 'manage-selection-memory.ps1'
$archive = Join-Path (Split-Path $PSScriptRoot) 'Backup-SelectionMemory.ps1'
$Explain = (Resolve-Path -LiteralPath $Explain).Path
$temp = [IO.Path]::TrimEndingDirectorySeparator([IO.Path]::GetTempPath())
$id = 'harukoto-cn11-' + [Guid]::NewGuid().ToString('N')
$root = Join-Path $temp $id
$registry = 'HKCU:\Software\' + $id
$program = Join-Path $root 'program'
$live = Join-Path $root 'profile A'
$backup = Join-Path $root 'backup'
$next = Join-Path $root 'profile B'
$journal = Join-Path $live 'selection-memory.tsv'
$words = Join-Path $live 'selection-memory-words.tsv'
$hour = 480000
$common = @{Path = $journal; RegistryPath = $registry}
$utf8 = [Text.UTF8Encoding]::new($false)
function Check($ok, $why) { if (!$ok) { throw $why } }
function Reject([scriptblock]$action, $why) {
    $failed = $false
    try { & $action | Out-Null } catch { $failed = $true }
    Check $failed $why
}
function First([string]$Folder, [string]$Reading, [string]$Mode = '--hans', [int]$Memory = 1) {
    $psi = [Diagnostics.ProcessStartInfo]::new($Explain)
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.Environment['LOCALAPPDATA'] = $root
    $psi.RedirectStandardOutput = $true
    $psi.StandardOutputEncoding = $utf8
    foreach ($arg in @('--bundled', "--data=$program", "--local=$Folder", $Mode, '--typo=0', '--fuzzy=0',
                       "--memory=$Memory", '--limit=1', $Reading)) { $psi.ArgumentList.Add($arg) }
    $proc = [Diagnostics.Process]::Start($psi)
    try {
        $text = $proc.StandardOutput.ReadToEnd()
        $proc.WaitForExit()
        Check ($proc.ExitCode -eq 0 -and $text -match '(?m)^ 1\. (\S+)') 'candidate explanation failed'
        return $Matches[1]
    } finally { $proc.Dispose() }
}
function Select-Word([string]$Text) {
    # Same event bytes as Store::record and Store::recordWord. The service
    # selection path itself is exercised separately by tsf_focus_cancel.
    [IO.File]::AppendAllText($journal, "1`ts`tgongsi`t$Text`n", $utf8)
    [IO.File]::AppendAllText($words, "+`ts`tgongsi`t$Text`t$hour`n", $utf8)
}
function Export-At([string]$Folder, [long]$At) {
    $csv = Join-Path $root 'learning.csv'
    & $manage -Path (Join-Path $Folder 'selection-memory.tsv') -RegistryPath $registry -Hour $At -Export $csv | Out-Null
    Import-Csv -LiteralPath $csv
}
function Weight($Rows, $Text) {
    $hits = @($Rows | Where-Object { $_.Kind -eq '个人词频' -and $_.Text -ceq $Text })
    Check ($hits.Count -eq 1) "missing weight: $Text"
    [double]::Parse($hits[0].Count, [Globalization.CultureInfo]::CurrentCulture)
}

New-Item -ItemType Directory -Path $root | Out-Null
try {
    [IO.Directory]::CreateDirectory($program) | Out-Null
    [IO.Directory]::CreateDirectory($live) | Out-Null
    $lexicon = @(
        'MEOWPUUT-PINYIN-2','gong gong1 公 公 8000 8000',
        'gongsi gong1si1 公司 公司 9000 9000','gongsi gong1si1 攻絲 攻丝 8000 8000',
        'gongsi gong1si1 公私 公私 7000 7000','san san1 三 三 8000 8000','si si1 司 司 8000 8000',
        'zhang zhang1 張 张 8000 8000','zhangsan zhang1san1 張三 张三 6000 6000'
    ) -replace ' ', [char]9
    [IO.File]::WriteAllText((Join-Path $program 'native-pinyin.tsv'), ($lexicon -join "`n") + "`n", $utf8)
    Check ((First $live gongsi) -ceq '公司') 'initial top choice'
    Select-Word '攻丝'
    Check ((First $live gongsi) -ceq '攻丝') 'wrong selection was not reproduced'
    Select-Word '公私'
    Check ((First $live gongsi) -ceq '公私') 'equal-count correction must win by recency'
    Check ((First $live gongsi '--hant') -ceq '公司') 'simplified memory affected traditional'
    Check ((First $live gongsi '--hans' 0) -ceq '公司') 'disabled memory still influences ranking'
    $before = @(Export-At $live $hour)
    Check ($before.Count -eq 4 -and (Weight $before '攻丝') -eq 0.5 -and (Weight $before '公私') -eq 1) 'wrong correction weights'
    $half = @(Export-At $live ($hour + 336))
    Check ((Weight $half '公私') -eq 0.5 -and (Weight $half '攻丝') -eq 0.25) '14-day half-life'
    $old = @(Export-At $live ($hour + 336 * 5))
    Check ($old.Count -eq 2 -and @($old | Where-Object Kind -ne '选词').Count -eq 0) 'decay removed phrase memory'

    # Whole-phrase recall is separate from word-level scoring. Exercise both
    # inclusive journal limits (128 ASCII keys and 192 UTF-8 text bytes).
    $longReading = 'si' * 64
    $mistake = '思' * 64
    $correction = '丝' * 64
    [IO.File]::AppendAllText($journal, "2`ts`t$longReading`t$mistake`n1`ts`t$longReading`t$correction`n", $utf8)
    Check ((First $live $longReading) -ceq $mistake) 'long phrase frequency'
    [IO.File]::AppendAllText($journal, "-`ts`t$longReading`t$mistake`n", $utf8)
    Check ((First $live $longReading) -ceq $correction) 'long phrase forget'
    Check ((First $live $longReading '--hans' 0) -ceq ('司' * 64)) 'disabled long phrase recall'

    & $manage @common -AddWord 'zhang san' -Text '张珊' -Traditional '張珊' | Out-Null
    Check ((First $live zhangsan '--hans' 0) -ceq '张珊') 'manual word requires learning'
    $table = Join-Path $root 'words.tsv'
    & $manage @common -ExportWords $table | Out-Null
    & $manage @common -ClearWords | Out-Null
    Check ((First $live zhangsan) -ceq '张三') 'clear did not restore defaults'
    & $manage @common -ImportWords $table | Out-Null
    Check ((First $live zhangsan '--hant') -ceq '張珊') 'traditional spelling not restored'

    # Only the three live tables, never undo history or unrelated files.
    [IO.File]::WriteAllText((Join-Path $live 'not-learning.txt'), 'unrelated')
    Reject { & $archive -ProfileDirectory $live -Backup $backup } 'missing offline confirmation accepted'
    Reject { & $archive -ProfileDirectory $live -Backup (Join-Path $live 'nested') -Offline } 'nested target accepted'
    $writer = [IO.File]::Open($words, 'Open', 'Write', 'ReadWrite')
    try { Reject { & $archive -ProfileDirectory $live -Backup $backup -Offline } 'open writer accepted' }
    finally { $writer.Dispose() }
    Check (!(Test-Path -LiteralPath $backup)) 'failed backup left a partial target'
    & $archive -ProfileDirectory $live -Backup $backup -Offline | Out-Null
    Check ([IO.Directory]::GetFiles($backup).Length -eq 4) 'wrong backup members'
    Reject { & $archive -ProfileDirectory $live -Restore $backup -Offline } 'restore overwrote a live directory'
    & $archive -ProfileDirectory $next -Restore $backup -Offline | Out-Null
    Check ([IO.Directory]::GetFiles($next).Length -eq 3) 'restored extra files'
    foreach ($name in @('selection-memory.tsv','selection-memory-words.tsv','selection-memory-user.tsv')) {
        Check ((Get-FileHash -LiteralPath (Join-Path $live $name)).Hash -eq
               (Get-FileHash -LiteralPath (Join-Path $next $name)).Hash) 'restore changed journal bytes'
    }
    Check ((First $next gongsi) -ceq '公私' -and (First $next zhangsan '--hant') -ceq '張珊') 'restored first choices'
    Check ((First $next $longReading) -ceq $correction) 'restored long phrase'
    $after = @(Export-At $next ($hour + 336))
    Check ((Weight $after '公私') -eq 0.5 -and (Weight $after '攻丝') -eq 0.25) 'restored decay clock'
    $survivors = @($after | Where-Object Reading -ceq $longReading)
    Check ($survivors.Count -eq 1 -and $survivors[0].Text -ceq $correction -and
           $survivors[0].Count -eq 1) 'forgotten long phrase returned in export'
    $bad = Join-Path $root 'bad'
    $extra = Join-Path $backup 'extra'
    [IO.File]::WriteAllText($extra,'unexpected')
    Reject { & $archive -ProfileDirectory $bad -Restore $backup -Offline } 'extra entry accepted'
    [IO.File]::Delete($extra)
    $target = Join-Path $backup 'selection-memory.tsv'
    $bytes = [IO.File]::ReadAllBytes($target)
    $bytes[0] = 50
    [IO.File]::WriteAllBytes($target,$bytes)
    Reject { & $archive -ProfileDirectory $bad -Restore $backup -Offline } 'same-size tampering accepted'
    Check (!(Test-Path -LiteralPath $bad)) 'failed restore published a partial target'
    Check (@(Get-ChildItem -LiteralPath $root -Force -Filter '.cn11-*').Count -eq 0) 'staging residue'
    # Profile with a single, empty journal. Missing tables must stay missing.
    $one = Join-Path $root 'one'
    $sparse = Join-Path $root 'sparse'
    [IO.Directory]::CreateDirectory($one) | Out-Null
    [IO.File]::WriteAllText((Join-Path $one 'selection-memory.tsv'), '', $utf8)
    & $archive -ProfileDirectory $one -Backup $sparse -Offline | Out-Null
    & $archive -ProfileDirectory $bad -Restore $sparse -Offline | Out-Null
    Check ([IO.Directory]::GetFiles($bad).Length -eq 1 -and
           (Get-Item -LiteralPath (Join-Path $bad 'selection-memory.tsv')).Length -eq 0) 'sparse profile changed'
    Reject { & $archive -ProfileDirectory $live -Backup (Join-Path $live 'nested') -Offline } 'nested destination accepted'
    Check (!(Test-Path -LiteralPath $registry)) 'temporary registry key unexpectedly written'
    Write-Output 'PASS CN-11: correction, script/setting isolation, decay, custom words, offline round trip and rejection paths'
} finally {
    if ((Resolve-Path -LiteralPath $root).Path -eq $root -and (Split-Path $root -Parent) -eq $temp -and
        (Split-Path $root -Leaf) -eq $id -and $id -match '^harukoto-cn11-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
