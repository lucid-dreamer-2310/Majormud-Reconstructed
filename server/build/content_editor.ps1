param(
    [string]$OutputDirectory = 'build/content-editor'
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$project = Join-Path $repoRoot 'server\tools\content_editor\MajorMUD.ContentEditor.csproj'
$output = [System.IO.Path]::GetFullPath((Join-Path $repoRoot $OutputDirectory))

dotnet publish $project --configuration Release --runtime win-x64 --self-contained true `
    -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true `
    -p:DebugType=None -p:DebugSymbols=false --output $output

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "Created $output\MajorMUD Content Editor.exe"
