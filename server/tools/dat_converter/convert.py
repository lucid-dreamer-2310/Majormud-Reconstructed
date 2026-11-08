"""Convert MajorMUD Btrieve DATs to SQLite with MBBSEmu's WBTRV32 shim.

The shim creates each .db next to the DAT it opens, so this tool stages copies
of the originals and publishes only SQLite files after complete conversion.
"""

from __future__ import annotations

import argparse
from contextlib import closing
import ctypes
import hashlib
import json
import shutil
import sqlite3
import struct
import subprocess
import sys
from pathlib import Path


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def btrieve_header(path: Path) -> dict[str, int | str]:
    with path.open("rb") as source:
        first = source.read(512)
        if len(first) < 512:
            raise ValueError("DAT header is too short")
        version = "v6" if first[:4] == b"FC\0\0" else "v5"
        page_size = int.from_bytes(first[8:10], "little")
        if page_size < 512 or page_size % 512:
            raise ValueError(f"invalid Btrieve page size: {page_size}")
        if version == "v6":
            source.seek(page_size)
            second = source.read(512)
            if len(second) < 512:
                raise ValueError("second v6 file control record is missing")
            if int.from_bytes(second[4:8], "little") >= int.from_bytes(first[4:8], "little"):
                first = second
        count = (int.from_bytes(first[0x1A:0x1C], "little") << 16) | int.from_bytes(
            first[0x1C:0x1E], "little"
        )
        return {"version": version, "page_size": page_size, "record_count": count}


def inspect_sqlite(path: Path) -> dict[str, int | str]:
    if not path.is_file():
        raise ValueError("converter did not create a SQLite database")
    record_digest = hashlib.sha256()
    record_count = 0
    with closing(sqlite3.connect(f"{path.as_uri()}?mode=ro", uri=True)) as database:
        integrity = database.execute("PRAGMA integrity_check").fetchone()
        if integrity != ("ok",):
            raise ValueError(f"SQLite integrity_check failed: {integrity}")
        metadata = database.execute(
            "SELECT record_length, physical_record_length, page_length, "
            "variable_length_records, version FROM metadata_t"
        ).fetchone()
        if metadata is None:
            raise ValueError("SQLite metadata_t is empty")
        for (record,) in database.execute("SELECT data FROM data_t ORDER BY id"):
            record_digest.update(struct.pack("<I", len(record)))
            record_digest.update(record)
            record_count += 1
        key_count = database.execute("SELECT COUNT(*) FROM keys_t").fetchone()[0]
    return {
        "record_count": record_count,
        "record_length": metadata[0],
        "physical_record_length": metadata[1],
        "page_size": metadata[2],
        "variable_length_records": bool(metadata[3]),
        "sqlite_schema_version": metadata[4],
        "key_segments": key_count,
        "records_sha256": record_digest.hexdigest(),
        "sqlite_sha256": sha256_file(path),
    }


def load_btrcall(driver_path: Path):
    if sys.platform != "win32":
        raise RuntimeError("the supplied WBTRV32 build requires Windows")
    driver = ctypes.WinDLL(str(driver_path))
    btrcall = driver.BTRCALL
    btrcall.argtypes = [
        ctypes.c_ushort,
        ctypes.c_void_p,
        ctypes.c_void_p,
        ctypes.POINTER(ctypes.c_uint32),
        ctypes.c_void_p,
        ctypes.c_ubyte,
        ctypes.c_byte,
    ]
    btrcall.restype = ctypes.c_int
    return driver, btrcall


def open_dat_with_driver(driver_path: Path, dat_path: Path) -> None:
    driver, btrcall = load_btrcall(driver_path)
    try:
        name = str(dat_path).encode("ascii")
    except UnicodeEncodeError as exc:
        raise ValueError("WBTRV32 requires an ASCII output path") from exc
    if len(name) > 254:
        raise ValueError("output DAT path exceeds the Btrieve key buffer")

    position = ctypes.create_string_buffer(128)
    key = ctypes.create_string_buffer(name + b"\0")
    length = ctypes.c_uint32(0)
    status = btrcall(0, position, None, ctypes.byref(length), key, len(name), 0)
    if status != 0:
        raise ValueError(f"BTRCALL Open failed with status {status}")
    close_status = btrcall(1, position, None, ctypes.byref(length), None, 0, 0)
    if close_status != 0:
        raise ValueError(f"BTRCALL Close failed with status {close_status}")


