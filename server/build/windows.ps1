param(
    [string]$BuildDirectory = 'build/windows',
    [int]$Jobs = 4
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$output = [System.IO.Path]::GetFullPath((Join-Path $repoRoot $BuildDirectory))
cmake -S (Join-Path $repoRoot 'server') -B $output -G Ninja `
    -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build $output --parallel $Jobs
exit $LASTEXITCODE
