from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from release_files import pack


class ReleaseLayout(unittest.TestCase):
    def test_stable_paths_and_payloads(self):
        with TemporaryDirectory() as folder:
            d = Path(folder)
            files = [d / name for name in ('LDOE.apk', 'ldoe.nro', 'ldoe-setup.nro')]
            for path in files:
                path.write_bytes(bytes(16) + b'NRO0' + path.name.encode())
            pack(*files, d / 'ldoe.zip')
            with ZipFile(d / 'ldoe.zip') as z:
                self.assertEqual(sorted(n for n in z.namelist() if n.endswith('.nro')),
                                 ['switch/ldoe-setup.nro', 'switch/ldoe/ldoe.nro'])
                for path, name in zip(files, ['LDOE/.apk', 'switch/ldoe/ldoe.nro',
                                               'switch/ldoe-setup.nro']):
                    self.assertEqual(z.read(name), path.read_bytes())
                self.assertFalse(any('local-v1' in n for n in z.namelist()))
