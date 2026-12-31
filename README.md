![LDOE NX для Nintendo Switch](docs/ldoe-nx.svg)

# LDOE NX

[![Сборка](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/ci.yml/badge.svg)](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/ci.yml)
[![Обновления APK](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/upstream-watch.yml/badge.svg)](https://github.com/Dimasick-git/ldoe-switch-port/actions/workflows/upstream-watch.yml)

**[Скачать сборку](https://github.com/Dimasick-git/ldoe-switch-port/releases) · [Управление и кэш](docs/ldoe-oled-ru.md) · [Сообщить о проблеме](https://github.com/Dimasick-git/ldoe-switch-port/issues/new)**

Неофициальный загрузчик **Last Day on Earth: Survival** для Nintendo Switch с Atmosphère. Запускает Android-библиотеки ARM64 прямо в Horizon. Поддерживает сенсор, Joy-Con, звук и системную клавиатуру.

> Сборка экспериментальная. Проверена на Switch OLED с APK **1.55.2 (5000024)**. Для игры нужны интернет и запуск с полной памятью. При смене локации загрузка иногда останавливается даже при полной полосе.

## Установка

1. Скачайте **ldoe.zip** из релиза r58 или новее. В архиве уже есть загрузчик, установщик и проверенный APK.
2. Распакуйте содержимое в корень microSD с заменой файлов. Проверьте пути `/switch/ldoe/ldoe.nro`, `/switch/ldoe-setup.nro` и `/LDOE/.apk`. Отдельно скачивать APK и переименовывать его не нужно.
3. В первый раз запустите `/switch/ldoe-setup.nro`. Он сверит контрольную сумму и распакует ресурсы. Дождитесь кода 0. Оставьте APK на карте.
4. Запустите `ldoe.nro` из папки `/switch/ldoe/` в режиме приложения. В стандартной конфигурации Atmosphère для этого удерживайте **R** при открытии игры до появления hbmenu. Режим апплета через Альбом для загрузчика не подходит.

При обновлении загрузчика с тем же APK достаточно заменить `/switch/ldoe/ldoe.nro`. Старые `ldoe-rXX.nro` можно удалить после проверки запуска. В релизах до r58 APK скачивался отдельно и сохранялся как `/LDOE/.apk`. **Сохраните резервную копию `/switch/ldoe/local-v1/`**. Здесь находятся данные профиля и сеанса. Не публикуйте эту папку и не переносите её на другую консоль.

## Управление

| Кнопка | Действие |
| --- | --- |
| Левый стик | Передвижение |
| Правый стик | Курсор |
| A | Нажатие под курсором или взаимодействие |
| ZR / ZL | Атака / скрытность |
| X / Y | Рюкзак / строительство |
| B | Назад |

[Полная раскладка, переназначение и подготовка кэша](docs/ldoe-oled-ru.md)

## Профиль и производительность

- На тестовой OLED после перезапуска восстановились персонаж и задания. Вход через Kefir ID → Google Web требует совместимого HOME с резервированием памяти web44. Встроенных Google Play Services нет.
- На OLED с четырьмя доступными ядрами и кэшем повторная загрузка карты занимала около 70 секунд. Первый запуск может занять больше времени.
- Если загрузка остановилась, укажите версию NRO, модель консоли, длительность сессии и обе локации. Приложите только строки `[transition]`, `[load]`, `[traffic]` и `[perf]`. Не присылайте коды входа, файлы профиля или журнал целиком.

## Разработка

Исходники загрузчика находятся в [switch/loader](switch/loader), установщика в [switch/setup](switch/setup). Нужны devkitA64, libnx и [пакеты сборки](tools/build_candidate.sh). Распакуйте [Mesa NX](https://github.com/Dimasick-git/ldoe-switch-port/releases/tag/mesa-nx-gm20b-1) в `third_party/mesa-nx`. SHA-256 указан в [сценарии сборки](.github/actions/candidate/action.yml). Для своей иконки положите JPEG 256×256 в `switch/loader/icon.jpg`.

```sh
make -C switch/setup
make -C switch/loader
python -m unittest discover -s tests
```

[Автоматическая проверка обновлений](docs/automation.md) · [Лицензия загрузчика](switch/loader/LICENSE.md) · [Компоненты so-loader](switch/runtime/LICENSE-so_util.txt)

Проект не связан с KEFIR или Nintendo. Права на [игру](https://kefirgames.com/games/last-day-on-earth) принадлежат её правообладателям. Лицензия исходников загрузчика не распространяется на APK.
