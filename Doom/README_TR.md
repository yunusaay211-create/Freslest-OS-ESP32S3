# Freslest OS 1.6.6 ve Doom 6.16

Doom, 0x20000 adresindeki 896 KiB OTA_2 bölümünde çalışır. Kendi uyumlu Episode 1 verini A/B v3 düzeninde 0x900000 adresindeki 4 MiB alandan okur. Oyun verisi kurucuya ve USB paketine eklenmez. Kayıt alanı 0xE00000 adresinde 2 MiB olarak kalır.

[İlk kurulum, v2 geçişi ve geri yükleme](../docs/1_6_6_TR.md) · [Derleme ve test](../docs/LOCAL_FIRMWARE_TR.md) · [Motor lisansı](components/prboom/COPYING)

Mevcut v3 kartta Doom için etkin ekran çıkışına uyan paketi seç. OS güncellemesi Doom'u veya WAD'ı değiştirmez. Doom projesinden doğrudan `idf.py flash` çalıştırma. Kurucu iki uygulamayı aynı tabloyla doğru adreslere yerleştirir.
