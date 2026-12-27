# Architecture and staged implementation

## Intended runtime shape

```text
Official user-supplied APK
       │ read-only inspection / version pin
       ▼
Game-specific Switch NRO wrapper ── Horizon/libnx input, storage, audio, graphics
       │                                  │
       ├── Android ABI loader             └── Switch-specific compatibility shims
       ├── JNI/Bionic surface
       └── app assets and native code
                    │
                    ▼
      official game services over network (if compatible)
```

The current APK is confirmed as Unity IL2CPP for Android ARM64. `switch/probe` is a compiled NRO boot/input test only. No Android ABI loader, JNI/Bionic layer, Unity graphics bridge, or game-service integration exists yet.

## Stages

1. **Acquire and identify one official build — complete.** The analysis target is KEFIR package version `1.55.2` / code `5000024`. Keep the APK outside Git.
2. **Read-only inventory — complete.** The package contains Unity IL2CPP libraries and Android graphics/media dependencies; see [APK analysis](apk-analysis.md).
3. **Compatibility assessment — active.** Inventory ELF imports, relocations, JNI entry points, Unity graphics calls, and online requirements. Evaluate which interfaces can be implemented on Horizon without bypassing game controls or services.
4. **NRO boot probe — locally built.** The libnx probe builds in the official devkitPro container, carries the `NRO0` header, and has produced identical bytes from two different local source paths. It only tests NRO startup and controller input. It has not been tested on a real Switch.
5. **Android/Unity compatibility prototype — not started.** Do not load the game library until its dependencies and initialization contract are mapped.
6. **Playable vertical slice — not started.** Validate display, controller input, audio, saves, and official online services on hardware.
7. **Playable release — not started.** Add release automation only after a reproducible game-specific build and hardware smoke tests. APK updates trigger compatibility review; they do not imply wrapper compatibility.

## Security and scope

APK inspection must be read-only and the original file stays outside source control. Do not put user accounts, service tokens, Nintendo keys, signing material, or proprietary assets in Actions logs or Git. Do not bypass game access controls or service protections.
