param([switch]$FrameworkDependent)
$ErrorActionPreference = 'Stop'
$clientRoot = $PSScriptRoot
$repoRoot = Split-Path -Parent $clientRoot
$clientOutput = Join-Path $repoRoot 'build\client-wpf'
if (-not (Get-Command dotnet -ErrorAction SilentlyContinue)) {
    throw 'Install the .NET 9 SDK to build, or use an already published build\client-wpf\Wayfarer.exe.'
}
$selfContained = if ($FrameworkDependent) { 'false' } else { 'true' }
& dotnet publish (Join-Path $clientRoot 'Wayfarer.Wpf\Wayfarer.Wpf.csproj') `
    -c Release -r win-x64 --self-contained $selfContained `
    -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true `
    -o $clientOutput --nologo
if ($LASTEXITCODE -ne 0) { throw 'Wayfarer build failed.' }
Set-Content -LiteralPath (Join-Path $clientOutput '.build-stamp') -Value ([DateTime]::UtcNow.ToString('O'))
Write-Output "Published C# WPF client: $clientOutput\Wayfarer.exe"
