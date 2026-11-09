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
.\wgserver.exe --dll .\wccmmud.dll --dat-dir .\dats\v1.11p --bind 127.0.0.1 --port 2323
```

Prebuilt Windows and Linux archives are prepared by the manual release
workflow. They contain the host, module, converted runtime tables and required
runtime libraries, so players do not need a compiler or SDK. The Windows archive
also contains the Wayfarer client and the offline content editor. Extract an
archive and run the command in its `README.txt`.

The original Worldgroup server, original DLL, original DAT files, reverse
engineering evidence, and test captures are deliberately kept out of this
public runtime repository. Development and behavior-reconstruction work
continues in the separate MajorMUD repository.

## Build from source

See [REBUILD_AND_RELEASE.md](REBUILD_AND_RELEASE.md) for Windows, Linux, Docker
and macOS build instructions, packaging, and release workflow details.

## Repository layout

- `server/game/majormud/native/` — reconstructed game methods.
- `server/game/majormud/runtime/` — runtime adapter and module ABI.
- `server/wgs/` — the WGS-compatible TCP host.
- `server/dats/v1.11p/` — converted runtime game tables.
- `server/build/` — platform build and release packaging scripts.
- `server/tools/` — verified DAT-to-SQLite conversion tooling.
- `server/tools/content_editor/` — Windows WPF editor for runtime items and known monsters.
- `client/` — Wayfarer Windows WPF client, terminal parser, atlas, and local checks.
- `status/` — published reconstruction-method inventory and coverage snapshot.

## Reconstruction status

This is a playable, in-progress compatibility runtime—not the original
Worldgroup server or original MajorMUD DLL. It currently provides an x64 WGS
host, reconstructed game module, converted V1.11p runtime tables, Windows
content editor, and Wayfarer client.

As of 2026-11-08, the private reconstruction ledger records **595 of 803 DLL
methods verified (74.1%)** and **208 methods still draft**.

**Native method verification:** `595 / 803` — `[███████████████░░░░░] 74.1%`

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
