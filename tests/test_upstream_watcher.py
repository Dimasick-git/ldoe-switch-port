import unittest

from tools.check_official_apk import fingerprint_changed


class UpstreamFingerprintTests(unittest.TestCase):
    def setUp(self):
        self.current = {
            "etag": '"abc"',
            "content_length": 125,
            "last_modified": "Tue, 01 Dec 2026 00:00:00 GMT",
            "content_type": "application/vnd.android.package-archive",
            "resolved_origin": "https://example.test/build.apk",
            "source_page": "https://kefirgames.com/games/last-day-on-earth",
        }

    def test_first_observation_is_new(self):
        self.assertTrue(fingerprint_changed(None, self.current))

    def test_same_fingerprint_is_unchanged(self):
        self.assertFalse(fingerprint_changed(dict(self.current), self.current))

    def test_changed_etag_is_new_build(self):
        old = dict(self.current, etag='"old"')
        self.assertTrue(fingerprint_changed(old, self.current))

    def test_changed_length_is_new_build(self):
        old = dict(self.current, content_length=124)
        self.assertTrue(fingerprint_changed(old, self.current))


if __name__ == "__main__":
    unittest.main()
