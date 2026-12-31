# Freslest OS 1.6.5 · Manager ve CoreBoost

> [1.6.1 depolama onarımı ve doğrulama](1_6_1_TR.md) · 1.5.8 indirmeleri eski sürüme aittir.

## Sürüm notları

VGA masaüstünde **Manager** simgesine çift tıkla. Klavyeyle Start menüsünden, LCD’de ana menüden **Manager** seçilir. Pencere önce CoreBoost’u gösterir. Alttaki iki düğme mevcut yazılımsal 3D motorunu ve giriş testini açar. VGA pencere başlığındaki X, LCD’deki X ve Manager ana sayfasındaki BACK pencereyi kapatır. Servis çalışmayı sürdürür.

- **Automatic** oyun açılışını, depolama ekranlarını ve en yoğun çekirdeği izler. Manuel seçimler **Eco**, **Balanced**, **Performance** ve **Game Boost** olarak sunulur. Seçim değişince mevcut `freslest` NVS alanındaki yalnızca `cb_mode` anahtarı yazılır. Okunamayan veya aralık dışı bir değer Automatic’e döner.
- **Memory details** iki bellek havuzu ve tüm 8 bit heap’ler için kullanılan, boş, toplam, en büyük blok ve minimum boş alanı gösterir. Parçalanma göstergesi, boş baytların en büyük bitişik blok dışında kalan oranıdır. Miktarlar ayrılabilir heap’i ifade eder. Birim KiB’dir. Toplam heap için IDF’nin minimum değeri, bölgelerin ayrı ayrı kaydedilmiş düşük su işaretlerinin toplamıdır.
- **FreeRTOS tasks** isteğe bağlı bir anlık görüntüdür. Yukarı/aşağı veya tekerlek kaydırır. OK yeniden örnekler. Satırlar görev numarası, durumu, çekirdek bağı, önceliği, en az boş stack baytını ve birikimli çalışma süresini gösterir. Yıldız zamanlayıcının iki çekirdeği de kullanabildiğini belirtir. Geçici görevler numaralarıyla gösterilir.
- **3D Testing** için FIRE veya alt çubuk yükü değiştirir. Low bir, Medium iki, High dört, Stress Test dokuz nesne çizer. OK dönüşü duraklatır, uzun OK küp ve piramit arasında geçer. Oklar dönüşü kontrol eder. FPS ve kare süresi, uygulamanın VGA sunucusunun kabul ettiği veya LCD’ye gönderdiği kareler arasından hesaplanır. Bu sayı monitörün elektriksel yenileme hızı değildir. Ortalama bütün aralığın kare/saniye değeridir. Yeni yük seviyesi yeni bir ölçüm açar.
- **Button Tester** fiziksel yedi giriş ile HID yönleri, Enter, Escape, Space ve üç fare tuşunu ayrı gösterir. Basılı öğe yeşile döner. Aygıt sayıları ve basılı bir HID kullanım kodu alttadır. Escape/BACK kısa basışla görülebilir, 700 ms basılı tutunca Manager’a dönülür.

## RAM Monitor

**Manager → Profiles and diagnostics → Memory details → History (OK)** yolunu izle. Tekrar OK canlı değerlere döner. **I** dahili belleği, **P** PSRAM’i gösterir. Open ve Close satırları son uygulama geçişinde sistemin boş belleğindeki farkı bayt olarak gösterir. Artı işareti boş alanın arttığını belirtir. Arka plan işleri de sonucu etkiler. Tek bir negatif fark bellek sızıntısı kanıtı oluşturmaz. Aynı uygulamayı aynı koşullarda tekrarlayıp boş alanın ve en büyük bloğun geri dönüp dönmediğine bak.

CoreBoost, açık kaldığı süre boyunca 1, 6 ve 24. saatlerin ilk dakikasında dahili bellek ve PSRAM için boş alan, en düşük boş alan ve en büyük kesintisiz bloğu KiB olarak kaydeder. Bekleyen ölçüm **Pending**, kaçırılan ölçüm **No sample** olarak görünür. Manager açık kalmak zorunda değildir. Kontrol noktaları RAM’de tutulur. Kart yeniden başlarsa veya ayrı Doom bölümüne geçerse yeni bir oturum başlar.

## Teknik değişiklik raporu

