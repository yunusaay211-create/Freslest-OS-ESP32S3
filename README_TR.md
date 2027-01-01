# Freslest OS 1.6.6

[Freslest OS 1.6.6 ve Doom 6.16](docs/1_6_6_TR.md) · İki adet 4 MiB OS yuvası, Episode 1 ve yedekli Windows geçişi. **A/B v2 kurulu cihazda 1.6.6 USB veya Wi-Fi güncellemesini kullanma.** Fiziksel doğrulama bekliyor. [Önceki VGA çalışması](docs/1_6_5_TR.md) ve indirmeler kendi sürümlerine aittir.

> **1.6.1 SD ve USB onarımı** [1.5.8 kaynaklarından](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/commit/d8a7b05053f901371f3745661847da8bdd6010b3) geliştirilen 1.6 tabanını kullanır. Üç ekran profili yerel olarak derlendi. Fiziksel kart testi yapılmadı. Aşağıdaki eski indirmeler ve sağlama toplamları önceki sürümlere aittir. [Değişiklikler ve doğrulama](docs/1_6_1_TR.md)

**Mikrodenetleyicide masaüstü deneyimi.**

Freslest OS, **ESP32-S3 N16R8** (16 MB flash, 8 MB PSRAM) üzerinde çalışan pencere tabanlı bir gömülü sistemdir. Masaüstü, dosya yönetimi, DOOM ve NES oyun desteği, USB, Wi-Fi ve uygulama ekosistemi sunar.

**Kaynak sürümü** [1.6.6](OS/CMakeLists.txt) · **Firmware** C/C++ · **SDK** ESP-IDF 5.4.4

[Yayımlanmış kurucular ve USB paketleri](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases) · [1.5.8 dosya özetleri](DOGRULAMA.txt) · [English](README.md) · [Hata bildir](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/issues)

## Hızlı başlangıç

