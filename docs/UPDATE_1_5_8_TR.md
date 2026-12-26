# Freslest OS 1.5.8 · USB güncellemesi ve video oynatma

23 Aralık 2026 tarihli `Freslest_1.5.8_USB.zip` paketi, Freslest A/B v2 kurulu ESP32-S3 N16R8 kartlar için üç OS güncellemesi içerir. Mevcut Doom 6.11 kurulumu aynı kalır. Boş kart için [Windows kurucusu](../README_TR.md#158-kurulumu-ve-usb-güncellemesi) gerekir.

Hazır yazılımın [kaynak kodunu](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/tree/2984e408b40e5ab05a31fdcff30ece0af537b14d) inceleyebilir, indirdiğin dosyaların SHA-256 değerlerini [paket özetleriyle](../DOGRULAMA.txt) karşılaştırabilirsin. Ana dal, bu paketten sonra yapılan SD kart ve USB düzeltmelerini de içerir.

## Kurulu profili seç

Ekran profilini **Wi-Fi Update** menüsünden kontrol et. VGA çıkışına geçtiysen ve kurulu profil hâlâ ILI9488 ise `OS88.ZIP` kullan.

| Kurulu profil | USB dosyası | Görüntü |
| --- | --- | --- |
| ILI9488 | `OS88.ZIP` | 480 × 320 SPI |
| ILI9341 | `OS41.ZIP` | 320 × 240 SPI |
| VGA | `OSVGA.ZIP` | 640 × 480 VGA |

1. Dosyalarını ve kayıtlarını yedekle. Bilgisayarda dış arşivi çıkar.
2. Profiline ait tek ZIP dosyasını açmadan FAT32 USB belleğin köküne kopyala.
3. USB PC Viewer’ı kapat. Belleği kartın USB Host / OTG girişine tak.
4. **Freslest Update → USB Update → OS** menüsünde dosya adını ve **1.5.8** sürümünü doğrula. **OK** ile başlat. Kart yeniden açılana kadar belleği çıkarma ve gücü kesme.

## Video ve Card Craft

- [Video dönüştürücüsü](../tools/video_donustur.py) Python 3, FFmpeg ve ffprobe kullanır. Windows’ta Tcl/Tk kuruluysa [VIDEO_DONUSTUR.bat](../VIDEO_DONUSTUR.bat) ile dosya seçebilirsin.
- Dönüştürdüğün `.fsv` dosyasını SD veya USB’ye kopyala. **Files** içinden aç. **OK** oynatmayı duraklatır veya sürdürür. **FIRE** kare hızını gösterir. Yukarı ve aşağı ses düzeyini değiştirir. **BACK** listeye döner.
- FPM2 yükleyicisi yalnızca onaylı Card Craft 1.0.1 paketini kabul eder. `Freslest_OS_1.5.8_Video_FPM2.zip` arşivindeki `FPM/cardcraft.fpm` dosyasını SD veya USB üzerinde aynı klasöre kopyala. **Files** içinden dosyayı açıp **Run** seç.

## Wi-Fi Update

OS ile Doom farklı kanalları kullanır. Kart eşleşmesi ve erişim sorunları için [Wi-Fi Update uyarılarına](UPDATE_1_5_5_TR.md#erişim-uyarıları) bak.

## Yerel derleme

[ESP-IDF 5.4.4 ortamında](LOCAL_FIRMWARE_TR.md) depo kökünden çalıştır.

```sh
python tools/local_firmware_release.py --output dist/OS158
python tools/local_doom_boards.py dist/doom611
python Doom/tests/run_update_output_tests.py
python tools/local_fpm_usb.py dist/OS158 dist/doom611 dist/USB
python tests/run_ota_http_tests.py
```

OS sürümünü [CMake](../OS/CMakeLists.txt) ve [kurucu](../installer/release_version.py) birlikte belirler.
Donanım testi ile bilgisayardaki denetimler ayrı değerlendirilir. [Doğrulama bilgileri](../DOGRULAMA.txt).
