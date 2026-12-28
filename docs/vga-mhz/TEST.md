# Kart ve monitör üzerinde VGA deneyi

**Henüz donanım sonucu yok.** [Çizelgede](./deney.csv) 4 frekans × (24 OS koşulu + 3 Doom koşulu) × 3 tekrar için 324 boş satır var. `NOT_RUN` denenmedi demektir. Yapılamayan koşulları nedenleriyle işaretle. Ölçülmeyen hücreleri boş bırak.

## 1. Aynı koşulları kur

1. Önce kart ve dosyalarını yedekle. Kurulu ilk ekran profiline uygun OS ve Doom paketlerini kullan. VGA profili için OSVGA.ZIP ile DOOMVGA.ZIP farklı uygulama bölümlerine gider. Paketlerin içine girme. Güncelleme sırasında gücü kesme.
2. Aynı kart, kablo, monitör, güç kaynağı, çözünürlük ve renk kazançlarını kullan. Bluetooth, ayna yayını, kurulum portalı ve kamera kapalı olsun. Monitörü ısıt. Varsa ikinci monitörün sonuçlarını ayrı kaydet.
3. **Settings → Display → VGA RGB / MHz** bölümünde Auto ve %100 renk kazançlarını ayarla. VGA MHz satırında LEFT/RIGHT ile seç, OK ile dene. Kilit gelmezse 12 saniye bekle. OK ile kaydet veya BACK ile vazgeç. Her başlangıçtan diğer üç frekansa geçip 12 yönü dene. Kaydetme, iptal, süre aşımı ve yeniden açmayı kontrol et. Test sırasını her tekrarda değiştir.
4. Önce 25,175 MHz’i, ardından 24, 25 ve 26 MHz’i karşılaştır. Her frekansta **Display → FIRE** ile C4 desenine bak. Açılışta RIGHT tutmak da OS ve Doom için C4’ü çağırır. İlk iki çubuk beyaz ve sarı olmalı. Tam RGB332 bağlantısında mavi rampada dört düzey, bit satırında D0–D7 beklenir. Kısıtlı bağlantıda bağlı bitleri değerlendir. C4 renk kazancını atlar. Normal görüntüdeki renkleri de aynı içerikle karşılaştır.

## 2. Yükleri ayır

- **Hızlı tarama** için her seçenekte 60 saniye masaüstü, SD veya USB’den aynı hareketli görüntü, Wi-Fi açık dosya kopyası ve aynı Doom sahnesini karşılaştır. Kalıcı seçim için her uygulanabilir satırı üç kez, örneğin 120’şer saniye ölç. Son iki adayı en zor tekrarlanabilir yükte en az 15 dakika tekrar dene.
- **OS** için Wi-Fi kapalı, bağlı-boşta ve veri akışı varken karşılaştır. Kapalı denemede portal ve kamera da kapalı olmalı. Her birinde masaüstü, hareket, SD okuma/yazma, USB okuma/yazma ve iki yönde kopya satırları var. Aynı boyutta ayrı test dosyaları kullan. Kopya sonrası içeriği doğrula. Önemli dosyaların üzerine yazma. Cihaz aynı anda iki işi başlatamıyorsa yapılamayan koşulu kaydet.
- **Doom** açılmadan önce frekansı OS’de kaydet. Oyunu yeniden başlat. Aynı menüyü, aynı hareketli sahneyi ve USB HID ile aynı sahneyi karşılaştır. Gamma, ses, ayarlar ve ekran boyutu sabit kalsın. Oyun çalışırken OS’deki SD/USB kopyası veya Wi-Fi trafiğini etkin sayma.
- Her turda ilk kilit, yeniden kilitlenme, renk sapması, tekil parazit kümeleri, tüm satır kayması ve yeniden başlatmayı ayrı kaydet. Kayıtlar arasında güç, kablo veya monitör değişirse yeni seri aç.

## 3. Ölçüm

**OS UART0, 115200 baud.** PC Viewer kapalıyken küçük `i` gönder. Geçişten sonra birkaç kare bekle. Aynı ayarda başta ve sonda tekrar gönder. Tanı çıktısı da yük oluşturacağından sürekli sorgulama yapma. `rows` 24 veya 20 satırı, `target_hz` isteği, N/B/A/MO o anda okunan bölücüleri gösterir. Geçiş sırasında eski bölücü kısa süre görülebilir. Çıktıyı aynı açılışa ait bir metin dosyasında topla.

```sh
python tools/vga_uart.py uart.txt > sonuc.csv
```

Dağıtım arşivinde araç `TEST/vga_uart.py` konumundadır. Her örnek aralığını 30 dakikadan kısa tut. `scan_Hz` bölücüden hesaplanır. `vsync_irq_Hz` VSYNC sayacı farkı / geçen saniye, `frames_copied_s` tamamlanan kaynak kopyaları, `submitted_s` yazılımın sunduğu karelerdir. `drops` bekleme veya çizim hatası farkıdır. Bu sayaç her DMA açığını ve monitör parazitini yakalamaz. `target_matches` bölücünün hedefe beklenen yuvarlamayla uyup uymadığını denetler. Doom’da UART i komutu yoktur. Başlangıç veya C4 tanısını ve dış ölçümü kullan.

**Osiloskop veya mantık analizörü.** Gerçek HS/VS pinlerini Installer kaydından veya tanıdaki H/V değerinden doğrula. Varsayılanlar GPIO47/48. Ortak toprak ve 3,3 V uyumlu yüksek empedanslı giriş kullan. GPIO atamalarını değiştirme. Birkaç yüz karede düşen kenarlar arası süreyi, minimumu, maksimumu ve düşük darbe genişliklerini kaydet. Bir VSYNC periyodunda 525 HSYNC beklenir. PCLK pini dışarı verilmediği için ortalama PCLK yaklaşık 800 × ölçülen HSYNC’tir. Bu yöntem tek pikseldeki titreşimi göstermez. Genişlikleri kendi frekans raporundaki µs değerleriyle ve cihazın ölçüm belirsizliğiyle karşılaştır.

**Gecikme.** Test düzeneğinde izleme varsa GDMA EOF ile yeniden dolum başlangıcı arasını ve dolum başı–sonu süresini ayrı ölç. En kötü toplamı rapordaki pencereyle karşılaştır. Önbellek kaçırmaları ve güç değişimlerini aynı zaman çizgisinde izle. Üretim firmware’i doğrudan dolum süresi veya PSRAM gecikmesi ölçmez. UART sayacından bu iki süreyi türetme.

## 4. Karar

Kilit kaybı, tekrar eden kayma, kalıcı renk hatası veya görünen parazit üreten seçeneği o düzenekte ele. Kalanlarda aynı yük ve sürede hata sayısını, süre payını ve tekrarlanabilirliği karşılaştır. Tam eşitlikte 25,175 MHz’i tercih et. Hiçbiri temiz değilse kablo, ortak toprak, besleme, DAC ve monitörü tek tek değiştirerek dene. Donanım gözlemi olmadan bir frekansı kesin kazanan ilan etme.
