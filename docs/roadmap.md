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
- Estimate a minimal game-specific compatibility prototype and document blockers before implementing an app loader.
- ARM64 ABI match is necessary but not proof that the Android engine can run on Horizon.

## Phase 3 — diagnostic NRO probe (local build passed; hardware test pending)

- `switch/probe` builds a libnx diagnostic NRO for the pinned APK version; it reports that game loading is not implemented.
- The build ran in the official devkitPro container. The output has the `NRO0` header.
- Two local builds from different source paths were byte-identical.
- GitHub Actions builds and uploads the probe as a short-lived artifact; the newest deterministic build will be checked after the local validation commit is pushed.
- Test boot and controller input on Switch 1 hardware. This probe does not inspect, load, or launch the APK.

## Phase 4 — playable release (not started)

A versioned game release requires all of the following:

- reproducible build from committed game-wrapper source;
- supported APK version and ABI explicitly documented;
- real-console smoke test for launch, display, controls, audio, save/load, and network/login as applicable;
- no private keys, user credentials, or game binaries embedded in CI logs/artifacts;
- release notes describing known limitations and compatibility of later APK updates.

**Current release status: none.** The diagnostic NRO is not a playable port. The original proprietary APK will not be included in GitHub releases; users keep their authorized official copy separately.
