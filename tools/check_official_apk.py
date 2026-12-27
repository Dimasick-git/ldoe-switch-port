#!/usr/bin/env python3
"""Check the official KEFIR APK endpoint with a one-byte HTTP Range request."""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import urllib.request
from pathlib import Path
from urllib.parse import urlsplit, urlunsplit

OFFICIAL_PAGE = "https://kefirgames.com/games/last-day-on-earth"
OFFICIAL_APK_LINK = "https://ldoe.onelink.me/yNEY/apk"
USER_AGENT = "LDoE-Horizon-Port-upstream-check/1.0"
FINGERPRINT_FIELDS = ("etag", "content_length", "last_modified", "content_type", "resolved_origin")


def fetch_metadata(timeout: int = 45) -> dict[str, object]:
    # OneLink rejects HEAD. A one-byte GET Range follows its official redirect but avoids
    # transferring the full 1.25 GB package. The response must prove it honored the range.
    req = urllib.request.Request(
        OFFICIAL_APK_LINK,
        headers={"User-Agent": USER_AGENT, "Range": "bytes=0-0"},
    )
    with urllib.request.urlopen(req, timeout=timeout) as response:
        content_range = response.headers.get("Content-Range", "")
        match = re.fullmatch(r"bytes 0-0/(\d+)", content_range)
        if response.status != 206 or not match:
            raise RuntimeError(f"Official endpoint did not honor one-byte range: {response.status} {content_range!r}")
        if len(response.read(1)) != 1:
            raise RuntimeError("Official endpoint returned no byte for the range probe")
        final = urlsplit(response.geturl())
        # Do not persist marketing/tracking query parameters from the redirect.
        origin = urlunsplit((final.scheme, final.netloc, final.path, "", ""))
        return {
            "source_page": OFFICIAL_PAGE,
            "apk_link": OFFICIAL_APK_LINK,
            "resolved_origin": origin,
            "etag": response.headers.get("ETag"),
            "content_length": int(match.group(1)),
            "last_modified": response.headers.get("Last-Modified"),
            "content_type": response.headers.get("Content-Type"),
        }


def fingerprint_changed(previous: dict[str, object] | None, current: dict[str, object]) -> bool:
    if previous is None:
        return True
    return any(previous.get(key) != current.get(key) for key in FINGERPRINT_FIELDS)


def check(state_path: Path, timeout: int = 45) -> tuple[bool, dict[str, object]]:
    current = fetch_metadata(timeout=timeout)
    previous = None
    if state_path.exists():
        previous = json.loads(state_path.read_text(encoding="utf-8"))
        if not isinstance(previous, dict):
            raise ValueError(f"State file must contain a JSON object: {state_path}")
    changed = fingerprint_changed(previous, current)
    if changed:
        state_path.parent.mkdir(parents=True, exist_ok=True)
        state_path.write_text(json.dumps(current, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return changed, current


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--state", type=Path, default=Path("state/official-apk.json"))
    parser.add_argument("--github-output", type=Path, help="write changed=true/false for a GitHub Actions step")
    parser.add_argument("--timeout", type=int, default=45)
    args = parser.parse_args(argv)
    try:
        changed, metadata = check(args.state, args.timeout)
    except Exception as exc:
        print(f"error: upstream check failed: {exc}", file=sys.stderr)
        return 2

    print(json.dumps({"changed": changed, "metadata": metadata}, indent=2, ensure_ascii=False))
    if args.github_output:
        with args.github_output.open("a", encoding="utf-8") as output:
            output.write(f"changed={'true' if changed else 'false'}\n")
    elif os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            output.write(f"changed={'true' if changed else 'false'}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
