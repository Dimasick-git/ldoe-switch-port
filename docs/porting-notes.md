# Porting notes for the first compatibility spike

The official APK is Unity IL2CPP, not a single stand-alone ARM64 game library. `libunity.so` imports Android libraries such as `libandroid.so`, `libEGL.so`, and `libmediandk.so`; the `libil2cpp.so` binary alone has 285 undefined dynamic-symbol entries. Matching AArch64 code generation does not provide Android's linker, JNI, Bionic, EGL, lifecycle, or service APIs.

Two public Switch projects show per-title approaches, not a general APK converter:

- [`ctr2_nx`](https://github.com/NaGaa95/ctr2_nx) runs a specific Android build of Cut the Rope 2 with a large set of Unity, JNI, NDK, graphics, media, and audio shims. Its code and game assets are specific to that title and version.
- [`tsto-nx`](https://github.com/neverlless/tsto-nx) loads a specific native engine and implements title-specific JNI, system APIs, and an offline service layer. That architecture is not evidence that its engine layer works for LDoE.

## Prototype gate

The current `switch/probe` target is only an NRO boot/input probe. The next code-bearing compatibility step must be based on a machine-readable import inventory for the exact official APK and must avoid bypassing integrity controls or substituting for KEFIR services. No game compatibility should be claimed until the required imports, dynamic relocations, JNI entry points, Unity graphics path, storage, lifecycle, and online requirements have been inventoried.

The official APK remains a user-supplied local file. CI may build the open wrapper code and report metadata, but it must not upload the proprietary APK or extracted game assets. A release containing the game itself is not part of this project; the user's local licensed copy must remain separate.
