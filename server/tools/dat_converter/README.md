# Convert MajorMUD DAT files

`convert.py` turns a directory of Btrieve V5/V6 `.dat` files into the SQLite
tables used by the reconstructed runtime. It uses the open-source
[MBBSEmu WBTRV32](https://github.com/mbbsemu/wbtrv32) driver at revision
`c357abcbbc940a31c6077f45981c092524d8c233`.

The converter is Windows-only because the driver exposes the Windows BTRCALL
ABI. It needs Python 3, Git, and Visual Studio 2022 Build Tools with the C++
workload. It downloads and builds the driver in ignored `build/tools/wbtrv32/`;
the driver and original DAT files are never committed to this repository.

Before running the downloaded `Convert-MajorMudDats.ps1`, unblock it in File
Explorer: right-click the file, choose **Properties**, select **Unblock** in the
**Security** section of the **General** tab, then choose **Apply**.

Every command in this guide assumes the current directory is the repository
root. Run:

```powershell
.\server\tools\Convert-MajorMudDats.ps1 `
  -DatDirectory 'C:\path\to\MajorMUD\DAT Files V1.11p' `
  -OutputDirectory build\converted-v111p
```

The output path must be new or empty and must be outside the source DAT
directory. The tool only reads the source files. It copies each DAT into a
temporary output subdirectory because WBTRV32 writes SQLite beside the opened
file, verifies the copied SHA-256, Btrieve record count, SQLite record count,
page size and `PRAGMA integrity_check`, then publishes only the `.db` files and
`conversion-manifest.json` on complete success.

Use `-RebuildDriver` to rebuild the pinned WBTRV32 driver. To start the server
with converted data, pass the resulting directory to `wgserver --dat-dir`.

The conversion preserves logical record payload bytes. It does not prove every
original Btrieve behavior, including all key-order and deleted-record cases.
