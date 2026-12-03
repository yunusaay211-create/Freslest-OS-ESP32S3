"""Build the Windows installer and profile-matched OS and Doom USB updates."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import zipfile
import zlib

from check_windows_archive import check_archive
from make_doom_update_zip import DOOM_PROJECT, DOOM_SLOT_SIZE, OS_PROJECT, OS_SLOT_SIZE, _manifest, _write_package, checked_image
from repack_doom_installer import Entry, read_archive, write_archive
from repack_update_installer import PROFILES, _verify_payload

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "installer"))
from payload import ITEMS, validated_payload

INSTALLER = "Freslest Installer.exe"
VIEWER = "Freslest USB Viewer.exe"
OFFICIAL = {
    INSTALLER: "ea734ab826fae14b17ab359d082fa1f4994de035d79dfa03632d87dd3b859df7",
    VIEWER: "4b20e6a50dc26478b34997a2f0ccb9949f9dbcc91cfa8c8f48fae25dd31173c6",
}
UPDATE = {"ili9488": "OS88.ZIP", "ili9341": "OS41.ZIP", "vga": "OSVGA.ZIP"}
DOOM_UPDATE = {"ili9488": "DOOM88.ZIP", "ili9341": "DOOM41.ZIP", "vga": "DOOMVGA.ZIP"}
WINDOWS_GUIDE = """Freslest OS 1.5 · FMUI ve Fres3Party · Windows x64

İlk kurulum
1. ZIP'i çıkar ve Freslest Installer.exe dosyasını aç.
2. ESP32-S3 N16R8 kartını veri taşıyan bir kabloyla programlama/UART portundan bilgisayara bağla.
3. COM portunu ve ekran profilini seç: ILI9488 (480 × 320), ILI9341 (320 × 240) veya VGA (640 × 480).
4. Kart ve profil bilgilerini kontrol et. Yazma işlemini başlat, kurulum bitene kadar güç ve kabloyu koru.

Games > Doom > Start Doom oyunu seçtiğin dahili ekran veya VGA çıkışında açar. Tam kurulum seçilen profilin yedi bölümünü yazar. Bunlara dahili dosya sistemi ve Doom imajı da dahildir. Mevcut A/B kurulumunda kişisel dosyalar ve uygulamalar için ayrı USB Updates paketini kullan. USB Viewer isteğe bağlıdır. SD Sound Install ayrı bir işlemdir.

Fres3Party: https://fres3party.cladthrush8.chatgpt.site/
Wi-Fi ile mağazayı doğrudan cihazda açabilirsin. PC'den mağaza bağlantısı için Fres3Party > USB > Enable USB transfer yolunu seç; kart yeniden başladıktan sonra native USB/OTG portunu ve sitedeki Connect device düğmesini kullan.
"""
UPDATE_GUIDE = """Freslest OS 1.5 · USB üzerinden A/B güncellemesi

Mevcut Freslest A/B v2 kurulumunu güncellemek için bu dış ZIP'i bilgisayarda aç. Kurulu profiline ait OS ZIP’ini açmadan FAT16/FAT32 USB belleğin köküne kopyala.
ILI9488 (480 × 320)     OS88.ZIP ve DOOM88.ZIP
ILI9341 (320 × 240)     OS41.ZIP ve DOOM41.ZIP
VGA (640 × 480)         OSVGA.ZIP ve DOOMVGA.ZIP

Kartı UART portundan besle ve belleği USB Host modundaki native USB/OTG portuna tak. Freslest Update > OS Update ile güncelle. Bu işlem pasif OS yuvasına yazar ve kartındaki Doom, WAD ve kayıtlara dokunmaz.

Kartında farklı bir ekrana ait Doom imajı varsa OS açıldıktan sonra oyun için kullanacağın çıkışı ayarlardan seç. Bu çıkışın Doom ZIP’ini belleğe kopyala ve Freslest Update > Doom Update ile kur. Bu seçim yalnızca Doom uygulama bölümünü günceller. Ayarlardan VGA'ya alınmış LCD kurulumunda OS için kurulu LCD profilinin ZIP’ini kullan. İlk kurulum için Windows Installer paketini kullan.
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

def pack(source, profiles, output):
    output.mkdir(parents=True, exist_ok=True)
    images = {p: checked_image(profiles / p / (OS_PROJECT + ".bin"), OS_PROJECT, OS_SLOT_SIZE, profile=p)
              for p in PROFILES}
    doom = {p: checked_image(profiles / p / (DOOM_PROJECT + ".bin"), DOOM_PROJECT, DOOM_SLOT_SIZE, profile=p)
            for p in PROFILES}
    for name, digest in OFFICIAL.items():
        require(sha((source / name).read_bytes()) == digest, "Unexpected base release: " + name)
    check_archive(source / INSTALLER, require_sd_audio=True)
    prefix, version, library, before = read_archive(source / INSTALLER)
    pe = struct.unpack_from("<I", prefix, 0x3c)[0]
    require(prefix[pe:pe+6] == b"PE\0\0\x64\x86", "Expected Windows AMD64 PE")
    originals = {entry.name: entry for entry in before}
    manifests = _verify_payload(originals)
    replaced = {}
    for profile, image in images.items():
        parent = "firmware\\" + profile + "\\"
        for project, binary in ((OS_PROJECT, image), (DOOM_PROJECT, doom[profile])):
            name = project + ".bin"
            manifests[profile]["firmware/" + name] = sha(binary)
            replaced[parent + name] = binary
        replaced[parent + "SHA256.json"] = (json.dumps(manifests[profile], indent=2) + "\n").encode()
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
        update_members = []
        for profile, image in images.items():
            for target, filename, project, binary, manifest_name in (
                ("os", UPDATE[profile], OS_PROJECT, image, "freslest-update.json"),
                ("doom", DOOM_UPDATE[profile], DOOM_PROJECT, doom[profile], "freslest-doom-update.json"),
            ):
                path = _write_package(tmp / filename, [
                    (manifest_name, _manifest(target, binary, profile, explicit_display=True)),
                    ("firmware/" + project + ".bin", binary),
                ])
                update_members.append((path.name, path.read_bytes()))
        updates = write_zip(tmp / "Freslest_OS_1.5_USB_Updates.zip", [
            *update_members, ("KURULUM.txt", text_bytes(UPDATE_GUIDE))])
        bundle = write_zip(tmp / "Freslest_OS_1.5_Windows_Installer.zip", [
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
            verified = validated_payload(dest.parent, "en", profile, expected_version="1.5")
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
    args = parser.parse_args()
    pack(args.source, args.profiles, args.output)