def convert_one(driver_path: Path, source: Path, output: Path) -> dict:
    copied_dat = output / source.name
    sqlite_path = copied_dat.with_suffix(".db")
    shutil.copy2(source, copied_dat)
    if sha256_file(source) != sha256_file(copied_dat):
        raise ValueError("copied DAT checksum differs from source")

    header = btrieve_header(copied_dat)
    completed = subprocess.run(
        [sys.executable, str(Path(__file__).resolve()), "--worker-dat",
         str(copied_dat), "--driver-dll", str(driver_path)],
        capture_output=True, text=True, check=False, cwd=output,
    )
    if completed.returncode != 0:
        raise ValueError((completed.stderr or completed.stdout).strip())

    database = inspect_sqlite(sqlite_path)
    if database["record_count"] != header["record_count"]:
        raise ValueError(
            "record count mismatch: Btrieve header has "
            f"{header['record_count']}, SQLite has {database['record_count']}"
        )
    if database["page_size"] != header["page_size"]:
        raise ValueError("Btrieve and SQLite page sizes differ")
    return {
        "source": source.name,
        "source_bytes": source.stat().st_size,
        "source_sha256": sha256_file(source),
        "sqlite": sqlite_path.name,
        "btrieve": header,
        "converted": database,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dat-dir", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--driver-dll", type=Path, required=True)
    parser.add_argument("--driver-revision", help="source revision used to build the driver")
    parser.add_argument("--worker-dat", type=Path, help=argparse.SUPPRESS)
    options = parser.parse_args()

    driver_path = options.driver_dll.resolve(strict=True)
    if options.worker_dat:
        open_dat_with_driver(driver_path, options.worker_dat.resolve(strict=True))
        return 0
    if not options.dat_dir or not options.out:
        parser.error("--dat-dir and --out are required")

    source_dir = options.dat_dir.resolve(strict=True)
    output_dir = options.out.resolve()
    if not source_dir.is_dir():
        parser.error("--dat-dir must be a directory")
    if output_dir == source_dir or source_dir in output_dir.parents:
        parser.error("--out must be outside the original DAT directory")
    if output_dir.exists() and any(output_dir.iterdir()):
        parser.error("--out must be empty; use a new directory for each conversion")
    dat_files = sorted(source_dir.glob("*.dat"), key=lambda path: path.name.lower())
    if not dat_files:
        parser.error("--dat-dir has no DAT files")

    output_dir.mkdir(parents=True, exist_ok=True)
    staging_dir = (output_dir / "_working").resolve()
    if staging_dir.parent != output_dir:
        parser.error("unsafe staging directory")
    staging_dir.mkdir()
    manifest = {
        "format": "MajorMUD Btrieve-to-SQLite conversion v1",
        "converter": "MBBSEmu wbtrv32",
        "driver_revision": options.driver_revision,
        "driver_sha256": sha256_file(driver_path),
        "tables": [],
        "errors": [],
    }
    for source in dat_files:
        try:
            result = convert_one(driver_path, source, staging_dir)
            manifest["tables"].append(result)
            print(f"{source.name}: {result['converted']['record_count']} records")
        except Exception as exc:
            manifest["errors"].append({"source": source.name, "error": str(exc)})
            print(f"{source.name}: ERROR: {exc}", file=sys.stderr)

    if not manifest["errors"]:
        for table in manifest["tables"]:
            staged = staging_dir / table["sqlite"]
            staged.replace(output_dir / table["sqlite"])
        # This exact directory was created above and contains only DAT copies.
        if staging_dir.parent != output_dir:
            raise RuntimeError("unsafe staging cleanup path")
        shutil.rmtree(staging_dir)

    manifest_path = output_dir / "conversion-manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Manifest: {manifest_path}")
    return 0 if not manifest["errors"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
