# Switch diagnostic NRO probe

This target builds `ldoe-switch-probe.nro` with libnx. It checks that the NRO starts under Switch homebrew and accepts controller input. The screen states the current tested APK version and clearly identifies the missing Android runtime layer.

**This is not a game port.** It does not read or launch an APK, load ELF libraries, render Unity, implement Android/JNI/Bionic APIs, or connect to KEFIR services. It contains no game code or assets.

The `Build Switch NRO probe` GitHub Actions workflow builds this diagnostic NRO in the official `devkitpro/devkita64` container and stores it as a short-lived workflow artifact. The artifact is not a playable release. Do not add the proprietary APK to the repository or the workflow artifact; keep the user's official copy on the SD card or another authorized local location.

To build locally with devkitPro and libnx installed:

```sh
make -C switch/probe
```

On Switch, start the `.nro` from the homebrew menu and press `+` to exit. Real-device testing is still required; a successful CI build only proves compilation.
