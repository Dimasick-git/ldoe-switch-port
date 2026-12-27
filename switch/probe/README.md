# Switch diagnostic NRO probe

This target builds `ldoe-switch-probe.nro` with libnx. It checks NRO startup, attempts to read the configured APK path from the SD card, and reports file size plus a ZIP signature check.

**This is not a game port.** Finding the APK does not parse or launch it. The probe does not load ELF libraries, render Unity, implement Android/JNI/Bionic APIs, or connect to KEFIR services. It contains no game code or assets.

## Build locally

With devkitPro and libnx installed:

```sh
make -C switch/probe
```

Alternatively, with Podman and the official devkitPro image already pulled:

```sh
podman run --rm --network=none \
  -v "$PWD:/work:Z" -w /work/switch/probe \
  docker.io/devkitpro/devkita64:latest make
```

This Sandbox build was checked with the official [`devkitpro/devkita64` image](https://hub.docker.com/r/devkitpro/devkita64). The local NRO has the `NRO0` header, and two builds from different source paths produced identical bytes. The Makefile follows the public-domain [libnx application template](https://github.com/switchbrew/switch-examples/tree/master/templates/application). See the [Switch development setup guide](https://switchbrew.org/wiki/Setting_up_Development_Environment) for native toolchain installation.

## Put the APK on the SD card and test

Use `tools/stage_apk_to_sd.py` from a PC where the Switch SD card is mounted. For example: `python3 tools/stage_apk_to_sd.py --apk /path/to/official.apk --sd-root /path/to/sd`. It creates `LDOE/.apk`, verifies the copy by SHA-256, and refuses to overwrite an existing file unless `--replace` is supplied. The target is a dot-prefixed filename and may be hidden in some file managers. Do not put the APK in the Git repository or rename it to an NRO.

Copy `ldoe-switch-probe.nro` to the SD card and start it from the homebrew menu. Confirm that the screen reports the APK as found, shows its byte size, and recognizes the ZIP signature. Press `+` to exit. The probe does not validate the APK's integrity or run the game.

The `Build Switch NRO probe` GitHub Actions workflow builds a short-lived diagnostic artifact. The artifact is not a playable release. Do not add the proprietary APK to the repository or workflow artifact; keep the user's official copy local and separate.
