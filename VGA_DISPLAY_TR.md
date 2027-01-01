# Freslest LCD RGB565 → VGA RGB332

[1.6.6 VGA teknik raporu](docs/VGA_1_6_6_TR.md) · [Kurucuda GPIO seçimi](docs/INSTALLER_GPIO_TR.md)

VGA masaüstü 640×480 RGB565 kaynaktan çizilir. Ekran çıkışı RGB332'dir. ILI9341 menüleri 320×240, ILI9488 menüleri 480×320 tuval kullanır. VGA profilinde kayıtlı boyut yoksa %100, LCD profilinden VGA'ya geçildiğinde varsayılan %90 uygulanır. OS ve Doom kayıtlı boyuta öncelik verir. Doom kendi 320×240 indeksli karesini ve RGB888 paletini kullanır.

Varsayılan V1.0 ağı 8 hat üzerinden 256 dijital kod taşır. Hedef 25,175 MHz ve 640×480 etkin alan, toplam 800×525'tir. ESP-IDF 5.4.4 saat bölücüsüyle hesaplanan değerler 25,177665 MHz ve 59,947 Hz'dir. Fiziksel sinyal ölçülmedi.

## VGA renk kablolarını seçme

Pinleri yalnızca **Installer → Ekranlar → Özel → VGA** adımında tam kurulumla değiştir. **Settings → Display → VGA RGB / MHz** renk dönüşümünü, kanal kazançlarını ve piksel saatini ayarlar. Bu menü GPIO atamalarını değiştirmez.

| Kurucudaki seçenek | Varsayılan renk çıkışları | Dijital kod sayısı | VGA sırasında TFT |
|---|---|---:|---|
| RGB332 | Aşağıdaki sekiz V1.0 direnç hattı | 256 | GPIO41 mavi veri taşır. Arka ışığı söndürmek için fiziksel ayrım gerekir. |
| RGB111 · 39 / 40 / 42 | R=39, G=40, B=42 | 8 | OS ve Doom, arka ışık MOSFET'ini (GPIO41) ve TFT RESET'i (GPIO8) düşük tutar. |
| RGB111 · 39 / 2 / 8 | R=39, G=2, B=8 | 8 | GPIO41 düşük, GPIO8 mavi çıkışıdır. |
| RGB331 | V1.0 direnç ağı, B0 sürülmez | 128 | GPIO41 düşük, GPIO8 mavi çıkışıdır. |

V1.0 devresinde GPIO39, 40 ve 42 kırmızı kanalın üç ağırlığıdır. Bu pinlerin ayrı ayrı DB15'in R/G/B uçlarına gittiği adaptörde ilk satırı seçmek, üç renk girişine de kırmızının farklı bitlerini gönderir. DB15 tarafında her iki devre de üç renk pini kullanır. Ayarı seçerken dirençlerden **önceki ESP32 bağlantılarına** bak. Varsayılan HSYNC (GPIO47) ve VSYNC (GPIO48) tüm seçeneklerde aynıdır. Kayıtlı bir tercih yoksa OS V1.0 direnç ağını seçer.

Masaüstü her düz renk alanı için sabit bir çıkış kodu üretir. Üç renk GPIO'sunda kanal başına iki fiziksel seviye vardır. **Settings → Display → FIRE** ile ham renk çubuklarını göster. Beklenen sıra beyaz, sarı, camgöbeği, yeşil, macenta, kırmızı, mavi ve siyahtır. Renk çubuklarının altında R, G, B ve gri basamakları, tek tek D0–D7 hatları ve en altta 00–FF ızgarası vardır. OS veya Doom VGA açılışında RIGHT basılıyken de bu ekran gelir. Test 10 saniye sürer. Erken çıkmak için BACK tuşuna bas. Arka ışık doğrudan beslemeye bağlıysa GPIO41 onu kapatamaz.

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

OS ve Doom aynı kurulum kaydını okur. Tam RGB332 bağlantısında %100 kazançla her renk kanalı üst bitlerini kullanır. Düz renklerde noktalama yapılmaz. Az pinli bağlantılarda Doom, tek bitlik kanalın ara tonlarını 2×2 desenle üretebilir. Yalnız OS Update ZIP'i yüklemek Doom'u güncellemez. A/B v3 için kurulu OS profiline ve etkin Doom çıkışına karşılık gelen ayrı paketleri kullan.

DFPlayer ses yolu VGA’dan ayrıdır: ESP GPIO18 TX → DFPlayer RX, DFPlayer TX → ESP GPIO17 RX, ortak GND. SD kart/modül geri geldiğini UART üzerinden bildirirse yazılım kaynak, DAC ve ses ayarını geri kurar. RX hattı bağlı değilse bu bildirim alınamaz. Kesilme sürerse Settings ses testi ve Viewer tanı komutuyla DFPLAYER DIAG satırındaki RX, error ve recovery değerleri kaydedilmelidir.

## Durum ve test sınırı

OS iki 307.200 baytlık PSRAM karesi ve iki 24 satırlık dahili DMA tamponu kullanır. Tamponlar toplam 30.720 bayt tutar. RAM yetersizse iki 20 satırlık tamponla toplam 25.600 bayta iner. Doom iki 614.400 baytlık PSRAM karesi kullanır. 16 bitlik her sözcüğün düşük baytı RGB332, üst baytı sıfırdır. İki dahili 20 satırlık tampon toplam 51.200 bayt tutar.

Önceki karenin belleği yalnızca sürücünün kare tamamlama bildiriminden sonra yazılabilir. Başarısız gönderimden sonra OS, sonraki kısmi güncellemede arka tamponu baştan çizer. Her VSYNC'te koşulsuz sıfırlama kapalıdır. OS ve Doom'da PSRAM XIP ve IRAM güvenli RGB kesmeleri açıktır.

Yazılım testleri fiziksel sinyal kararlılığını, analog renkleri veya panel uyumunu kanıtlamaz. Parazit ham C4 ekranında da varsa [ölçüm adımlarını](docs/VGA_1_6_6_TR.md) izle.
