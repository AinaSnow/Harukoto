#requires -Version 7.0
# Compile only the production view and its offscreen checks in a private directory.
param([ValidateSet('All','Layout','Frame')][string]$Only = 'All')
$ErrorActionPreference = 'Stop'
$windows = Split-Path $PSScriptRoot
$folder = Join-Path ([IO.Path]::GetTempPath()) ('harukoto-perf07-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $folder | Out-Null
try {
    $compiler = Join-Path $env:WINDIR 'Microsoft.NET/Framework/v4.0.30319/csc.exe'
    $wpf = Join-Path (Split-Path $compiler) 'WPF'
    $references = 'WindowsBase','PresentationCore','PresentationFramework','UIAutomationTypes' |
        ForEach-Object { '/reference:' + (Join-Path $wpf "$_.dll") }
    $sources = 'CandidatePayload.cs','CandidateLayout.cs','LayoutOptions.cs','CandidateView.cs','CandidateTheme.cs' |
        ForEach-Object { Join-Path $windows $_ }
    $xaml = Join-Path $windows 'CandidateWindow.xaml'
    foreach ($part in 'Layout','Frame') {
        if ($Only -ne 'All' -and $Only -ne $part) { continue }
        $name = "Perf07${part}Tests"
        $exe = Join-Path $folder "$name.exe"
        try {
            & $compiler /nologo /target:exe /out:$exe $references /reference:System.Xaml.dll "/resource:$xaml,CandidateWindow.xaml" $sources (Join-Path $PSScriptRoot "$name.cs")
            if ($LASTEXITCODE) { throw "PERF-07 $part test build failed." }
            & $exe
            if ($LASTEXITCODE) { throw "PERF-07 $part checks failed." }
        } finally {
            if (Test-Path -LiteralPath $exe -PathType Leaf) { Remove-Item -LiteralPath $exe }
        }
    }
} finally {
    [IO.Directory]::Delete($folder, $false)
}
