# Roadmap and release gates

## Phase 0 — project setup (done)

- Private repository created.
- Scope documented as a game-specific Switch 1 wrapper investigation.
- Offline CI checks added for the APK inventory tool.

## Phase 1 — package inventory (in progress)

- Download the current APK from KEFIR's official link.
- Verify exact byte count and SHA-256.
- Run the read-only inspector and record package/version, ABI, native library and engine evidence.
- Do not store the APK or extracted game data in the repository.

## Phase 2 — compatibility decision (blocked on Phase 1)

- Identify runtime, JNI, graphics, input, storage, networking, and platform dependencies.
- Estimate a minimal prototype; document blockers before coding an app-specific loader.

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
