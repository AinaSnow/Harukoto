#requires -Version 7.0
# CN-11: an offline copy of the current learning journals and manual word table.
# Deliberately no default profile, no archive-supplied paths and no overwrite mode.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateNotNullOrEmpty()][string]$ProfileDirectory,
    [Parameter(Mandatory, ParameterSetName='Backup')][ValidateNotNullOrEmpty()][string]$Backup,
    [Parameter(Mandatory, ParameterSetName='Restore')][ValidateNotNullOrEmpty()][string]$Restore,
    [switch]$Offline
)

$ErrorActionPreference = 'Stop'
if (!$Offline) { throw '请先退出使用晴词的程序和词库工具，确认不再写入后加 -Offline。' }
$restoring = $PSCmdlet.ParameterSetName -eq 'Restore'
# SelectionMemory.h: MaxFile and UserWordModel::MaxFile.
$limits = [ordered]@{
    'selection-memory.tsv' = 4MB
    'selection-memory-words.tsv' = 4MB
    'selection-memory-user.tsv' = 2MB
}
$manifest = 'Harukoto-CN11.sha256'

function Local-Path([string]$Value) {
    # Resolve relative paths against PowerShell's location, not the process current directory.
    $full = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Value)
    if ($full -notmatch '^[a-z]:\\' -or $full.Substring(2).Contains(':')) { throw '请使用本机文件夹路径。' }
    $drive = [IO.DriveInfo]::new([IO.Path]::GetPathRoot($full))
    if ($drive.DriveType -eq [IO.DriveType]::Network) { throw '仅支持本地文件夹，不向网络盘写入学习数据。' }
    return [IO.Path]::TrimEndingDirectorySeparator([IO.Path]::GetFullPath($full))
}

function Check-Folder([string]$Folder) {
    for ($item = [IO.DirectoryInfo]::new($Folder); $null -ne $item; $item = $item.Parent) {
        if (!$item.Exists -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw '源目录和目标父目录必须已存在，且不能经过链接或联接点。'
        }
    }
}

function Get-Members([string]$Folder, [bool]$IsBackup) {
    $names = @()
    foreach ($file in [IO.DirectoryInfo]::new($Folder).EnumerateFileSystemInfos()) {
        if ($limits.Contains($file.Name) -or ($IsBackup -and $file.Name -eq $manifest)) {
            if ($file.Attributes -band ([IO.FileAttributes]::ReparsePoint -bor [IO.FileAttributes]::Directory)) {
                throw '学习数据及清单必须是普通文件。'
            }
            if ($file.Name -in $names) { throw '发现同名文件。' }
            $names += $file.Name
        } elseif ($IsBackup) { throw '备份目录含有清单之外的文件。' }
    }
    if ($IsBackup -and $manifest -notin $names) { throw '缺少晴词备份清单。' }
    # Canonical order. Never take a path from a manifest or archive.
    foreach ($name in $limits.Keys) { if ($name -in $names) { $name } }
}

function Get-Manifest([string]$Folder, [string[]]$Names) {
    $lines = @('Harukoto-CN11-v1')
    foreach ($name in $Names) {
        $path = [IO.Path]::Combine($Folder, $name)
        $length = [IO.FileInfo]::new($path).Length
        if ($length -gt $limits[$name]) { throw "文件超过晴词读取上限：$name" }
        $digest = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
        $lines += "$name $length $digest"
    }
    return ($lines -join [char]10) + [char]10
}

$profilePath = Local-Path $ProfileDirectory
if ($restoring) { $source = Local-Path $Restore; $destination = $profilePath }
else { $source = $profilePath; $destination = Local-Path $Backup }
$parent = [IO.Path]::GetDirectoryName($destination)
if (!$parent -or (Test-Path -LiteralPath $destination)) { throw '目标必须是尚不存在的新目录，不覆盖现有数据。' }
Check-Folder $source
Check-Folder $parent
if ($destination.StartsWith($source.TrimEnd([char]92) + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw '目标目录不能放在源目录中。'
}

$names = @(Get-Members $source $restoring)
if (!$names.Count) { throw '找不到可以备份或恢复的学习数据。' }
$handles = [Collections.Generic.List[IO.FileStream]]::new()
$stage = $null
try {
    # Pin all present members before reading any one of them. Refuse an open
    # writer; offline use is still required because absent files cannot be locked.
    $members = $names
    if ($restoring) { $members += $manifest }
    foreach ($name in $members) {
        $handles.Add([IO.File]::Open([IO.Path]::Combine($source, $name), 'Open', 'Read', 'Read'))
    }
    $expected = Get-Manifest $source $names
    if ($restoring) {
        $index = [IO.Path]::Combine($source, $manifest)
        if ([IO.FileInfo]::new($index).Length -ne $expected.Length -or
            [IO.File]::ReadAllText($index, [Text.Encoding]::ASCII) -cne $expected) {
            throw '清单与备份内容不一致。'
        }
    }
    $temp = [IO.Path]::Combine($parent, '.cn11-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temp -ErrorAction Stop | Out-Null
    $stage = $temp
    # Copy only the validated primary streams. Do not carry over NTFS alternate streams.
    for ($i = 0; $i -lt $names.Count; $i++) {
        $out = [IO.File]::Open([IO.Path]::Combine($stage, $names[$i]), 'CreateNew', 'Write', 'None')
        try { $handles[$i].CopyTo($out); $out.Flush($true) } finally { $out.Dispose() }
    }
    if (!$restoring) {
        [IO.File]::WriteAllText([IO.Path]::Combine($stage, $manifest), $expected, [Text.Encoding]::ASCII)
    }
    $again = @(Get-Members $source $restoring)
    if (($again -join ',') -cne ($names -join ',') -or (Get-Manifest $source $again) -cne $expected -or
        (Get-Manifest $stage $names) -cne $expected) { throw '写入期间数据有变动，未发布任何文件。' }
    # One same-parent rename. If another process created the destination, fail closed.
    [IO.Directory]::Move($stage, $destination)
    $stage = $null
} finally {
    foreach ($handle in $handles) { $handle.Dispose() }
    if ($stage) {
        foreach ($name in ($names + $manifest)) { [IO.File]::Delete([IO.Path]::Combine($stage, $name)) }
        [IO.Directory]::Delete($stage, $false)
    }
}
$action = if ($restoring) { '已恢复' } else { '已备份' }
Write-Output "$action $($names.Count) 个学习数据文件到 $destination。请妥善保管，文件未加密。"
