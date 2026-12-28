"""Synthetic diagnostic records only. No hardware measurements."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from vga_uart import intervals


def sample(t, n, target=25175000, b=11, a=62):
    return [f"output=VGA RGB332 640x480 started=1 syncs={n} images={n//2} "
            f"sync-age=100 us healthy=1 dropped=0 frames={n} fit=90% wiring=0 H=47 V=48 "
            f"rows=24 at_us={t}", f"VGA CLOCK: target_hz={target} N=3 B={b} A={a} MO=2"]


class DiagnosticIntervals(unittest.TestCase):
    def test_rates_and_wrap(self):
        for hz, b, a, expected in [(25175000,11,62,59.946821), (24000000,1,3,57.142857),
                                    (25000000,1,5,59.523810), (26000000,1,13,61.904762)]:
            log = sample(2**32-500000,100,hz,b,a) + sample(500000,160,hz,b,a)
            result, = intervals(log)
            self.assertEqual(result[2:], [expected,24,1.0,60,60,30,0,True])

    def test_skip_transition_and_reboot(self):
        base = sample(1,0)
        self.assertFalse(list(intervals(base + sample(2,1,24000000,1,3))))
        self.assertFalse(list(intervals(base + ["FRESLEST_VGA:RAW332_C4_READY"] + sample(2,1))))
        with self.assertRaises(ValueError):
            list(intervals(base + base))

    def test_stale_divider(self):
        row, = intervals(sample(0,0,26000000) + sample(1000000,60,26000000))
        self.assertFalse(row[-1])


if __name__ == "__main__":
    unittest.main()
