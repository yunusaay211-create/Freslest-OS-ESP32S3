"""Exercise the firmware's P-256 proof with host NVS, ESP-IDF mbedTLS and OpenSSL."""
import hashlib
import os
from pathlib import Path
import subprocess as sp
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
TLS = Path(os.environ["IDF_PATH"]) / "components/mbedtls/mbedtls"
APP = ROOT / "OS/freslest/src/freslest"
NVS = r"""
#include <cassert>
using esp_err_t = int;
using nvs_handle_t = int;
enum {ESP_OK, ESP_ERR_NVS_NOT_FOUND, NVS_READWRITE};
static unsigned char stored[32];
static bool exists=false, broken=false;
static int writes=0;
int nvs_open(const char *ns,int,nvs_handle_t *h){
    assert(!strcmp(ns,"fl_store")); *h=1; return ESP_OK;
}
int nvs_get_blob(int,const char *key,void *out,size_t *size){
    assert(!strcmp(key,"ota_p256") && *size==sizeof(stored));
    if(broken)return -1;
    if(!exists)return ESP_ERR_NVS_NOT_FOUND;
    memcpy(out,stored,sizeof(stored)); return ESP_OK;
}
int nvs_set_blob(int,const char *key,const void *in,size_t size){
    assert(!strcmp(key,"ota_p256") && size==sizeof(stored));
    exists=true; ++writes; memcpy(stored,in,size); return ESP_OK;
}
int nvs_commit(int){return ESP_OK;}
void nvs_close(int){}
"""
RANDOM = r"""
#include <random>
void esp_fill_random(void *bytes,size_t n){
    static std::random_device random;
    for(auto p=static_cast<unsigned char*>(bytes); n; --n)*p++=random();
}
"""
PROBE = r"""
#include "ota_identity.h"
#include <cstdlib>
int main(int argc,char **argv){
    assert(argc>=3);
    ota::Proof proof{};
    for(int i=2;i<argc;++i){
        assert(ota::signRequest(argv[i],strtoul(argv[1],nullptr,10),proof));
        printf("%s %s %s %s %s\n",proof.id,proof.key,proof.timestamp,proof.nonce,proof.signature);
    }
    assert(writes==1);
    broken=true;
    assert(!ota::signRequest(argv[2],1700000000,proof));
    broken=false;
    memset(stored,0,sizeof(stored));
    assert(!ota::signRequest(argv[2],1700000000,proof));
    assert(writes==1);
    exists=false;
    assert(ota::signRequest(argv[2],1700000000,proof));
    assert(writes==2);
    printf("%s\n",proof.id);
}
"""


def compile_probe(folder, library=None):
    if library is None:
        build = folder / "build"
        sp.run(["cmake", "-G", "Ninja", "-S", TLS, "-B", build,
                "-DENABLE_PROGRAMS=OFF", "-DENABLE_TESTING=OFF"], check=True)
        sp.run(["cmake", "--build", build, "--target", "mbedcrypto"], check=True)
        library = build / "library/libmbedcrypto.a"
    for name, text in (("nvs.h", NVS), ("esp_random.h", RANDOM), ("probe.cpp", PROBE)):
        (folder / name).write_text(text)
    exe = folder / "proof"
    sp.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", folder, "-I", APP,
            "-I", TLS / "include", folder / "probe.cpp", library, "-o", exe], check=True)
    return exe


def der_integer(raw):
    value = raw.lstrip(b"\x00") or b"\x00"
    if value[0] & 128:
        value = b"\x00" + value
    return bytes([2, len(value)]) + value


def verify(exe, dest):
    paths = ["/v2/os/" + profile + "/" + suffix for profile in ("vga", "ili9341", "ili9488")
             for suffix in ("manifest", "f" * 64)]
    now = str(int(time.time()))
    rows = sp.check_output([exe, now, *paths], text=True).splitlines()
    assert len(rows) == len(paths) + 1
    card = rows[0].split()[0]
    assert card != rows[-1]
    seen = set()
    for path, row in zip(paths, rows):
        identity, point, timestamp, nonce, sig = row.split()
        assert identity == card == hashlib.sha256(bytes.fromhex(point)).hexdigest()[:24]
        assert len(nonce) == 24 and nonce not in seen and timestamp == now
        seen.add(nonce)
        assert len(sig) == 128
        parts = der_integer(bytes.fromhex(sig[:64])) + der_integer(bytes.fromhex(sig[64:]))
        (dest / "sig").write_bytes(bytes([48, len(parts)]) + parts)
        (dest / "key").write_bytes(bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d030107034200" + point))
        command = ["openssl", "dgst", "-sha256", "-keyform", "DER", "-verify", dest / "key",
                   "-signature", dest / "sig"]
        data = "\n".join(["FRESLEST-OTA-2", "GET", path, now, nonce]).encode()
        assert sp.run(command, input=data, capture_output=True).returncode == 0
        assert sp.run(command, input=data+b"x", capture_output=True).returncode != 0
    print("PASS: OTA profiles, P-256 proofs, tamper rejection, stable ID, fresh nonces and NVS reset")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        verify(compile_probe(Path(work)), Path(work))
