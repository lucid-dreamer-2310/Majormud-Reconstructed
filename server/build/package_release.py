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
WINDOWS_RUNTIME = ("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll")
KINDS = {
    "windows-server": ("majormud-server-windows-x64", ".zip"),
    "linux-server": ("majormud-server-linux-x64", ".zip"),
    "macos-server": ("majormud-server-macos-arm64", ".zip"),
}


def digest(stream: object) -> tuple[str, int]:
    checksum = hashlib.sha256()
    size = 0
    while chunk := stream.read(1024 * 1024):
        checksum.update(chunk)
        size += len(chunk)
    return checksum.hexdigest(), size


def source_commit() -> str:
    return subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()


def inputs(kind: str, binary_directory: Path, runtime_directory: Path | None,
           content_editor_directory: Path | None, wayfarer_directory: Path | None) -> dict[str, Path]:
    files: dict[str, Path] = {}
    binary_names = (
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
        if content_editor_directory is not None:
            files["Content Editor/MajorMUD Content Editor.exe"] = (
                content_editor_directory / "MajorMUD Content Editor.exe"
            )
        if wayfarer_directory is not None:
            files["Wayfarer/Wayfarer.exe"] = wayfarer_directory / "Wayfarer.exe"
    elif kind == "linux-server":
        if runtime_directory is None:
            raise ValueError("Linux packaging requires --runtime-dir containing libsqlite3.so.0")
        files["libsqlite3.so.0"] = runtime_directory / "libsqlite3.so.0"

    databases = sorted(DAT_DIRECTORY.glob("*.db"))
    if len(databases) != 14:
        raise ValueError(f"Expected 14 converted SQLite tables, found {len(databases)}")
    for path in sorted(DAT_DIRECTORY.iterdir()):
        if path.is_file():
            files[f"dats/v1.11p/{path.name}"] = path
    return files


def instructions(kind: str, includes_content_editor: bool, includes_wayfarer: bool) -> bytes:
    if kind == "windows-server":
        command = ".\\wgserver.exe --dll .\\wccmmud.dll --dat-dir .\\dats\\v1.11p --bind 127.0.0.1 --port 2323"
    elif kind == "linux-server":
        command = "./wgserver --dll ./wccmmud.so --dat-dir ./dats/v1.11p --bind 127.0.0.1 --port 2323"
    elif kind == "macos-server":
        command = "./wgserver --dll ./wccmmud.dylib --dat-dir ./dats/v1.11p --bind 127.0.0.1 --port 2323"
    else:
        raise ValueError(f"Unsupported package kind: {kind}")
    lines = [
        "MajorMUD reconstruction release bundle",
        "",
        command,
        "",
        "This is the reconstructed game and host, not the original Worldgroup 3.30 server or stock DLL.",
        "Use test credentials for the reconstructed localhost login.",
        "Build details and current limitations: repository REBUILD_AND_RELEASE.md.",
    ]
    if kind == "linux-server":
        lines.insert(4, "The archive bundles SQLite; use a recent x86-64 Linux system with glibc.")
    if includes_content_editor:
        lines.extend(["", "The Windows Content Editor is in Content Editor/MajorMUD Content Editor.exe.",
                      "Stop wgserver before using it; it creates a database backup before each save."])
    if includes_wayfarer:
        lines.extend(["", "Wayfarer is in Wayfarer/Wayfarer.exe.",
                      "Start the server first; Wayfarer's default profile connects to 127.0.0.1:2323."])
    return ("\n".join(lines) + "\n").encode("utf-8")


def archive_entries(kind: str, binary_directory: Path, runtime_directory: Path | None,
                    content_editor_directory: Path | None,
                    wayfarer_directory: Path | None) -> dict[str, bytes | Path]:
    entries: dict[str, bytes | Path] = dict(inputs(kind, binary_directory, runtime_directory,
                                                    content_editor_directory, wayfarer_directory))
    entries["README.txt"] = instructions(kind, content_editor_directory is not None,
                                         wayfarer_directory is not None)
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
            runtime_directory: Path | None, content_editor_directory: Path | None,
            wayfarer_directory: Path | None) -> Path:
    if not re.fullmatch(r"v\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?", tag):
        raise ValueError("Release tag must look like v1.2.3 or v1.2.3-rc1")
    stem, extension = KINDS[kind]
    folder = f"{stem}-{tag}"
    entries = archive_entries(kind, binary_directory, runtime_directory, content_editor_directory,
                              wayfarer_directory)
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
    parser.add_argument("--content-editor-dir", type=Path)
    parser.add_argument("--wayfarer-dir", type=Path)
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
    if (args.content_editor_dir is not None or args.wayfarer_dir is not None) and args.kind != "windows-server":
        parser.error("--content-editor-dir and --wayfarer-dir are supported only by windows-server packaging")
    output = package(args.kind, args.tag, args.bin_dir, args.output_dir, args.runtime_dir,
                     args.content_editor_dir, args.wayfarer_dir)
    print(f"Created {output} SHA-256={entry_digest(output)[0]}")


if __name__ == "__main__":
    main()
