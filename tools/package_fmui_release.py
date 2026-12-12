"""Build the Windows and USB releases with the same CPython 3.11 as the installer."""
import argparse
import hashlib
import importlib.util
import io
import json
import marshal
from pathlib import Path
import struct
import sys
import tempfile
import zipfile
import zlib

from check_windows_archive import check_archive
from make_doom_update_zip import DOOM_PROJECT, DOOM_SLOT_SIZE, OS_PROJECT, OS_SLOT_SIZE, _manifest, _write_package, checked_image
from repack_doom_installer import Entry, read_archive, write_archive
from repack_update_installer import PROFILES, REPORT, _verify_payload

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "installer"))
from payload import ITEMS, validated_payload
from release_version import OS_VERSION

INSTALLER = "Freslest Installer.exe"
VIEWER = "Freslest USB Viewer.exe"
OFFICIAL = {
    INSTALLER: "ea734ab826fae14b17ab359d082fa1f4994de035d79dfa03632d87dd3b859df7",
    VIEWER: "4b20e6a50dc26478b34997a2f0ccb9949f9dbcc91cfa8c8f48fae25dd31173c6",
}
# The immediately prior FMUI package and its original Windows base share one runtime.
FMUI_INSTALLER_SHA = "34fb6c4d44dbba7607e49578a1094cd1054c264cbe6ed36b45b22bc28115342d"
UPDATE = {"ili9488": "OS88.ZIP", "ili9341": "OS41.ZIP", "vga": "OSVGA.ZIP"}
DOOM_UPDATE = {"ili9488": "DOOM88.ZIP", "ili9341": "DOOM41.ZIP", "vga": "DOOMVGA.ZIP"}
SYSTEM_GUIDE = """Bu paket yerel olarak derlenen bir önizlemedir. Fiziksel kart testi bekliyor.
Mevcut kartta önce dahili dosyaları ve oyun kayıtlarını yedekle. Tam kurulum LittleFS üzerine yazar.
VGA adaptöründe R=GPIO39, G=GPIO40 ve B=GPIO42 kullanıyorsan Settings > Display / Ayarlar > Ekran bölümünün son satırını seç. Sol veya sağ ile VGA RGB: R39 G40 B42 ayarına gel. OK ile onaylayıp yeniden başlat. Üç renk hattı 8 renk verir. Sekiz hatlı RGB332 direnç ağında varsayılan DAC seçeneğini koru. Renk testi için VGA açıkken Ekran menüsünde FIRE tuşuna bas.
16 MiB toplam flash kapasitesidir. Dahili dosya alanı 320 KiB olarak ayrılır. SD kart ayrı gösterilir.
Dil için Settings > Language veya Terminal'de lang tr ve lang en komutları kullanılabilir.
Fabrika ayarlarına dönmek dahili uygulamaları, dosyaları, ayarları ve Doom kayıtlarını siler. Bu işlem güncelleme için gerekmez.
"""
WINDOWS_GUIDE = f"""Freslest OS {OS_VERSION} · Windows x64

{SYSTEM_GUIDE}

İlk kurulum
1. ZIP'i çıkar ve Freslest Installer.exe dosyasını aç.
2. ESP32-S3 N16R8 kartını veri taşıyan bir kabloyla programlama/UART portundan bilgisayara bağla.
3. COM portunu ve ekran profilini seç: ILI9488 (480 × 320), ILI9341 (320 × 240) veya VGA (640 × 480).
4. Kart ve profil bilgilerini kontrol et. Yazma işlemini başlat, kurulum bitene kadar güç ve kabloyu koru.

Games > Doom > Start Doom oyunu seçtiğin dahili ekran veya VGA çıkışında açar. Tam kurulum seçilen profilin yedi bölümünü yazar. Bunlara dahili dosya sistemi ve Doom imajı da dahildir. Mevcut A/B kurulumunda kişisel dosyalar ve uygulamalar için ayrı USB Updates paketini kullan. USB Viewer isteğe bağlıdır. SD Sound Install ayrı bir işlemdir.

Wi-Fi ile OS güncelleme sayfası: https://freslest-updates.cladthrush8.chatgpt.site/
Fres3Party: https://fres3party.cladthrush8.chatgpt.site/
Wi-Fi ile mağazayı doğrudan cihazda açabilirsin. PC'den mağaza bağlantısı için Fres3Party > USB > Enable USB transfer yolunu seç; kart yeniden başladıktan sonra native USB/OTG portunu ve sitedeki Connect device düğmesini kullan.
"""
UPDATE_GUIDE = f"""Freslest OS {OS_VERSION} · USB üzerinden A/B güncellemesi

{SYSTEM_GUIDE}
Mevcut Freslest A/B v2 kurulumunu güncellemek için bu dış ZIP'i bilgisayarda aç. Kurulu profiline ait OS ZIP’ini açmadan FAT16/FAT32 USB belleğin köküne kopyala.
ILI9488 (480 × 320)     OS88.ZIP ve DOOM88.ZIP
ILI9341 (320 × 240)     OS41.ZIP ve DOOM41.ZIP
VGA (640 × 480)         OSVGA.ZIP ve DOOMVGA.ZIP

Kartı UART portundan besle ve belleği USB Host modundaki native USB/OTG portuna tak. Freslest Update > OS Update ile güncelle. Bu işlem pasif OS yuvasına yazar ve kartındaki Doom, WAD ve kayıtlara dokunmaz.

Yeni VGA kablo eşlemesini ve çift çekirdekli görüntü aktarımını Doom içinde kullanmak için Doom yazılımını da güncelle. OS açıldıktan sonra oyun çıkışını seç. Bu çıkışın Doom ZIP’ini belleğe kopyala ve Freslest Update > Doom Update ile kur. Doom sürüm etiketi 6.10 olarak kalır. Bu seçim yalnızca Doom uygulama bölümünü günceller. Ayarlardan VGA'ya alınmış LCD kurulumunda OS için kurulu LCD profilinin ZIP’ini kullan. İlk kurulum için Windows Installer paketini kullan.
"""

