# Nightmare Redux

**Nightmare Redux v1.8.4** by syntax53, the long-standing MajorMUD database editor, is packaged
here to run on this project's converted SQLite game tables instead of Btrieve DAT files.

## Special thanks

Special thanks to **syntax53**, author and maintainer of Nightmare Redux, and to everyone who has
contributed to it over the years (its changelog credits Ghaleon, Fujin and others). Nightmare Redux
is their work; this project only packages it to run on the converted tables.

Original repository: <https://github.com/syntax53/Nightmare-Redux> (branch `v184`, commit
`e195ef8a8b20eede525dcc903325bc5e69dcc61a`).

The SQLite driver is MBBSEmu's [WBTRV32 replacement](https://github.com/mbbsemu/wbtrv32), the same
revision (`c357abcbbc940a31c6077f45981c092524d8c233`) that produced `server/dats/v1.11p`.

## What was changed

Nightmare Redux itself is **not modified**: the editor executable, its controls and its data files
are the upstream v1.8.4 files byte for byte. The changes are all in what surrounds it:

| Change | Why |
| --- | --- |
| Pervasive's `WBTRV32.DLL`, `W32MKDE.EXE`, `W32MKRC.DLL` and `W32MKSET.DLL` removed | The Btrieve engine is no longer needed. |
| 32-bit `wbtrv32.dll` built from MBBSEmu's open-source driver added | Same `BTRCALL` interface; reads and writes the `.db` tables. Nightmare Redux loads it from its own folder. |
| Converted V1.11p tables bundled under `dats\v1.11p` | Ready-to-edit data, identical to the server release. |
| `Setup-NightmareRedux.ps1` added | Gets Microsoft's VB6 controls, registers controls, prepares the data folder and `settings.ini` (below). |
| Empty `.dat` placeholder beside each `.db`, dated 2000-01-01 | Nightmare Redux refuses to start unless `w??race2.dat` and `w??clas2.dat` exist. The driver discards a `.db` whose `.dat` is newer, so the placeholders must stay older than the tables. |
| `settings.ini` written for V1.11p, call letters `cc`, data folder `dats\v1.11p` | Skips the first-run prompts. |
| Microsoft VB6 controls (`mscomctl.ocx`, `TabCtl32.ocx`, `ComDlg32.ocx`, `msstdfmt.dll`) downloaded at setup | Not redistributed: setup fetches Microsoft's signed VB6 SP6 Cumulative Update from microsoft.com, checks its hash and signature, and extracts the four files without installing anything. |
| Upstream `README.md` included as `NMR-CHANGELOG.md` | Keeps the full Nightmare Redux history and credits. |

## Setup

1. Extract the `majormud-nightmare-redux-windows-x86` archive to a permanent folder (controls are
   registered from there).
2. Unblock and run `Setup-NightmareRedux.ps1`. It asks for administrator rights once, for `regsvr32`.
3. Run `nightmare_redux.exe`.

To edit another converted table set, run `Setup-NightmareRedux.ps1 -DataDirectory <folder>` after
deleting `settings.ini`. Never put a real Btrieve `.dat` next to a converted `.db`: the driver may
replace the table from it.

## Verified

On 2026-11-11, with the converted V1.11p tables: Nightmare Redux v1.8.4 started and opened the item,
room, monster, textblock, action, class, race, shop, spell and message editors with the expected
records. Saving an item weight change wrote exactly that byte; reverting it left all 14 tables
record-for-record identical to `server/dats/v1.11p`. Insert, delete, import/export, merge and MME
export were not exercised.

## Building the package

Needs Git and Visual Studio 2022 with the C++ workload. From the repository root:

```powershell
.\nightmare-redux\build.ps1 -OutputDirectory build\nightmare-redux
python server/build/package_release.py windows-nightmare-redux --tag v0.1.0 --bin-dir build/nightmare-redux --output-dir build/dist
```
