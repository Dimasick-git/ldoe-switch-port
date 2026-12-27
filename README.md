# LDoE Horizon Port

> Feasibility and porting workspace for running a user-supplied, official Android build of **Last Day on Earth: Survival** as a Nintendo Switch homebrew application.

**Status:** Diagnostic NRO boot on Switch hardware is confirmed by the user. The probe now checks for the APK at `sdmc:/LDOE/.apk`; it still does **not** launch the game. Android/Unity compatibility remains unimplemented.

[![CI](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/ci.yml/badge.svg)](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/ci.yml)

## Project scope

This is a game-specific Android-native wrapper investigation for **Switch 1 / Horizon**. It is not an Android emulator or universal APK-to-NRO converter. The current `switch/probe` target tests NRO startup and checks that an APK-shaped ZIP file is present at the configured SD path; it does not parse the APK, load its libraries, or run the game.

The official [KEFIR game page](https://kefirgames.com/games/last-day-on-earth) links to the APK download and update notes. The current official APK was downloaded and passed archive integrity checks; its Unity IL2CPP and Android dependency inventory is recorded in [the APK analysis](docs/apk-analysis.md).

## Repository layout

```text
docs/                     feasibility, architecture, roadmap, automation, porting notes
tools/                    APK inspector, ELF scanner, SD staging, fingerprint checker, downloader
tests/                    offline tests for project tools
.github/workflows/        CI, APK watcher, diagnostic NRO build
switch/probe/             diagnostic libnx NRO; does not load the game
state/                    last observed official APK metadata
Makefile                  local test, check, inspect, native analysis, SD staging, and download commands
```

## Inspect an APK

The inspector reports archive metadata, Android ABIs, native `.so` libraries, and engine-related markers. It does not modify, extract, execute, decompile, or upload the APK.

```bash
python3 tools/inspect_apk.py /path/to/official-build.apk
python3 tools/inspect_apk.py /path/to/official-build.apk --json report.json
python3 tools/inspect_apk.py /path/to/official-build.apk --verify-crc
make analyze-native APK=/path/to/official-build.apk
```

Package and version metadata are included when Android SDK tools (`apkanalyzer` or `aapt`) are installed. See [the current APK analysis](docs/apk-analysis.md).

The **Watch official APK** workflow checks KEFIR's link daily. On a changed fingerprint it downloads and inspects the APK, then uploads only the JSON report. The **Build Switch NRO probe** workflow builds a diagnostic NRO artifact; it does not create issues, include the APK, or claim to run the game. See [automation details](docs/automation.md), [porting notes](docs/porting-notes.md), and [probe instructions](switch/probe/README.md).

## Build the diagnostic probe

With devkitPro/libnx installed, run `make -C switch/probe`. A container-based build command and Switch test instructions are in [the probe README](switch/probe/README.md).

Run the Python source checks with `make check`. The native dependency analyzer requires `readelf` or `llvm-readelf`; it streams ARM64 `.so` members to temporary files and never executes them.

## Handling game files

Use only a copy you are authorized to use. APKs, extracted assets, and account data are excluded by `.gitignore`; do not commit them. A private repository does not grant redistribution rights. The official APK remains separate from the wrapper and will not be included in GitHub releases or build artifacts.

To copy an authorized APK from a PC to a mounted Switch SD card, run the staging helper. It creates `LDOE/.apk`, refuses to overwrite unless requested, and verifies that the copied file's SHA-256 matches the source:

```bash
python3 tools/stage_apk_to_sd.py --apk /path/to/LastDayOnEarth.apk --sd-root /path/to/mounted/sd
```

On Windows, for example, use `py -3 tools\stage_apk_to_sd.py --apk "$env:USERPROFILE\Downloads\LastDayOnEarth.apk" --sd-root E:\`. Add `--replace` to update an existing `LDOE/.apk`. Then start the updated diagnostic NRO; it checks the path/ZIP header only and still does not launch Android or Unity.

## Release gate

A playable release must identify the exact supported APK version, build reproducibly, boot on Switch 1 outside applet mode, pass a documented playability test, and state unsupported features. A new APK may require wrapper changes and fresh hardware testing; automatic download alone cannot guarantee compatibility.

Start with the [feasibility assessment](docs/feasibility.md), [architecture](docs/architecture.md), [roadmap](docs/roadmap.md), and [release policy](docs/release-policy.md).
