# Freslest device UI

Use English for device menus, app names, dialogs, status messages, and bundled FreStore starter cards in every display profile, including LCD and VGA.

# Freslest OS geliştirme kuralları

1. Freslest OS derlemelerini kendi çalışma ortamında yerel olarak yap. Derleme için GitHub Actions kullanma.
2. ESP32-S3 hedefi için ESP-IDF ve uyumlu ESP32-S3 derleme araçlarını kullan.
3. Her küçük değişiklikten sonra derleme başlatma.
4. İlgili kod değişikliklerini ve hata düzeltmelerini toplu olarak uygula.
5. Gereksiz araç çağrılarından ve tekrarlanan log okumalarından kaçın. Derleme çıktısında yalnızca ilgili hataları ve tanı için gereken satırları incele.
6. Kod değişikliklerini GitHub'a ancak yerel derleme başarıyla tamamlandıktan sonra gönder.
7. Work kullanım kotasını mümkün olduğunca verimli kullan.
8. Bu kuralları gelecekteki tüm Freslest OS geliştirme çalışmalarında uygula.

## Firmware yayımlama

- Firmware'i yalnızca yerel ESP-IDF ortamında derle. GitHub Actions ile otomatik veya elle firmware derlemesi başlatma.
- Her ekran profili için aynı başarılı derlemenin `firmware.bin`, `bootloader.bin` ve `partitions.bin` dosyalarını birlikte hazırla.
- Sürümü, ESP32-S3 hedefini, ekran profilini, flash düzenini, bölüm sınırlarını ve dosya bütünlüğünü doğrula. Başarısız derlemeyi, eksik paketi veya doğrulamadan geçmeyen dosyaları yayımlama.
- Doğrulama geçince kaynak değişikliklerini GitHub'a gönder. Hazır dosyaları ilgili GitHub Release'e yükle ve SHA-256 özetlerini karşılaştır. Yükleme sırasında firmware'i yeniden derleme.
