import tempfile
import unittest
import zipfile
from pathlib import Path

from tools.inspect_apk import inspect_apk


class InspectApkTests(unittest.TestCase):
    def make_apk(self, root: Path) -> Path:
        apk = root / "sample.apk"
        with zipfile.ZipFile(apk, "w") as zf:
            zf.writestr("AndroidManifest.xml", b"manifest-placeholder")
            zf.writestr("classes.dex", b"dex-placeholder")
            zf.writestr("lib/arm64-v8a/libgame.so", b"native-placeholder")
            zf.writestr("lib/armeabi-v7a/libgame.so", b"native-placeholder")
            zf.writestr("assets/bin/Data/global-metadata.dat", b"marker")
            zf.writestr("assets/bin/Data/boot.config", b"marker")
        return apk

    def test_reports_architectures_and_markers(self):
        with tempfile.TemporaryDirectory() as tmp:
            report = inspect_apk(self.make_apk(Path(tmp)))
        self.assertEqual(report["native_abis"], ["arm64-v8a", "armeabi-v7a"])
        self.assertTrue(report["manifest_present"])
        self.assertEqual(report["dex_files"], ["classes.dex"])
        self.assertIn("Unity", report["engine_evidence"])
        self.assertFalse(report["crc_verified"])

    def test_optional_crc_verification(self):
        with tempfile.TemporaryDirectory() as tmp:
            report = inspect_apk(self.make_apk(Path(tmp)), verify_crc=True)
        self.assertTrue(report["crc_verified"])

    def test_missing_file_fails(self):
        with self.assertRaises(FileNotFoundError):
            inspect_apk(Path("does-not-exist.apk"))


if __name__ == "__main__":
    unittest.main()
