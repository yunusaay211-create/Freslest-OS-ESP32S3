# Freslest LCD RGB565 → VGA RGB332

VGA, LCD için çizilen aynı framebuffer’ı kullanır. Ayrı bir VGA arayüzü yoktur: menüler, uygulamalar, oyunlar ve fare imleci aynı kaynaktan gelir. ILI9341 menüler ve Apps listesindeki uygulamalar için 320×240 tuval kullanır; ILI9488 ve mevcut oyun uyumluluk düzenleri 480×320’dir. Görüntünün tamamı varsayılan olarak 640×480 sinyalin ortasındaki 576×432 alana ölçeklenir; TV kenar kırpılmasına karşı siyah pay bırakılır. Doom’un 320×240 indeksli karesi özgün PLAYPAL RGB888 paletinden ayrı bir RGB332 çizim yoluyla aktarılır; LCD RGB565 ara dönüşümünü kullanmaz.

Varsayılan V1.0 direnç ağı **RGB332 / 8 bit / 256 renk** kullanır. OS kaynak görüntüsü RGB565’tir. VGA RGB565 veya 65.536 renk çıkışı değildir. Bağlantı/bit sırası kaynağı `Freslest_VGA_RGB332_1_0_Core(1).zip` V1.0 çekirdeğidir. Yeni hedef zamanlama **25.175 MHz PCLK, 640×480, 59.94 Hz** (800×525 toplam piksel). Bu değerler yazılım hedefidir; osiloskop ölçümü değildir.

## VGA renk kablolarını seçme

ESP32 tarafında kırmızı **GPIO39**, yeşil **GPIO40**, mavi **GPIO42** kullanılıyorsa **Settings → Display** içindeki son satırı seç. **LEFT/RIGHT** veya aynı satıra tekrar dokunarak **VGA RGB: R39 G40 B42** değerine gel. **OK** ile kaydet ve onayla. VGA açıksa OS yeniden başlar. LCD'deysen ayar kaydedilir. Aynı menüden **VGA (640x480)** seçilerek VGA başlatılır.

| Display satırı | ESP32 renk çıkışları | Fiziksel renk sayısı | VGA sırasında TFT |
|---|---|---:|---|
| VGA DAC: RGB332 (8 pins) | Aşağıdaki sekiz V1.0 direnç hattı | 256 | GPIO41 mavi veri taşır. Arka ışığı söndürmek için fiziksel ayrım gerekir. |
| VGA RGB: R39 G40 B42 | R=39, G=40, B=42 | 8 | OS ve Doom, arka ışık MOSFET'ini (GPIO41) ve TFT RESET'i (GPIO8) düşük tutar. |
| VGA RGB: R39 G2 B8 | R=39, G=2, B=8 | 8 | GPIO41 düşük, GPIO8 mavi çıkışıdır. |
| VGA DAC: RGB331 (BL off) | V1.0 direnç ağı, B0 sürülmez | 128 | GPIO41 düşük, GPIO8 mavi çıkışıdır. |

V1.0 devresinde GPIO39, 40 ve 42 kırmızı kanalın üç ağırlığıdır. Bu pinlerin ayrı ayrı DB15'in R/G/B uçlarına gittiği adaptörde ilk satırı seçmek, üç renk girişine de kırmızının farklı bitlerini gönderir. DB15 tarafında her iki devre de üç renk pini kullanır. Ayarı seçerken dirençlerden **önceki ESP32 bağlantılarına** bak. HSYNC (GPIO47) ve VSYNC (GPIO48) tüm seçeneklerde aynıdır. Kayıtlı bir tercih yoksa OS V1.0 direnç ağını seçer.

Masaüstü her düz renk alanı için sabit bir çıkış kodu üretir. Üç renk GPIO'sunda kanal başına iki fiziksel seviye vardır. **Settings → Display → FIRE** ile ham renk çubuklarını göster. Beklenen sıra beyaz, sarı, camgöbeği, yeşil, macenta, kırmızı, mavi ve siyahtır. Ekranın arka ışığı modülde doğrudan beslemeye bağlıysa GPIO41 onu kapatamaz.

## Seçim

Installer **1. Ekranlar** adımında ILI9488, ILI9341 veya **VGA RGB332 — 25.175 MHz** seçilir. VGA profili ayrı OS+Doom dosyalarını yükler; LCD kurtarma sürücüsü ILI9341’dir. Bu profilin ilk etkinleşmesinde eski LCD ayarı olsa bile VGA seçilir. Daha sonra Display menüsündeki tercih hatırlanır. BACK basılı RESET, LCD’ye döner.

Settings → Display → LCD / VGA RGB332 / USB PC Viewer. LCD/VGA değişimi iki aşamalı onaydan sonra yeniden başlatılır. VGA modunda SPI LCD ve GPIO41 backlight PWM başlatılmaz. LCD installer profillerinde eski AV seçimi LCD’ye döner. VGA installer profili ise ilk etkinleşmede VGA’yı seçer. BACK basılıyken RESET, LCD’yi seçer.

## TV boyutu ve LCD profili

