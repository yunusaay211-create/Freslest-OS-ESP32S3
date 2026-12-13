# Freslest OS 1.5 — FMUI ve Fres3Party

ESP32-S3 N16R8 için FMUI masaüstü VGA (640×480), ILI9488 (480×320) ve ILI9341 (320×240) ekranlarında açılır. **Games** üzerinden Doom ve NES’e, **Files** üzerinden dosyalarına, **Manager** üzerinden CoreBoost ve sistem bilgilerine ulaşabilirsin. Türkçeyi **Settings → Language** üzerinden veya `lang tr` komutuyla seçebilirsin. [1.5.2 önizlemesi, VGA ayarı, depolama ve sıfırlama](docs/SYSTEM_1_5_2_TR.md) [English README](README.md)

İlk kurulum için Windows x64 paketini çıkar ve **Freslest Installer.exe** dosyasını aç. Tam kurulum dahili dosya sistemini yeniden yazar. Kurulu A/B v2 sisteminde, USB paketinden kurulu profiline uygun OS ZIP’ini seç. ILI9488, ILI9341 ve VGA için ayrı Doom ZIP’leri de pakette. Üç ekranda da **Games → Doom → Start Doom** ile oyunu açabilirsin. [Kurulum ve ekran profilleri](docs/FMUI_FRES3PARTY_1_5_TR.md)

## Manager ve CoreBoost

Masaüstündeki **Manager** simgesinden veya Start menüsünden açılır. CoreBoost 1.0 açılışta başlar. Varsayılan profil Automatic’tir. Manager iki çekirdeği, dahili RAM’i, PSRAM’i ve görevleri gösterir. Alt sıradan 3D Testing ve Button Tester açılır. [Sürüm notları, teknik rapor ve testler](docs/MANAGER_COREBOOST_TR.md)

## 1.5 yenilikleri

- **FMUI.** Masaüstü, görev çubuğu, pencereler ve uygulama listesi etkin ekranın boyutlarına göre yerleşir. Kurulu oyunları Games menüsünde de görebilirsin.
- **Fres3Party.** Mağazayı kendi bilgisayarında çalıştır. Yayıncılar mağaza hesabıyla giriş yapar. **Device manager → Connect device → Link store** üzerinden kartı eşleştir. Yerel kullanımda USB ile, kendi HTTPS adresinle Wi-Fi üzerinden uygulama kurabilirsin. [Sunucu kurulumu ve taşıma](fres3party/standalone/OKU-BENI.md)
- **Bluetooth.** HID eşlemleri ve eşleşme listesi tamponları PSRAM kullanır. BLE açılışta 2.500 KiB boş PSRAM bekler, bağlantıdan önce dahili RAM’i kontrol eder ve kayıtlı cihazlara yeniden bağlanır.
- **Doom kayıtları.** Başlatma menüsünde SD, USB bellek ve native USB üzerinden PC’ye `.dsg` kopyalama seçenekleri var.
- **Wi-Fi Update.** 1.5.3 ve sonraki sürümlerde masaüstü Wi-Fi bağlantısı ve saat eşitlemesi hazır olduğunda OS güncellemelerini otomatik denetler. Güncelleme sen onayladığında başlar. Mağaza hesabı veya eşleştirme kodu gerekmez.
- **VGA ve USB.** Geciken VGA kareleri yeniden eşitlenir. USB klavye veya fare ayrılınca basılı girişler bırakılır. NES, Doom, ses ve Recovery yolları korunur.

## 1.5.4 kurulumu ve USB güncellemesi

[Kurulum ve ekran profili kılavuzu](docs/FMUI_FRES3PARTY_1_5_TR.md) doğru OS ve Doom dosyasını gösterir. 1.5.3 yüklü bir cihazı bağımsız mağazaya bağlamak için yalnızca kurulu profiline ait OS ZIP’ini kullan. Doom’u yeniden yüklemen gerekmez. [USB güncelleme biçimi](UPDATE_FORMAT.md)

## Önceki 1.5 sürümü

- [Freslest 1.5 test paketi](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/actions/runs/42897905512/artifacts/13802621454)
- [Windows x64 Installer ve USB Viewer](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/actions/runs/42897905512/artifacts/13802406945)
- [Derleme ve test sonuçları](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/actions/runs/42897905512)

## Ekran ve SD bağlantıları

VGA hedefi 640×480, 59,94 Hz ve 25.175 MHz RGB332. [VGA pin ve direnç tablosu](VGA_DISPLAY_TR.md)

Fres3Party FAT16/FAT32 microSD kartı ve USB Host modunda bağlı depolamayı kullanabilir. Kart değiştirilirse cihaz takılan kartın kimliğini kontrol eder.

| SD-SPI hattı | ESP32-S3 | Not |
| --- | --- | --- |
| MOSI / DI | GPIO11 | TFT MOSI ile ortak |
| SCK / CLK | GPIO12 | TFT SCK ile ortak |
| MISO / DO | GPIO46 | Açılış modu pini |
| CS | GPIO0 | Açık drenç çıkışı. Normal açılış için reset sırasında yüksek |

SD modülü reset sırasında GPIO46’yı yüksek tutarsa ESP32-S3 ROM yükleme moduna giremeyebilir. [ESP32-S3 açılış modu](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html) · [SD pull-up gereksinimleri](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32s3/api-reference/peripherals/sd_pullup_requirements.html)

## Derleme

ESP-IDF **5.4.4** ortamında üç ekran profilinin OS dosyalarını yerel olarak hazırlamak için `python tools/local_firmware_release.py` çalıştır. [Derleme, adresler ve Release denetimleri](docs/LOCAL_FIRMWARE_TR.md) tam kurulumdan farklıdır. Tam kurucu için `python tools/build_lcd_profiles.py` ile OS ve Doom imajlarını yerelde hazırla. Windows x64 ortamında `python build_windows.py` ile kurucuyu ve Viewer uygulamasını paketle. GitHub Actions firmware derlemez.
