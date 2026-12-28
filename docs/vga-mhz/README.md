# VGA saatleri ve renk doğrulaması

**Freslest OS 1.6.2 · Doom 6.11 · ESP32-S3 N16R8 · ESP-IDF 5.4.4**

Dört seçeneğin tamamı kaynak ve bilgisayar testleriyle incelendi. Kart ve monitör bağlı değildi. Tablodaki değerler 160 MHz kaynaktan bölücülerle hesaplandı. Gerçek karttaki saat sapması, parazit, monitör kilidi ve kare üretim hızı ölçülmedi.

**İlk deneme için 25,175 MHz** önerilir. Standart VGA zamanlamasına en yakın seçenek budur. Yük arttığında parazit görülürse aynı koşullarda 25 ve 24 MHz’i karşılaştır. 24 MHz taramayı yavaşlatır, bazı monitörler bu sinyale kilitlenmeyebilir. 26 MHz’in dolum süresi en kısa. Varsayılan değer değiştirilmedi.

| Menü MHz | Bölücü | PCLK MHz | HSYNC kHz | Tarama Hz | 25,175’e göre | OS / Doom MB/s | DMA | Dikkat |
|---|---|---:|---:|---:|---:|---:|---|---|
| [25,175](./25-175.md) | (3 + 11/62) × 2 | 25,177665 | 31,472081 | 59,946821 | +0,0106 % | 18,42 / 36,83 | Geçti¹ | Referansa en yakın |
| [24](./24.md) | (3 + 1/3) × 2 | 24,000000 | 30,000000 | 57,142857 | -4,6673 % | 17,55 / 35,11 | Geçti¹ | Düşük yük, kilit riski |
| [25](./25.md) | (3 + 1/5) × 2 | 25,000000 | 31,250000 | 59,523810 | -0,6951 % | 18,29 / 36,57 | Geçti¹ | Ara seçenek |
| [26](./26.md) | (3 + 1/13) × 2 | 26,000000 | 32,500000 | 61,904762 | +3,2771 % | 19,02 / 38,03 | Geçti¹ | En dar süre payı |

¹ Tampon boyutu, kesme sırası ve toparlanma mantığı bilgisayarda doğrulandı. Fiziksel bant genişliği garanti edilmez. MHz bağlantıları ayrı raporları açar. [Hesap CSV](./saatler.csv) · [Test adımları](./TEST.md) · [Boş kayıt çizelgesi](./deney.csv)

## Neler düzeltildi?

- **Doom paleti.** `doom_rgb332_tune` tüm ayarı doğruladıktan sonra renk için yalnız alt 16 biti saklıyor. Önceki kod saat bitlerini de varsayılan renk değeriyle karşılaştırıyordu. Böylece yalnız MHz değişince varsayılan doğrudan bit seçimi yerine başka bir yuvarlama yolu çalışıyordu. Auto, tam RGB332 bağlantısı ve %100 kazançta 24, 25 ve 26 MHz’in her birinde 256 gri tonunun 76’sı farklıydı. Düzeltmeden sonra dördünde de 0 fark var. Bunun fiziksel karıncalanma nedeni olduğu gösterilmedi.
- **OS kayıt hatası.** NVS’ye yalnız renk ayarı yazılamadığında saat değişmemesine rağmen sürücüye tekrar PCLK isteği gidiyordu. Artık yalnız gerçekten bir değişiklik istenmişse saat geri alınıyor. Önizleme sonrası kayıt hatası, BACK ve 12 saniyelik zaman aşımında ekran menüsü kayıtlı ayara dönüyor.
- **Tanılama.** OS’nin hata düzeyiyle derlenen ilk sürümünde uyarı düzeyindeki VGA sayaç satırı ikili dosyada yoktu. Açık tanı çağrısı iki uygulamada da sayaçları, tampon satırlarını, zamanı ve LCD_CAM saat yazmacından tek okumayla N/B/A/MO değerlerini gösteriyor. Bu işlem tarama kesmesine günlük eklemiyor.

Renk kazançları, C4 deseninin ham baytları, GPIO, polarite, boşluklar, DMA burst, bellek düzeni ve diğer ekran profillerinin varsayılanları korundu. Doom ve OS başlangıçta aynı kayıtlı ayarı kullanır. LCD’ye geçiş ya da bir sürüm artışı gerekmez.

