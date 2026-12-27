# Official APK update automation

The `Watch official APK` GitHub Actions workflow runs daily at 06:23 UTC and can also be started manually from **Actions → Watch official APK → Run workflow**. It probes the official KEFIR download link with a one-byte HTTP `Range` request, because the redirect service rejects `HEAD`. That obtains the archive's ETag, total byte count, modification date, content type, and final host without downloading the full APK.

When the fingerprint changes, the workflow immediately downloads the new APK from KEFIR with the resumable range downloader `tools/download_official_apk.py`, validates the ZIP, and runs `tools/inspect_apk.py`, and uploads only the JSON inspection report as a 30-day workflow artifact. It records the new fingerprint in `state/official-apk.json`. It does not create GitHub issues, and it never uploads the APK itself to the repository or as an Actions artifact.

**The workflow does not build an NRO yet.** There is no game-specific LDoE wrapper/build target in this repository, so producing an NRO now would be fake. Once that implementation exists and has a working build, the update job can be extended to build a candidate NRO. A changed APK still needs compatibility validation and real Switch 1 testing before a stable release is claimed.
