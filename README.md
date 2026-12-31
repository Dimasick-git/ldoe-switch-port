# LDOE NX для Nintendo Switch

[Инструкция на русском](docs/ldoe-oled-ru.md) · [Релизы](https://github.com/Dimasick-git/ldoe-switch-port/releases) · [Проверка обновлений](docs/automation.md)

Экспериментальный загрузчик официальной ARM64-сборки Last Day on Earth 1.55.2 (5000024) для Atmosphère. Установщик проверяет ваш APK и готовит ресурсы на карте. В приватном релизе доступны ZIP, два отдельных NRO и оригинальный LDOE.apk с сайта KEFIR. Сохраните APK на карте как `/LDOE/.apk`. В Git хранятся исходники и метаданные без файлов игры и профиля.

На OLED проверены выход на карту, бой, сенсор и Joy-Con, звук, Google Web через совместимый HOME и сохранение выбранного персонажа. Остаются проблемы с переходами и сетью. Время загрузки и стабильные 60 FPS не гарантируются.

## Сборка

Используйте devkitA64 и пакеты из [скрипта сборки](tools/build_candidate.sh). Распакуйте mesa-nx-gm20b.zip из [зависимостей](https://github.com/Dimasick-git/ldoe-switch-port/releases/tag/mesa-nx-gm20b-1) в third_party/mesa-nx. Контрольная сумма закреплена в [.github/actions/candidate/action.yml](.github/actions/candidate/action.yml). Для своей иконки положите JPEG 256×256 в switch/loader/icon.jpg. Без него используется стандартный значок libnx.

```sh
make -C switch/setup
make -C switch/loader
python -m unittest discover -s tests
```

## Диагностика

Каталог switch/probe содержит отдельный ранний тестовый NRO. Для игры используйте switch/loader.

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
