"""Run the installed ESP-IDF 5.4.4 divider, timing and RGB ISR code on a host.

Usage: with IDF_PATH set, python tests/run_vga_idf_tests.py > clocks.csv
Only the C functions under test are copied to a temporary directory. Register
writes target a struct. Interrupt timing and PSRAM latency are not simulated.
"""
import csv
from fractions import Fraction
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def function(source, name):
    match = re.search(r"^[\w ]+\b" + name + r"\([^;{}]*\)\s*\n\{.*?^\}",
                      source, re.MULTILINE | re.DOTALL)
    if not match:
        raise ValueError(f"Missing IDF function {name}")
    return match.group(0) + "\n"


def run_model(idf):
    version = (idf / "tools/cmake/version.cmake").read_text()
    if re.findall(r"set\(IDF_VERSION_\w+ (\d+)\)", version) != ["5", "4", "4"]:
        raise ValueError("Use the ESP-IDF 5.4.4 firmware toolchain")
    components = idf / "components"
    hal = components / "hal"
    clocks = (components / "soc/esp32s3/include/soc/clk_tree_defs.h").read_text()
    if not re.search(r"LCD_CLK_SRC_DEFAULT\s*=\s*SOC_MOD_CLK_PLL_F160M", clocks):
        raise ValueError("Recheck LCD source clock")
    ll = (hal / "esp32s3/include/hal/lcd_ll.h").read_text()
    driver = (components / "esp_lcd/rgb/esp_lcd_panel_rgb.c").read_text()
    parts = []
    for key in ("CLK_FRAC_DIV_N_MAX", "CLK_FRAC_DIV_AB_MAX", "PCLK_DIV_MAX", "EVENT_VSYNC_END"):
        parts.append(re.search(r"^#define LCD_LL_" + key + r"\s+[^\n]+", ll, re.MULTILINE)[0])
    for name in ("pixel_clock_prescale", "group_clock_coeff", "horizontal_timing",
                 "vertical_timing", "idle_level"):
        parts.append(function(ll, "lcd_ll_set_" + name))
    parts.append(function((hal / "lcd_hal.c").read_text(), "lcd_hal_cal_pclk_freq"))
    for name in ("esp_lcd_rgb_panel_set_pclk", "esp_lcd_rgb_panel_restart",
                 "lcd_rgb_panel_fill_bounce_buffer", "lcd_rgb_panel_eof_handler",
                 "lcd_rgb_panel_try_restart_transmission", "lcd_rgb_panel_try_update_pclk",
                 "rgb_lcd_default_isr_handler"):
        parts.append(function(driver, name))
    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp)
        (tmp / "hal").mkdir()
        (tmp / "hal/assert.h").write_text("#include <assert.h>\n#define HAL_ASSERT assert\n")
        (tmp / "idf_rgb_functions.h").write_text("\n".join(parts))
        exe = tmp / "model"
        subprocess.run([
            "gcc", "-std=gnu17", "-O1", "-Wall", "-Werror", "-g",
            "-fsanitize=address,undefined", "-fno-pie", "-no-pie", "-I", tmp,
            "-I", hal / "include", "-I", ROOT / "shared_components/freslest_video/include",
            ROOT / "tests/vga_idf_model.c", hal / "hal_utils.c", "-o", exe,
        ], check=True)
        return subprocess.check_output([exe], text=True,
                                       env={**os.environ, "UBSAN_OPTIONS": "halt_on_error=1"})


def write_csv(lines):
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["slot", "target_Hz", "N", "B", "A", "MO", "HAL_Hz", "PCLK_Hz",
                     "HSYNC_Hz", "VSYNC_Hz", "HSYNC_us", "VSYNC_us", "line_us",
                     "blank_V_us", "frame_ms", "OS_MB_s", "Doom_MB_s",
                     "OS24_us", "OS20_or_Doom20_us"])
    actual = []
    for line in lines.splitlines():
        slot, target, n, b, a, mo, hz = map(int, line.split())
        actual.append((slot, target))
        pclk = Fraction(160_000_000 * a, (n * a + b) * mo)
        if abs(pclk - hz) > 1:
            raise ValueError("Register and HAL results disagree")
        horizontal = pclk / 800
        vertical = horizontal / 525
        period = 1_000_000 / pclk
        payload = 640 * 480 * vertical / 1_000_000
        values = (pclk, horizontal, vertical, 96 * period, 1600 * period, 800 * period,
                  45 * 800 * period, 1000 / vertical, payload, 2 * payload,
                  24 * 800 * period, 20 * 800 * period)
        writer.writerow([slot, target, n, b, a, mo, hz, *(f"{float(x):.6f}" for x in values)])
    if actual != list(enumerate((25_175_000, 24_000_000, 25_000_000, 26_000_000))):
        raise ValueError("The VGA menu has changed. Update coverage and reports.")


if __name__ == "__main__":
    write_csv(run_model(Path(os.environ["IDF_PATH"])))
