import hashlib
import tempfile
import unittest
from pathlib import Path
from tools.check_candidate import changed_libraries
from tools.prepare_cache import prepare


class CandidateTests(unittest.TestCase):
    def test_changed_and_missing(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            lib = root / 'example.so'
            expected = {'example.so': hashlib.sha256(b'example').hexdigest()}
            self.assertEqual(changed_libraries(root, expected), ['example.so'])
            lib.write_bytes(b'example')
            self.assertEqual(changed_libraries(root, expected), [])
            lib.write_bytes(b'changed')
            self.assertEqual(changed_libraries(root, expected), ['example.so'])

    def test_unknown_apk_cannot_create_cache(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            apk = root / 'wrong.apk'
            apk.write_bytes(b'wrong')
            with self.assertRaises(ValueError):
                prepare(apk, root / 'cache', None)
            self.assertFalse((root / 'cache').exists())
