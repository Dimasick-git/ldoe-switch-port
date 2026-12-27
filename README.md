# LDoE Horizon Port

> Feasibility and porting workspace for running a user-supplied, official Android build of **Last Day on Earth: Survival** as a Nintendo Switch homebrew application.

**Status:** official APK inspected; diagnostic NRO probe source and CI workflow are added, awaiting build and console testing. **There is no playable game port.**

[![CI](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/ci.yml/badge.svg)](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/ci.yml)

## Project scope

This is a game-specific Android-native wrapper investigation for **Switch 1 / Horizon**. It is not an Android emulator or universal APK-to-NRO converter. The current `switch/probe` target only tests NRO startup and controller input; it does not load the APK or run the game.

The official [KEFIR game page](https://kefirgames.com/games/last-day-on-earth) links to the APK download and update notes. The current official APK was downloaded and passed archive integrity checks; its Unity IL2CPP and Android dependency inventory is recorded in [the APK analysis](docs/apk-analysis.md). The probe is not a game-specific implementation.

## Repository layout

```text
docs/                     feasibility, architecture, roadmap, automation, porting notes
tools/                    APK inspector, fingerprint checker, resumable downloader
tests/                    offline tests for project tools
.github/workflows/        CI, APK watcher, diagnostic NRO build
switch/probe/             diagnostic libnx NRO; does not load the game
state/                    last observed official APK metadata
Makefile                  local test, check, inspect, and download commands
```

## Inspect an APK

The inspector reports archive metadata, Android ABIs, native `.so` libraries, and engine-related markers. It does not modify, extract, execute, decompile, or upload the APK.

```bash
python3 tools/inspect_apk.py /path/to/official-build.apk
python3 tools/inspect_apk.py /path/to/official-build.apk --json report.json
python3 tools/inspect_apk.py /path/to/official-build.apk --verify-crc
```

The CRC option reads all archive members and may take a while for a large package. Package and version metadata are included when Android SDK tools (`apkanalyzer` or `aapt`) are installed.

The GitHub Actions **Watch official APK** workflow checks the official link daily. On a changed fingerprint it downloads and inspects the APK, then uploads only the JSON report. The separate **Build Switch NRO probe** workflow builds a diagnostic NRO artifact; it does not create issues, include the APK, or claim to run the game. See [automation details](docs/automation.md), [porting notes](docs/porting-notes.md), and [probe instructions](switch/probe/README.md).

Run local source checks with:

```bash
make check
```

## Handling game files

Use only a copy you are authorized to use. APKs, extracted assets, and account data are excluded by `.gitignore`; do not commit them. A private repository does not grant redistribution rights. Keep the official APK separate and local; GitHub artifacts/releases contain only wrapper code and permitted diagnostics, never the proprietary game package.

## Release gate

A playable release must identify the exact supported APK version, build reproducibly, boot on Switch 1 outside applet mode, pass a documented playability test, and state unsupported features. A new APK may require wrapper changes and fresh hardware testing; automatic download alone cannot guarantee compatibility.

Start with the [APK analysis](docs/apk-analysis.md), [feasibility assessment](docs/feasibility.md), [architecture](docs/architecture.md), [roadmap](docs/roadmap.md), and [release policy](docs/release-policy.md).
