# Freslest OS 1.6 · ESP32-S3 için yerel derleme

> [1.6 kaynak değişiklikleri ve doğrulama](1_6_TR.md) · Bu dal için derleme yapılmadı. 1.5.8 indirmeleri eski sürüme aittir.

Freslest OS, ESP32-S3 N16R8 kartını 16 MiB DIO flash ve octal PSRAM ile hedefler. Her üç profili yerel olarak derle. ESP-IDF 5.4.4 ortamını yerel bilgisayarda etkinleştir ve depo kökünde aşağıdaki komutları çalıştır.

    python tools/local_firmware_release.py

Sürüm kontrolleri için aşağıdaki testleri de yerel ortamda çalıştır. USB uyumluluk testleri eski okuyucunun kaynak kodlarını karşılaştırır. Sığ depo kopyasında önce ilgili commit'i getir.

    git fetch --no-tags origin 8d599ced5d172e76c5dc6c972498eea3182422d1
    python -m unittest discover -s tests -p test_local_firmware_release.py
    python Doom/tests/run_update_tests.py
    python Doom/tests/run_update_target_tests.py
    python Doom/tests/run_update_target_tests.py --lcd-model 9488
    python Doom/tests/run_update_output_tests.py
    python Doom/tests/run_idf_rollback_tests.py

Yerel derleyici tek bir derleme dizinini kullanır. Her ekran profilinin imajlarını bir sonraki profile geçmeden önce doğrular. Mevcut çıktı dizininin üzerine yazmaz. Başka bir deneme için yeni bir yol seçmek istersen `--output dist/yeni-deneme` kullan.

## Denetimler

- ESP-IDF proje sürümü, uygulamanın başlığındaki sürüm ve kurucunun `OS_VERSION` değeri aynı olmalı.
- Uygulama ve bootloader ESP32-S3 için olmalı. Dosya boyutu, ekran imzası, flash ayarları, ESP checksum ve SHA-256 denetimleri geçmeli.
- `partitions.bin`, ESP-IDF'nin `OS/partitions.csv` dosyasından ürettiği tabloyla birebir aynı olmalı. Üç profilde bootloader ve tablo eşleşmeli.
- Herhangi bir hata varsa işlem başarısız olur. Eksik dizini veya önceki derlemenin dosyalarını yayımlama. `build/local-os/` altındaki ilgili günlükten hatayı incele.

## Dosyalar

Başarılı işlem `dist/<sürüm>/` içinde tek bir ZIP, beş ham dosya ve `SHA256SUMS.txt` üretir. ZIP içindeki `vga`, `ili9341` ve `ili9488` klasörlerinin her birinde `firmware.bin`, `bootloader.bin`, `partitions.bin` ve SHA-256 listesi vardır.

| Release dosyası | Hedef | Adres |
|---|---|---|
| `firmware.bin` | VGA, 640×480 | `0x100000` |
| `firmware-ili9341.bin` | ILI9341, 320×240 | `0x100000` |
| `firmware-ili9488.bin` | ILI9488, 480×320 | `0x100000` |
| `bootloader.bin` | Üç profil | `0x000000` |
| `partitions.bin` | Üç profil | `0x008000` |

Adresler Freslest A/B v2 düzeninde OS A için geçerlidir. `0x010000` OTA seçim verilerine ayrılmıştır. Bu üç imaj bir ilk kurulum için gerekli tüm içeriği sağlamaz. Yeni kartta tam kurucuyu, mevcut kartta uygun A/B güncellemesini kullan. Ham ZIP’i USB güncelleme menüsüne yükleme.

## Kaynak kodu ve teslim

Geliştirme sırasında yalnızca başarılı yerel derlemenin ardından kaynak değişikliklerini GitHub'a gönder. Çıktı dizininde `sha256sum -c SHA256SUMS.txt` ile dosyaları doğrula. Doğrulanmış paketi, SHA-256 listesini ve kaynak commit'inin kimliğini kullanıcıya teslim et. Fiziksel kart testi yapılmadıysa bunu belirt.

## Depo sahibinin yayın adımları

Sürüm etiketini oluşturma, GitHub Release taslağını hazırlama, dosyaları yükleme ve yayımlama işlemleri depo sahibine aittir. Geliştirme süreci kaynak gönderimi ve yerel dosyaların teslimiyle tamamlanır.

Depo sahibi sürüm etiketini doğrulanmış kaynak commit'ine bağlar. Taslağa aynı yerel derlemenin yedi dosyasını yükler ve indirilen dosyaların SHA-256 özetlerini yerel çıktıyla karşılaştırır. Eksik veya bozuk bir paketi yayımlamaz. Önizlemeleri GitHub'da ön sürüm olarak işaretler.