Settings → Display → VGA size: LEFT/RIGHT ile %80, %85, %90, %95, %100. OK sonraki değeri seçer; ayar hemen kaydedilir. OS ve Doom aynı ayarı okur. Sinyal her zaman 640×480 kalır; boyut ayarı porch veya saat değerlerini değiştirmez.

Display menüsü ILI9488 ve ILI9341’i ayrı satırlarda gösterir. `[loaded]` derlenip yüklenmiş LCD profilidir. Diğer model seçildiğinde installer’daki gerekli ekran profili gösterilir; yalnızca NVS değeri değiştirerek farklı SPI sürücüsü uygulanmış gibi davranılmaz. Model değişimi için installer > Screens adımından eşleşen OS+Doom firmware’ini yükleyin.

## V1.0 bağlantıları

| GPIO / bit | Direnç | VGA DB15 |
|---|---|---|
| 39 / R2 | 510 Ω + 47 Ω seri | 1 RED |
| 40 / R1 | 1 kΩ | 1 RED |
| 42 / R0 | 2.2 kΩ | 1 RED |
| 2 / G2 | 510 Ω + 47 Ω seri | 2 GREEN |
| 14 / G1 | 1 kΩ | 2 GREEN |
| 13 / G0 | 2.2 kΩ | 2 GREEN |
| 8 / B1 | 680 Ω | 3 BLUE |
| 41 / B0 | 1.5 kΩ | 3 BLUE |
| 47 | Doğrudan | 13 HSYNC |
| 48 | Doğrudan | 14 VSYNC |
| GND | Doğrudan | 5, 6, 7, 8, 10 |

Aynı rengin direnç çıkışları birleşir; GPIO uçları birbirine doğrudan bağlanmaz. VGA pin 9 kullanılmaz. Renkler, VGA girişinin 75 Ω sonlandırmasını kullanır.

GPIO8 LCD RESET ile ortaktır. GPIO41 LCD arka ışık MOSFET’i ile ortaktır. VGA sinyali GPIO41’e bağlı MOSFET’i fiziksel olarak sürebilir. SD MISO için GPIO13’ü kullanan kartlarda VGA D2 de SD hattıyla ortaktır. Paylaşılan hatları seçili çıkışa göre fiziksel olarak ayır. Framebuffer seçili ekrana gönderilir. [SD bağlantı tablosu](README_TR.md#ekran-ve-sd-bağlantıları)

## Doom renkleri ve ses

Bu sürümün Doom VGA paketi, açılışta OS'te kaydedilen VGA kablo seçimini okur. Oyun RGB332 görüntüsünü kendi paletiyle üretir. Kablo seçimi yalnızca etkin fiziksel renk pinlerini belirler. Eski Doom paketi V1.0 DAC düzenini kullanır. Üç GPIO'lu bir adaptörde yeni Doom VGA paketini de yükle. OS renkleri doğruyken yalnızca Doom kırmızı görünüyorsa bağlantıdaki R/B uçlarını değiştirmeyin. Son düzeltmede eklenmiş 4×4 renk noktalaması kaldırılmıştır; özgün palet doğrudan RGB332 bitlerine çevrilir ve düz renkler düz kalır; tam installer bu Doom firmware’ini de yükler. OS Update ZIP’i Doom’u güncellemez.

DFPlayer ses yolu VGA’dan ayrıdır: ESP GPIO18 TX → DFPlayer RX, DFPlayer TX → ESP GPIO17 RX, ortak GND. SD kart/modül geri geldiğini UART üzerinden bildirirse yazılım kaynak, DAC ve ses ayarını geri kurar. RX hattı bağlı değilse bu bildirim alınamaz. Kesilme sürerse Settings ses testi ve Viewer tanı komutuyla DFPLAYER DIAG satırındaki RX, error ve recovery değerleri kaydedilmelidir.

## Durum ve test sınırı

Bu geçiş deneysel VGA desteğidir. Önceki donanım denemelerinde sinyal gidip gelmesi görülmüştür; kesin giderildiği iddia edilmez. Yeni aktarım iki PSRAM kare ve iki dahili yirmi satırlık DMA tamponu kullanır. CPU aktif kareye yazmaz; tamamlanma bildirimi gelmezse yeni kare atlanır ve OS tekrar dener. Koşulsuz her-VBlank DMA sıfırlaması kapatılmıştır. Flash yazımında önbelleğin erişilebilir kalması için OS ve Doom’da PSRAM XIP açıktır. Bu mimari değişikliğinin fiziksel sonucu cihazda doğrulanmalıdır. Yazılım VSYNC ve gönderilen kareleri izler; monitörün fiziksel bağlantısını veya analog sinyal kalitesini tespit edemez.

AV/kompozit motoru, test modu ve TV renk/hizalama menüleri kaldırıldı. USB Viewer bağımsız olarak korunur. Fiziksel ESP32-S3/LCD/VGA testi bu çalışma ortamında yapılamaz.

Son 16 bit sözcük aktarımı geri alındı: LCD_CAM doğrudan 8 bit RGB332 kullanır. İki PSRAM kare toplam 614.400 bayt, iki 20 satırlık dahili bounce tamponu toplam 25.600 bayttır. RGB/GDMA kesmesinin IRAM-safe seçeneği her iki firmware projesinde açıktır.
