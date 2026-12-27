#!/usr/bin/env python3
"""Inventory an Android APK without extracting or executing it."""
from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
import zipfile
from collections import defaultdict
from pathlib import Path
from typing import Any

ABI_NAMES = {"arm64-v8a", "armeabi-v7a", "x86_64", "x86"}
ENGINE_MARKERS = {
    "Unity": ("lib/arm64-v8a/libunity.so", "assets/bin/Data/", "libil2cpp.so", "global-metadata.dat"),
    "Unreal Engine": ("libUnreal.so", "UE4Game/", "libUE4.so"),
    "Cocos2d": ("libcocos2dcpp.so", "libcocos2djs.so"),
    "Godot": ("libgodot_android.so", "libgodot-cpp.so"),
    "Flutter": ("libflutter.so", "flutter_assets/"),
}


def _sdk_metadata(apk: Path) -> dict[str, str]:
    """Use installed SDK command-line tools when available; never install tools implicitly."""
    apkanalyzer = shutil.which("apkanalyzer")
    if apkanalyzer:
        result: dict[str, str] = {}
        for key, subcommand in (("package", "application-id"), ("version_name", "version-name"), ("version_code", "version-code")):
            try:
                p = subprocess.run(
                    [apkanalyzer, "manifest", subcommand, str(apk)],
                    check=True, capture_output=True, text=True, timeout=30,
                )
                result[key] = p.stdout.strip()
            except (subprocess.SubprocessError, OSError):
                continue
        if result:
            return result

    aapt = shutil.which("aapt")
    if aapt:
        try:
            p = subprocess.run([aapt, "dump", "badging", str(apk)], check=True,
                               capture_output=True, text=True, timeout=60)
            first = p.stdout.splitlines()[0] if p.stdout else ""
            match = re.search(r"package: name='([^']+)' versionCode='([^']*)' versionName='([^']*)'", first)
            if match:
                return {"package": match.group(1), "version_code": match.group(2), "version_name": match.group(3)}
        except (subprocess.SubprocessError, OSError, IndexError):
            pass
    return {}


def inspect_apk(apk: Path, verify_crc: bool = False) -> dict[str, Any]:
    if not apk.is_file():
        raise FileNotFoundError(f"APK not found: {apk}")

    with zipfile.ZipFile(apk, "r") as zf:
        infos = zf.infolist()
        names = [info.filename for info in infos]
        name_set = set(names)
        native_by_abi: dict[str, list[dict[str, Any]]] = defaultdict(list)
        for info in infos:
            parts = info.filename.split("/")
            if len(parts) >= 3 and parts[0] == "lib" and parts[1] in ABI_NAMES and info.filename.endswith(".so"):
                native_by_abi[parts[1]].append({"path": info.filename, "size": info.file_size})
        for libs in native_by_abi.values():
            libs.sort(key=lambda item: item["path"])

        markers = sorted(name for name in names if any(token in name for token in (
            "libil2cpp.so", "libunity.so", "global-metadata.dat", "assets/bin/Data/",
            "libUnreal.so", "libUE4.so", "libcocos2dcpp.so", "libflutter.so",
            "libgodot_android.so", "libgodot-cpp.so", "flutter_assets/",
        )))
        engine_evidence = {
            engine: [marker for marker in marker_list if marker in name_set or any(marker in name for name in names)]
            for engine, marker_list in ENGINE_MARKERS.items()
        }
        engine_evidence = {engine: hits for engine, hits in engine_evidence.items() if hits}

        bad_member = zf.testzip() if verify_crc else None
        if bad_member:
            raise zipfile.BadZipFile(f"CRC check failed for archive member: {bad_member}")

        report: dict[str, Any] = {
            "file": apk.name,
            "file_size_bytes": apk.stat().st_size,
            "zip_member_count": len(infos),
            "compressed_content_bytes": sum(i.compress_size for i in infos),
            "uncompressed_content_bytes": sum(i.file_size for i in infos),
            "manifest_present": "AndroidManifest.xml" in name_set,
            "resources_table_present": "resources.arsc" in name_set,
            "dex_files": sorted(name for name in names if re.fullmatch(r"classes(?:\d+)?\.dex", name)),
            "native_abis": sorted(native_by_abi),
            "native_libraries": dict(sorted(native_by_abi.items())),
            "engine_evidence": engine_evidence,
            "notable_markers": markers,
            "crc_verified": verify_crc,
            "metadata": _sdk_metadata(apk),
            "limitations": [
                "Archive markers are evidence, not proof that a game can run on Horizon.",
                "This tool does not extract, execute, decompile, decrypt, or patch the APK.",
                "A native ARM64 library alone does not provide Android/JNI, graphics, network, or game-service compatibility.",
            ],
        }
        return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path, help="APK file to inspect (read-only)")
    parser.add_argument("--json", type=Path, metavar="FILE", help="also write the report as JSON")
    parser.add_argument("--verify-crc", action="store_true", help="read all archive members to verify ZIP CRCs")
    args = parser.parse_args(argv)
    try:
        report = inspect_apk(args.apk, verify_crc=args.verify_crc)
    except (OSError, zipfile.BadZipFile, RuntimeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    rendered = json.dumps(report, indent=2, ensure_ascii=False)
    print(rendered)
    if args.json:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
