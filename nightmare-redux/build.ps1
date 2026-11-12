# Stages Nightmare Redux for release: the editor from its upstream repository, the 32-bit SQLite
# WBTRV32 driver built from source, and the setup script. Package the staged folder with
#   python server/build/package_release.py windows-nightmare-redux --tag vX.Y.Z --bin-dir <OutputDirectory>
[CmdletBinding()]
param(
    [string]$OutputDirectory = 'build\nightmare-redux',
    [string]$WorkDirectory = 'build\nightmare-redux-work',
    [string]$MSBuild = ''
)
$ErrorActionPreference = 'Stop'

$NmrRepository = 'https://github.com/syntax53/Nightmare-Redux.git'
$NmrCommit = 'e195ef8a8b20eede525dcc903325bc5e69dcc61a'       # branch v184, Nightmare Redux v1.8.4
$DriverRepository = 'https://github.com/mbbsemu/wbtrv32.git'
$DriverCommit = 'c357abcbbc940a31c6077f45981c092524d8c233'    # same revision that converted server/dats

# Files taken from Nightmare Redux unchanged. The Pervasive Btrieve engine (WBTRV32.DLL, W32MKDE.EXE,
# W32MKRC.DLL, W32MKSET.DLL) is deliberately left out and replaced by the SQLite driver.
$NmrFiles = @(
    'nightmare_redux.exe', 'NMRTaskBar.ocx', 'exlimiter.ocx', 'PAln32.dll', 'lltmmudxp.dll',
    'ability.mdb', 'license.txt', 'readme.rtf'
)

function Get-Checkout([string]$Repository, [string]$Commit, [string]$Path)
{
    if (-not (Test-Path (Join-Path $Path '.git')))
    {
        git clone --quiet $Repository $Path
        if ($LASTEXITCODE -ne 0) { throw "git clone $Repository failed" }
    }
    git -C $Path fetch --quiet origin $Commit
    git -C $Path checkout --quiet --force $Commit
    if ($LASTEXITCODE -ne 0) { throw "git checkout $Commit failed" }
}

if (-not $MSBuild)
{
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $MSBuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' |
        Select-Object -First 1
    if (-not $MSBuild) { throw 'MSBuild not found; install Visual Studio 2022 with the C++ workload' }
}

New-Item -ItemType Directory -Force $WorkDirectory | Out-Null
$nmr = Join-Path $WorkDirectory 'Nightmare-Redux'
$driver = Join-Path $WorkDirectory 'wbtrv32'
Get-Checkout $NmrRepository $NmrCommit $nmr
Get-Checkout $DriverRepository $DriverCommit $driver

$solution = Join-Path $driver 'vstudio\vstudio.sln'
foreach ($target in 'btrieve_driver', 'wbtrv32')
{
    & $MSBuild $solution "/t:$target" /p:Configuration=Release /p:Platform=x86 /p:PlatformToolset=v143 /m /verbosity:minimal
    if ($LASTEXITCODE -ne 0) { throw "MSBuild $target failed" }
}

if (Test-Path $OutputDirectory) { Remove-Item -Recurse -Force $OutputDirectory }
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
foreach ($name in $NmrFiles) { Copy-Item (Join-Path $nmr $name) $OutputDirectory }
Copy-Item (Join-Path $nmr 'README.md') (Join-Path $OutputDirectory 'NMR-CHANGELOG.md')
Copy-Item (Join-Path $driver 'bin\wbtrv32\Win32\Release\wbtrv32.dll') $OutputDirectory
Copy-Item (Join-Path $driver 'LICENSE') (Join-Path $OutputDirectory 'wbtrv32-LICENSE.txt')
Copy-Item (Join-Path $PSScriptRoot 'Setup-NightmareRedux.ps1') $OutputDirectory
Write-Host "Staged Nightmare Redux in $OutputDirectory"
