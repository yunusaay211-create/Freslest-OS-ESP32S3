"""Compare two or more consecutive VGA diagnostic samples from one OS boot."""
import argparse
import csv
from pathlib import Path
import re
import sys

FIELDS = ["target_Hz", "divider_Hz", "scan_Hz", "rows", "seconds", "vsync_irq_Hz",
          "frames_copied_s", "submitted_s", "drops", "target_matches"]
U32 = 1 << 32


def samples(lines):
    pending = None
    for line in lines:
        if "FRESLEST_VGA:RAW332_C4_READY" in line or "output=LCD " in line:
            pending = None
            yield None
        if "output=VGA RGB332" in line:
            pending = dict(re.findall(r"([a-z_]+)=(\d+)", line))
        elif pending and "VGA CLOCK:" in line:
            pending.update(re.findall(r"([A-Za-z_]+)=(\d+)", line))
            try:
                data = {k: int(pending[k]) for k in (
                    "syncs", "images", "frames", "dropped", "at_us", "rows",
                    "target_hz", "N", "B", "A", "MO")}
            except KeyError as exc:
                raise ValueError(f"Incomplete diagnostic sample, missing {exc}") from exc
            if not (data["A"] > data["B"] and data["N"] >= 2 and data["MO"] > 0):
                raise ValueError("Invalid clock divider")
            yield data
            pending = None


def intervals(lines):
    last = None
    for data in samples(lines):
        if data and last and all(data[k] == last[k] for k in ("N", "B", "A", "MO", "target_hz", "rows")):
            dt = ((data["at_us"] - last["at_us"]) % U32) / 1e6
            if not 0 < dt <= 1800:
                raise ValueError("Use samples less than 30 minutes apart within one boot")
            pclk = 160e6 / ((data["N"] + data["B"]/data["A"]) * data["MO"])
            delta = [(data[k] - last[k]) % U32 for k in ("syncs", "frames", "images", "dropped")]
            if any(x >= U32//2 for x in delta):
                raise ValueError("Counters reset, split the log by boot")
            target = data["target_hz"]
            yield [target, round(pclk, 3), round(pclk/420000, 6), data["rows"], dt,
                   *(round(x/dt, 6) for x in delta[:3]), delta[3],
                   round(pclk) == (25177665 if target == 25175000 else target)]
        last = data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        with args.log.open(encoding="utf-8", errors="replace") as log:
            results = list(intervals(log))
        if not results:
            parser.error("Need two matching samples. Send 'i' twice at the same VGA setting.")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(FIELDS)
    writer.writerows(results)


if __name__ == "__main__":
    main()