## Kaynak ve saat hesabı

`OS/freslest/src/freslest/settings_pages.cpp` içindeki **Settings → Display → VGA RGB / MHz → VGA MHz** satırı 0–3 arasında döner. `shared_components/freslest_video/include/vga_tuning.h` içindeki `vga_tune_valid` ve `vga_clock` tüm geçerli girişleri belirler. `fl_video/vga_rgb1` değerinin 16 ve 17. bitleri saat seçimidir. 25,2 MHz eski bir kayıttır ve bu menüde yoktur. LCD SPI, CPU, PSRAM ve SD saatleri VGA seçeneği değildir.

- `PCLK = 160 000 000 / ((N + B/A) × MO)`. MO = 2, CLK_EQU_SYSCLK = 0, CLK_CNT_N = 1. Tablo kesirli oranı kullanır. ESP-IDF tamsayı saat dönüşü 25 177 665 Hz veya diğer üç tam değerdir.
- H = 640 + 16 + 96 + 48 = 800 piksel. V = 480 + 10 + 2 + 33 = 525 satır. Sıra etkin alan, ön boşluk, darbe, arka boşluk. Boşta yüksek, iki darbe de negatif. HSYNC = PCLK / 800 ve VSYNC = PCLK / 420 000. Referans 25,175 MHz ile 59,940476 Hz. Tarama hızı, sabit resimde de aynı kalır.
- IDF’nin S3 yazmaç kodunda yatay toplam/etkin/darbe alanları 799/639/95, dikey alanlar 524/479/1, başlangıç boşluk alanları 143/34. OS’de 8/8, Doom’da 16/16 bit sayesinde bir saat bir piksel taşır. Doom üst sekiz hattı sürücüye bağlamaz. PCLK ayrı GPIO’ya çıkarılmaz.

## Tampon güvenliği ve olası karıncalanma

| Yol | PSRAM kareleri | İç bellek | Dolum / kare | D-cache ve satır |
|---|---:|---:|---:|---:|
| OS normal | 2 × 307 200 B | 2 × 15 360 B | 20 | 32 KiB / 32 B |
| OS bellek yedeği | 2 × 307 200 B | 2 × 12 800 B | 24 | 32 KiB / 32 B |
| Doom | 2 × 614 400 B | 2 × 25 600 B | 24 | 64 KiB / 64 B |

- ESP-IDF iki iç tamponu sırayla GDMA’ya verir. EOF kesmesinde PSRAM’den `memcpy` ile doldurur ve sonraki bölgeyi önbelleğe almayı başlatır. `640 × 480 × Hz × piksel baytı` tek yönlü ortalama görüntü yüküdür. Çizim, bellek yazmaları, kod, ses ve çevre birimleri buna eklenir. Kenarlıklar da tarandığından %80–100 görüntü boyutu bant genişliğini değiştirmez.
- Octal PSRAM 80 MHz, XIP, talimat ve sabit veri erişimi açık. RGB ISR IRAM güvenli yapılandırılmış. XIP, flash yazımında önbelleğin kapalı kalması riskini azaltır. CPU, iki çekirdeğin D-cache trafiği ve radyo aynı bellek kaynaklarını kullanabilir. PSRAM saatinden tek başına gerçek erişim gecikmesi hesaplanamaz.
- Yaklaşık pencere `satır × 800 / PCLK`. Aktif satırlarda gereken ortalama hız `0,8 × PCLK × piksel baytı`. Bir dolum için kesme gecikmesi, kopya ve diğer giderlerin toplamı pencereye yaklaşırsa piksel kayması veya bozulması olabilir. Ayrı raporlar 40 ve 60 MB/s örnekleriyle bu duyarlılığı gösterir. 64 bayt burst, FIFO ve IRQ fazı nedeniyle bunlar kesin donanım sınırı değildir.
- OS’de `esp_lcd_rgb_panel_set_pclk` isteği VSYNC sonunda işlenir. Sürücü önce VSYNC bildirimi, ardından bölücü güncellemesi ve gerekiyorsa DMA toparlanması yapar. Normal saat geçişinde iki kare tamponu korunur. IDF sürekli yeniden başlatma seçeneği kapalıdır. Eksik EOF veya açık yeniden başlatma isteğinde FIFO ve GDMA sıfırlanır, gerektiğinde tamponlar tekrar doldurulur. Kaynak seçimi tamamlandıktan sonra gelen `on_frame_buf_complete` eski kareyi yazılabilir yapar. VSYNC tek başına izin vermez.
- Yaklaşık 100 ms beklemede yazılım yeniden başlatma ister ve kareyi bırakır, bekleyen tamponu kullanmaz. OS geçen süreyi sıraya almadan itibaren, Doom bekleme çağrısından itibaren sayar. VSYNC de tamamen kaybolursa IDF isteği uygulanamaz. Donanım kilidi test edilmelidir. Doom oyunda MHz değiştirmez, OS’de kaydedilen değeri açılışta okuyup iki tamponu temizler.
- C4’te beyaz FF, sarı FC, mavi 03 ve siyah 00. D7–D5 kırmızı, D4–D2 yeşil, D1–D0 mavi. Tam bağlantı, iki tek bitli bağlantı ve D0’sız bağlantı ayrı kontrol edildi. Eksik fiziksel renk hatlarının düzey sayısı sınırlıdır. Sabit renk sapması, yükle artan geçici noktalar ve tüm satır kayması ayrı belirtiler olarak kaydedilmelidir.

