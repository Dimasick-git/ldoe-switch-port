import io
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory

from tools.ldoe_stats import report


class TestStats(unittest.TestCase):
    def test_current_run_and_unpaired_windows(self):
        with TemporaryDirectory() as tmp:
            log = Path(tmp) / "test.log"
            log.write_text("""[boot] === ldoe_nx r42
[load] t=9999 ms frame=33 io_ms=666
[boot] === ldoe_nx r43
[load] t=100 ms frame=1 io_ms=20
[frame] 5.3 s
[wait-source] sleep=0ms futex=5232.6ms
[wait-source] sleep=0ms futex=1000ms
[phase] GameManager.<LoadCompleted>k__BackingField => 1
[load] t=6100 ms frame=17 io_ms=24
[frame] 5.0 s
[wait-source] sleep=0ms futex=100ms
""")
            result = io.StringIO()
            with redirect_stdout(result):
                report(log)
            self.assertIn("pre main futex 5.23s in 5.3s", result.getvalue())
            self.assertIn("post main futex 0.10s in 5.0s", result.getvalue())
            self.assertIn("read io_ms 24 largest load marker gap_ms 6000", result.getvalue())
