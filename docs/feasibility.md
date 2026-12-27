# Feasibility and first milestone

**Status: not a playable port; no NRO release exists.** This note records the initial feasibility assessment and the evidence needed before implementation.

## What the wrapper examples demonstrate

Some Switch homebrew projects run a game's original Android ARM64 native library inside a game-specific compatibility layer. For example, NaGaa95's `ctr2_nx` README says it targets Cut the Rope 2 Android ARM64 version 1.47.1, loads that game's shared library, and expects the user to extract that APK's contents beside the NRO. It also documents specific devkitPro libraries and build steps. This is an existence proof for a *per-game wrapper*, not a general APK-to-NRO converter.

Reference: https://github.com/NaGaa95/ctr2_nx

A second example, `tsto-nx`, documents a custom Horizon layer for a particular game's Android engine and a built-in local server because that game's original services were unavailable. Its architecture and game-specific server work cannot be assumed to apply to LDoE.

Reference: https://github.com/neverlless/tsto-nx

## LDoE facts and APK acquisition

The official KEFIR [game page](https://kefirgames.com/games/last-day-on-earth) provides a **Download APK** link and release notes. The official package was downloaded to the analysis workspace (not committed), is `1,253,355,494` bytes, passed ZIP CRC validation, and has SHA-256 `700321db587a3fe5e452b4cae728a2f2ce8898e4b4af6ee294dc96ba7736a0c3`. See [the static APK report](apk-analysis.md) for observed engine and dependency evidence.

The official [Google Play listing](https://play.google.com/store/apps/details?id=zombie.survival.craft.z) identifies package ID `zombie.survival.craft.z` and says a stable internet connection is required. The target is confirmed as **Switch 1 with homebrew**.

## First milestone: inspect the official APK (complete)

The archive inventory confirms Android ABIs `arm64-v8a` and `armeabi-v7a`, Unity IL2CPP markers (`libunity.so`, `libil2cpp.so`, Unity Data and metadata), and Android native library dependencies. The binary manifest reports version `1.55.2` (code `5000024`), minimum SDK 28, and target SDK 36; details are in [the APK report](apk-analysis.md). This establishes the engine from package contents rather than assumption.

## Compatibility factors

An ARM64 `.so` being present does not prove it can run on Horizon. The next assessment must establish the Android/JNI and Bionic APIs used, graphics and input paths, storage, network/login requirements, service dependencies, memory use, and any compatibility or integrity checks. No bypass of access controls or game-service protections is part of this plan.

## Release gate

Do not publish an NRO release until a game-specific implementation builds, boots on real hardware, passes a documented playability smoke test, and clearly records its supported APK version. When a new APK changes incompatible native code or interfaces, the wrapper must be updated and retested; CI alone cannot guarantee compatibility.

## Current blocker

The first inventory is complete. The blocker is now the game-specific compatibility layer: matching ARM64 alone does not resolve Unity's Android JNI, Bionic, EGL/media, input, storage, or online-service dependencies. No wrapper source, NRO implementation, or playable release exists yet. Do not commit APKs, extracted proprietary assets, account tokens, or signing keys to this repository.
