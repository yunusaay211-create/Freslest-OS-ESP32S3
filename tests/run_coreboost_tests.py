"""Run the actual CoreBoost service, NVS settings, Manager and software 3D app with deterministic peripherals."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
apps = root / "OS/freslest/src/freslest"


def source(name):
    return "\n".join(line for line in (apps / name).read_text().splitlines()
                     if not line.startswith(("#include", "#pragma once")))


with tempfile.TemporaryDirectory() as temp:
    path = Path(temp) / "manager_test.cpp"
    platform = (root / "tests/coreboost_host.cpp.in").read_text()
    enum = (apps / "apps.h").read_text().split("enum AppId", 1)[1].split("};", 1)[0]
    platform = platform.replace("// APP_IDS", "enum AppId" + enum + "};")
    code = "\n".join([platform, source("settings.h"), source("coreboost.cpp"),
                      source("settings.cpp"), '#include "fmui_controls.h"', source("manager.cpp"), source("test_3d.cpp"),
                      (root / "tests/test_coreboost.inc").read_text()])
    path.write_text(code)
    exe = path.with_suffix("")
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fno-pie", "-no-pie",
                    "-fsanitize=address,undefined", "-I", apps, "-I", root / "OS/freslest",
                    "-I", root / "shared_components/freslest_video/include",
                    "-I", root / "shared_components/freslest_hid/include", path, apps / "fmui_atlas.cpp", "-lz", "-o", exe], check=True)
    subprocess.run([exe], check=True, env={**os.environ, "ASAN_OPTIONS": os.environ.get("ASAN_OPTIONS", "detect_leaks=1")})
