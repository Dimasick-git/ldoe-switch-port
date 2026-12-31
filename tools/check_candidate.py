"""Report candidate compatibility without executing anything from the APK."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import json
import sys
import shutil
if __package__:
    from .prepare_cache import APK, digest
    from .check_loader_bindings import inventory
else:
    from prepare_cache import APK, digest
    from check_loader_bindings import inventory


def changed_libraries(root, known):
    return [name for name, expected in known.items()
            if not (root / name).is_file() or digest(root / name) != expected]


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
        known = json.loads((Path(__file__).resolve().parents[1] / 'state/arm64-1552.json').read_text())
        changed = changed_libraries(root, known)
        if changed:
            raise SystemExit('Review changed ARM64 libraries: ' + ', '.join(changed))
        if inventory(elf, root):
            raise SystemExit('Unresolved ARM64 imports')
    if actual != APK:
        raise SystemExit('Unverified APK revision. Review layout, libraries and hardware tests before updating setup.')
