# Feasibility and first milestone

**Status: not a playable port; no NRO release exists.** This note records the initial feasibility assessment and the evidence needed before implementation.

## What the wrapper examples demonstrate

Some Switch homebrew projects run a game's original Android ARM64 native library inside a game-specific compatibility layer. For example, NaGaa95's `ctr2_nx` README says it targets Cut the Rope 2 Android ARM64 version 1.47.1, loads that game's shared library, and expects the user to extract that APK's contents beside the NRO. It also documents specific devkitPro libraries and build steps. This is an existence proof for a *per-game wrapper*, not a general APK-to-NRO converter.

Reference: https://github.com/NaGaa95/ctr2_nx

A second example, `tsto-nx`, documents a custom Horizon layer for a particular game's Android engine and a built-in local server because that game's original services were unavailable. Its architecture and game-specific server work cannot be assumed to apply to LDoE.

Reference: https://github.com/neverlless/tsto-nx

## LDoE facts confirmed so far

The official Google Play listing identifies the app as **Last Day on Earth: Survival**, developer **KEFIR!**, package ID `zombie.survival.craft.z`, and says a stable internet connection is required. The listing page is metadata and does not provide the raw APK binary for this project to inspect.

Reference: https://play.google.com/store/apps/details?id=zombie.survival.craft.z

## First milestone: inspect one user-provided APK

Before writing an app-specific loader or claiming compatibility, inspect a single APK the user is authorized to use and record:

- version name/code and package metadata;
- available ABIs and whether ARM64 native libraries are present;
- native library names and sizes, without modifying them;
- whether the app uses Unity/IL2CPP or a different engine (to be established from actual package contents, not presumed);
- required Android/JNI interfaces and API assumptions;
- network/service dependencies and whether the target build can authenticate and play on its real services;
- target console model, firmware/homebrew environment, and memory requirements.

This is a feasibility check only. An ARM64 `.so` being present does not prove it can run on Horizon. Graphics, input, Android/Bionic/JNI APIs, permissions, storage, network, anti-tamper/DRM and updates can all require separate engineering. No bypass of access controls or game-service protections is part of this plan.

## Release gate

Do not publish an NRO release until a game-specific implementation builds, boots on real hardware, passes a documented playability smoke test, and clearly records its supported APK version. When a new APK changes incompatible native code or interfaces, the wrapper must be updated and retested; CI alone cannot guarantee compatibility.

## Next required input

Provide one legally obtained APK for a specific version (or a lawful package dump you can share), plus the target (Switch 1 or Switch 2) and homebrew environment. Do not commit proprietary APKs, signing keys, account tokens, or personal data to this repository. Until that input is available, a game-specific NRO implementation and release cannot be built or validated.
