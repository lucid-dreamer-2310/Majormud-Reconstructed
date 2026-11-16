# MajorMUD Reconstructed

This repository contains the reconstructed x64 MajorMUD game module and its
small WGS-compatible TCP host. Build outputs are `wgserver` and `wccmmud`.
For a source checkout, run every build, conversion and packaging command from
the repository root. Follow [REBUILD_AND_RELEASE.md](REBUILD_AND_RELEASE.md)
to build the WGS host and game module. For a prebuilt release archive, extract
it and run the command in its `README.txt` from the extracted archive directory.

After a source build, start the host with the reconstructed module and bundled
converted game tables:

```powershell
.\wgserver.exe --dll .\wccmmud.dll --dat-dir .\dats\v1.11p --settings .\gameplay.ini --server .\server.json `
  --splash .\branding\splash.ans --menu .\branding\menu.json --bind 127.0.0.1 --port 2323
```

`gameplay.ini` holds the game settings ([reference](server/config/gameplay-settings.md)). `server.json` holds
the board's name and its account rules. Callers log on as on Worldgroup 3.3: their User-ID and password, or `new`
to sign up with Worldgroup's gender, User-ID and password questions ([reference](server/config/server-settings.md)). The `branding`
folder holds the board's splash screen, shown after login, and a small menu tree (MajorMUD and Exit) that callers
see before the game; edit them to brand your board ([how](server/config/branding/README.md)). The release's
`gameplay.ini` turns on `show_main_menu`, so after login players see the original MajorMUD entry screen
with its version line and `[MAJORMUD]:` prompt. In a source checkout these files are under `server/config`.

Prebuilt Windows and Linux archives are prepared by the manual release
workflow. They contain the host, module, converted runtime tables and required
runtime libraries, so players do not need a compiler or SDK. Extract an
archive and run the command in its `README.txt`.

The original Worldgroup server, original DLL, original DAT files, reverse
engineering evidence, and test captures are deliberately kept out of this
public runtime repository. Development and behavior-reconstruction work
continues in the separate MajorMUD repository.

## Build from source

See [REBUILD_AND_RELEASE.md](REBUILD_AND_RELEASE.md) for Windows, Linux, Docker
and macOS build instructions, packaging, and release workflow details.

The C++ layout and naming rules are in [CODING-STANDARD.md](CODING-STANDARD.md).

## Repository layout

- `server/game/majormud/native/` — reconstructed game methods.
- `server/game/majormud/runtime/` — runtime adapter and module ABI.
- `server/wgs/` — the WGS-compatible TCP host.
- `server/dats/v1.11p/` — converted runtime game tables.
- `server/build/` — platform build and release packaging scripts.
- `server/tools/` — verified DAT-to-SQLite conversion tooling.
- `nightmare-redux/` — Nightmare Redux, syntax53's MajorMUD database editor, packaged for the SQLite tables; see [nightmare-redux/README.md](nightmare-redux/README.md).
- `status/` — published reconstruction-method inventory and coverage snapshot.

## Reconstruction status

This is a playable, in-progress compatibility runtime—not the original
Worldgroup server or original MajorMUD DLL. It currently provides an x64 WGS
host, reconstructed game module, and converted V1.11p runtime tables.

As of 2026-11-11, the private reconstruction ledger records **all 803 DLL
methods verified (100%)**.

**Native method verification:** `803 / 803` — `[████████████████████] 100%`

The [published method-status inventory](status/README.md) lists every verified
and still-draft native method. This is the conservative native-method coverage
measure: it is not a percentage of gameplay completeness, an estimate of
remaining time, or a guarantee that every caller and host integration path has
been exercised. Remaining work focuses on original-behavior comparisons,
incomplete callers, and runtime integration.

The public runtime repository intentionally excludes the original DLL,
Worldgroup files, original DATs, private evidence, credentials, and captures.
Use the release notes and issue tracker for public-facing changes and known
runtime limitations.

The reconstructed runtime remains an in-progress compatibility implementation.
