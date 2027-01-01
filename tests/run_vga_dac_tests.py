"""Model nominal V1.0 RGB332 outputs. This is not a hardware measurement."""
import csv
from itertools import pairwise, product
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "installer"))
from board_config import DEFAULT, GROUPS, VGA


# D0 is the LSB of blue. Resistances follow VGA_DISPLAY_TR.md, in ohms.
PINS = (41, 8, 13, 14, 2, 42, 40, 39)
RG = (2200, 1000, 510 + 47)
BLUE = (1500, 680)


def levels(resistors):
    """Ideal 3.3 V GPIOs driving 75 ohms. Low pins also sink current."""
    total = 1 / 75 + sum(1 / r for r in resistors)
    return [3300 * sum(1 / r for bit, r in enumerate(resistors) if n & (1 << bit)) / total
            for n in range(1 << len(resistors))]


def main():
    assert GROUPS["vga"] == ("B0", "B1", "G0", "G1", "G2", "R0", "R1", "R2", "HSYNC", "VSYNC")
    assert VGA[0] == PINS
    assert tuple(DEFAULT[key] for key in GROUPS["vga"]) == (*PINS, 47, 48)
    for ladder in (RG, BLUE):
        for tolerance in (0, .01, .05):
            for signs in product((-1, 1), repeat=len(ladder)):
                values = levels([r * (1 + sign * tolerance) for r, sign in zip(ladder, signs)])
                assert values[0] == 0 and all(a < b for a, b in pairwise(values))
    rg, blue = levels(RG), levels(BLUE)
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(("RGB332", "D7..D0", "R", "G", "B", "high_GPIOs", "model_R_mV", "model_G_mV", "model_B_mV"))
    seen = set()
    for code in range(256):
        r, g, b = code >> 5, (code >> 2) & 7, code & 3
        outputs = (rg[r], rg[g], blue[b])
        seen.add(outputs)
        pins = " ".join(str(pin) for bit, pin in enumerate(PINS) if code & (1 << bit))
        writer.writerow((f"0x{code:02X}", f"{code:08b}", r, g, b, pins, *(f"{v:.2f}" for v in outputs)))
    assert len(seen) == 256


if __name__ == "__main__":
    main()
