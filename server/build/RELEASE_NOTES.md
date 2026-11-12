# MajorMUD Reconstructed

This release contains the reconstructed x64 game module, the WGS-compatible
TCP host, and the converted game tables required at runtime. It does not
contain the original Worldgroup server or original MajorMUD DLL.

Extract the archive and follow `README.txt`. The reconstructed runtime is an
in-progress compatibility implementation.

The `majormud-content-editor-windows-x86` archive is a Windows content editor:
Nightmare Redux v1.8.4 by syntax53 and contributors
(<https://github.com/syntax53/Nightmare-Redux>), unmodified, running on the
converted SQLite tables through MBBSEmu's open-source WBTRV32 driver. Special
thanks to syntax53. See `CONTENT-EDITOR.md` in the archive for setup and the
list of what was changed.
