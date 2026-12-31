"""Generate optional Switch caches locally from the verified user's APK."""
import argparse
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zipfile

APK = '700321db587a3fe5e452b4cae728a2f2ce8898e4b4af6ee294dc96ba7736a0c3'
LEVELS = 'f24cda164c8b8e05aa14fdc5694d4fb8fc9f0371dc8ef56eb240de5ec83ecb59'


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def prepare(apk, output, builder):
    if digest(apk) != APK:
        raise ValueError('Expected LDOE 1.55.2 build 5000024')
    output.mkdir(exist_ok=True, parents=True)
    levels = output / 'ldoe-levels48.bin'
    rom = output / 'ldoe-1552-all.romfs'
    if levels.exists() or (builder and rom.exists()):
        raise FileExistsError('Choose an empty output folder')
    sizes = dict(line.split() for line in Path(__file__).with_name('ldoe-levels.tsv').read_text().splitlines())
    with tempfile.TemporaryDirectory(dir=output) as folder, zipfile.ZipFile(apk) as z:
        tmp = Path(folder)
        bundles = tmp / 'bundles'
        bundles.mkdir()
        index = tmp / levels.name
        with index.open('wb') as f:
            for entry in sorted(z.namelist()):
                if not entry.startswith('assets/aa/Android/') or not entry.endswith('.bundle'):
                    continue
                name = Path(entry).name
                key = name[:-7]
                if key in sizes:
                    size = int(sizes[key])
                    with z.open(entry) as src:
                        f.write(struct.pack('<32sI', key.encode(), size))
                        f.write(src.read(size))
                if builder:
                    with z.open(entry) as src, (bundles/name).open('xb') as dest:
                        shutil.copyfileobj(src, dest)
        if digest(index) != LEVELS:
            raise ValueError('Unexpected cache contents')
        if builder:
            image = tmp / rom.name
            subprocess.run([builder, str(bundles), str(image)], check=True)
            if digest(image) != '31305576476b9c0fb649a3e60aa793784aeb3bcae7d3b4c7f60576bb4c3186a1':
                raise ValueError('Unexpected RomFS size')
            image.rename(rom)
        index.rename(levels)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('apk', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--build-romfs', help='Path to devkitPro build_romfs executable')
    args = p.parse_args()
    prepare(args.apk, args.output, args.build_romfs)
