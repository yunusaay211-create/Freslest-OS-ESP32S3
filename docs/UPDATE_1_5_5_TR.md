> **Arşiv** · [Freslest OS 1.5.8 kılavuzu](UPDATE_1_5_8_TR.md)

# Freslest OS 1.5.5 · Kurulum ve Wi-Fi Update

Bu sürüm ESP32-S3 N16R8 için OS ve Doom güncelleme sorgularını düzeltir.
Doom 6.11 yüklüyse sadece OS paketini güncellemen yeterli.

## Hangi dosyayı kullanmalıyım?

İlk kurulumda Windows x64 kurucusunu aç. Ekranını ve [GPIO bağlantılarını](INSTALLER_GPIO_TR.md) kontrol et. Tam kurulum dahili dosya sistemini yeniden yazar. Önce kişisel dosyalarını ve oyun kayıtlarını yedekle.

A/B v2 kurulu kartta OS için **kurulu profili**, Doom için **etkin çıkışı** esas al.

| Kurulu profil | Etkin çıkış | OS 1.5.5 | Doom 6.11 |
| --- | --- | --- | --- |
| ILI9488 | LCD | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | LCD | `OS41.ZIP` | `DOOM41.ZIP` |
| ILI9488 | VGA | `OS88.ZIP` | `DOOMVGA.ZIP` |
| ILI9341 | VGA | `OS41.ZIP` | `DOOMVGA.ZIP` |
| VGA | VGA | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

1. Dış arşivi bilgisayarda aç. İçindeki uygun ZIP’i çıkarmadan FAT16 veya FAT32 USB belleğin ana dizinine kopyala.
2. USB PC Viewer’ı kapat. USB belleği kartın USB Host girişine tak.
3. USB güncellemesini aç, hedefi ve sürümü kontrol et. OK ile onayla. Yeniden başlatma tamamlanana kadar gücü kesme.
4. Wi-Fi bağlantısı ve saat hazır olduğunda Wi-Fi Update’i aç. FIRE tuşuyla OS ve Doom arasında geçiş yap.

## Erişim uyarıları

İmzalı isteklerin HTTP gönderme tamponu 512 bayttan 2048 bayta çıkarıldı.
`HTTP_HEADER` uyarısı tek başına kartın engellendiğini göstermez.
Sunucu 403 döndürdüğünde OS, tanıdığı yanıtları ayrı mesajlarla gösterir.

| Kartta görünen mesaj | Kontrol |
| --- | --- |
| OS build not registered | Kanal sahibi, kurulu profilin aynı OS paketini OTA üzerinden yayımlamış olmalı. Sadece dosya kontrolü kayıt oluşturmaz. |
| OS build does not match | Aynı sürümün farklı derlemeleri olabilir. Kayıtlı derlemenin dosyasını ve SHA-256 özetini karşılaştır. |
| Card access disabled | Panelde kartın erişim durumuna bak. Erişim yetkisini kanal sahibi yönetir. |
| Invalid OS profile | Yüklü OS profilinin paket ve kartla eşleştiğini kontrol et. |
| OS installation required | Kartta OTA destekli OS kurulumunu kontrol et. |

OS ve Doom ayrı kanallardır. Bir kanalda yalnız daha yeni bir sürüm yayımlanır. Yayımlama o kanaldaki diğer uyumlu kartlara da güncellemeyi sunar.

## Yerel derleme

[ESP-IDF 5.4.4 ortamında](LOCAL_FIRMWARE_TR.md) depo kökünden çalıştır.

```sh
python tools/local_firmware_release.py --output dist/OS155
python tools/local_doom_boards.py dist/doom611
python Doom/tests/run_update_output_tests.py
python tools/local_fpm_usb.py dist/OS155 dist/doom611 dist/USB
python tests/run_ota_http_tests.py
```

OS sürümünü [CMake](../OS/CMakeLists.txt) ve [kurucu](../installer/release_version.py) birlikte belirler.
Donanım testi ile bilgisayardaki denetimler ayrı değerlendirilir. [Doğrulama bilgileri](../DOGRULAMA.txt).
