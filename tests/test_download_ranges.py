import unittest

from tools.download_official_apk import make_ranges


class RangePlannerTests(unittest.TestCase):
    def test_partitions_with_final_short_range(self):
        self.assertEqual(make_ranges(10, 27, 8), [(10, 17), (18, 25), (26, 26)])

    def test_empty_when_start_equals_total(self):
        self.assertEqual(make_ranges(12, 12, 4), [])

    def test_rejects_invalid_parameters(self):
        with self.assertRaises(ValueError):
            make_ranges(-1, 10, 4)
        with self.assertRaises(ValueError):
            make_ranges(5, 4, 1)
        with self.assertRaises(ValueError):
            make_ranges(0, 10, 0)


if __name__ == "__main__":
    unittest.main()
