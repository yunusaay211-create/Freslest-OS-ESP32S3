"""Build the portable store from verified, redistributable Windows runtimes."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
from zipfile import ZipFile, ZIP_DEFLATED

BASE = Path(__file__).resolve().parent
RUNTIME = {
    "node.exe": "48d1892809ac34d21aed7b21b3fbf6d6a4273b34a6637215e02f2d8fcefcb38e",
    "caddy.exe": "2622e239c79df700b0eb92cbd950d1edee365e155a7859f358f0e55f002df591",
}
FILES = ("start.mjs", "storage.mjs", "server.mjs", "accounts.mjs", "public.mjs", "catalog.mjs",
         "server.json", "BASLAT.cmd", "INTERNET.cmd", "YEDEKLE.cmd", "PAROLA_SIFIRLA.cmd",
         "OKU-BENI.md", "Caddyfile.example")


def package(runtime, seed, output):
    # Never walk the whole store directory. It can contain accounts and a private key.
    members = {}
    for name in FILES:
        data = (BASE / name).read_bytes()
        if name.endswith(".cmd"):
            data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
        if name.endswith(".mjs") and re.search(rb"chatgpt|oai-authenticated", data, re.I):
            raise ValueError("Hosted dependency in " + name)
        members[name] = data
    if json.loads(members["server.json"]) != {"port": 8787, "publicOrigin": ""}:
        raise ValueError("Use the default local server configuration")
    for name, digest in RUNTIME.items():
        data = (runtime / name).read_bytes()
        if sha256(data).hexdigest() != digest:
            raise ValueError("Unexpected runtime version or checksum for " + name)
        members["runtime/" + name] = data
    for name in ("LICENSE-Node.txt", "LICENSE-Caddy.txt"):
        members["runtime/" + name] = (runtime / name).read_bytes()
    if seed:
        manifest = (seed / "catalog.json").read_bytes()
        for item in json.loads(manifest):
            if not re.fullmatch("[a-z0-9][a-z0-9-]{0,23}", item["id"]):
                raise ValueError("Invalid catalog ID")
            name = item["id"] + ".zip"
            data = (seed / name).read_bytes()
            if sha256(data).hexdigest() != item["sha256"]:
                raise ValueError("Invalid seed archive " + name)
            members["seed/" + name] = data
        members["seed/catalog.json"] = manifest
    members["SHA256SUMS.txt"] = "".join(
        sha256(buf).hexdigest() + "  " + name + "\n" for name, buf in members.items()
    ).encode()
    output.parent.mkdir(exist_ok=True, parents=True)
    dest = output.with_suffix(".part")
    with ZipFile(dest, "w", ZIP_DEFLATED, compresslevel=6) as archive:
        for name, buf in members.items():
            archive.writestr(name, buf)
    with ZipFile(dest) as archive:
        for name, buf in members.items():
            if archive.read(name) != buf:
                raise ValueError("Archive mismatch " + name)
    dest.replace(output)
    print("Verified", len(members), "files in", output.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True, help="Node.js 24.24.0, Caddy 2.11.9 x64 and licenses")
    parser.add_argument("--seed", type=Path, help="Optional initial catalog.json and signed-off application ZIPs")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    package(args.runtime, args.seed, args.output)
