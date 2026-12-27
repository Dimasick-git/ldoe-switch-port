#!/usr/bin/env python3
"""Download the official KEFIR APK with resumable HTTP Range requests."""
from __future__ import annotations

import argparse
import hashlib
import http.client
import os
import shutil
import sys
import threading
import time
import urllib.error
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.check_official_apk import fetch_metadata  # noqa: E402

DEFAULT_CHUNK_SIZE = 16 * 1024 * 1024
LEGACY_CHUNK_SIZE = 64 * 1024 * 1024
USER_AGENT = "LDoE-Horizon-Port-downloader/1.0"


def make_ranges(start: int, total: int, chunk_size: int = DEFAULT_CHUNK_SIZE) -> list[tuple[int, int]]:
    if start < 0 or total < start or chunk_size <= 0:
        raise ValueError("Invalid start, total, or chunk_size")
    return [(offset, min(offset + chunk_size - 1, total - 1)) for offset in range(start, total, chunk_size)]


def _probe_prefix(url: str, etag: str | None, total: int, prefix_path: Path) -> None:
    length = min(64 * 1024, prefix_path.stat().st_size, total)
    if length <= 0:
        return
    headers = {"User-Agent": USER_AGENT, "Range": f"bytes=0-{length - 1}"}
    if etag:
        headers["If-Match"] = etag
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=60) as response:
        expected_range = f"bytes 0-{length - 1}/{total}"
        if response.status != 206 or response.headers.get("Content-Range") != expected_range:
            raise RuntimeError("Could not validate local prefix against the current official APK")
        remote = response.read(length)
    with prefix_path.open("rb") as local_file:
        local = local_file.read(length)
    if local != remote:
        raise RuntimeError("Existing partial file does not match the current official APK; refusing unsafe resume")


def _seed_from_legacy_ranges(part_path: Path, start: int, end: int, base_start: int, legacy_dir: Path) -> None:
    """Reuse completed 64 MiB blocks left by the first download attempt."""
    relative = start - base_start
    if relative < 0:
        return
    old_index, old_offset = divmod(relative, LEGACY_CHUNK_SIZE)
    old_part = legacy_dir / f"{old_index:03d}.part"
    expected = end - start + 1
    if old_part.is_file() and old_part.stat().st_size >= old_offset + expected and not part_path.exists():
        with old_part.open("rb") as src:
            src.seek(old_offset)
            data = src.read(expected)
        if len(data) == expected:
            part_path.write_bytes(data)


def _download_one(url: str, etag: str | None, total: int, start: int, end: int,
                  part_path: Path, print_lock: threading.Lock, retries: int) -> Path:
    expected = end - start + 1
    part_path.parent.mkdir(parents=True, exist_ok=True)
    if part_path.exists() and part_path.stat().st_size > expected:
        part_path.unlink()

    attempts = 0
    while (part_path.stat().st_size if part_path.exists() else 0) < expected:
        current_size = part_path.stat().st_size if part_path.exists() else 0
        request_start = start + current_size
        headers = {"User-Agent": USER_AGENT, "Range": f"bytes={request_start}-{end}"}
        if etag:
            headers["If-Match"] = etag
        try:
            request = urllib.request.Request(url, headers=headers)
            with urllib.request.urlopen(request, timeout=120) as response:
                content_range = response.headers.get("Content-Range", "")
                expected_prefix = f"bytes {request_start}-{end}/{total}"
                if response.status != 206 or content_range != expected_prefix:
                    raise RuntimeError(f"Unexpected range response: HTTP {response.status}, {content_range!r}")
                with part_path.open("ab") as out_file:
                    while True:
                        try:
                            block = response.read(1024 * 1024)
                        except http.client.IncompleteRead as exc:
                            block = exc.partial
                            if block:
                                out_file.write(block)
                                out_file.flush()
                            break
                        if not block:
                            break
                        out_file.write(block)
                        out_file.flush()
            new_size = part_path.stat().st_size
            if new_size <= current_size:
                raise ConnectionError("The server closed the range without transferring bytes")
            attempts = 0
            with print_lock:
                print(f"range {start}-{end}: {new_size}/{expected} bytes", flush=True)
        except urllib.error.HTTPError as exc:
            if exc.code in (412, 416):
                raise RuntimeError(f"Official APK changed or rejected range request (HTTP {exc.code})") from exc
            attempts += 1
            if attempts > retries:
                raise
            time.sleep(min(2 * attempts, 15))
        except (OSError, urllib.error.URLError, TimeoutError, ConnectionError, RuntimeError) as exc:
            attempts += 1
            if isinstance(exc, RuntimeError) and str(exc).startswith("Unexpected range response"):
                raise
            if attempts > retries:
                raise
            with print_lock:
                print(f"retry range {start}-{end} from byte {part_path.stat().st_size if part_path.exists() else 0}: {exc}", flush=True)
            time.sleep(min(2 * attempts, 15))

    if part_path.stat().st_size != expected:
        raise RuntimeError(f"Range {start}-{end} has wrong size {part_path.stat().st_size}/{expected}")
    return part_path


