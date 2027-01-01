![LDOE NX для Nintendo Switch](docs/ldoe-nx.svg)

# LDOE NX

Неофициальный загрузчик **Last Day on Earth: Survival** для Nintendo Switch с Atmosphère. Игра запускается в Horizon. Для управления можно использовать Joy-Con и сенсорный экран.

**[Скачать ldoe.zip](https://github.com/Dimasick-git/ldoe-switch-port/releases/latest/download/ldoe.zip)** · [Все версии](https://github.com/Dimasick-git/ldoe-switch-port/releases) · [Руководство](docs/ldoe-oled-ru.md) · [Сообщить об ошибке](https://github.com/Dimasick-git/ldoe-switch-port/issues/new)

| Совместимость | Проверено на Switch OLED |
| --- | --- |
| Игра | 1.55.2, сборка 5000024, ARM64 |
| Изображение | 1280 × 720 в портативном режиме |
| Запуск | hbmenu в режиме приложения с полной памятью |
| Подключение | Требуется интернет |

## На Nintendo Switch OLED

| Карта мира | Выбор персонажа |
| :---: | :---: |
| [![Карта мира и вход в локацию «Дом»](docs/screenshots/world-map.jpg)](docs/screenshots/world-map.jpg) | [![Персонажи «Дома» и «Кратера»](docs/screenshots/survivors.jpg)](docs/screenshots/survivors.jpg) |

Оба снимка сделаны на консоли в разрешении 1280 × 720. Нажмите на изображение, чтобы открыть оригинал.

## Что скачать

| Задача | Файл |
| --- | --- |
| Установить игру впервые | [ldoe.zip](https://github.com/Dimasick-git/ldoe-switch-port/releases/latest/download/ldoe.zip) — полный комплект для корня карты |
| Обновить загрузчик с тем же APK | [ldoe.nro](https://github.com/Dimasick-git/ldoe-switch-port/releases/latest/download/ldoe.nro) — заменить один файл |

В полном архиве уже есть `LDOE.apk` и `ldoe-setup.nro`. Отдельные вложения пригодятся, если потребуется восстановить один из этих файлов.

## Первая установка

1. Скачайте **ldoe.zip** и распакуйте его в корень microSD.
2. Откройте **ldoe-setup.nro** в hbmenu. Дождитесь `result=0`. Установщик проверит APK и распакует ресурсы. Оставьте файл `/LDOE/.apk` на карте.
3. Вернитесь в HOME. Удерживая **R**, запустите установленную игру и дождитесь hbmenu. Откройте **Last Day on Earth NX**. При запуске через Альбом игре не хватает памяти.

## Обновление

Сначала сделайте резервную копию `/switch/ldoe/local-v1/`. Если версия игры та же, скачайте только [ldoe.nro](https://github.com/Dimasick-git/ldoe-switch-port/releases/latest/download/ldoe.nro) и замените файл в `/switch/ldoe/`. Повторно запускать установщик не требуется.

<details>
<summary>Расположение файлов на microSD</summary>

```text
/
├── LDOE/
│   └── .apk
└── switch/
    ├── ldoe-setup.nro
    └── ldoe/
        ├── ldoe.nro
        └── docs/
```

Начиная с r58 имя загрузчика постоянно. После успешного запуска можно убрать старые файлы вида `ldoe-r55.nro`. Папку с профилем оставьте на месте.

</details>

## Управление

| Действие | Кнопка |
| --- | --- |
| Перемещение | Левый стик |
| Курсор и касание | Правый стик и нажатие на него |
| Взаимодействие или выбор под курсором | A |
| Назад | B |
| Атака и скрытность | ZR и ZL |
| Рюкзак и строительство | X и Y |

[Все кнопки и переназначение](docs/ldoe-oled-ru.md#управление) · [Подготовка кэша](docs/ldoe-oled-ru.md#ускорение-загрузки)

## Если игра не запускается

| Симптом | Что проверить |
| --- | --- |
| Установщик вернул код 9 | Проверьте версию и [SHA-256 APK](docs/ldoe-oled-ru.md#запуск). Файл на карте должен называться `/LDOE/.apk`. |
| Игра закрывается при открытии из Альбома | Запустите hbmenu через установленную игру с зажатой **R**. |
| В hbmenu несколько копий | Оставьте `/switch/ldoe/ldoe.nro` и установщик. Уберите старые номерные NRO после проверки запуска. |

## Что важно знать

- **Частота кадров.** В настройках игры можно выбрать 60 FPS. Фактическая частота зависит от сцены. В тесте r62 на OLED карта мира работала при 60 FPS. После перехода в локацию счётчик держался около 30 FPS при той же цели. [Настройка запуска](docs/ldoe-oled-ru.md#частота-кадров).
- **Вход в аккаунт.** Для Kefir ID → Google Web нужен совместимый HOME с резервированием памяти для браузера. На OLED после перезапуска сохранились персонаж и задания. Google Play Services в загрузчик не входят.
- **Переходы.** Иногда загрузка останавливается при полной полосе. В отчёте укажите модель консоли, версию загрузчика и обе локации. [Какие строки журнала приложить](docs/ldoe-oled-ru.md#ограничения).

<details>
<summary>Об игре · иллюстрации KEFIR</summary>

<p align="center">
  <img width="28%" src="https://kefirgames.com/_next/static/media/1.3a2f168d.jpg" alt="Убежище">
  <img width="28%" src="https://kefirgames.com/_next/static/media/3.94c114aa.jpg" alt="Выжившие">
  <img width="28%" src="https://kefirgames.com/_next/static/media/7.5f246355.jpg" alt="Заражённый">
</p>

[Официальные материалы Last Day on Earth: Survival](https://kefirgames.com/games/last-day-on-earth) · KEFIR

</details>

<details>
<summary>Сборка из исходников</summary>

Исходники загрузчика находятся в [switch/loader](switch/loader), установщика в [switch/setup](switch/setup). Нужны devkitA64, libnx и [пакеты сборки](tools/build_candidate.sh). Распакуйте [Mesa NX](https://github.com/Dimasick-git/ldoe-switch-port/releases/tag/mesa-nx-gm20b-1) в `third_party/mesa-nx` с заменой файлов. SHA-256 указан в [сценарии сборки](.github/actions/candidate/action.yml). Для своей иконки положите JPEG 256×256 в `switch/loader/icon.jpg`.

```sh
make -C switch/setup
make -C switch/loader
python -m unittest discover -s tests
```

[Автоматическая проверка обновлений](docs/automation.md) · [Лицензия загрузчика](switch/loader/LICENSE.md) · [Компоненты so-loader](switch/runtime/LICENSE-so_util.txt)

</details>

Проект не связан с KEFIR или Nintendo. Права на [игру](https://kefirgames.com/games/last-day-on-earth) принадлежат её правообладателям. Лицензия исходников загрузчика не распространяется на APK.
