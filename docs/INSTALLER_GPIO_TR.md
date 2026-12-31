# Freslest OS 1.6.6 · Installer ve GPIO

> [1.6.1 depolama onarımı ve doğrulama](1_6_1_TR.md) · 1.5.8 indirmeleri eski sürüme aittir.

## Kurulum ve bağlantı

Özel bağlantılar için Windows x64 Installer ile tam kurulum yap. V2 kartta [yedekli v3 geçişi](1_6_6_TR.md) gerekir. Yalnız tamamen boş karta başlangıç LittleFS imajı yazılır. Önce dosyalarını ve oyun kayıtlarını yedekle. USB ve Wi-Fi ile OS güncellemesi mevcut atamaları korur, GPIO bölümü oluşturmaz. 1.5.2'deki özel VGA kablo seçimi artık NVS üzerinden okunmaz. Bu bağlantıyı kullanıyorsan doğrudan tam kurulum yap.

1. **Ekranlar** bölümünde ILI9488, ILI9341 veya VGA'yı seç. VGA profilinin ikinci ekranı ILI9341'dir.
2. Varsayılan bağlantılar için **Devam** seç. Farklı kablolama için **Özel** seç. Üç renk hattı R39, G40, B42 ise VGA grubunda **RGB111 · 39 / 40 / 42** seç. Sekiz renk hattı için varsayılan RGB332 düzenini kullan.
3. SPI, SD, LCD, VGA, DFPlayer, PWM, DHT, pil ölçümü ve tuşları kontrol et. Ana ekran ve tuşlar zorunludur. SPI saat ve veri çıkışı LCD ve SD tarafından paylaşılır. VGA ile aynı anda etkin olmayan LCD hatları dışında pinler çakışamaz. USB ve programlama bağlantıları sabittir.
4. **Kaydet ve devam et** ile özeti aç. Yıldızlı bağlantılar değişen pinlerdir. Uyarıları ve kabloları kontrol et. Bu aşamada henüz karta yazılmaz.
5. COM portunu seç, kurulumu onayla. İşlem tamamlanana kadar gücü kesme. Sonradan pin değiştirmek için yeniden kurulum gerekir.

## Kayıt ve kurtarma

Kurucu altı temel imajı ve varsa kişisel WAD dosyasını doğrular. Tam kurulumda 0x12000 adresindeki 4096 baytlık fl_board bölümüne 48 baytlık FLGP v1 kaydını yazar. Normal kurulum da önceki özel kaydın yerine varsayılan kaydı yazar. Format, özellik bitleri, ekran modu, 30 hat, ilk ekran, kurulum kimliği ve CRC32 iki uygulamada aynı şekilde yorumlanır. Kurulum kimliği eski ekran seçiminin yeni kurulumun üzerine geçmesini önler.

OS ve Doom açılırken kaydı bir kez okur. Kayıt yoksa, konumu veya boyutu hatalıysa, pinler geçersizse ya da CRC uyuşmuyorsa varsayılanlar kullanılır. Görüntü çıkışını seçmek pinleri değiştirmez. Fabrika sıfırlaması özel kaydı, kullanıcı dosyalarını, oyun kayıtlarını ve kullanıcı ayarlarını siler. İşlemi başlatmadan önce varsayılan kablolamaya dönebileceğinden emin ol.

Görüntü ve tuşlar çalışmıyorsa USB programlama bağlantısıyla BOOT basılıyken RESET'e basıp bırak, sonra BOOT'u bırak. Varsayılan bağlantılara dönüp Installer ile normal kurulum yap. Bu yöntem yapılandırılmış ekran veya haricî tuş gerektirmez.

## Wi-Fi Update

Masaüstünde Wi-Fi ve saat hazır olduğunda kart otomatik bağlanır. Karttaki **Güncelle** düğmesi yüklemeyi başlatır. Boş bir kart ilk kez USB ile kurulmalıdır. Daha önce eşleştirilmemiş 1.5.2 kartlarına otomatik bağlantı için OS 1.5.8 yükle. Kart kimliğinin imzası ve tanınan derlemeye ait bilgi kontrol edilir. Bu kontrol donanım tabanlı kimlik kanıtı sağlamaz. Firmware paketini elinde tutan biri derleme bilgisini okuyabilir. Yayın yetkisi özel panel hesabında kalır.
