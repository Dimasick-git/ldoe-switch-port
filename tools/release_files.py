"""Attach the exact tested NRO and setup alongside a matching official APK."""
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

from prepare_cache import digest


def assets(tag):
    output = subprocess.check_output(['gh', 'release', 'view', tag, '--json', 'assets'])
    return {a['name']: a['digest'] for a in json.loads(output)['assets']}


def attach(tag):
    if not re.fullmatch(r'r[0-9]+', tag):
        raise ValueError('Unexpected tag')
    apk = Path('LDOE.apk')
    expected = re.findall(r"^APK = '([0-9a-f]{64})'$", Path('pinned.txt').read_text(), re.M)
    if expected != [digest(apk)]:
        raise ValueError('Official APK has changed. Review compatibility before publishing.')
    archive = Path(f'ldoe-nx-{tag}-experimental.zip')
    current = assets(tag)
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
