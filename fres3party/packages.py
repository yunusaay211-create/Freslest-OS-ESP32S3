"""Validate a developer ZIP and produce the signed, bounded card the ESP32 can open."""
import base64
import hashlib
import json
import os
import re
import shutil
import stat
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from PIL import Image

MAX_ZIP = 32 * 1024 * 1024
MAX_EXPANDED = 40 * 1024 * 1024
MAX_MANIFEST = 12 * 1024
TARGETS = ("internal", "sd", "usb")
APP_ID = re.compile(r"[a-z0-9][a-z0-9-]{0,23}")
OS_VERSION = re.compile(r"(?:0|[1-9][0-9]{0,3})(?:\.(?:0|[1-9][0-9]{0,3})){1,2}")


class InvalidPackage(ValueError):
    pass


def require(value, message):
    if not value:
        raise InvalidPackage(message)


def string(value, limit, label, empty=False):
    require(isinstance(value, str) and len(value) <= limit and (empty or value)
            and all(" " <= ch <= "~" for ch in value), "Invalid " + label + ".")
    return value


def signed(key, payload):
    body = json.dumps(payload, ensure_ascii=True, separators=(",", ":")).encode()
    return base64.b64encode(key.sign(body, ec.ECDSA(hashes.SHA256()))) + b"\n" + body


def load_key(directory):
    path = directory / "publisher.pem"
    if not path.exists():
        pem = ec.generate_private_key(ec.SECP256R1()).private_bytes(
            serialization.Encoding.PEM, serialization.PrivateFormat.TraditionalOpenSSL,
            serialization.NoEncryption())
        with tempfile.NamedTemporaryFile(dir=directory, prefix=".key-", delete=False) as tmp:
            tmp.write(pem)
            tmp.flush()
            os.fsync(tmp.fileno())
        try:
            os.link(tmp.name, path)
        except FileExistsError:
            pass
        finally:
            os.unlink(tmp.name)
    key = serialization.load_pem_private_key(path.read_bytes(), password=None)
    require(isinstance(key, ec.EllipticCurvePrivateKey) and isinstance(key.curve, ec.SECP256R1),
            "Invalid catalog signing key.")
    return key


def member_path(value):
    require(isinstance(value, str) and value and len(value.encode()) <= 200
            and not any(ch in value for ch in ("\\", ":", "\x00"))
            and all(ord(ch) >= 32 for ch in value)
            and all(part not in ("", ".", "..") for part in value.split("/")),
            "Invalid ZIP member name.")
    return PurePosixPath(value)


def decode_manifest(raw):
    def unique(pairs):
        obj = {}
        for k, v in pairs:
            require(k not in obj, "Duplicate manifest field.")
            obj[k] = v
        return obj
    obj = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=unique)
    require(isinstance(obj, dict), "Invalid manifest.")
    return obj


def prepare(upload, folder, key):
    archive = folder / "package.zip"
    upload.save(archive)
    zip_bytes = archive.stat().st_size
    require(0 < zip_bytes <= MAX_ZIP, "Package exceeds the upload limit.")
    with zipfile.ZipFile(archive) as z:
        members = {}
        seen = set()
        expanded = 0
        require(0 < len(z.infolist()) <= 32, "ZIP must contain 1 to 32 entries.")
        for entry in z.infolist():
            path = member_path(entry.filename.rstrip("/"))
            mode = stat.S_IFMT(entry.external_attr >> 16)
            require(mode in (0, stat.S_IFREG, stat.S_IFDIR) and not (entry.flag_bits & 1)
                    and entry.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED),
                    "Unsupported ZIP entry.")
            normalized = str(path).casefold()
            require(normalized not in seen, "Duplicate ZIP member.")
            seen.add(normalized)
            if not entry.is_dir():
                expanded += entry.file_size
                require(expanded <= MAX_EXPANDED, "Expanded package exceeds the limit.")
                members[path] = entry
        manifests = [p for p in members if p.suffix.lower() == ".json"]
        require(len(manifests) == 1, "One application manifest is required.")
        manifest = manifests[0]
        require(members[manifest].file_size <= MAX_MANIFEST, "Manifest is too large.")
        obj = decode_manifest(z.read(members[manifest]))
        ident = obj.get("id")
        require(isinstance(ident, str) and APP_ID.fullmatch(ident), "Invalid application ID.")
        name = string(obj.get("name"), 34, "name")
        version = obj.get("version")
        category = obj.get("category")
        require(type(version) is int and 1 <= version <= 999999, "Invalid version.")
        require(type(category) is int and 1 <= category <= 4, "Invalid category.")
        developer = string(obj.get("developer"), 29, "developer")
        description = string(obj.get("description"), 96, "description")
        lines = obj.get("lines")
        require(isinstance(lines, list) and 0 < len(lines) <= 20, "Supply 1 to 20 card lines.")
        lines = [string(line, 45, "card line", empty=True) for line in lines]
        require(obj.get("entry", "card") == "card" and obj.get("target", "esp32s3") == "esp32s3"
                and obj.get("abi", 1) == 1 and obj.get("dependencies", []) == [],
                "This device supports ESP32-S3 ABI 1 cards only.")
        minimum = obj.get("min_os", "1.5")
        require(isinstance(minimum, str) and OS_VERSION.fullmatch(minimum), "Invalid minimum OS.")
        targets = obj.get("targets", list(TARGETS))
        require(isinstance(targets, list) and 1 <= len(targets) <= 3
                and all(t in TARGETS for t in targets) and len(set(targets)) == len(targets),
                "Invalid installation targets.")
        mask = sum(1 << TARGETS.index(t) for t in targets)
        notes = string(obj.get("release_notes", ""), 512, "release notes", empty=True)
        device = dict(format="frestore-card-1", target="esp32s3", abi=1, id=ident, name=name,
                      version=version, category=category, min_os=minimum, target_mask=mask, lines=lines)
        allowed = {manifest}
        def copy_member(value, destination, limit):
            member = manifest.parent / member_path(value)
            require(member in members and member not in allowed and
                    0 < members[member].file_size <= limit, "Missing or invalid package member.")
            allowed.add(member)
            with z.open(members[member]) as src, destination.open("wb") as dst:
                shutil.copyfileobj(src, dst, 65536)
            return destination.stat().st_size
        asset_bytes = 0
        if obj.get("asset"):
            asset_bytes = copy_member(obj["asset"], folder / "asset", MAX_EXPANDED)
            with (folder / "asset").open("rb") as src:
                device.update(asset_size=asset_bytes, asset_sha256=hashlib.file_digest(src, "sha256").hexdigest())
        pictures = obj.get("screenshots", [])
        require(isinstance(pictures, list) and len(pictures) <= 4, "At most four screenshots.")
        images = ([("icon", obj["icon"])] if obj.get("icon") else [])
        images += [(f"screen-{i}", value) for i, value in enumerate(pictures)]
        for role, value in images:
            path = folder / role
            copy_member(value, path, 2 * 1024 * 1024)
            with Image.open(path) as im:
                require(im.format == "PNG" and im.width * im.height <= 2_000_000, "Use a PNG under two megapixels.")
                im.verify()
        for p, entry in members.items():
            if p not in allowed:
                require(p.suffix.lower() in (".md", ".txt") and entry.file_size <= 65536,
                        "Unexpected file outside the manifest.")
                z.read(entry)
    envelope = signed(key, device)
    require(len(envelope) <= 4096, "Signed card exceeds the device limit.")
    (folder / "card").write_bytes(envelope)
    offer = dict(id=ident, name=name, developer=developer, description=description, version=version,
                 size=len(envelope), category=category, sha256=hashlib.sha256(envelope).hexdigest(),
                 dependencies=[], asset_size=asset_bytes, target_mask=mask, min_os=minimum)
    return dict(**offer, zip_bytes=zip_bytes, installed_bytes=len(envelope) + asset_bytes,
                release_notes=notes, icon=bool(obj.get("icon")), screenshots=len(pictures), target="esp32s3")


