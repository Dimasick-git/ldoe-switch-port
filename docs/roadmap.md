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

## Phase 3 — prototype (not started)

- Build only against a pinned APK version and the licensed Switch homebrew toolchain.
- Produce diagnostic NRO builds only for controlled testing; no public release yet.
- Test boot and crash/log paths on Switch 1 hardware.

## Phase 4 — playable release (not started)

A versioned release requires all of the following:

- reproducible build from committed source;
- supported APK version and ABI explicitly documented;
- real-console smoke test for launch, display, controls, audio, save/load, and network/login as applicable;
- no private keys, user credentials, or game binaries embedded in CI logs/artifacts;
- release notes describing known limitations and compatibility of later APK updates.

**Current release status: none.** No NRO artifact is available yet.
