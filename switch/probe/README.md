# Switch diagnostic NRO probe

This target builds `ldoe-switch-probe.nro` with libnx. It checks that an NRO starts under Switch homebrew and accepts controller input. The screen states the current tested APK version and identifies the missing Android runtime layer.

**This is not a game port.** It does not read or launch an APK, load ELF libraries, render Unity, implement Android/JNI/Bionic APIs, or connect to KEFIR services. It contains no game code or assets.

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

## Test on Switch

Copy `ldoe-switch-probe.nro` to the SD card and start it from the homebrew menu. Press `+` to exit. Real-device testing is still required; a successful compile only proves that the NRO was produced.

The `Build Switch NRO probe` GitHub Actions workflow builds a short-lived diagnostic artifact. The artifact is not a playable release. Do not add the proprietary APK to the repository or workflow artifact; keep the user's official copy local and separate.
