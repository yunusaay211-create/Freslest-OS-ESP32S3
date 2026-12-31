"""Run both production VGA backends with separate VSYNC and frame events."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
VIDEO = ROOT / "shared_components/freslest_video"
DOOM = ROOT / "Doom/components/freslest_video"


class VgaClocks(unittest.TestCase):
    def check_backend(self, doom):
        flags = ["-DDOOM_RGB332_WORDS=1", DOOM / "doom_rgb332.c"] if doom else [
            "-DFRESLEST_FMUI_VGA=1", VIDEO / "vga_doom.c"]
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "clocks"
            subprocess.run([
                "gcc", "-std=gnu17", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                "-Wno-unused-function", "-fsanitize=address,undefined", "-fno-pie", "-no-pie",
                "-DFRESLEST_VGA_PRESET_ID=25175", "-I", ROOT / "tests/vga_stubs",
                "-I", VIDEO / "include", "-I", DOOM / "include",
                ROOT / "tests/test_vga_clocks.c", VIDEO / "vga_pixels.c", *flags, "-o", exe
            ], check=True)
            for fit in (0, 91, 255):
                with self.subTest(stored_fit=fit):
                    subprocess.run([exe, "0", "20" if doom else "24", str(fit)],
                                   stdout=subprocess.DEVNULL, check=True)
            for lines in ([20] if doom else [24, 20]):
                for slot in range(4):
                    with self.subTest(slot=slot, lines=lines):
                        for fit in (80, 85, 90, 95, 100):
                            with self.subTest(stored_fit=fit):
                                subprocess.run([exe, str(slot), str(lines), str(fit)],
                                               stdout=subprocess.DEVNULL, check=True)
                        log = subprocess.check_output(
                            [exe, str(slot), str(lines)], text=True,
                            env={**os.environ, "UBSAN_OPTIONS": "halt_on_error=1"})
                        self.assertIn("output=VGA RGB332", log)
                        self.assertIn("dropped=1 frames=", log)
                        self.assertIn(f"rows={lines} ", log)
                        print(log.splitlines()[-1])

    def test_os(self):
        self.check_backend(False)

    def test_doom(self):
        self.check_backend(True)


if __name__ == "__main__":
    unittest.main()
