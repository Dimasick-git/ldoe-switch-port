#!/usr/bin/env python3
"""Inventory dynamic ELF dependencies in an APK without modifying or executing it."""
from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

NEEDED_RE = re.compile(r"\(NEEDED\).*Shared library: \[([^]]+)\]")
UNDEFINED_RE = re.compile(
    r"^[ \t]*\d+:[ \t]+\S+[ \t]+\d+[ \t]+\S+[ \t]+\S+[ \t]+\S+[ \t]+UND[ \t]+(\S+)",
    re.MULTILINE,
)
RELOCATION_SECTION_RE = re.compile(
    r"^Relocation section '([^']+)' .* contains (\d+) entr(?:y|ies):", re.MULTILINE
)

SYMBOL_GROUPS: dict[str, re.Pattern[str]] = {
    "jni": re.compile(r"^(?:Java_|JNI_OnLoad$|JNI_)"),
    "android_native": re.compile(r"^(?:AAsset|AChoreographer|AInput|ALooper|ANative|ASensor)"),
    "graphics": re.compile(r"^(?:egl[A-Z0-9_]|gl[A-Z0-9_]|vk[A-Z0-9_])"),
    "media": re.compile(r"^(?:AMedia|AImage|ACodec|AAudio|OpenSLES|SL_)"),
    "network": re.compile(
        r"^(?:accept|bind|connect|freeaddrinfo|getaddrinfo|gethostbyaddr|gethostbyname|"
        r"getnameinfo|getsockname|getsockopt|inet_ntop|inet_pton|listen|recv|recvfrom|"
        r"recvmsg|select|send|sendfile|sendmsg|sendto|setsockopt|shutdown|socket|SSL_|BIO_)"
        r"(?:@.*)?$"
    ),
    "logging": re.compile(r"^__android_log_(?:buf_write|print|vprint|write)(?:@.*)?$"),
}


def parse_readelf(text: str) -> dict[str, Any]:
    """Extract stable, high-level facts from GNU/LLVM readelf output."""
    needed = sorted(set(NEEDED_RE.findall(text)))
    symbols = sorted(set(UNDEFINED_RE.findall(text)))
    relocations = {
        section: int(count)
        for section, count in RELOCATION_SECTION_RE.findall(text)
    }
    return {"needed_libraries": needed, "undefined_symbols": symbols,
            "relocation_sections": relocations}


def _symbol_groups(symbols: list[str]) -> dict[str, list[str]]:
    return {
        group: [symbol for symbol in symbols if pattern.search(symbol)]
        for group, pattern in SYMBOL_GROUPS.items()
        if any(pattern.search(symbol) for symbol in symbols)
    }


def inspect_native_deps(apk: Path, abi: str = "arm64-v8a", readelf: str | None = None) -> dict[str, Any]:
    if not apk.is_file():
        raise FileNotFoundError(f"APK not found: {apk}")
    tool = readelf or shutil.which("readelf") or shutil.which("llvm-readelf")
    if not tool:
        raise FileNotFoundError("readelf/llvm-readelf not found; install binutils or LLVM tools")

    prefix = f"lib/{abi}/"
    with zipfile.ZipFile(apk, "r") as zf:
        members = sorted(
            (info for info in zf.infolist() if info.filename.startswith(prefix)
             and info.filename.endswith(".so") and not info.is_dir()),
            key=lambda item: item.filename,
        )
        if not members:
            raise ValueError(f"No native .so libraries found for ABI {abi!r}")

        libraries: list[dict[str, Any]] = []
        dependency_users: dict[str, list[str]] = defaultdict(list)
        all_symbols: set[str] = set()
        relocation_totals: Counter[str] = Counter()
        with tempfile.TemporaryDirectory(prefix="ldoe-elf-") as temp_dir:
            temp_path = Path(temp_dir) / "member.so"
            for member in members:
                with zf.open(member, "r") as source, temp_path.open("wb") as target:
                    shutil.copyfileobj(source, target, length=1024 * 1024)
                result = subprocess.run(
                    [tool, "-dW", "-sW", "-rW", str(temp_path)],
                    capture_output=True, text=True, check=False, timeout=120,
                )
                if result.returncode:
                    raise RuntimeError(
                        f"readelf failed for {member.filename}: {result.stderr.strip()[:500]}"
                    )
                facts = parse_readelf(result.stdout)
                symbols = facts["undefined_symbols"]
                all_symbols.update(symbols)
                for dependency in facts["needed_libraries"]:
                    dependency_users[dependency].append(member.filename)
                relocation_totals.update(facts["relocation_sections"])
                libraries.append({
                    "path": member.filename,
                    "size_bytes": member.file_size,
                    "needed_libraries": facts["needed_libraries"],
                    "undefined_symbol_count": len(symbols),
                    "undefined_symbols": symbols,
                    "relocation_sections": facts["relocation_sections"],
                })

    unique_symbols = sorted(all_symbols)
    return {
        "apk_file": apk.name,
        "apk_size_bytes": apk.stat().st_size,
        "abi": abi,
        "readelf_tool": tool,
        "library_count": len(libraries),
        "needed_library_users": {
            key: sorted(value) for key, value in sorted(dependency_users.items())
        },
        "relocation_entry_counts_by_section": dict(sorted(relocation_totals.items())),
        "unique_undefined_symbol_count": len(unique_symbols),
        "unique_undefined_symbols": unique_symbols,
        "symbol_groups": _symbol_groups(unique_symbols),
        "libraries": libraries,
        "limitations": [
            "Static ELF imports do not reveal APIs resolved later through dlsym or JNI lookup strings.",
            "This inventory does not prove that Horizon provides Android/Bionic, EGL, media, or game-service behavior.",
            "The APK is read-only; native libraries are streamed one at a time to temporary storage and are not executed.",
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path, help="official APK to inspect (read-only)")
    parser.add_argument("--abi", default="arm64-v8a", help="APK ABI directory (default: arm64-v8a)")
    parser.add_argument("--readelf", help="readelf executable (default: readelf or llvm-readelf on PATH)")
    parser.add_argument("--json", type=Path, metavar="FILE", help="write the complete report to FILE")
    args = parser.parse_args(argv)
    try:
        report = inspect_native_deps(args.apk, abi=args.abi, readelf=args.readelf)
    except (OSError, RuntimeError, ValueError, zipfile.BadZipFile, subprocess.SubprocessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    rendered = json.dumps(report, indent=2, ensure_ascii=False)
    print(rendered)
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
