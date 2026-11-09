param([string]$StateDir, [string]$DataDir, [switch]$Build)
$ErrorActionPreference = 'Stop'
$clientRoot = $PSScriptRoot
$repoRoot = Split-Path -Parent $clientRoot
$clientExe = Join-Path $repoRoot 'build\client-wpf\Wayfarer.exe'
$clientStamp = Join-Path $repoRoot 'build\client-wpf\.build-stamp'
$needsBuild = $Build -or -not (Test-Path -LiteralPath $clientExe)
if (-not $needsBuild) {
    $binaryTime = if (Test-Path -LiteralPath $clientStamp) { (Get-Item -LiteralPath $clientStamp).LastWriteTimeUtc } else { [DateTime]::MinValue }
    $newerSource = Get-ChildItem -LiteralPath $clientRoot -Recurse -File |
        Where-Object { $_.FullName -notmatch '\\(bin|obj)\\' -and $_.Extension -in '.cs','.xaml','.csproj','.props' -and $_.LastWriteTimeUtc -gt $binaryTime } |
        Select-Object -First 1
    $needsBuild = $null -ne $newerSource
}
if ($needsBuild) { & (Join-Path $clientRoot 'build.ps1') }
$clientArguments = @()
if ($StateDir) { $clientArguments += @('--state-dir', $StateDir) }
if ($DataDir) { $clientArguments += @('--data-dir', $DataDir) }
& $clientExe @clientArguments
