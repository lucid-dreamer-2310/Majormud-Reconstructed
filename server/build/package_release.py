#!/usr/bin/env python3
"""Build and verify source-pinned release archives without external packages."""

from __future__ import annotations

import argparse
import glob
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import tarfile
import zipfile


ROOT = Path(__file__).resolve().parents[2]
DAT_DIRECTORY = ROOT / "server/dats/v1.11p"
CONFIG_DIRECTORY = ROOT / "server/config"
BRANDING_FILES = ("splash.ans", "menu.json", "README.md")
WINDOWS_RUNTIME = ("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll")
KINDS = {
    "windows-server": ("majormud-server-windows-x64", ".zip"),
    "linux-server": ("majormud-server-linux-x64", ".zip"),
    "macos-server": ("majormud-server-macos-arm64", ".zip"),
    "windows-nightmare-redux": ("majormud-nightmare-redux-windows-x86", ".zip"),
}
NIGHTMARE_REDUX_FILES = (
    "nightmare_redux.exe", "NMRTaskBar.ocx", "exlimiter.ocx", "PAln32.dll", "lltmmudxp.dll",
    "ability.mdb", "license.txt", "readme.rtf", "NMR-CHANGELOG.md", "wbtrv32.dll",
    "wbtrv32-LICENSE.txt", "Setup-NightmareRedux.ps1",
)


def digest(stream: object) -> tuple[str, int]:
    checksum = hashlib.sha256()
    size = 0
    while chunk := stream.read(1024 * 1024):
        checksum.update(chunk)
        size += len(chunk)
    return checksum.hexdigest(), size


def source_commit() -> str:
    return subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()


def inputs(kind: str, binary_directory: Path, runtime_directory: Path | None) -> dict[str, Path]:
    files: dict[str, Path] = {}
    if kind == "windows-nightmare-redux":
        for name in NIGHTMARE_REDUX_FILES:
            files[name] = binary_directory / name
        files["NIGHTMARE-REDUX.md"] = ROOT / "nightmare-redux/README.md"
    binary_names = () if kind == "windows-nightmare-redux" else (
        ("wgserver.exe", "wccmmud.dll")
        if kind == "windows-server"
        else ("wgserver", "wccmmud.dylib")
        if kind == "macos-server"
        else ("wgserver", "wccmmud.so")
    )
    for name in binary_names:
        files[name] = binary_directory / name
    if kind == "windows-server":
        dependency_directory = runtime_directory or binary_directory
        for name in WINDOWS_RUNTIME:
            files[name] = dependency_directory / name
    elif kind == "linux-server":
        if runtime_directory is None:
            raise ValueError("Linux packaging requires --runtime-dir containing libsqlite3.so.0")
        files["libsqlite3.so.0"] = runtime_directory / "libsqlite3.so.0"

    if kind != "windows-nightmare-redux":
        files["gameplay-settings.md"] = CONFIG_DIRECTORY / "gameplay-settings.md"
        files["server.json"] = CONFIG_DIRECTORY / "server.json"
        files["server-settings.md"] = CONFIG_DIRECTORY / "server-settings.md"
        for name in BRANDING_FILES:
            files[f"branding/{name}"] = CONFIG_DIRECTORY / "branding" / name

    databases = sorted(DAT_DIRECTORY.glob("*.db"))
    if len(databases) != 14:
        raise ValueError(f"Expected 14 converted SQLite tables, found {len(databases)}")
    for path in sorted(DAT_DIRECTORY.iterdir()):
        if path.is_file():
            files[f"dats/v1.11p/{path.name}"] = path
    return files


