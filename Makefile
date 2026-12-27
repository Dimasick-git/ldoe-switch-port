PYTHON ?= python3

.PHONY: test check inspect analyze-native stage-apk

test:
	$(PYTHON) -m unittest discover -s tests -v

check: test
	$(PYTHON) -m compileall -q tools tests

inspect:
	@test -n "$(APK)" || (echo 'Usage: make inspect APK=/path/to/game.apk' >&2; exit 2)
	$(PYTHON) tools/inspect_apk.py "$(APK)"

analyze-native:
	@test -n "$(APK)" || (echo 'Usage: make analyze-native APK=/path/to/game.apk' >&2; exit 2)
	$(PYTHON) tools/analyze_native_deps.py "$(APK)" --abi arm64-v8a

stage-apk:
	@test -n "$(APK)" || (echo 'Usage: make stage-apk APK=/path/to/game.apk SD_ROOT=/path/to/sd' >&2; exit 2)
	@test -n "$(SD_ROOT)" || (echo 'Set SD_ROOT to the mounted SD card root' >&2; exit 2)
	$(PYTHON) tools/stage_apk_to_sd.py --apk "$(APK)" --sd-root "$(SD_ROOT)" $(if $(filter 1 true yes,$(REPLACE)),--replace,)

.PHONY: download
download:
	@test -n "$(OUT)" || (echo 'Usage: make download OUT=/path/to/game.apk' >&2; exit 2)
	$(PYTHON) tools/download_official_apk.py --output "$(OUT)"
