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