## Wi-Fi ve depolama

| Durum | Kaynak incelemesi | Kartta karşılaştırma |
|---|---|---|
| Wi-Fi kapalı | İstasyon kapatılır. Portal ve kamera ayrıca ağ kullanabilir. VGA’da Eco CPU düşürme koşulu sağlanmaz. | Portal, kamera ve Bluetooth kapalı. USB aygıtı olmadan başla. |
| Wi-Fi açık | OS başlangıç isteğini menüden 2,5 sn sonra serbest bırakır. Wi-Fi/LwIP için PSRAM tahsisi denenebilir. | Bağlı-boşta ve aktif ağ trafiği sırasında ayrı ölç. |
| SD | SPI denemeleri 20/10/4/1 MHz. Tek hat ham üst sınırları 2,5/1,25/0,5/0,125 MB/s. | Gerçek SD saatini, okuma ve yazmayı kaydet. |
| USB | ESP32-S3 Full Speed 12 Mbit/s, en fazla 1,5 MB/s ham hat. MSC komutu en çok 8192 B, sektörler 512–4096 B. | Okuma, yazma, SD ↔ USB kopyalama ve bağlantı değişimi. |
| Doom | Ayrı bölümde çalışır. OS Wi-Fi, SD ve MSC işçileri oyunla aynı anda çalışmaz. USB HID ve oyun verisi erişimi sürer. | Sabit menü, hareket ve USB klavye/fareyi karşılaştır. |

Bu hat hızları PSRAM’den doğrudan düşülemez. Kısa kesme gecikmeleri ve bellek kopyaları ortalama trafik düşükken de önemlidir. Wi-Fi durum, USB zamanlayıcı, MSC disk ve depolama testleri ayrı ayrı geçti. Fiziksel eşzamanlı çalışma sınanmadı.

## Yeniden üretme

Depo kökünde Linux, GCC ve yerel ESP-IDF 5.4.4 ortamıyla çalıştır. Son komutun çıktısını `saatler.csv` ile karşılaştır.

```sh
python -B tests/test_vga_clocks.py
python -B tests/test_vga_transition.py
python -B tests/run_display_menu_tests.py
FRESLEST_TEST_NATIVE_UI=1 python -B tests/run_display_menu_tests.py
python -B tests/run_doom_vga_tests.py
python -B tests/run_doom_presenter_tests.py
python -B tests/run_vga_idf_tests.py
```

İlk test gerçek OS ve Doom kodunu sahte çevre birimleriyle çalıştırır. Son test kurulu IDF’nin HAL, LL, RGB EOF, VSYNC, saat ve yeniden başlatma işlevlerini geçici dizinde derler. 4 × 4 geçiş ve üç tampon düzeni için 48 durum incelenir. Bunların 16 tanesi 16 bit sürücü modelidir. Fiziksel DMA süreleri, analog renk, bellek gecikmesi ve monitör tepkisi bu modelde yoktur.