- Kurucu ZIP dosyasını çıkar. Python 3.11 ile `Baslat.pyw` dosyasını aç ve 1.6.6 sürümünü doğrula. Ekran profilini, GPIO bağlantılarını ve COM portunu seç.
- A/B v2 kurulu kartta [yedekli geçişi](docs/1_6_6_TR.md) kullan. Yeni USB paketleri yalnız A/B v3 içindir.
- [Donanım ve bağlantılar](README.md#pin-connections) · [Kurulum ve güncelleme](docs/1_6_6_TR.md) · [Yerel derleme](docs/LOCAL_FIRMWARE_TR.md)

Tam kurulumdan önce dosyalarını ve kayıtlarını yedekle. Güncelleme sırasında gücü kesme.

## 1.5.8 yenilikleri

**Files** içinde SD kart veya USB bellekten `.fsv` video açabilirsin. **OK** oynatmayı duraklatır, **FIRE** kare hızını gösterir, **BACK** dosya listesine döner. FPM2 yükleyicisi onaylı Card Craft 1.0.1 paketini çalıştırır. VGA masaüstünde ekran ve imleç güncellemeleri iyileştirildi.

[23 Aralık paketinin kaynak kodu](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/tree/2984e408b40e5ab05a31fdcff30ece0af537b14d) ayrı bir kayıtta duruyor. `main` dalı daha sonra yapılan SD kart ve USB düzeltmelerini de içeriyor. Yayımlanmış kurucuların ve USB paketlerinin sürümü farklı olabilir. [1.5.8 kurulum kılavuzu](docs/UPDATE_1_5_8_TR.md)

## Manager ve CoreBoost

Masaüstündeki **Manager** simgesinden veya Start menüsünden açılır. CoreBoost açılışta başlar. Varsayılan profil Automatic’tir. Manager iki çekirdeği, dahili RAM’i, PSRAM’i ve görevleri gösterir. Alt sıradan 3D Testing ve Button Tester açılır. [Sürüm notları, teknik rapor ve testler](docs/MANAGER_COREBOOST_TR.md)

## Masaüstü ve bağlantılar

- **FMUI.** Masaüstü, görev çubuğu, pencereler ve uygulama listesi etkin ekranın boyutlarına göre yerleşir. Kurulu oyunları Games menüsünde de görebilirsin.
- **Fres3Party.** Mağazayı kendi bilgisayarında çalıştır. Yayıncılar mağaza hesabıyla giriş yapar. **Device manager → Connect device → Link store** üzerinden kartı eşleştir. Yerel kullanımda USB ile, kendi HTTPS adresinle Wi-Fi üzerinden uygulama kurabilirsin. [Sunucu kurulumu ve taşıma](fres3party/standalone/OKU-BENI.md)
- **Bluetooth.** HID eşlemleri ve eşleşme listesi tamponları PSRAM kullanır. BLE açılışta 2.500 KiB boş PSRAM bekler, bağlantıdan önce dahili RAM’i kontrol eder ve kayıtlı cihazlara yeniden bağlanır.
- **Doom kayıtları.** Başlatma menüsünde SD, USB bellek ve native USB üzerinden PC’ye `.dsg` kopyalama seçenekleri var.
- **Wi-Fi Update.** Wi-Fi ve saat hazır olduğunda kart güncellemeleri denetler. **FIRE** ile OS ve Doom arasında geçiş yapabilirsin. Kurulum kartta onay verdiğinde başlar.
- **VGA ve USB.** Geciken VGA kareleri yeniden eşitlenir. USB klavye veya fare ayrılınca basılı girişler bırakılır. NES, Doom, ses ve Recovery yolları korunur.

## 1.6.6 kurulumu ve USB güncellemesi

**İlk kurulum veya geçiş** için [kurulum kılavuzunu](docs/1_6_6_TR.md) oku. Kurucu mevcut NVS, LittleFS ve kayıtları korur. Özel [GPIO bağlantılarını](docs/INSTALLER_GPIO_TR.md) tekrar gir. Oyun verisi, ROM ve ses paketi dağıtıma dahil değildir. Kurucu, uyumlu v2 oyun verisini karttan dönüştürür. Boş kartta Doom için kendi uyumlu `doom_flash.wad` dosyanı EXE yanına koy.

**A/B v3 kurulumunda** dış arşivi bilgisayarda çıkar. Kurulu profile uyan ZIP’i açmadan FAT16/FAT32 USB belleğin ana dizinine kopyala. **Freslest Update** menüsünde hedefi ve sürümü kontrol et. Kart yeniden açılana kadar gücü kesme.

| Ekran | Çözünürlük | OS 1.6.6 | Doom 6.16 |
| --- | --- | --- | --- |
| ILI9488 | 480 × 320 | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | 320 × 240 | `OS41.ZIP` | `DOOM41.ZIP` |
| VGA | 640 × 480 | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

OS paketini kurulu profile, Doom paketini etkin görüntü çıkışına göre seç. Örneğin ILI9488 kurulu bir kartı VGA’ya aldıysan OS için `OS88.ZIP`, Doom için `DOOMVGA.ZIP` kullan. [USB paket biçimi](UPDATE_FORMAT.md)

## Ekran ve SD bağlantıları

VGA hedefi 640×480, 59,94 Hz ve 25.175 MHz RGB332. [VGA pin ve direnç tablosu](VGA_DISPLAY_TR.md) · [1.6.6 VGA renkleri, testler ve ölçümler](docs/VGA_1_6_6_TR.md)

Fres3Party FAT16/FAT32 microSD kartı ve USB Host modunda bağlı depolamayı kullanabilir. Kart değiştirilirse cihaz takılan kartın kimliğini kontrol eder.

| SD-SPI hattı | ESP32-S3 | Not |
| --- | --- | --- |
| MOSI / DI | GPIO11 | TFT MOSI ile ortak |
| SCK / CLK | GPIO12 | TFT SCK ile ortak |
| MISO / DO | GPIO46 | Açılış modu pini |
| CS | GPIO0 | Açık drenaj çıkışı. Normal açılış için reset sırasında yüksek |

SD modülü reset sırasında GPIO46’yı yüksek tutarsa ESP32-S3 ROM yükleme moduna giremeyebilir. [ESP32-S3 açılış modu](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html) · [SD pull-up gereksinimleri](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32s3/api-reference/peripherals/sd_pullup_requirements.html)

## Derleme

ESP-IDF **5.4.4** ortamında üç ekran profilinin OS dosyalarını yerel olarak hazırlamak için `python tools/local_firmware_release.py` çalıştır. [Derleme, adresler ve Release denetimleri](docs/LOCAL_FIRMWARE_TR.md) tam kurulumdan farklıdır. Tam kurucu için `python tools/build_lcd_profiles.py` ile OS ve Doom imajlarını yerelde hazırla. Windows x64 ortamında `python build_windows.py` ile kurucuyu ve Viewer uygulamasını paketle.

## Uygulama geliştir ve katkıda bulun

- [Freslest Package Manager (FPM)](https://github.com/yunusaay211-create/freslest-package-manager-fpm) — ayrı paketleme projesi; desteklenen biçimler ve sınırlamalar için kendi belgelerine bak.
- [Fres3Party](fres3party) — uygulama dağıtım altyapısı.
- [GitHub Issues](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/issues) — sürüm, kart, ekran profili, hata adımları ve ilgili günlüklerle hata veya öneri bildir.

Proje lisansı ve üçüncü taraf bileşenlerinin koşulları inceleme aşamasındadır. [Üçüncü taraf kaynaklar](THIRD_PARTY.md).
