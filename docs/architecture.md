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

This is an investigation diagram, not an implementation claim. The exact engine and native ABI of the downloaded package are not yet confirmed. No Android API compatibility layer, loader, graphics bridge, or game service integration is implemented in this repository today.

## Stages

1. **Acquire and identify one official build.** Follow the KEFIR APK link, verify archive size/hash, record package/version/ABI, and keep the binary outside Git.
2. **Read-only inventory.** Use `tools/inspect_apk.py` to list ZIP members, native libraries, ABIs, and engine markers. Confirm metadata with Android SDK tools if available.
3. **Compatibility assessment.** Determine which native/runtime APIs the game actually needs and whether Horizon equivalents or legal shims are feasible. Identify network, login, and anti-tamper constraints without bypassing them.
4. **Minimal boot experiment.** Only after the static assessment: build an isolated, version-pinned prototype for Switch 1 and test on real hardware.
5. **Playable vertical slice.** Validate display, touch/controller input, audio, saves, and official online services as applicable.
6. **Release automation.** Add an NRO build/release workflow only when the source builds deterministically and hardware smoke tests exist. A new APK triggers a compatibility review; it does not automatically imply wrapper compatibility.

## Security / scope

APK inspection must be read-only and the original file stays outside source control. Do not put user accounts, service tokens, Nintendo keys, signing material, or proprietary assets in Actions logs or Git. Do not bypass game access controls or service protections.
