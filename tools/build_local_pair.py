"""Locally build OS and Doom for one display, then export checked USB ZIPs and raw images."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from local_firmware_release import (ROOT, PROFILES, checksums, reference_table,
                                    require, verify_profile)
from make_doom_update_zip import (DOOM_PROJECT, DOOM_SLOT_SIZE, OS_PROJECT,
                                  checked_image, _manifest, _write_package)
from make_update_zip import NAMES, make_package
from release_version import DOOM_VERSION, OS_VERSION


def package_pair(os_build, doom_build, profile, table, output):
    require(not output.exists(), f"Choose an empty destination. Already exists: {output}")
    raw = verify_profile(os_build, profile, table)
    doom = checked_image(doom_build / (DOOM_PROJECT + ".bin"), DOOM_PROJECT,
                         DOOM_SLOT_SIZE, profile)
    desc = json.loads((doom_build / "project_description.json").read_text(encoding="utf-8"))
    require(desc["target"] == "esp32s3" and desc["project_name"] == DOOM_PROJECT
            and desc["project_version"] == DOOM_VERSION
            and doom[48:80].split(b"\0")[0] == DOOM_VERSION.encode("ascii"),
            f"Expected ESP32-S3 Doom {DOOM_VERSION}")
    require((doom_build / "partition_table/partition-table.bin").read_bytes() == table,
            "Doom and OS partition layouts differ")
    raw["doom.bin"] = doom
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as work:
        stage = Path(work) / "pair"
        (stage / "RAW").mkdir(parents=True)
        for name, data in raw.items():
            (stage / "RAW" / name).write_bytes(data)
        os_zip = NAMES[profile]
        make_package(stage / os_zip, os_build / (OS_PROJECT + ".bin"), profile)
        _write_package(stage / ("DOOM" + os_zip[2:]), [
            ("freslest-doom-update.json", _manifest("doom", doom, profile, explicit_display=True)),
            ("firmware/" + DOOM_PROJECT + ".bin", doom),
        ])
        files = {p.relative_to(stage).as_posix(): p.read_bytes()
                 for p in stage.rglob("*") if p.is_file()}
        (stage / "SHA256SUMS.txt").write_bytes(checksums(files))
        stage.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", nargs="?", choices=tuple(PROFILES), default="vga")
    parser.add_argument("--output", type=Path, help="New directory for the finished files")
    args = parser.parse_args()
    require(not os.environ.get("GITHUB_ACTIONS"), "Use a local ESP-IDF command prompt")
    idf = Path(os.environ.get("IDF_PATH", "")).resolve()
    tool = idf / "tools/idf.py"
    require(tool.is_file(), "Activate the ESP-IDF 5.4.4 environment first")
    profile = args.profile
    preset, model = PROFILES[profile]
    output = args.output or ROOT / "dist" / f"OS-{OS_VERSION}_Doom-{DOOM_VERSION}" / profile
    require(not output.exists(), f"Destination exists: {output}. Use --output with a new path.")
    build = ROOT / "build" / "pair" / profile
    for name in ("OS", "Doom"):
        project, folder = ROOT / name, build / name
        folder.mkdir(parents=True, exist_ok=True)
        config = folder / "sdkconfig"
        shutil.copyfile(project / "sdkconfig", config)
        subprocess.run([sys.executable, str(tool), "-B", str(folder),
                        f"-DSDKCONFIG={config}", f"-DFRESLEST_LCD_MODEL={model}",
                        f"-DFRESLEST_VGA_PROFILE={preset}", "reconfigure", "build"],
                       cwd=project, check=True,
                       env=dict(os.environ, IDF_TARGET="esp32s3", IDF_COMPONENT_MANAGER="0"))
    package_pair(build / "OS", build / "Doom", profile, reference_table(idf), output)
    print(f"OS {OS_VERSION} and Doom {DOOM_VERSION} ready: {output}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from error
