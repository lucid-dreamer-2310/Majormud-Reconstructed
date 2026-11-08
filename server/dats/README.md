# Runtime data

`v1.11p/` contains the fourteen SQLite tables the reconstructed module loads at
runtime, plus its conversion manifest and small external text assets. The host
requires this directory through `--dat-dir`.

The original DAT files are intentionally not part of this public runtime
repository. The Windows-only [conversion tool](../tools/dat_converter/README.md)
can create a fresh SQLite directory from an authorized DAT set. Release archives
include this converted runtime directory so they can start immediately after
extraction.
