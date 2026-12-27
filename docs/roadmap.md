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

- Assess the observed Unity IL2CPP runtime, JNI/Bionic, EGL/media, input, storage, networking, and platform dependencies.
- Estimate a minimal prototype and document blockers before coding an app-specific loader.
- ARM64 ABI match is necessary but not proof that the Android engine can run on Horizon.

## Phase 3 — diagnostic NRO probe (source added; build and hardware test pending)

- `switch/probe` contains a libnx NRO that reports the pinned APK version and checks the standard controller input loop.
- GitHub Actions builds it in the official devkitPro `devkita64` container and uploads a short-lived artifact.
- This probe does not inspect, load, or launch the APK; it is not a game port or release.
- Test the NRO on Switch 1 hardware before beginning an Android library loader.

## Phase 4 — playable release (not started)

A versioned release requires all of the following:

- reproducible build from committed source;
- supported APK version and ABI explicitly documented;
- real-console smoke test for launch, display, controls, audio, save/load, and network/login as applicable;
- no private keys, user credentials, or game binaries embedded in CI logs/artifacts;
- release notes describing known limitations and compatibility of later APK updates.

**Current release status: none.** No playable NRO exists. A diagnostic NRO artifact may be produced for boot/input testing only.
