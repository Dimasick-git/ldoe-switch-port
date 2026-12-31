"""Attach the exact tested NRO and setup alongside a matching official APK."""
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import shutil

from prepare_cache import digest


def assets(tag):
    output = subprocess.check_output(['gh', 'release', 'view', tag, '--json', 'assets'])
    return {a['name']: a['digest'] for a in json.loads(output)['assets']}


def pack(apk, loader, setup, output):
    # Fixed timestamps and paths make retries independent of download times.
    root = Path(__file__).resolve().parents[1]
    with ZipFile(output, 'w') as z:
        for name, src in [('LICENSE.md', 'switch/loader/LICENSE.md'),
                          ('SDL.txt', 'switch/loader/source/vendor/sdl2285/LICENSE.txt'),
                          ('MESA.html', 'third_party/mesa-nx/license.html'),
                          ('README-RU.md', 'docs/ldoe-oled-ru.md'),
                          ('tools/prepare_cache.py', 'tools/prepare_cache.py'),
                          ('tools/ldoe-levels.tsv', 'tools/ldoe-levels.tsv')]:
            z.writestr(ZipInfo('switch/ldoe/docs/' + name), (root / src).read_bytes())
        for name, path in [('switch/ldoe/ldoe.nro', loader),
                           ('switch/ldoe-setup.nro', setup), ('LDOE/.apk', apk)]:
            info = ZipInfo(name)
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            info.file_size = path.stat().st_size
            if path != apk:
                if path.read_bytes()[16:20] != b'NRO0':
                    raise ValueError(f'Invalid NRO header: {path}')
                info.compress_type = ZIP_DEFLATED
            with path.open('rb') as src, z.open(info, 'w') as dst:
                shutil.copyfileobj(src, dst, 1024 * 1024)


def attach(tag):
    if not re.fullmatch(r'r[0-9]+', tag):
        raise ValueError('Unexpected tag')
    apk = Path('LDOE.apk')
    expected = re.findall(r"^APK = '([0-9a-f]{64})'$", Path('pinned.txt').read_text(), re.M)
    if expected != [digest(apk)]:
        raise ValueError('Official APK has changed. Review compatibility before publishing.')
    current = assets(tag)
    if int(tag[1:]) >= 58:
        loader, setup = Path('ldoe.nro'), Path('ldoe-setup.nro')
        for path in (loader, setup):
            if current.get(path.name) != 'sha256:' + digest(path):
                raise ValueError(f'Release digest mismatch: {path}')
        archive = Path('ldoe.zip')
        pack(apk, loader, setup, archive)
        files = [apk, loader, setup, archive]
    else:
        archive = Path(f'ldoe-nx-{tag}-experimental.zip')
        if current.get(archive.name) != 'sha256:' + digest(archive):
            raise ValueError('Release archive digest mismatch')
        files = [apk]
        with ZipFile(archive) as z:
            for name in (f'switch/ldoe/ldoe-{tag}.nro', 'switch/ldoe-setup.nro'):
                if z.getinfo(name).file_size > 64 * 1024 * 1024:
                    raise ValueError('NRO too large')
                data = z.read(name)
                if data[16:20] != b'NRO0':
                    raise ValueError('Invalid NRO header')
                path = Path(name).name
                Path(path).write_bytes(data)
                files.append(Path(path))
    wanted = {p.name: 'sha256:' + digest(p) for p in files}
    for name, sha in wanted.items():
        if name in current and current[name] != sha:
            raise ValueError(f'Refusing to overwrite {name}')
    missing = [n for n in wanted if n not in current]
    if missing:
        subprocess.run(['gh', 'release', 'upload', tag, *missing], check=True)
    if not wanted.items() <= assets(tag).items():
        raise ValueError('GitHub digest mismatch')
    print('Verified', *wanted)


if __name__ == '__main__':
    attach(sys.argv[1])
