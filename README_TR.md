# Freslest OS

**Mikrodenetleyicide masaüstü deneyimi.**

Freslest OS, **ESP32-S3 N16R8** (16 MB flash, 8 MB PSRAM) üzerinde çalışan pencere tabanlı bir gömülü sistemdir. Masaüstü, dosya yönetimi, DOOM ve NES oyun desteği, USB, Wi-Fi ve uygulama ekosistemi sunar.

**Güncel sürüm:** [1.5.5](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases/tag/1.5.5) · **Firmware:** C/C++ · **SDK:** ESP-IDF 5.4.4

[Windows Kurucusu](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases/download/1.5.5/Freslest.Installer.exe) · [USB Güncellemeleri](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases/download/1.5.5/Freslest_OS_1.5.5_USB_Updates.zip) · [English](README.md) · [Hata bildir](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/issues)

## Hızlı başlangıç

- Yeni kart: Windows kurucusunu indir, ekran profilini ve COM portunu seç.
- Mevcut A/B v2 kurulum: USB güncelleme paketini indir ve uygun iç ZIP dosyasını seç.
- [Donanım ve bağlantılar](README.md#pin-connections) · [Kurulum ve güncelleme](#155-kurulumu-ve-usb-güncellemesi) · [Yerel derleme](docs/LOCAL_FIRMWARE_TR.md)

Tam kurulumdan önce dosyalarını ve kayıtlarını yedekle. Güncelleme sırasında gücü kesme.

## 1.5.5 yenilikleri

**1.5.5 ile OS ve Doom’un Wi-Fi güncelleme istekleri için HTTP gönderme tamponu 2048 bayta çıktı.** Sunucu nedeni bildirdiğinde tanınmayan OS derlemesi ve engellenen kart için ayrı uyarılar görürsün. Bu düzeltme için yalnızca OS’yi güncellemen yeterli.

[OS kaynak kodu](OS/CMakeLists.txt) ve [Windows kurucusu](installer/release_version.py) aynı **1.5.5** sürümünü kullanır. Üç ekran profili için [yerel doğrulama bilgilerine](DOGRULAMA.txt) bakabilirsin. Firmware bütünlük denetimleri ve 12 OTA isteği testi geçti. Fiziksel kart, canlı OTA ve Windows kurucusunun açılış testleri bekliyor.

## Manager ve CoreBoost

Masaüstündeki **Manager** simgesinden veya Start menüsünden açılır. CoreBoost açılışta başlar. Varsayılan profil Automatic’tir. Manager iki çekirdeği, dahili RAM’i, PSRAM’i ve görevleri gösterir. Alt sıradan 3D Testing ve Button Tester açılır. [Sürüm notları, teknik rapor ve testler](docs/MANAGER_COREBOOST_TR.md)

## Masaüstü ve bağlantılar

- **FMUI.** Masaüstü, görev çubuğu, pencereler ve uygulama listesi etkin ekranın boyutlarına göre yerleşir. Kurulu oyunları Games menüsünde de görebilirsin.
- **Fres3Party.** Mağazayı kendi bilgisayarında çalıştır. Yayıncılar mağaza hesabıyla giriş yapar. **Device manager → Connect device → Link store** üzerinden kartı eşleştir. Yerel kullanımda USB ile, kendi HTTPS adresinle Wi-Fi üzerinden uygulama kurabilirsin. [Sunucu kurulumu ve taşıma](fres3party/standalone/OKU-BENI.md)
- **Bluetooth.** HID eşlemleri ve eşleşme listesi tamponları PSRAM kullanır. BLE açılışta 2.500 KiB boş PSRAM bekler, bağlantıdan önce dahili RAM’i kontrol eder ve kayıtlı cihazlara yeniden bağlanır.
- **Doom kayıtları.** Başlatma menüsünde SD, USB bellek ve native USB üzerinden PC’ye `.dsg` kopyalama seçenekleri var.
- **Wi-Fi Update.** Wi-Fi ve saat hazır olduğunda kart güncellemeleri denetler. **FIRE** ile OS ve Doom arasında geçiş yapabilirsin. Kurulum kartta onay verdiğinde başlar.
- **VGA ve USB.** Geciken VGA kareleri yeniden eşitlenir. USB klavye veya fare ayrılınca basılı girişler bırakılır. NES, Doom, ses ve Recovery yolları korunur.

## 1.5.5 kurulumu ve USB güncellemesi

**İlk kurulum** için [Freslest.Installer.exe](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases/download/1.5.5/Freslest.Installer.exe) dosyasını indir ve aç. Tam kurulum dahili dosya sistemini yeniden yazar. Önce dosyalarını ve oyun kayıtlarını yedekle. Ekranı, [GPIO bağlantılarını](docs/INSTALLER_GPIO_TR.md) ve COM portunu kontrol et.

**Mevcut A/B v2 kurulumunda** [USB güncelleme paketini](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases/download/1.5.5/Freslest_OS_1.5.5_USB_Updates.zip) indir ve dış arşivi bilgisayarda çıkar. Aşağıdaki uygun iç ZIP’i açmadan FAT16/FAT32 USB belleğin ana dizinine kopyala. **USB Update** menüsünde dosyayı seçip onayla. Kart yeniden açılana kadar gücü kesme.

| Ekran | Çözünürlük | OS 1.5.5 | Doom 6.11 |
| --- | --- | --- | --- |
| ILI9488 | 480 × 320 | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | 320 × 240 | `OS41.ZIP` | `DOOM41.ZIP` |
| VGA | 640 × 480 | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

OS paketini kurulu profile, Doom paketini etkin görüntü çıkışına göre seç. Örneğin ILI9488 kurulu bir kartı VGA’ya aldıysan OS için `OS88.ZIP`, Doom için `DOOMVGA.ZIP` kullan. [USB paket biçimi](UPDATE_FORMAT.md)

## Ekran ve SD bağlantıları

VGA hedefi 640×480, 59,94 Hz ve 25.175 MHz RGB332. [VGA pin ve direnç tablosu](VGA_DISPLAY_TR.md)

Fres3Party FAT16/FAT32 microSD kartı ve USB Host modunda bağlı depolamayı kullanabilir. Kart değiştirilirse cihaz takılan kartın kimliğini kontrol eder.

| SD-SPI hattı | ESP32-S3 | Not |
| --- | --- | --- |
| MOSI / DI | GPIO11 | TFT MOSI ile ortak |
| SCK / CLK | GPIO12 | TFT SCK ile ortak |
| MISO / DO | GPIO46 | Açılış modu pini |
| CS | GPIO0 | Açık drenaj çıkışı. Normal açılış için reset sırasında yüksek |

SD modülü reset sırasında GPIO46’yı yüksek tutarsa ESP32-S3 ROM yükleme moduna giremeyebilir. [ESP32-S3 açılış modu](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html) · [SD pull-up gereksinimleri](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32s3/api-reference/peripherals/sd_pullup_requirements.html)

## Derleme

ESP-IDF **5.4.4** ortamında üç ekran profilinin OS dosyalarını yerel olarak hazırlamak için `python tools/local_firmware_release.py` çalıştır. [Derleme, adresler ve Release denetimleri](docs/LOCAL_FIRMWARE_TR.md) tam kurulumdan farklıdır. Tam kurucu için `python tools/build_lcd_profiles.py` ile OS ve Doom imajlarını yerelde hazırla. Windows x64 ortamında `python build_windows.py` ile kurucuyu ve Viewer uygulamasını paketle. GitHub Actions firmware derlemez.

## Uygulama geliştir ve katkıda bulun

- [Freslest Package Manager (FPM)](https://github.com/yunusaay211-create/freslest-package-manager-fpm) — ayrı paketleme projesi; desteklenen biçimler ve sınırlamalar için kendi belgelerine bak.
- [Fres3Party](fres3party) — uygulama dağıtım altyapısı.
- [GitHub Issues](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/issues) — sürüm, kart, ekran profili, hata adımları ve ilgili günlüklerle hata veya öneri bildir.

Proje lisansı ve üçüncü taraf bileşenlerinin koşulları inceleme aşamasındadır. [Üçüncü taraf kaynaklar](THIRD_PARTY.md).
