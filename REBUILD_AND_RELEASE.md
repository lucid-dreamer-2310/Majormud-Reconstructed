# Build and release

Every command in this guide assumes the current directory is the repository
root. Generated output stays under `build/` and is not committed.

## Windows x64

Before running a downloaded PowerShell script, unblock it in File Explorer:
right-click `server\build\windows.ps1`, choose **Properties**, select
**Unblock** in the **Security** section of the **General** tab, then choose
**Apply**. Repeat this for `server\tools\Convert-MajorMudDats.ps1` before using
the DAT converter.

Install CMake 3.20 or newer, Ninja, and an x64 MinGW-w64 compiler, then run:

```powershell
.\server\build\windows.ps1 -BuildDirectory build\windows
```

Start the local host:

```powershell
.\build\windows\wgserver.exe --dll .\build\windows\wccmmud.dll `
  --dat-dir .\server\dats\v1.11p --bind 127.0.0.1 --port 2323
```

## Linux x64

Install CMake 3.20 or newer, Ninja, a C++17 compiler, and SQLite development
headers. On Debian or Ubuntu:

```sh
sudo apt-get update
sudo apt-get install -y cmake g++ libsqlite3-dev ninja-build
bash server/build/linux.sh build/linux
./build/linux/wgserver --dll ./build/linux/wccmmud.so --dat-dir ./server/dats/v1.11p --bind 127.0.0.1 --port 2323
```

## macOS

macOS support is provided by the portable host and module code. Install Xcode
Command Line Tools, CMake, Ninja and SQLite with Homebrew, then run:

```sh
brew install cmake ninja sqlite
bash server/build/macos.sh build/macos
./build/macos/wgserver --dll ./build/macos/wccmmud.dylib --dat-dir ./server/dats/v1.11p --bind 127.0.0.1 --port 2323
```

The macOS packaging workflow is available separately and is not part of the
regular Windows/Linux release run. Its first artifact needs a macOS build host
for verification and code signing before it should be advertised broadly.

## Docker

```sh
docker build -f server/build/Dockerfile -t majormud-reconstructed .
docker run --rm -p 2323:2323 -v majormud-state:/var/lib/majormud majormud-reconstructed
```

## Convert original DAT files

Windows users with an authorized DAT set can use the included converter. It
downloads and builds the pinned open-source WBTRV32 driver, then writes verified
SQLite databases to a new output directory:

```powershell
.\server\tools\Convert-MajorMudDats.ps1 `
  -DatDirectory 'C:\path\to\DAT Files V1.11p' `
  -OutputDirectory build\converted-v111p
```

See [the converter documentation](server/tools/dat_converter/README.md) for
requirements, safety checks and limitations.

## Release archives

The manual **Draft release packages** workflow builds Windows and Linux, checks
the archives, and creates a GitHub draft release from an existing `vX.Y.Z` tag.
It does not run on normal pushes. It produces ZIP archives that contain the
host, reconstructed module, converted tables, manifest, launch instructions,
and each platform's required runtime library.

For a local release archive, first build the platform and then run:

```powershell
python server/build/package_release.py windows-server --tag v0.1.0 `
  --bin-dir build/windows --runtime-dir C:/path/to/mingw64/bin `
  --output-dir build/dist
```

On Linux, copy the `libsqlite3.so.0` used by `wccmmud.so` into the build folder
and pass that folder as `--runtime-dir`:

```sh
cp "$(ldd build/linux/wccmmud.so | awk '/libsqlite3\.so\.0/{print $3}')" build/linux/libsqlite3.so.0
python3 server/build/package_release.py linux-server --tag v0.1.0 \
  --bin-dir build/linux --runtime-dir build/linux --output-dir build/dist
```

Nightmare Redux (syntax53's editor, on the SQLite tables) is staged and packaged
separately; see [nightmare-redux/README.md](nightmare-redux/README.md):

```powershell
.\nightmare-redux\build.ps1 -OutputDirectory build\nightmare-redux
python server/build/package_release.py windows-nightmare-redux --tag v0.1.0 --bin-dir build/nightmare-redux --output-dir build/dist
```

`package_release.py verify build/dist/*.zip` verifies manifests and content
hashes after packaging.
