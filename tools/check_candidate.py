"""Report candidate compatibility without executing anything from the APK."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import sys
import shutil
from prepare_cache import APK, digest
from check_loader_bindings import inventory

if __name__ == '__main__':
    apk, elf = map(Path, sys.argv[1:])
    actual = digest(apk)
    print('APK SHA-256', actual, flush=True)
    with TemporaryDirectory() as folder, ZipFile(apk) as z:
        root = Path(folder)
        for item in z.namelist():
            if item.startswith('lib/arm64-v8a/') and item.endswith('.so'):
                with z.open(item) as src, (root / Path(item).name).open('xb') as out:
                    shutil.copyfileobj(src, out)
        if inventory(elf, root):
            raise SystemExit('Unresolved ARM64 imports')
    if actual != APK:
        raise SystemExit('Unverified APK revision. Review layout, libraries and hardware tests before updating setup.')
