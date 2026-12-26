> **Arşiv** · Güncel kurulum ve dosya seçimi için [Freslest OS 1.5.8 kılavuzuna](docs/UPDATE_1_5_8_TR.md) bak.

# Freslest OS — LCD & VGA Update

## VGA titreme regresyonu

Son 16 bit sözcük aktarımı geri alındı. OS ve Doom yeniden doğrudan 8 bit RGB332 kullanır. PSRAM tarama yükü ve kare belleği yarıya iner; genişletme geçişi kaldırılır. DMA bounce tamponu 10 satırdan 20 satıra çıkarıldı. Her iki projede RGB/GDMA kesmesinin flash kritik işlemlerinde çalışmasını koruyan IRAM-safe ayarı etkinleştirildi. Pinler, 640×480 / 25.175 MHz ve mevcut kare sahipliği korunur. Yeni test ekranı eklenmedi. Ayrıntı: `docs/2026-10-28-vga-flicker-regression.md`.

## VGA eski zamanlamaya dönüş — 25.175 MHz

- Installer ekran listesine **VGA RGB332 — 25.175 MHz (640×480 / 59.94 Hz)** eklendi. Üç profil kendi doğrulanmış OS+Doom dosyalarını yükler.
- VGA profilinin ilk etkinleşmesi VGA çıkışını seçer; daha sonraki LCD/VGA tercihleri korunur. BACK+RESET, ILI9341 LCD kurtarmasını seçer.
- Tüm yeni VGA çıkışları 25.175 MHz hedef PCLK kullanır. 800×525 toplam zamanlamayla hedef 59.94 Hz’dir; pinler ve porch değerleri korunur. Fiziksel ölçüm yapılmamıştır.

## 1.1 sürüm bilgisi

Installer başlığı, Türkçe/İngilizce kurulum mesajları, Viewer başlığı, derleme raporu ve iki LCD profili için derlenen OS sürüm alanı 1.1 olarak güncellendi. C5 Doom menü/gamma düzeltmeleri ve C4 doğrudan VGA renk testi korunur. Kullanıcının C5 sonrasında bildirdiği aşırı kırmızılık henüz giderildi olarak doğrulanmamıştır; C4 doğrudan renk testi fotoğrafı alınmıştır.

Bu güncelleme ILI9341 uygulama ekranlarını düzenler, VGA kaymasına karşı önlemler ekler, Doom VGA renk dönüşümünü iyileştirir ve Freslest ses modülünün yeniden bağlantıdan sonra toparlanmasını sağlar. Kompozit AV kaldırılmıştır.

## C5 — Doom menü renkleri ve gamma

- Doom menüsü açıkken normal palet kullanılır. Hasar sonrası duraklamada kırmızı palet menüde kalmaz; menü kapanınca oyunun hasar, bonus ve güçlendirme renkleri geri gelir.
- Doom'un mevcut 0–4 gamma seviyeleri artık hem LCD hem VGA paletine uygulanır. WAD dosyasındaki renkler değiştirilmez.
- C4 doğrudan VGA renk testi korunur: VGA modunda **Settings → Display → FIRE** veya **RIGHT basılı RESET**. Test 10 saniye sürer, BACK erken çıkarır.
- C5 değişikliklerini yüklemek için yeni installer ile **OS ve Doom** kurulmalıdır. OS-only Update ZIP, Doom bölümünü güncellemez. TV'deki bütün renk bozukluklarının giderildiği fiziksel cihazda henüz doğrulanmamıştır.

Ayrıntılar: [C5 Doom incelemesi ve düzeltmeleri](docs/2026-10-28-doom-menu-gamma-c5.md).

## Ekranlar ve kurulum

- Kurulumdaki **1. Ekranlar** adımından **ILI9488 (480×320)**, **ILI9341 (320×240)** veya **VGA (640×480 / 25.175 MHz)** seçilebilir. Kurucu seçilen ekranın OS ve Doom firmware’lerini birlikte kullanır.
- ILI9341 ana menüsü, uygulama/oyun/ayar listeleri ve görev değiştirici 320×240’a uygun düzenlendi. Menü yazıları artık büyük arayüzden küçültülmüyor; başlıklar, alt bilgiler ve fare seçim alanları yeni yerleşime uyarlandı.
- Calculator, Note, Clock, Paint, Camera, Files, Browser, ekran klavyesi ve Settings, ILI9341’de doğrudan 320×240 tuvale çizilir. Yazılar küçültülmez; giriş/fare alanları ve metin kaydırma yeni yerleşime uyarlandı. Oyunların mevcut uyumluluk düzenleri korunur.
- Doom’un ILI9341 yön ayarı OS ile eşleştirildi; ters/aynalanmış yazılara neden olan yön biti düzeltildi.

## AV’den VGA’ya geçiş

