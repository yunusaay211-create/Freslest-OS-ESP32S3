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

## Yerel firmware hazırlığı ve yayın yetkisi

- Firmware'i yalnızca yerel ESP-IDF ortamında derle. GitHub Actions ile otomatik veya elle firmware derlemesi başlatma.
- Her ekran profili için aynı başarılı derlemenin `firmware.bin`, `bootloader.bin` ve `partitions.bin` dosyalarını birlikte hazırla.
- Sürümü, ESP32-S3 hedefini, ekran profilini, flash düzenini, bölüm sınırlarını ve SHA-256 özetlerini doğrula. Başarısız derlemeyi veya eksik paketi hazır olarak sunma.
- Başarılı yerel doğrulamadan sonra GitHub'a yalnızca kaynak değişikliklerini gönder. Derlenmiş dosyaları ve SHA-256 listesini yerelde hazırla ve kullanıcıya teslim et.
- GitHub Release işlemlerini kullanıcı yapar. Sürüm etiketi veya Release taslağı oluşturma, dosya yükleme, sürüm yayımlama ya da mevcut etiket ve sürümleri değiştirme veya silme. Bu işlemler için GitHub Actions da kullanma.

## GPIO yapılandırması

- GPIO düzenleme yalnızca Freslest OS Installer içindeki tam kurulumda yapılır. OS ve Doom dahili flash kaydını doğrular ve salt okunur kullanır.
- Ayarlar, Manager, Terminal, masaüstü, uygulamalar, USB ve Wi-Fi güncellemesi ile Recovery Mode üzerinden pin ataması değiştirilemez. Fabrika sıfırlaması kaydı silerek varsayılan bağlantılara döner.
- Yeni donanımı eklerken kurucunun ve firmware'in pin doğrulama kurallarını, çakışma ve kurtarma testlerini birlikte güncelle.
