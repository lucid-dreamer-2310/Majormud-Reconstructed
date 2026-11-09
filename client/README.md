# Wayfarer

Wayfarer is the Windows WPF client for the reconstructed MajorMUD server. It
provides a CP437/ANSI terminal, saved connection profiles, Windows Credential
Manager password storage, per-server SQLite atlas data, map tiles, route
planning, and opt-in combat assistance.

The client is separate from the server: it connects using ordinary TCP and can
be pointed at another compatible host from its profile dialog.

## Run it locally

All commands start at the repository root. Build and start the reconstructed
server first:

```powershell
.\server\build\windows.ps1 -BuildDirectory build\windows
.\build\windows\wgserver.exe --dll .\build\windows\wccmmud.dll `
  --dat-dir .\server\dats\v1.11p --bind 127.0.0.1 --port 2323
```

In another PowerShell window, build and start Wayfarer:

```powershell
.\client\build.ps1
.\client\launch.ps1
```

The first profile targets the reconstructed server at `127.0.0.1:2323`. The
reconstructed login is a local test harness rather than a Worldgroup account
service, so use test credentials. Wayfarer stores no password in its profile
JSON; a saved password stays in Windows Credential Manager.

`client\build.ps1` creates a self-contained `build\client-wpf\Wayfarer.exe`.
No .NET runtime is required to run that published executable. Double-click
`client\launch.cmd` to build as needed and launch the client.

## Content and state

Wayfarer loads its optional world atlas from `server\dats\v1.11p`. It records
profiles and atlas state under `state\client` for a source checkout, or under
`%LOCALAPPDATA%\Wayfarer` for a copied executable. Pass `--state-dir` or
`--data-dir` to `client\launch.ps1` to override either location.

Atlas imports read converted SQLite data without modifying the game tables.
Room-tile artwork, landmarks, classifications, and profile settings are local
client state. See [ROOM_TILES.md](ROOM_TILES.md) for map-tile details.

## Verification

```powershell
dotnet build .\client\Wayfarer.sln -c Release
dotnet run --project .\client\Wayfarer.Verify -c Release -- --unit
```

The unit suite covers terminal parsing, profiles, atlas import, routes,
credentials, capture redaction, and local rendering where a Windows display is
available. The optional `--live` check starts a local reconstructed server and
requires an already built `build\windows` server output.

Wayfarer is Windows-only because its desktop interface is WPF. Its terminal
parser and TCP core remain separate .NET assemblies.
