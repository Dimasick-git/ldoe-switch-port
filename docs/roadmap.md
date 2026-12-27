# Roadmap and release gates

## Phase 0 — project setup (done)

- Private repository created.
- Scope documented as a game-specific Switch 1 wrapper investigation.
- Offline CI checks added for the APK inventory tool.

## Phase 1 — package inventory (done)

- Downloaded the current APK from KEFIR's official link; verified byte count, SHA-256, and ZIP CRC.
- Recorded Android ABIs, native libraries, Unity IL2CPP markers, and selected ELF dependencies in [the APK analysis](apk-analysis.md).
- Decoded manifest metadata: version `1.55.2`, code `5000024`, min SDK 28, target SDK 36.
- The APK and extracted game data are not stored in the repository.

## Phase 2 — compatibility decision (in progress)

- Static ARM64 ELF inventory completed: 27 libraries, 895 unique undefined imports, and 1,231,495 relocation entries; see [APK analysis](apk-analysis.md).
- Continue assessing Unity IL2CPP, dynamically resolved JNI/Bionic APIs, EGL/media, input, storage, networking, and platform dependencies.
- Estimate a minimal game-specific compatibility prototype and document blockers before implementing an app loader.
- ARM64 ABI match is necessary but not proof that the Android engine can run on Horizon.

## Phase 3 — diagnostic NRO probe (hardware boot confirmed; APK-path check added)

- `switch/probe` builds a libnx diagnostic NRO for the pinned APK version; user confirmed it starts on Switch hardware.
- The build ran in the official devkitPro container. The output has the `NRO0` header.
- Two local builds from different source paths were byte-identical.
- The probe now checks for an APK at `sdmc:/LDOE/.apk`, prints its size, and checks for a ZIP signature. This is not APK validation or game loading.
- Verify controller input and the APK-path message on hardware after building version `0.2.0`; separately implement and test Android/Unity compatibility.

## Phase 4 — playable release (not started)

A versioned game release requires all of the following:

- reproducible build from committed game-wrapper source;
- supported APK version and ABI explicitly documented;
- real-console smoke test for launch, display, controls, audio, save/load, and network/login as applicable;
- no private keys, user credentials, or game binaries embedded in CI logs/artifacts;
- release notes describing known limitations and compatibility of later APK updates.

**Current release status: none.** The diagnostic NRO is not a playable port. The original proprietary APK will not be included in GitHub releases; users keep their authorized official copy separately.
