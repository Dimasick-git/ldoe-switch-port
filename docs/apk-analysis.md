# Official APK — static inventory

**Observed:** 2026-12-27. **This report records metadata only; the APK is not stored in this repository.**

## Source and integrity

The file came from the **Download APK** link on KEFIR's official LDoE page.[1] The link resolves to `last-day-client.kefirgames.com`. The downloaded archive is `1,253,355,494` bytes. The resumable downloader completed a ZIP CRC test successfully and calculated SHA-256:

```text
700321db587a3fe5e452b4cae728a2f2ce8898e4b4af6ee294dc96ba7736a0c3
```

The binary Android manifest identifies package `zombie.survival.craft.z`, version name `1.55.2`, version code `5000024`, minimum SDK 28, and target SDK 36. Google Play also states that a stable internet connection is required.[2] The official download fingerprint is available separately in `state/official-apk.json`.

## Archive and ABI

The ZIP contains **7,886 entries**, 10 DEX files (`classes.dex` through `classes10.dex`), and 27 native shared libraries for each of two Android ABIs: `arm64-v8a` and `armeabi-v7a`. The ARM64 native files inspected are ELF64, little-endian, and report the AArch64 machine type, matching the Switch 1 CPU architecture at the instruction-set level.

## Engine evidence and large libraries

The package contains `libunity.so`, `libil2cpp.so`, `assets/bin/Data/`, and `assets/bin/Data/Managed/Metadata/global-metadata.dat`; these markers identify a **Unity IL2CPP** build.

| ARM64 library / component | APK size | Observation |
|---|---:|---|
| `libil2cpp.so` | 181,613,144 bytes | Unity IL2CPP native runtime/game binary |
| `libunity.so` | 25,110,144 bytes | Unity Android engine library |
| `libFirebaseCppApp-13_17_0.so` | 4,237,672 bytes | Firebase C++ integration library |
| `libenet.so` | 45,528 bytes | ENet native library |
| `libnms.so` | 293,672 bytes | Present; role not determined from filename alone |
| `libpglarmor.so` | 68,600 bytes | Present; role not determined from filename alone |

`readelf -d` reports that the ARM64 Unity library depends on Android libraries including `libandroid.so`, `libEGL.so`, `libmediandk.so`, `liblog.so`, `libz.so`, `libm.so`, `libdl.so`, and `libc.so`. `libil2cpp.so` directly needs `liblog.so`, `libm.so`, `libdl.so`, and `libc.so`. This is a native-ABI dependency inventory, not a complete list of APIs used at runtime.

## Engineering implication

The app is not a single portable ARM64 library. It is a large Unity IL2CPP application with substantial engine and game binaries, Android graphics/media dependencies, DEX/JNI-side integration, assets, and an online-service requirement. The matching ARM64 ABI is encouraging but **does not establish Horizon compatibility**. A playable Switch NRO would need a game-specific native/JNI/Bionic integration, graphics and input adaptation, storage/network handling, and testing against KEFIR's live services. An offline-server approach for an unrelated title would not satisfy the official listing's online requirement.

This report does not decompile code, patch the APK, or claim that those services can be run on Switch. It establishes the next prototype boundary only. **No LDoE wrapper source, NRO build target, or playable release exists yet.**

## Next checks

1. Teach the inspector and daily workflow to include package version and Android SDK levels in every new APK report.
2. Inventory required JNI and graphics/media interfaces from the wrapper's observed imports and runtime logs, without bypassing integrity or access controls.
3. Decide whether an authorized, version-pinned Switch 1 prototype is technically feasible before investing in a full port.

## References

[1]: https://kefirgames.com/games/last-day-on-earth "KEFIR Last Day on Earth: Survival"
[2]: https://play.google.com/store/apps/details?id=zombie.survival.craft.z "Last Day on Earth: Survival on Google Play"
