# Release and update policy

A new APK is a new compatibility target, not a guaranteed new NRO build. The wrapper may depend on specific native symbols, JNI behavior, asset layout, or engine ABI; an upstream update can change any of these.

Once a tested port exists, the intended update workflow is:

1. Detect a new official version from KEFIR's releases page or APK metadata.
2. Download the official package in a controlled CI run without committing it.
3. Compare package/version/ABI/native-library fingerprints with the last known-good build.
4. Stop for maintainer review if native inputs changed; do not label an untested build as compatible.
5. Build and run automated host-side checks; publish a candidate artifact only after successful checks.
6. Require real Switch 1 smoke testing before marking a release stable.

This repository does not yet contain the game-specific wrapper or a runnable NRO. The update workflow is therefore documented but intentionally not enabled; an automated job cannot create the missing compatibility implementation.
