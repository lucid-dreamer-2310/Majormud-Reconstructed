[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$DatDirectory,

    [Parameter(Mandatory)]
    [string]$OutputDirectory,

    [string]$ToolsDirectory = 'build/tools',

    [switch]$RebuildDriver
)

$ErrorActionPreference = 'Stop'

if ($env:OS -ne 'Windows_NT')
{
    throw 'The WBTRV32 converter driver currently requires Windows.'
}

$revision = 'c357abcbbc940a31c6077f45981c092524d8c233'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))

function Resolve-RepositoryPath
{
    param([string]$Path)

    if ([System.IO.Path]::IsPathRooted($Path))
    {
        return [System.IO.Path]::GetFullPath($Path)
    }

    return [System.IO.Path]::GetFullPath((Join-Path $repoRoot $Path))
}

function Find-MSBuild
{
    $command = Get-Command MSBuild.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($command)
    {
        return $command.Source
    }

    $candidates = @(
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe'),
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'),
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe'),
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe')
    )
    foreach ($candidate in $candidates)
    {
        if (Test-Path -LiteralPath $candidate -PathType Leaf)
        {
            return $candidate
        }
    }

    throw 'MSBuild 2022 was not found. Install Visual Studio Build Tools with C++ build tools.'
}

$sourceDirectory = Resolve-RepositoryPath $DatDirectory
$destinationDirectory = Resolve-RepositoryPath $OutputDirectory
$toolDirectory = Resolve-RepositoryPath $ToolsDirectory
$converter = Join-Path $PSScriptRoot 'dat_converter\convert.py'

if (!(Test-Path -LiteralPath $sourceDirectory -PathType Container))
{
    throw "DAT directory does not exist: $sourceDirectory"
}
if (!(Test-Path -LiteralPath $converter -PathType Leaf))
{
    throw "Converter script is missing: $converter"
}

$driverRepository = Join-Path $toolDirectory 'wbtrv32'
$driver = Join-Path $driverRepository 'bin\wbtrv32\x64\Release\wbtrv32.dll'
if ($RebuildDriver -or !(Test-Path -LiteralPath $driver -PathType Leaf))
{
    if (!(Test-Path -LiteralPath $driverRepository))
    {
        New-Item -ItemType Directory -Force -Path $toolDirectory | Out-Null
        & git clone https://github.com/mbbsemu/wbtrv32.git $driverRepository
        if ($LASTEXITCODE -ne 0)
        {
            throw 'Unable to download the WBTRV32 source.'
        }
    }
    if (!(Test-Path -LiteralPath (Join-Path $driverRepository '.git') -PathType Container))
    {
        throw "WBTRV32 directory is not a Git checkout: $driverRepository"
    }

    & git -C $driverRepository fetch --tags origin
    if ($LASTEXITCODE -ne 0)
    {
        throw 'Unable to refresh the WBTRV32 source.'
    }
    & git -C $driverRepository checkout --detach $revision
    if ($LASTEXITCODE -ne 0)
    {
        throw "Unable to select WBTRV32 revision $revision."
    }

    $msbuild = Find-MSBuild
    $solution = Join-Path $driverRepository 'vstudio\vstudio.sln'
    $buildArguments = @(
        '/p:Configuration=Release',
        '/p:Platform=x64',
        '/p:PlatformToolset=v143',
        '/m',
        '/verbosity:minimal'
    )
    foreach ($target in @('btrieve_driver', 'wbtrv32'))
    {
        & $msbuild $solution "/t:$target" @buildArguments
        if ($LASTEXITCODE -ne 0)
        {
            throw "WBTRV32 target $target failed."
        }
    }
}

if (!(Test-Path -LiteralPath $driver -PathType Leaf))
{
    throw "WBTRV32 driver was not built: $driver"
}

$python = Get-Command python -ErrorAction SilentlyContinue | Select-Object -First 1
if (!$python)
{
    throw 'Python 3 was not found. Install Python and make the python command available.'
}

$converterArguments = @(
    '--dat-dir',
    $sourceDirectory,
    '--out',
    $destinationDirectory,
    '--driver-dll',
    $driver,
    '--driver-revision',
    $revision
)
& $python.Source $converter @converterArguments
exit $LASTEXITCODE
