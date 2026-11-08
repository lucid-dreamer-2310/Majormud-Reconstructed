# Runtime data

`v1.11p/` contains the fourteen SQLite tables the reconstructed module loads at
runtime, plus its conversion manifest and small external text assets. The host
requires this directory through `--dat-dir`.

The original DAT files and their conversion tools are intentionally not part of
this public runtime repository. Release archives include this converted runtime
directory so they can start immediately after extraction.