- Kompozit AV motoru, AV test modu ve TV renk/hizalama sayfaları kaldırıldı.
- **Settings → Display** içinde ILI9488, ILI9341, VGA RGB332, USB Viewer ve VGA size satırları bulunur. Yüklü LCD profili `[loaded]` ile gösterilir; diğer LCD modeli için installer’dan eşleşen OS+Doom profili yüklenmelidir. LCD/VGA değişikliği onay ve yeniden başlatma ile uygulanır. BACK basılıyken RESET, LCD’ye dönüş sağlar.
- VGA ayrı bir masaüstü çizmez. **OS için çizilen aynı RGB565 görüntü RGB332’ye dönüştürülür**; Doom aynı oyun karesini özgün indeksli paletinden RGB332’ye çevirir. Menüler, uygulamalar, oyunlar ve fare imleci aynı içerikle seçilen çıkışta gösterilir.
- VGA hedefi **640×480, yaklaşık 59.94 Hz, RGB332/256 renk**. RGB565 kaynak kullanılması, fiziksel VGA çıkışının RGB565 olduğu anlamına gelmez.
- Önceki AV seçimi otomatik VGA’ya dönüştürülmez; güncelleme sonrasında LCD ile açılır.

## VGA kayması, Doom renkleri ve ses

- VGA aktarımı iki PSRAM kare ve iki dahili yirmi satırlık DMA tamponu kullanır. Yeni kare, görüntüleyicinin okumadığı bellekte hazırlanır; kare tamamlanmadan eski tampon yeniden kullanılmaz. Her VBlank’te koşulsuz DMA sıfırlaması kaldırıldı. Flash/NVS/OTA işlemleri sırasında bu yolun çalışabilmesi için PSRAM XIP etkinleştirildi. Saat, senkronizasyon ve pinler korunur.
- Doom için ayrı RGB332 çizim yolu eklendi. Özgün PLAYPAL RGB888 renkleri LCD’nin RGB565 dönüşümüne uğramadan önbellekli RGB332 tablosuna çevrilir. Son düzeltmede 4×4 renk noktalaması kaldırıldı; düz renk kaynak alanları düz kalır. Dönüşüm çalışan V1.0 çekirdeğinin doğrudan RGB332 bit paketlemesini kullanır; oyun içi hasar/bonus paletleri ve LCD yönü korunur.
- TV kenar kırpılması için **Settings → Display → VGA size** eklendi. Varsayılan %90; LEFT/RIGHT ile %80–100 arasında ayarlanır. Görüntünün tamamı siyah kenarlar içinde ortalanır; VGA sinyali 640×480 kalır. Ayar OS ve Doom tarafından ortak kullanılır.
- Freslest DFPlayer sesinde SD dosya sorgusu düzeltildi. SD kart yeniden takıldığında veya modül yeniden başlama bildirimi verdiğinde kaynak, DAC ve kullanıcının ses düzeyi geri yüklenir. Sessiz ayarı korunur; eski efektler yeniden oynatılmaz.
- Bu düzeltmeler yazılım testleriyle doğrulanır; bildirilen VGA kayması, kırmızı ton ve aralıklı ses kesilmesinin cihazda tamamen giderildiği henüz doğrulanmadı.

**Doom renk düzeltmesi için tam installer kullanın.** Freslest Update ZIP’leri yalnızca OS bölümünü günceller; Doom firmware’ini değiştirmez. Tam kurulumdan önce verilerinizi yedekleyin.

## Bağlantı ve bilinen sınırlar

VGA, V1.0 direnç DAC çekirdeğinin pinlerini kullanır. GPIO8/41 LCD, GPIO13 ise SD bağlantısıyla ortaktır; PCB veya mod anahtarlaması bu uçları ayırmalıdır. LCD ve VGA eşzamanlı sürülmez. USB PC Viewer korunur.

**VGA desteği deneyseldir.** Önceki donanım denemelerindeki sinyal kesilmesi sorununun kesin giderildiği iddia edilmez. Hareketli görüntülerde tearing görülebilir. Bağlantı tablosu ve teknik ayrıntılar için `VGA_DISPLAY_TR.md` dosyasına bakın.

Kurulumdan önce dosya, not ve ROM’larınızı yedekleyin. Ekran modelini kendi modülünüze göre seçin.

## Derleme doğrulaması

Üç ekran profili için altı OS/Doom firmware derlemesi, bölüm/hash kontrolleri, Windows kurucu/Viewer testleri ve EXE açılış testleri geçti: https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/actions/runs/40712563843

Bu ortamda fiziksel ESP32-S3/LCD/VGA testi yapılmadı.

Kullanıcının isteğiyle 25.2 MHz değişikliği geri alındı. Önceki kaynakta olduğu gibi 640×480 etkin alan ve 25.175 MHz hedef PCLK kullanılır; toplam 800×525 ile yaklaşık 59.94 Hz. VGA installer seçeneği ve 1.1 düzeltmeleri korunur. C4 fotoğrafı alındı; fiziksel renk sorunu henüz çözülmüş sayılmaz.

Son doğrulanmış paket: **Freslest-Installer-1.1-VGA-DMA.exe**, 35.247.677 bayt. OS ve Doom için eski **640×480 / 25.175 MHz** zamanlaması geri alındı. Firmware ve Windows derleme/test çalışması **40712563843** başarılı; TR/EN installer ve Viewer açılışları doğrulandı. Ayrıntı: `docs/2026-10-28-vga-timing-rollback.md`.