def instructions(kind: str) -> bytes:
    if kind == "windows-nightmare-redux":
        lines = [
            "Nightmare Redux v1.8.4 on the converted MajorMUD SQLite tables",
            "",
            "1. Extract this archive to a permanent folder.",
            "2. Unblock and run Setup-NightmareRedux.ps1 (asks for administrator rights once).",
            "3. Run nightmare_redux.exe.",
            "",
            "Nightmare Redux is the work of syntax53 and its contributors:",
            "https://github.com/syntax53/Nightmare-Redux",
            "What was changed for this package, and credits: NIGHTMARE-REDUX.md.",
        ]
        return ("\n".join(lines) + "\n").encode("utf-8")
    if kind == "windows-server":
        command = (".\\wgserver.exe --dll .\\wccmmud.dll --dat-dir .\\dats\\v1.11p --settings .\\gameplay.ini "
                   "--server .\\server.json --splash .\\branding\\splash.ans --menu .\\branding\\menu.json "
                   "--bind 127.0.0.1 --port 2323")
    elif kind == "linux-server":
        command = ("./wgserver --dll ./wccmmud.so --dat-dir ./dats/v1.11p --settings ./gameplay.ini "
                   "--server ./server.json --splash ./branding/splash.ans --menu ./branding/menu.json "
                   "--bind 127.0.0.1 --port 2323")
    elif kind == "macos-server":
        command = ("./wgserver --dll ./wccmmud.dylib --dat-dir ./dats/v1.11p --settings ./gameplay.ini "
                   "--server ./server.json --splash ./branding/splash.ans --menu ./branding/menu.json "
                   "--bind 127.0.0.1 --port 2323")
    else:
        raise ValueError(f"Unsupported package kind: {kind}")
    lines = [
        "MajorMUD reconstruction release bundle",
        "",
        command,
        "",
        "Game settings: gameplay.ini (see gameplay-settings.md). Restart the server after editing.",
        "Board name and account rules (User-ID, password, gender): server.json (see server-settings.md).",
        "Accounts are kept in state/accounts.tsv.",
        "Your board's splash screen and menu: branding/ (see branding/README.md).",
        "Leave out --server, --splash and --menu to go straight to the game's login.",
        "",
        "This is the reconstructed game and host, not the original Worldgroup 3.30 server or stock DLL.",
        "Use test credentials for the reconstructed localhost login.",
        "Build details and current limitations: repository REBUILD_AND_RELEASE.md.",
    ]
    if kind == "linux-server":
        lines.insert(4, "The archive bundles SQLite; use a recent x86-64 Linux system with glibc.")
    return ("\n".join(lines) + "\n").encode("utf-8")


def release_settings() -> bytes:
    # The repository file keeps the host defaults that the behavior checks rely on; a release shows the game's
    # own entry screen after login.
    text = (CONFIG_DIRECTORY / "gameplay.ini").read_bytes()
    if text.count(b"show_main_menu = false") != 1:
        raise ValueError("gameplay.ini must contain one 'show_main_menu = false' line")
    return text.replace(b"show_main_menu = false", b"show_main_menu = true")


def archive_entries(kind: str, binary_directory: Path, runtime_directory: Path | None) -> dict[str, bytes | Path]:
    entries: dict[str, bytes | Path] = dict(inputs(kind, binary_directory, runtime_directory))
    entries["README.txt"] = instructions(kind)
    if kind != "windows-nightmare-redux":
        entries["gameplay.ini"] = release_settings()
    missing = [str(value) for value in entries.values() if isinstance(value, Path) and not value.is_file()]
    if missing:
        raise FileNotFoundError("Missing release inputs: " + ", ".join(missing))
    return entries


def entry_digest(value: bytes | Path) -> tuple[str, int]:
    if isinstance(value, bytes):
        return hashlib.sha256(value).hexdigest(), len(value)
    with value.open("rb") as stream:
        return digest(stream)


def write_zip(path: Path, folder: str, entries: dict[str, bytes | Path]) -> None:
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for name, value in sorted(entries.items()):
            member = f"{folder}/{name}"
            if isinstance(value, bytes):
                archive.writestr(member, value)
            else:
                archive.write(value, member)


def write_tar(path: Path, folder: str, entries: dict[str, bytes | Path]) -> None:
    with tarfile.open(path, "w:gz") as archive:
        for name, value in sorted(entries.items()):
            member = f"{folder}/{name}"
            if isinstance(value, bytes):
                stream = io.BytesIO(value)
                size = len(value)
            else:
                stream = value.open("rb")
                size = value.stat().st_size
            info = tarfile.TarInfo(member)
            info.size = size
            info.mode = 0o755 if name == "wgserver" else 0o644
            info.mtime = 0
            with stream:
                archive.addfile(info, stream)