def sha(data):
    return hashlib.sha256(data).hexdigest()

def text_bytes(text):
    return text.replace("\n", "\r\n").encode("utf-8-sig")

def write_zip(out, members):
    hashes = "\n".join(sha(data) + "  " + name for name, data in members) + "\n"
    return _write_package(out, [*members, ("SHA256SUMS.txt", hashes.encode("utf-8"))])

def require(ok, message):
    if not ok:
        raise ValueError(message)

def update_version_module(pyz):
    """Compile release_version for the bundled Python and retain all other module bodies."""
    require(pyz[:4] == b"PYZ\0" and pyz[4:8] == importlib.util.MAGIC_NUMBER,
            "Run the packager with CPython 3.11, matching the Windows installer")
    table_offset, = struct.unpack_from("!I", pyz, 8)
    table = marshal.loads(pyz[table_offset:])
    module, start, length = dict(table)["release_version"]
    old_code = marshal.loads(zlib.decompress(pyz[start:start + length]))
    require(module == 0 and old_code.co_filename == "release_version.py", "Unexpected installer version module")
    code = compile((ROOT / "installer/release_version.py").read_bytes(), old_code.co_filename, "exec", optimize=0)
    new = zlib.compress(marshal.dumps(code), 9)
    difference = len(new) - length
    indices = []
    for name, (kind, offset, size) in table:
        if name == "release_version":
            size = len(new)
        elif offset > start:
            offset += difference
        indices.append((name, (kind, offset, size)))
    result = bytearray(pyz[:start] + new + pyz[start+length:table_offset] + marshal.dumps(indices))
    struct.pack_into("!I", result, 8, table_offset + difference)
    return bytes(result)


