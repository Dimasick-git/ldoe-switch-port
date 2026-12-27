#!/usr/bin/env python3
"""Copy an authorized APK to SD:/LDOE/.apk and verify the copied bytes."""
from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(4 * 1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def stage_apk(apk: Path, sd_root: Path, replace: bool = False) -> tuple[Path, str]:
    if not apk.is_file():
        raise FileNotFoundError(f"APK not found: {apk}")
    with apk.open("rb") as stream:
        if stream.read(2) != b"PK":
            raise ValueError("Source does not have a ZIP/APK signature")
    if not zipfile.is_zipfile(apk):
        raise ValueError("Source is not a readable ZIP/APK archive")
    if not sd_root.is_dir():
        raise NotADirectoryError(f"SD card root is not mounted or is not a directory: {sd_root}")

    target_dir = sd_root / "LDOE"
    target_dir.mkdir(parents=True, exist_ok=True)
    target = target_dir / ".apk"
    if target.exists() and not replace:
        raise FileExistsError(f"Destination already exists: {target}; use --replace to update it")

    digest = hashlib.sha256()
    temp_name: str | None = None
    try:
        with apk.open("rb") as source, tempfile.NamedTemporaryFile(
            mode="wb", prefix=".apk.", suffix=".part", dir=target_dir, delete=False
        ) as output:
            temp_name = output.name
            for block in iter(lambda: source.read(4 * 1024 * 1024), b""):
                digest.update(block)
                output.write(block)
            output.flush()
            os.fsync(output.fileno())

        temporary = Path(temp_name)
        source_hash = digest.hexdigest()
        copied_hash = _sha256(temporary)
        if temporary.stat().st_size != apk.stat().st_size or copied_hash != source_hash:
            raise OSError("Copy verification failed: size or SHA-256 mismatch")
        os.replace(temporary, target)
        temp_name = None
        return target, source_hash
    finally:
        if temp_name is not None:
            try:
                Path(temp_name).unlink()
            except FileNotFoundError:
                pass


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apk", required=True, type=Path, help="authorized APK source file")
    parser.add_argument("--sd-root", required=True, type=Path, help="mounted SD card root/drive")
    parser.add_argument("--replace", action="store_true", help="replace an existing LDOE/.apk")
    args = parser.parse_args(argv)
    try:
        target, sha256 = stage_apk(args.apk, args.sd_root, replace=args.replace)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(f"Copied and verified: {target}")
    print(f"Bytes: {target.stat().st_size}")
    print(f"SHA-256: {sha256}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