def package(kind: str, tag: str, binary_directory: Path, output_directory: Path,
            runtime_directory: Path | None) -> Path:
    if not re.fullmatch(r"v\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?", tag):
        raise ValueError("Release tag must look like v1.2.3 or v1.2.3-rc1")
    stem, extension = KINDS[kind]
    folder = f"{stem}-{tag}"
    entries = archive_entries(kind, binary_directory, runtime_directory)
    file_manifest = {}
    for name, value in sorted(entries.items()):
        checksum, size = entry_digest(value)
        file_manifest[name] = {"sha256": checksum, "size": size}
    manifest = {
        "schema": 1,
        "tag": tag,
        "source_commit": source_commit(),
        "archive_root": folder,
        "files": file_manifest,
    }
    entries["manifest.json"] = (json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode("utf-8")
    output_directory.mkdir(parents=True, exist_ok=True)
    archive_path = output_directory / f"{folder}{extension}"
    if extension == ".zip":
        write_zip(archive_path, folder, entries)
    else:
        write_tar(archive_path, folder, entries)
    verify(archive_path)
    return archive_path


def verify(path: Path) -> None:
    if path.name.endswith(".zip"):
        with zipfile.ZipFile(path) as archive:
            if len(archive.namelist()) != len(set(archive.namelist())):
                raise ValueError("Archive has duplicate members")
            if any(name.endswith("/") for name in archive.namelist()):
                raise ValueError("Archive has an unexpected directory entry")
            members = {name: archive.open(name) for name in archive.namelist()}
            verify_members(members)
    elif path.name.endswith(".tar.gz"):
        with tarfile.open(path, "r:gz") as archive:
            regular = archive.getmembers()
            if any(not member.isfile() for member in regular):
                raise ValueError("Archive has an unexpected special entry")
            if len(regular) != len({member.name for member in regular}):
                raise ValueError("Archive has duplicate members")
            members = {member.name: archive.extractfile(member) for member in regular}
            verify_members(members)
    else:
        raise ValueError(f"Unsupported archive: {path}")


def verify_members(members: dict[str, object]) -> None:
    if not members or any(name.startswith("/") or ".." in PurePosixPath(name).parts for name in members):
        raise ValueError("Archive has an invalid member path")
    manifests = [name for name in members if name.endswith("/manifest.json")]
    if len(manifests) != 1:
        raise ValueError("Archive must have one manifest")
    manifest = json.load(members[manifests[0]])
    root = manifest["archive_root"] + "/"
    expected = {root + name for name in manifest["files"]} | {manifests[0]}
    if set(members) != expected:
        raise ValueError("Archive member list differs from manifest")
    for name, expected_digest in manifest["files"].items():
        actual_hash, actual_size = digest(members[root + name])
        if actual_hash != expected_digest["sha256"] or actual_size != expected_digest["size"]:
            raise ValueError(f"Archive content differs from manifest: {name}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=(*KINDS, "verify"))
    parser.add_argument("--tag")
    parser.add_argument("--bin-dir", type=Path)
    parser.add_argument("--runtime-dir", type=Path)
    parser.add_argument("--output-dir", type=Path, default=ROOT / "build/release-assets")
    parser.add_argument("archives", type=Path, nargs="*")
    args = parser.parse_args()
    if args.kind == "verify":
        if not args.archives:
            parser.error("verify requires one or more archives")
        archives = [Path(match) for pattern in args.archives for match in glob.glob(str(pattern))]
        if not archives:
            parser.error("verify did not match any archives")
        for path in archives:
            verify(path)
            print(f"Verified {path}")
        return
    if not args.tag or not args.bin_dir:
        parser.error("packaging requires --tag and --bin-dir")
    output = package(args.kind, args.tag, args.bin_dir, args.output_dir, args.runtime_dir)
    print(f"Created {output} SHA-256={entry_digest(output)[0]}")


if __name__ == "__main__":
    main()