def download(output: Path, workers: int = 8, chunk_size: int = DEFAULT_CHUNK_SIZE, retries: int = 10) -> tuple[int, str]:
    metadata = fetch_metadata()
    total = metadata.get("content_length")
    url = metadata.get("resolved_origin")
    etag = metadata.get("etag")
    if not isinstance(total, int) or total <= 0 or not isinstance(url, str):
        raise RuntimeError("Official link did not provide a usable file length and destination")

    output.parent.mkdir(parents=True, exist_ok=True)
    existing = output.stat().st_size if output.exists() else 0
    if existing > total:
        raise RuntimeError("Existing local file is larger than the official APK")
    if existing == total:
        with zipfile.ZipFile(output, "r") as archive:
            if archive.testzip() is not None:
                raise RuntimeError("Existing APK failed ZIP CRC validation")
        return total, _sha256(output)
    if existing:
        _probe_prefix(url, etag if isinstance(etag, str) else None, total, output)

    work_dir = Path(str(output) + ".parts")
    work_dir.mkdir(parents=True, exist_ok=True)
    legacy_dir = Path(str(output) + ".ranges")
    ranges = make_ranges(existing, total, chunk_size)
    print(f"Official APK: {total:,} bytes; resume at {existing:,}; {len(ranges)} ranges; workers={workers}", flush=True)

    print_lock = threading.Lock()
    parts: list[Path] = []
    def prepare(item: tuple[int, int]) -> Path:
        start, end = item
        part_path = work_dir / f"{start:012d}.part"
        _seed_from_legacy_ranges(part_path, start, end, existing, legacy_dir)
        return _download_one(url, etag if isinstance(etag, str) else None, total,
                             start, end, part_path, print_lock, retries)

    with ThreadPoolExecutor(max_workers=max(1, workers)) as executor:
        parts = list(executor.map(prepare, ranges))

    assembled = Path(str(output) + ".assembled")
    with assembled.open("wb") as target:
        if existing:
            with output.open("rb") as source:
                shutil.copyfileobj(source, target, 8 * 1024 * 1024)
        for part in parts:
            with part.open("rb") as source:
                shutil.copyfileobj(source, target, 8 * 1024 * 1024)
    if assembled.stat().st_size != total:
        raise RuntimeError(f"Assembled APK has {assembled.stat().st_size} bytes; expected {total}")
    with zipfile.ZipFile(assembled, "r") as archive:
        bad_member = archive.testzip()
        if bad_member:
            raise RuntimeError(f"APK ZIP CRC check failed at {bad_member}")
    assembled.replace(output)
    shutil.rmtree(work_dir, ignore_errors=True)
    shutil.rmtree(legacy_dir, ignore_errors=True)
    return total, _sha256(output)


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(8 * 1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True, help="destination path for the APK")
    parser.add_argument("--workers", type=int, default=8)
    parser.add_argument("--chunk-size", type=int, default=DEFAULT_CHUNK_SIZE)
    parser.add_argument("--retries", type=int, default=10)
    args = parser.parse_args(argv)
    try:
        size, digest = download(args.output, args.workers, args.chunk_size, args.retries)
    except Exception as exc:
        print(f"error: APK download failed: {exc}", file=sys.stderr)
        return 2
    print(f"DOWNLOAD_COMPLETE {args.output} {size} bytes")
    print(f"SHA256 {digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
