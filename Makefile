PYTHON ?= python3

.PHONY: test check inspect analyze-native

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

.PHONY: download
download:
	@test -n "$(OUT)" || (echo 'Usage: make download OUT=/path/to/game.apk' >&2; exit 2)
	$(PYTHON) tools/download_official_apk.py --output "$(OUT)"
