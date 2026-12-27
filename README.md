# Last Day on Earth — Switch port workspace

Private workspace for evaluating a **lawful** Nintendo Switch port. This repository is not a working game port or launcher yet.

## Important: APK is not an NRO

An Android APK cannot be converted into a Nintendo Switch NRO by renaming it or running a file-conversion step. APKs contain Android application code and dependencies; an NRO is a Switch homebrew executable built for the Switch platform. A playable port requires platform-compatible source code, an appropriate legal SDK/toolchain, replacement or porting of Android-specific services, and authorization to use the game's code and assets.

Do not upload APKs, extracted proprietary assets, signing keys, or credentials here unless you have the rights and a clear legal basis to do so. Keeping this repository private does not grant those rights.

## What is needed before implementation

- Written permission or other clear authorization from the game's rights holder to create and distribute a Switch port.
- Source code that may legally be ported, or an authorized source release from the rights holder. An APK alone is not sufficient.
- A Switch development environment and build tools that you are licensed to use.
- A platform-port plan for rendering, input, networking, storage, account services, and game updates.
- A clean-room, reproducible build pipeline that compiles authorized source into an NRO; it must not claim that an APK has been converted.

## Intended automation (once authorized source exists)

1. Validate the source revision and required build configuration.
2. Build using an authorized Switch toolchain in a protected CI environment.
3. Run available checks and fail if required source or toolchain inputs are missing.
4. Publish an NRO artifact only after a successful build and explicit review.

No APK-to-NRO workflow is provided because it would create a mislabeled, nonfunctional artifact rather than a port.

## Current status

The project is in feasibility assessment only. See [docs/feasibility.md](docs/feasibility.md) for the evidence, first APK inspection milestone, and release gate. There is no playable NRO release yet.
