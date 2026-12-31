#!/usr/bin/env bash
set -euo pipefail
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
dkp-pacman -S --needed --noconfirm switch-mesa switch-sdl2 switch-libpng switch-libjpeg-turbo switch-zlib
make -j3 -C switch/setup
make -j3 -C switch/loader
mkdir -p candidate/switch/ldoe
cp switch/loader/ldoe_nx.nro candidate/switch/ldoe/ldoe-candidate.nro
cp switch/setup/ldoe-setup.nro candidate/switch/
mkdir -p candidate/tools
cp tools/prepare_cache.py tools/ldoe-levels.tsv candidate/tools/
cp docs/ldoe-oled-ru.md candidate/README-RU.md
cp switch/loader/LICENSE.md candidate/
cp third_party/mesa-nx/license.html candidate/MESA.html
cp switch/loader/source/vendor/sdl2285/LICENSE.txt candidate/SDL.txt
if [[ -f upstream.apk ]]; then
  python3 tools/check_candidate.py upstream.apk switch/loader/ldoe_nx.elf
fi