def with_edits(upload, fields, uploads, folder):
    """Keep the downloadable source ZIP and the signed release metadata in agreement."""
    from werkzeug.datastructures import FileStorage
    original = folder / "original"
    original.mkdir()
    raw = original / "upload.zip"
    upload.save(raw)
    require(raw.stat().st_size <= MAX_ZIP, "Package exceeds the upload limit.")
    new = original / "edited.zip"
    changed = False
    with zipfile.ZipFile(raw) as src:
        entries = src.infolist()
        require(len(entries) <= 32 and sum(x.file_size for x in entries) <= MAX_EXPANDED, "Package exceeds the expanded limit.")
        manifests = [x for x in entries if not x.is_dir() and x.filename.lower().endswith(".json")]
        require(len(manifests)==1 and manifests[0].file_size <= MAX_MANIFEST, "One application manifest is required.")
        manifest = manifests[0]
        parent = member_path(manifest.filename).parent
        meta = decode_manifest(src.read(manifest))
        for key in ("name","developer","description","version","category","min_os","release_notes"):
            if key in fields:
                value = fields[key]
                if key in ("version","category"):
                    require(value.isascii() and value.isdigit() and len(value)<=7, "Invalid numeric release field.")
                    value = int(value)
                if value != meta.get(key, {"min_os":"1.5","release_notes":""}.get(key)):
                    meta[key]=value
                    changed=True
        images = {}
        remove = set()
        existing = {entry.filename.casefold() for entry in entries}
        for field, prop in (("icon","icon"),("screens","screenshots")):
            supplied = [f for f in uploads.getlist(field) if f.filename]
            if not supplied:
                continue
            require(len(supplied) <= (1 if field=="icon" else 4), "Too many images.")
            old = meta.get(prop, [] if field=="screens" else None)
            for name in old if isinstance(old,list) else [old]:
                if name:
                    remove.add(str(parent/member_path(name)))
            names = []
            for file in supplied:
                name = "f3-"+os.urandom(7).hex()+".png"
                dest = str(parent/name)
                require(dest.casefold() not in existing, "Duplicate image name.")
                data=file.stream.read(2*1024*1024+1)
                require(0 < len(data) <= 2*1024*1024, "Image exceeds two MiB.")
                images[dest]=data
                names.append(name)
            meta[prop]=names[0] if field=="icon" else names
            changed=True
        if changed:
            with zipfile.ZipFile(new,"w",zipfile.ZIP_DEFLATED) as dst:
                for entry in entries:
                    if entry.filename in remove:
                        continue
                    if entry==manifest:
                        dst.writestr(entry,json.dumps(meta,ensure_ascii=False).encode())
                    else:
                        with src.open(entry) as a, dst.open(entry,"w") as b:
                            shutil.copyfileobj(a,b,65536)
                for name,data in images.items():
                    dst.writestr(name,data)
    return FileStorage(stream=(new if changed else raw).open("rb"),filename="application.zip")
