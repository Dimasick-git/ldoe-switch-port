# Official APK update monitor

The `Watch official APK` GitHub Actions workflow checks the official KEFIR download link once per day using a one-byte HTTP `Range` request. KEFIR's redirect service rejects `HEAD`, so the range probe follows the official APK redirect and reads only one byte while obtaining the archive's total length, ETag, modification date, and content type. It compares those values with `state/official-apk.json`.

If the fingerprint changes, the workflow opens a GitHub issue requesting compatibility review and records the new fingerprint. The workflow does **not** download the full 1.25 GB APK on every run, commit game files, or build and publish an NRO. A later build pipeline can be added only after a game-specific wrapper exists and is validated; a changed Android binary may not be compatible with the existing wrapper.

You can run it manually from **Actions → Watch official APK → Run workflow**. Scheduled runs are daily at 06:23 UTC. Marketing/tracking query parameters from the redirect are discarded before the destination is recorded.
