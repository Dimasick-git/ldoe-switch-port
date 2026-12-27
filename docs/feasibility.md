# Feasibility and first milestone

**Status: not a playable port; no NRO release exists.** This note records the initial feasibility assessment and the evidence needed before implementation.

## What the wrapper examples demonstrate

Some Switch homebrew projects run a game's original Android ARM64 native library inside a game-specific compatibility layer. For example, NaGaa95's `ctr2_nx` README says it targets Cut the Rope 2 Android ARM64 version 1.47.1, loads that game's shared library, and expects the user to extract that APK's contents beside the NRO. It also documents specific devkitPro libraries and build steps. This is an existence proof for a *per-game wrapper*, not a general APK-to-NRO converter.

Reference: https://github.com/NaGaa95/ctr2_nx

A second example, `tsto-nx`, documents a custom Horizon layer for a particular game's Android engine and a built-in local server because that game's original services were unavailable. Its architecture and game-specific server work cannot be assumed to apply to LDoE.

Reference: https://github.com/neverlless/tsto-nx

## LDoE facts and APK acquisition

The official KEFIR [game page](https://kefirgames.com/games/last-day-on-earth) provides a **Download APK** link and release notes. The link resolves to the official `last-day-client.kefirgames.com` host and serves an Android package directly. At the time checked, the server reported `application/vnd.android.package-archive`, `1,253,355,494` bytes, and `Last-Modified: 2026-12-16`. The file is being downloaded to the analysis workspace, not committed to Git.

The official [Google Play listing](https://play.google.com/store/apps/details?id=zombie.survival.craft.z) identifies package ID `zombie.survival.craft.z` and says a stable internet connection is required. The target is confirmed as **Switch 1 with homebrew**.

## First milestone: inspect the official APK

After the download completes, verify exact file size and SHA-256, then run `tools/inspect_apk.py` read-only. Record the package/version metadata where available, Android ABIs, native libraries, and engine markers. Establish the engine from actual package contents rather than assuming Unity or another runtime.

## Compatibility factors

An ARM64 `.so` being present does not prove it can run on Horizon. The next assessment must establish the Android/JNI and Bionic APIs used, graphics and input paths, storage, network/login requirements, service dependencies, memory use, and any compatibility or integrity checks. No bypass of access controls or game-service protections is part of this plan.

## Release gate

Do not publish an NRO release until a game-specific implementation builds, boots on real hardware, passes a documented playability smoke test, and clearly records its supported APK version. When a new APK changes incompatible native code or interfaces, the wrapper must be updated and retested; CI alone cannot guarantee compatibility.

## Current blocker

No additional user input is needed for the first inventory step: official APK acquisition is in progress and the target is known. The APK must finish downloading and pass archive integrity checks before the game-specific compatibility assessment can start. Do not commit APKs, extracted proprietary assets, account tokens, or signing keys to this repository. A game-specific NRO implementation and playable release do not exist yet.
