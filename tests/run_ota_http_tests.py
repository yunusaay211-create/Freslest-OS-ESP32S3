"""Host regression for ESP-IDF v5.4.4 OTA requests. No network or device keys."""
import os
import sys
from pathlib import Path
import re
import subprocess
import tempfile
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer'))
from release_version import OS_VERSION
HTTP = Path(os.environ['IDF_PATH']) / 'components/esp_http_client'
UPDATE = (ROOT / 'OS/freslest/src/freslest/network_update.cpp').read_text()
IDF = (HTTP / 'esp_http_client.c').read_text()

# Use the SDK header serializer with its logging and error hooks redirected.
STUBS = {
    'esp_err.h': 'typedef int esp_err_t; enum { ESP_OK, ESP_ERR_NO_MEM, ESP_ERR_INVALID_ARG, ESP_ERR_NOT_FOUND };',
    'esp_log.h': 'extern int warnings;\n#define ESP_LOGE(tag, ...) ((void)(tag), ++warnings)\n',
    'esp_check.h': '''#define ESP_RETURN_ON_FALSE(x,code,...) do {if (!(x)) return (code);} while(0)
#define ESP_GOTO_ON_FALSE(x,code,label,...) do {if (!(x)) {ret=(code); goto label;}} while(0)
''',
}

PROBE = r"""
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include "http_header.h"
extern "C" {int warnings=0;}
using esp_http_client_handle_t = const char *;
int esp_http_client_read_response(const char *data, char *out, int n) {
    int size = std::min(n, int(strlen(data)));
    memcpy(out, data, size);
    return size;
}
@DENIAL@
int main() {
    auto h = http_header_init();
    assert(h);
    @HEADERS@
    for (auto kind : {"os", "doom"}) {
        for (auto profile : {"ili9488", "ili9341", "vga"}) {
            for (std::string leaf : {std::string("manifest"), std::string(64,'f')}) {
                const auto line = std::string("GET /v2/")+kind+"/"+profile+"/"+leaf+" HTTP/1.1\r\n";
                char out[@TX@];
                warnings=0;
                int n = int(sizeof(out)-line.size());
                int count=http_header_generate_string(h,0,out,&n);
                assert(!warnings && count==8);
                assert(n>=4 && !memcmp(out+n-4,"\r\n\r\n",4));
                int total=int(line.size())+n;
                n=@DEFAULT@-int(line.size());
                count=http_header_generate_string(h,0,out,&n);
                assert(warnings==1 && count<8);
                printf("%s %s %s: %d bytes, one TX block\n",kind,profile,
                       leaf.size()==64?"image":"manifest",total);
            }
        }
    }
    http_header_destroy(h);
    auto check=[](const char *body,const char *expected){
        assert(!strcmp(denialReason(body,strlen(body)),expected));
    };
    check(R"({"error":"Bu OS sürümü tanınmıyor."})","403: OS build not registered.");
    check(R"({"error":"Freslest OS doğrulanamadı."})","403: OS build does not match.");
    check(R"({"error":"Erişim kapalı."})","403: Card access disabled.");
    check(R"({"error":"Geçersiz OS profili."})","403: Invalid OS profile.");
    check(R"({"error":"Freslest OS kurulumu gerekli."})","403: OS installation required.");
    check("unknown response","403: Card access denied.");
    for (auto size : {-1,0,28,128,8000})
        assert(!strcmp(denialReason("short",size),"403: Card access denied."));
    puts("PASS: 12 OTA requests and known, unknown, short and oversized 403 replies");
}
"""

def run(folder):
    for name, text in STUBS.items():
        (folder/name).write_text(text)
    origin = re.search(r'Origin\[\]\s*=\s*"([^"]+)"',UPDATE)[1]
    fields = {'User-Agent': re.search(r'DEFAULT_HTTP_USER_AGENT\s*=\s*"([^"]+)"',IDF)[1],
              'Host': urlsplit(origin).netloc}
    # Hex-encoded byte lengths used by ota_identity.h and network_update.cpp.
    data = {'proof.key':'a'*130, 'proof.timestamp':'1'*10, 'proof.nonce':'a'*24,
            'buildProof':'a'*64, 'appInfo->version':OS_VERSION, 'proof.signature':'a'*128}
    for name,value in re.findall(r'esp_http_client_set_header\(client,\s*"([^"]+)",\s*([^)]+)\)',UPDATE):
        fields[name]=data[value]
    assert len(fields)==8
    headers='\n'.join(f'assert(http_header_set(h,"{k}","{v}")==ESP_OK);' for k,v in fields.items())
    tx=re.search(r'config.buffer_size_tx\s*=\s*(\d+);',UPDATE)[1]
    default=re.search(r'DEFAULT_HTTP_BUF_SIZE\s+\((\d+)\)',(HTTP/'include/esp_http_client.h').read_text())[1]
    reason=UPDATE[UPDATE.index('const char *denialReason('):UPDATE.index('bool download(')]
    (folder/'test.cpp').write_text(PROBE.replace('@HEADERS@',headers).replace('@TX@',tx)
                                  .replace('@DEFAULT@',default).replace('@DENIAL@',reason))
    opts=['-I',folder,'-I',HTTP/'lib/include','-fsanitize=address,undefined','-fno-pie','-no-pie']
    subprocess.run(['gcc','-D_GNU_SOURCE','-c',HTTP/'lib/http_header.c',HTTP/'lib/http_utils.c',*opts],
                   cwd=folder,check=True)
    subprocess.run(['g++','-std=c++17','test.cpp','http_header.o','http_utils.o',*opts,'-o','probe'],
                   cwd=folder,check=True)
    subprocess.run([folder/'probe'],cwd=folder,check=True,
                   env={**os.environ, 'ASAN_OPTIONS':'detect_leaks=0:abort_on_error=1','UBSAN_OPTIONS':'halt_on_error=1'})

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp))