| Kaynak veya iş | Uygulama |
| --- | --- |
| CoreBoost | Tek bildirimle uyanan, önceliği 1 olan FreeRTOS görevi. Stack bütçesi 3.072 bayt. Manager veya 3D açıkken yaklaşık 1 s, kapalıyken Automatic’te 4 s ve manuel modlarda 10 s örnekleme. Görev oluşturulamazsa OS normal zamanlamayla açılır. |
| CPU ölçümü | ESP-IDF 5.4.4, mikro saniyelik ESP Timer ve 64 bit FreeRTOS sayaçları. Her çekirdek için kendi idle görevinin iki örneği arasındaki fark alınır. Yetersiz örnekte panel N/A gösterir. Servisin kendi CPU süresi ve stack düşük su işareti Memory details ile mevcut seri tanı çıktısında izlenebilir. |
| Görev dağılımı | Arduino masaüstü çekirdek 1’de, fiziksel düğmeler, USB HID/MSC, BLE ve OTA mevcut çekirdek 0 yollarında çalışır. Yeni Files ve FreStore işleri, çekirdek 0 ölçülen yükte çekirdek 1’i 15 puandan fazla geçiyorsa çekirdek 1’de başlar. Ölçüm yoksa çekirdek 0 seçilir. Çalışan bir aktarım taşınmaz. |
| Profiller | Automatic için performansa giriş eşiği %78, çıkış eşiği %58, Eco giriş/çıkış eşikleri %22/%40. Aday profil 4 s, Eco’ya giriş için 12 s kararlı kalır. Oyuna giriş ve çıkış örüntüsü doğrudan işlenir. Düşük dahili heap, küçük bitişik blok, düşük servis stack’i veya uzun servis sessizliği standart Balanced politikasına döndürür. |
| Saat ve oyun | Uygun boş LCD ekranında Eco 160 MHz ve 32 ms UI aralığı ister. VGA, radyo, aktif USB/depolama ve oyun yollarında standart 240 MHz kullanılır. Game, DHT okuma aralığını 5 saniyeye çıkarır ve yeni isteğe bağlı dosya işleri için 24 KiB dahili boşluk bırakır. GPIO örneklemesi ve ses hizmeti kendi zamanlamasında sürer. Doom ayrı bölümden yeniden açılır. OS servisi o bölümde çalışmaz. Doom görüntü kodu ölçek sütunlarını önbelleğe alır ve imleci ayrı çizer. |
| Görüntü | VGA çıkışı RGB332 640×480, piksel saati hedefi 25,175 MHz. Pencere içi 480×320. Manager ve testleri çizim bölgelerini işaretler. Masaüstü bunları pencere koordinatlarına taşır. RGB sürücüsü iki mevcut DMA karesinin önceki değişikliklerini ve imleci hesaba katar. Gönderim meşgulse değişiklikler korunur. Yeni tam ekran tamponu ayrılmaz. |
| Bellek ve depolama | Files dizin kayıtları ile iki sayfalık okuma önbelleği PSRAM’dedir. Dosya açma, listeleme, önizleme ve onaylı silme ayrı görevde yürür. USB medya değişim sayacı ve dosya sistemi kilidi eski aygıta ait işlemi ayıklar. FreStore imzalı içerikleri profile göre 1–4 KiB bloklarla mevcut geçici dosya ve doğrulama yoluna yazar. |
| Ağ ve koruma | Çalışan Wi-Fi taraması paylaşılır, taze sonuçlar 10 s yeniden kullanılabilir. Kayıtlı sunucu ve güven ayarları aynı formatı kullanır. BLE kapalıyken komut kuyruğunda daha uzun bekler ve komutla uyanır. Çalışma sırasında Bluetooth belleği iade edilmez. Watchdog, stack kanaryası, A/B deneme açılışı ve kurtarma mevcut yapılandırmayı kullanır. |

Kaynak tabanı `work/freslest-1.5`, commit `b3ea94e`. PR #5’in `main` ile üç yönlü birleştirme incelemesinde yalnızca `README.md` çakıştı. Güncelleme ayrı bir 1.5 entegrasyon dalında yer alır. Pin tablosu ve flash bölüm adresleri korunur.

## Derleme ve test

ESP-IDF v5.4.4 ortamında proje kökünden çalıştırılır.

```sh
python tools/build_lcd_profiles.py
python tests/run_coreboost_tests.py
python tests/test_vga_transition.py
python tests/test_lcd_profiles.py
python tests/run_desktop_tests.py
python tests/run_power_recovery_tests.py
python tests/run_frestore_tests.py
```

İlk komut ILI9488, ILI9341 ve VGA için OS ve Doom imajlarını kaynak koddan derler. Her profilin yedi installer bileşeni ve SHA-256 listesi `firmware/<profil>/` altında oluşur. FreStore testi için Go ve ESP-IDF’nin yerel C/C++ bağımlılıkları gerekir. Sanitizer altında alınan host sonuçları ESP32 üzerindeki hız veya bellek kullanımı hakkında sayısal bir iddia taşımaz.

## Kart üzerinde doğrulama

| Deney | Kaydedilecek sonuç |
| --- | --- |
| Soğuk açılış ve profil kalıcılığı | Yeni ayarda Automatic. Beş seçimin her birinde yeniden başlatma sonrası seçili mod, kullanıcı Wi-Fi ayarı ve sunucu adresi. |
| Açma/kapatma ve sızıntı | 60 Manager → Memory → Tasks → kapat döngüsü. Aynı arka plan yükünde boş internal RAM/PSRAM, en büyük blok, servis stack’i ve düşük su işaretleri. |
| CPU ve servis maliyeti | Boş masaüstü, her çekirdeğe ayrı yük, Files ve oyun sırasında iki çekirdek yüzdesi. Panel açık/kapalıyken seri tanıdan `worker_us/window_us`, saat ve serbest heap. |
| VGA ve 3D | Her yük seviyesinde aynı fit ve en az 60 s çalıştırma. FPS, ortalama, minimum, maksimum, kare süresi, gerçek monitörde titreme, imleç izi ve VGA tanısındaki kayıp kare sayısı. |
| Giriş ve ses | Yedi GPIO, USB klavye ve farenin kısa/uzun basışları, sağ/sol tık, tak-çıkar, BLE yeniden etkinleştirme ve ses sürekliliği. |
| Doom ve güncelleyiciler | Doom başlat, kayıt al, çık, kaydı yeniden aç ve SD/USB’ye dışa aktar. Uygun profilin OS ve Doom güncelleme menülerini gerçek kartta ayrı ayrı dene. |
| FreStore ve depolama | Kayıtlı Pi adresiyle kataloğu açıp dahili flash, SD ve USB’ye kur. Ağ veya USB sökülünce UI yanıtını, eski doğrulanmış uygulamayı ve bağlantı geri gelince yeniden denemeyi kontrol et. |
| CoreBoost açık/kapalı | Aynı VGA derlemesinin `CONFIG_FRESLEST_COREBOOST` açık ve kapalı imajlarını kullan. Kapalı imajda servis başlamaz. Diğer görüntü kodu ve FreeRTOS sayaçları ortaktır. Aynı kart, saat, fit, radyo ve oyun sahnesinde en az üç tekrar kaydet. |
