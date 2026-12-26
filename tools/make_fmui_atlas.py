"""Generate the FMUI icon masks and antialiased UI face. Firmware builds use the checked-in atlas."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import zlib
from PIL import Image, ImageDraw, ImageFont

ICONS = {
    "Files": '<path fill="white" stroke="none" opacity=".55" d="M2 6Q2 4 4 4h5l3 3h8q2 0 2 2v9H2Z"/><path fill="white" stroke="none" d="M2 10h21l-2 8q-.5 2-2 2H4q-2 0-2-2Z"/>',
    "Party": '<path d="M8 8V6a4 4 0 0 1 8 0v2M5 8h14l1 13H4z M9 13l3 3 3-3"/>',
    "Manager": '<rect x="2" y="4" width="20" height="16" rx="3"/><path d="M4 13h4l2-5 3 9 2-5h5"/>',
    "Settings": '<path fill="white" stroke="none" fill-rule="evenodd" d="m9.8 2 4.4 0 .7 2.8 2 .9 2.4-1.4 2.3 3.7-2.1 2 .2 2.4 2 1.9-2.3 3.9-2.7-1-1.7 1-.8 2.8H9.7l-.8-2.9-2-1-2.3 1.1-2.2-3.8 2-1.9v-2.4l-2-1.9 2.2-3.8 2.7 1.2 1.8-1z M16 12a4 4 0 1 0-8 0 4 4 0 1 0 8 0"/>',
    "Games": '<path fill="white" stroke="none" fill-rule="evenodd" d="M7 5C4 5 3 7 2 11l-1 5c-.6 4 2.5 5 5 2l3-3h6l3 3c2.5 3 5.5 2 5-2l-1-5c-1-4-2-6-5-6-1.4 0-2.5.8-5 .8S8.4 5 7 5zm0 3h1.5v2H11v1.6H8.5V14H7v-2.4H4.5V10H7zm11.3 1a1.2 1.2 0 1 0 0 2.4 1.2 1.2 0 0 0 0-2.4zm-3.1 2.7a1.2 1.2 0 1 0 0 2.4 1.2 1.2 0 0 0 0-2.4z"/>',
    "Calculator": '<rect x="5" y="2" width="14" height="20" rx="3"/><path d="M8 7h8M8 12h2m3 0h2 M8 16h2m3 0h2"/>',
    "Note": '<path d="M5 2h10l4 4v15H5z M14 3v4h4 M8 11h8 M8 14h8 M8 17h5"/>',
    "Terminal": '<rect x="2" y="4" width="20" height="16" rx="3"/><path d="m6 9 3 3-3 3m6 0h5"/>',
    "Paint": '<path fill="white" stroke="none" d="m8 14 11-12q3-2 2 2L11 17zM8 15q-5-2-6 5 4 1 7-1 2-2-1-4"/>',
    "Clock": '<circle cx="12" cy="12" r="9"/><path d="M12 6v6l4 3"/>',
    "Browser": '<circle cx="12" cy="12" r="9"/><ellipse cx="12" cy="12" rx="4.2" ry="9"/><path d="M4 9h16M4 15h16"/>',
    "Camera": '<path d="M2 7h5l2-3h6l2 3h5v13H2z"/><circle cx="12" cy="13" r="4"/>',
    "Music": '<path d="M9 16V5l11-2v12M9 9l11-2"/><ellipse fill="white" cx="6" cy="17" rx="3" ry="2.4"/><ellipse fill="white" cx="17" cy="15" rx="3" ry="2.4"/>',
    "Video": '<rect x="2" y="4" width="20" height="16" rx="3"/><path fill="white" stroke="none" d="M10 7.5l7 4.5-7 4.5z"/>',
    "Apps": '<g fill="white" stroke="none"><rect x="3" y="3" width="8" height="8" rx="2"/><rect x="13" y="3" width="8" height="8" rx="2"/><rect x="3" y="13" width="8" height="8" rx="2"/><rect x="13" y="13" width="8" height="8" rx="2"/></g>',
    "Update": '<path d="M12 3v12m-5-5 5 5 5-5 M4 16v4h16v-4"/>',
    "Info": '<circle cx="12" cy="12" r="9"/><path d="M12 11v6m0-10v.1"/>',
    "Wifi": '<path d="M2 8a16 16 0 0 1 20 0M5 12a11 11 0 0 1 14 0m-11 4a6 6 0 0 1 8 0"/><circle cx="12" cy="20" r="1.1" fill="white" stroke="none"/>',
}
# At 14px these fit a single compact list row with room for the focus marker.
ROW_ICONS = {**ICONS,
    "Brightness": '<circle cx="12" cy="12" r="5"/><path d="M12 1v2m0 18v2M1 12h2m18 0h2M4 4l2 2m12 12 2 2M4 20l2-2M18 6l2-2"/>',
    "Theme": '<circle cx="12" cy="12" r="9"/><path fill="white" d="M12 3a9 9 0 0 1 0 18z"/>',
    "Bluetooth": '<path d="M6 6l12 11-6 5V2l6 5L6 18"/>',
    "Sound": '<path d="M3 9h4l5-5v16l-5-5H3zM16 9q3 3 0 6m3-9q6 6 0 12"/>',
    "Reset": '<path d="M4 4v6h6M4 10a8.5 8.5 0 1 1 1 7"/>',
    "Display": '<rect x="2" y="3" width="20" height="14" rx="2"/><path d="M12 17v4M7 21h10"/>',
}
EXTRA = "ÇÖÜçöüĞğİıŞş…"
ICON_SIZE = 24
FONT_HEIGHT = 14


def pack(image):
    levels = [(value * 7 + 127) // 255 for value in image.tobytes()]
    if len(levels) % 2:
        levels.append(0)
    return bytes((hi << 4) | lo for hi, lo in zip(levels[::2], levels[1::2]))


def array(name, kind, values, columns=16):
    rows = [", ".join(map(str, values[i:i+columns])) for i in range(0, len(values), columns)]
    return f"inline constexpr {kind} {name}[] = {{\n    " + ",\n    ".join(rows) + "\n};"


def render_icons(icons, size):
    width = len(icons) * 24
    source = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} 24" width="{width}" height="24">'
    for i, shape in enumerate(icons.values()):
        source += f'<g transform="translate({i*24} 0)" fill="none" stroke="white" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round">{shape}</g>'
    with tempfile.TemporaryDirectory() as directory:
        svg = Path(directory) / "icons.svg"
        png = Path(directory) / "icons.png"
        svg.write_text(source + "</svg>")
        subprocess.run(["inkscape", svg, "--export-width=" + str(len(icons)*96), "--export-filename=" + str(png)], check=True)
        strip = Image.open(png).getchannel("A")
        for i in range(len(icons)):
            yield strip.crop((96*i, 0, 96*(i+1), 96)).resize((size, size), Image.Resampling.LANCZOS)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    fonts = Path("/usr/share/fonts/truetype/dejavu")
    parser.add_argument("--font", type=Path, default=fonts / "DejaVuSans.ttf")
    parser.add_argument("--title-font", type=Path, default=fonts / "DejaVuSans-Bold.ttf")
    parser.add_argument("--mono-font", type=Path, default=fonts / "DejaVuSansMono.ttf")
    args = parser.parse_args()
    face = ImageFont.truetype(str(args.font), 12)
    title_face = ImageFont.truetype(str(args.title_font), 23)
    data = bytearray().join(pack(icon) for icon in render_icons(ICONS, ICON_SIZE))
    face_offset = len(data)
    positions = []
    for char in "".join(map(chr, range(32, 127))) + EXTRA:
        advance = max(1, round(face.getlength(char)))
        tile = Image.new("L", (advance, FONT_HEIGHT))
        ImageDraw.Draw(tile).text((0, 11), char, font=face, anchor="ls", fill=255)
        column = (len(data) - face_offset) // (FONT_HEIGHT // 2)
        assert advance < 16 and column < 4096
        positions.append((advance << 12) | column)
        data.extend(pack(tile))
    wordmarks = []
    for word in ("FMUI", "Doom"):
        left, top, right, bottom = title_face.getbbox(word)
        tile = Image.new("L", (right-left, bottom-top))
        ImageDraw.Draw(tile).text((-left, -top), word, font=title_face, fill=255)
        wordmarks.append(f"inline constexpr Wordmark {word}Mark = {{{len(data)}, {tile.width}, {tile.height}}};")
        data.extend(pack(tile))
    # Keep the original glyph and wordmark offsets. Append two native-size
    # faces for fixed-column editors and the clock/calculator readouts.
    mono_offset = len(data)
    mono = ImageFont.truetype(str(args.mono_font), 10)
    for char in "".join(map(chr, range(32, 127))) + EXTRA:
        tile = Image.new("L", (6, 10))
        ImageDraw.Draw(tile).text((0, 8), char, font=mono, anchor="ls", fill=255)
        data.extend(pack(tile))
    digit_offset = len(data)
    digits = "0123456789:.-+e"
    for char in digits:
        tile = Image.new("L", (16, 26))
        ImageDraw.Draw(tile).text((8, 21), char, font=title_face, anchor="ms", fill=255)
        data.extend(pack(tile))
    row_offset = len(data)
    for icon in render_icons(ROW_ICONS, FONT_HEIGHT):
        data.extend(pack(icon))
    compressed = zlib.compress(data, 9)
    assert zlib.decompress(compressed) == data and len(data) <= 65535
    out = ["// Generated by tools/make_fmui_atlas.py. Font notice in tools/FONT_LICENSE.txt.",
           "#pragma once", "#include <stdint.h>", "namespace fmui {",
           "enum Icon : uint8_t { " + ", ".join(ICONS) + " };",
           "enum class RowIcon : int8_t { None=-1, " + ", ".join(ROW_ICONS) + " };",
           f"inline constexpr int RowOffset={row_offset};",
           f"inline constexpr int GlyphSize={ICON_SIZE}, FaceHeight={FONT_HEIGHT}, FaceOffset={face_offset}, MaskBytes={len(data)};",
           f"inline constexpr int MonoOffset={mono_offset}, DigitOffset={digit_offset};",
           f'inline constexpr char Digits[] = "{digits}";',
           "struct Wordmark { uint16_t offset; uint8_t width, height; };", *wordmarks,
           array("extraChars", "uint16_t", list(map(ord, EXTRA))),
           array("metrics", "uint16_t", positions), array("compressedMasks", "uint8_t", compressed), "}", ""]
    path = Path(__file__).resolve().parents[1] / "OS/freslest/src/freslest/fmui_atlas.h"
    path.write_text("\n".join(out))
    print(f"{len(data)} bytes of masks, {len(compressed)} bytes in flash")


if __name__ == "__main__":
    main()
