# One-time setup for the content editor (Nightmare Redux on the converted SQLite game tables).
#  1. Downloads Microsoft's Visual Basic 6.0 SP6 Cumulative Update from microsoft.com, checks its hash
#     and signature, and extracts the four VB6 controls the editor needs (nothing is installed).
#  2. Registers the editor's controls with the 32-bit regsvr32 (needs administrator rights).
#  3. Prepares the data folder and writes settings.ini.
[CmdletBinding()]
param(
    [string]$DataDirectory = (Join-Path $PSScriptRoot 'dats\v1.11p'),
    [switch]$NoPause
)
$ErrorActionPreference = 'Stop'

$MsiUrl = 'https://download.microsoft.com/download/5/6/3/5635d6a9-885e-4c80-a2e7-8a7f4488fbf1/VB60SP6-KB2708437-x86-ENU.msi'
$MsiSha256 = '350602B2E084B39C97D1394C8594B18E41EF622315D4A9635C5E8EA6AA977B5E'
$MicrosoftControls = 'mscomctl.OCX', 'TabCtl32.Ocx', 'ComDlg32.OCX', 'msstdfmt.dll'
$EditorControls = 'NMRTaskBar.ocx', 'exlimiter.ocx', 'PAln32.dll'
$DataDirectory = [IO.Path]::GetFullPath($DataDirectory)

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator))
{
    $arguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"",
        '-DataDirectory', "`"$DataDirectory`"")
    if ($NoPause) { $arguments += '-NoPause' }
    $process = Start-Process powershell -Verb RunAs -Wait -PassThru -ArgumentList $arguments
    exit $process.ExitCode
}

try
{
    # 1. Microsoft VB6 controls
    $missing = $MicrosoftControls | Where-Object { -not (Test-Path (Join-Path $PSScriptRoot $_)) }
    if ($missing)
    {
        $work = Join-Path ([IO.Path]::GetTempPath()) ('content-editor-' + [Guid]::NewGuid())
        New-Item -ItemType Directory $work | Out-Null
        $msi = Join-Path $work 'VB60SP6-KB2708437-x86-ENU.msi'
        Write-Host 'Downloading the Visual Basic 6.0 SP6 Cumulative Update from microsoft.com'
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -UseBasicParsing -Uri $MsiUrl -OutFile $msi
        if ((Get-FileHash $msi -Algorithm SHA256).Hash -ne $MsiSha256) { throw 'Downloaded MSI hash mismatch' }
        $signature = Get-AuthenticodeSignature $msi
        if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O=Microsoft Corporation')
        {
            throw 'Downloaded MSI is not validly signed by Microsoft'
        }
        $extract = Join-Path $work 'x'
        $p = Start-Process msiexec -Wait -PassThru -ArgumentList '/a', "`"$msi`"", '/qn', "TARGETDIR=`"$extract`""
        if ($p.ExitCode -ne 0) { throw "MSI extraction failed ($($p.ExitCode))" }
        foreach ($name in $MicrosoftControls) { Copy-Item (Join-Path $extract "SYSTEM\$name") $PSScriptRoot }
        Remove-Item -Recurse -Force $work
    }

    # 2. Register controls (32-bit)
    $regsvr32 = Join-Path $env:SystemRoot 'SysWOW64\regsvr32.exe'
    foreach ($name in $MicrosoftControls + $EditorControls)
    {
        $p = Start-Process $regsvr32 -Wait -PassThru -ArgumentList '/s', "`"$(Join-Path $PSScriptRoot $name)`""
        if ($p.ExitCode -ne 0) { throw "regsvr32 $name failed ($($p.ExitCode))" }
        Write-Host "Registered $name"
    }

    # 3. Data folder. The editor checks that .dat files exist; the SQLite driver reads the .db beside each one.
    # A .dat NEWER than its .db makes the driver discard the .db and reconvert from the .dat, so each
    # placeholder is empty and dated 2000-01-01. A real (non-empty) .dat is never touched.
    $databases = Get-ChildItem $DataDirectory -Filter '*.db'
    if ($databases.Count -eq 0) { throw "No .db files in $DataDirectory" }
    foreach ($db in $databases)
    {
        $dat = [IO.Path]::ChangeExtension($db.FullName, '.dat')
        if ((Test-Path $dat) -and (Get-Item $dat).Length -gt 0)
        {
            Write-Warning "$dat is a real Btrieve file; remove it or the driver may replace $($db.Name) from it"
            continue
        }
        if (-not (Test-Path $dat)) { New-Item -ItemType File $dat | Out-Null }
        (Get-Item $dat).LastWriteTime = [datetime]'2000-01-01'
    }
    $letters = ($databases | Where-Object Name -Match '^w(..)race2\.db$' | Select-Object -First 1).Name
    $letters = if ($letters) { $letters.Substring(1, 2) } else { 'cc' }

    $ini = Join-Path $PSScriptRoot 'settings.ini'
    if (-not (Test-Path $ini))
    {
        $lines = '[Settings]', 'FirstRun=1', "WGPath=$DataDirectory\", "DatCallLetters=$letters", 'eDatFileVersion=9'
        Set-Content -Path $ini -Value $lines -Encoding ASCII
    }
    Write-Host "Setup complete. Run nightmare_redux.exe; it edits the tables in $DataDirectory."
}
catch
{
    Write-Host "Setup failed: $_" -ForegroundColor Red
    if (-not $NoPause) { Read-Host 'Press Enter to close' }
    exit 1
}
if (-not $NoPause) { Read-Host 'Press Enter to close' }