def pack(source, profiles, output, previous_usb=None):
    output.mkdir(parents=True, exist_ok=True)
    images = {p: checked_image(profiles / p / (OS_PROJECT + ".bin"), OS_PROJECT, OS_SLOT_SIZE, profile=p)
              for p in PROFILES}
    doom = {p: checked_image(profiles / p / (DOOM_PROJECT + ".bin"), DOOM_PROJECT, DOOM_SLOT_SIZE, profile=p)
            for p in PROFILES}
    require(sha((source / INSTALLER).read_bytes()) in {OFFICIAL[INSTALLER], FMUI_INSTALLER_SHA},
            "Unexpected base release: " + INSTALLER)
    require(sha((source / VIEWER).read_bytes()) == OFFICIAL[VIEWER], "Unexpected base release: " + VIEWER)
    check_archive(source / INSTALLER, require_sd_audio=True)
    prefix, version, library, before = read_archive(source / INSTALLER)
    pe = struct.unpack_from("<I", prefix, 0x3c)[0]
    require(prefix[pe:pe+6] == b"PE\0\0\x64\x86", "Expected Windows AMD64 PE")
    originals = {entry.name: entry for entry in before}
    manifests = _verify_payload(originals)
    replaced = {"PYZ.pyz": update_version_module(originals["PYZ.pyz"].unpack())}
    report = {
        "release_version": OS_VERSION, "method": "ESP-IDF source build", "profiles": {},
        "legacy_root_payload": json.loads(originals[REPORT].unpack()),
    }
    for profile, image in images.items():
        parent = "firmware\\" + profile + "\\"
        info = report["profiles"][profile] = {}
        for project, binary in ((OS_PROJECT, image), (DOOM_PROJECT, doom[profile])):
            name = project + ".bin"
            info[name] = {"version": binary[48:80].split(b"\0", 1)[0].decode("ascii"),
                          "bytes": len(binary), "sha256": sha(binary)}
            manifests[profile]["firmware/" + name] = info[name]["sha256"]
            replaced[parent + name] = binary
        replaced[parent + "SHA256.json"] = (json.dumps(manifests[profile], indent=2) + "\n").encode()
    replaced[REPORT] = (json.dumps(report, indent=2) + "\n").encode()
    entries = []
    for entry in before:
        if entry.name in replaced:
            data = replaced[entry.name]
            encoded = zlib.compress(data, 9) if entry.compressed else data
            entry = Entry(entry.name, encoded, len(data), entry.compressed, entry.kind)
        entries.append(entry)
    with tempfile.TemporaryDirectory(dir=output) as t:
        tmp = Path(t)
        windows = tmp / INSTALLER
        write_archive(windows, prefix, version, library, entries)
        preserved_packages = {}
        if previous_usb:
            with zipfile.ZipFile(previous_usb) as old:
                for profile, filename in DOOM_UPDATE.items():
                    raw = old.read(filename)
                    with zipfile.ZipFile(io.BytesIO(raw)) as package:
                        manifest = json.loads(package.read("freslest-doom-update.json"))
                        expected = _manifest("doom", doom[profile], profile, explicit_display=True)
                        require(manifest == json.loads(expected) and
                                package.read("firmware/" + DOOM_PROJECT + ".bin") == doom[profile],
                                "Prior Doom package differs from staged image: " + profile)
                    preserved_packages[filename] = raw
        update_members = []
        for profile, image in images.items():
            for target, filename, project, binary, manifest_name in (
                ("os", UPDATE[profile], OS_PROJECT, image, "freslest-update.json"),
                ("doom", DOOM_UPDATE[profile], DOOM_PROJECT, doom[profile], "freslest-doom-update.json"),
            ):
                if filename in preserved_packages:
                    update_members.append((filename, preserved_packages[filename]))
                    continue
                path = _write_package(tmp / filename, [
                    (manifest_name, _manifest(target, binary, profile, explicit_display=True)),
                    ("firmware/" + project + ".bin", binary),
                ])
                update_members.append((path.name, path.read_bytes()))
        updates = write_zip(tmp / f"Freslest_OS_{OS_VERSION}_USB_Updates.zip", [
            *update_members, ("KURULUM.txt", text_bytes(UPDATE_GUIDE))])
        bundle = write_zip(tmp / f"Freslest_OS_{OS_VERSION}_Windows_Installer.zip", [
            (INSTALLER, windows.read_bytes()), (VIEWER, (source / VIEWER).read_bytes()),
            ("KURULUM.txt", text_bytes(WINDOWS_GUIDE))])
        # Reopen the final ZIP, then the embedded executable. Verify even the
        # compressed bytes of every entry outside the profile images and manifests.
        received = tmp / "received"
        received.mkdir()
        with zipfile.ZipFile(bundle) as archive:
            exe = Path(archive.extract(INSTALLER, received))
            require(sha(archive.read(VIEWER)) == OFFICIAL[VIEWER], "Viewer changed")
        check_archive(exe, require_sd_audio=True)
        result_prefix, result_version, result_library, after = read_archive(exe)
        require((prefix, version, library) == (result_prefix, result_version, result_library), "Runtime changed")
        require([e.name for e in after] == [e.name for e in before], "Executable inventory changed")
        final = {e.name: e for e in after}
        _verify_payload(final)
        for old, new in zip(before, after):
            if old.name in replaced:
                require(new.unpack() == replaced[old.name], "Wrong replacement: " + old.name)
            else:
                require(old == new, "Unexpected installer change: " + old.name)
        for profile, image in images.items():
            dest = received / "firmware" / profile
            dest.mkdir(parents=True)
            for name in [item[1] for item in ITEMS] + ["SHA256.json"]:
                (dest / name).write_bytes(final["firmware\\" + profile + "\\" + name].unpack())
            verified = validated_payload(dest.parent, "en", profile, expected_version=OS_VERSION)
            require([a[0] for a in verified] == [i[0] for i in ITEMS], "Incorrect flash addresses")
            require((dest / "freslest_os_s3.bin").read_bytes() == image, "Incorrect OS image")
            require((dest / (DOOM_PROJECT + ".bin")).read_bytes() == doom[profile], "Incorrect Doom image")
            print(profile, len(image), OS_SLOT_SIZE-len(image), sha(image), flush=True)
        for path in (bundle, updates):
            path.replace(output / path.name)
            print(path.name, (output / path.name).stat().st_size, sha((output / path.name).read_bytes()), flush=True)
        print(f"Verified {len(before)-len(replaced)} original entries, 3 profiles, 21 flash entries, 112 SD audio tracks.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True, help="Original 1.5 installer and USB Viewer directory")
    parser.add_argument("--profiles", type=Path, default=ROOT / "firmware")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--reuse-doom-updates", type=Path, metavar="USB_RELEASE.zip",
                        help="Copy the three verified original Doom update ZIPs without repacking")
    args = parser.parse_args()
    pack(args.source, args.profiles, args.output, args.reuse_doom_updates)
