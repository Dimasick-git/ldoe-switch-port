import tempfile
import unittest
import zipfile
from pathlib import Path

from tools.stage_apk_to_sd import stage_apk


class StageApkToSdTests(unittest.TestCase):
    def make_apk(self, directory: Path) -> Path:
        apk = directory / "official.apk"
        with zipfile.ZipFile(apk, "w") as archive:
            archive.writestr("AndroidManifest.xml", b"manifest")
            archive.writestr("lib/arm64-v8a/libunity.so", b"placeholder")
        return apk

    def test_copies_to_exact_sd_path_and_verifies_hash(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            apk = self.make_apk(root)
            sd = root / "sd"
            sd.mkdir()
            target, source_hash = stage_apk(apk, sd)
            self.assertEqual(target, sd / "LDOE" / ".apk")
            self.assertEqual(target.read_bytes(), apk.read_bytes())
            self.assertEqual(len(source_hash), 64)

    def test_existing_target_requires_explicit_replace(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            apk = self.make_apk(root)
            sd = root / "sd"
            target = sd / "LDOE" / ".apk"
            target.parent.mkdir(parents=True)
            target.write_bytes(b"old")
            with self.assertRaises(FileExistsError):
                stage_apk(apk, sd)
            stage_apk(apk, sd, replace=True)
            self.assertEqual(target.read_bytes(), apk.read_bytes())

    def test_rejects_non_zip_source(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / "not-an-apk"
            source.write_bytes(b"not a zip")
            sd = root / "sd"
            sd.mkdir()
            with self.assertRaises(ValueError):
                stage_apk(source, sd)


if __name__ == "__main__":
    unittest.main()
