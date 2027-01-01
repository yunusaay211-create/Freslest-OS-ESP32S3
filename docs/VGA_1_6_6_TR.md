# Freslest OS 1.6.6 · VGA renk ve görüntü raporu

ESP32-S3 N16R8 · ESP-IDF 5.4.4 · OS 1.6.6 · Doom 6.16 · A/B v3

**Yazılımda üç hata yeniden üretildi.** Dönüşüm yolları bazı renklere farklı kodlar veriyordu. Kesirli küçültme düz renk bloklarının sınırında ince bir ara ton üretiyordu. Ekrana gönderilemeyen bir kare, daha sonraki kısmi çizimde artık piksel bırakabiliyordu. Üç durumun bilgisayar testleri düzeltmeden sonra geçti.

**Fiziksel doğrulama bekliyor.** Kartın analog renk seviyeleri, harici VGA sinyali, monitörün örnekleme fazı ve yük altındaki karıncalanma ölçülmedi. Özellikle ham test ekranındaki parazit bunlardan birine bağlı olabilir.

Karşılaştırma [önceki 1.6.6](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/commit/4c0d9a47084368ab277b6eebea6a7e542fdfd24a) ile [derlenen kaynak](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/commit/38f7d8963709a87527f2df8df248aded6da42b64) arasındadır. Sürüm numaraları korundu. İmajları ayırt etmek için aşağıdaki SHA-256 değerlerini kullan.

## 1. Renk seviyeleri neden farklıydı?

Önceki masaüstü sürücüsü RGB565 kanalını 7 veya 3 üzerinden en yakına yuvarlıyordu. RGB888 indeksli görüntünün bazı yolları ise en yüksek bitleri alıyordu. Örneğin düşük bitleri sıfırla doldurulmuş mavi 2 ve 3 seviyeleri eski RGB565 yolunda aynı koda inebiliyordu. Doom'da başka bir kanalın kazancını değiştirmek de tam derinlikli kanalların dönüşümünü değiştiriyordu.

Şimdi varsayılan sekiz hatlı bağlantıda Auto ve RGB332, %100 kazançla aynı kurala uyuyor. RGB888 için kırmızı ve yeşilin üst üçer biti, mavinin üst iki biti alınır. RGB565 için kaynak bitleri sırasıyla 15–13, 10–8 ve 4–3'tür. OS ve Doom ayarlanan kazancı her kanala ayrı uygular ve sonucu o kanalın aralığında tutar. Tam renk yolunda noktalama veya tek tek renk kodlarını değiştiren bir filtre yoktur. Az pinli bağlantılar ve azaltılmış renk modları korunmuştur.

| Yazılım kontrolü | Önce | Sonra |
|---|---:|---:|
| RGB565 değerlerinde üst bit kuralından sapma, her tam renk modu | 24.768 / 65.536 | 0 / 65.536 |
| Düşük bitleri sıfırla doldurulmuş RGB332 kodunun RGB565 üzerinden dönüşünde sapma | 166 / 256 | 0 / 256 |
| Tam aralığa genişletilmiş RGB332 kodunda dönüş hatası | 0 / 256 | 0 / 256 |
| 256 gri girişinde beklenen RGB332 kodundan sapma | 64 | 0 |
| Gri girişte R ve G kodlarının ayrılması | 16 | 0 |
| Tek kanalda kazanç değiştirilirken diğer kanalın etkilenmesi | 4.284 | 0 |
| Aynı giriş ve kazançla OS ve Doom arasındaki fark | 3.228 | 0 |

İlk iki satır, önceki yuvarlama ile üst bitleri alma arasındaki farkı gösterir. Bu sayılar kartta kaç rengin ayırt edilebildiğini ölçmez. Tam aralığa genişletme 3 bit için `n × 255 / 7`, 2 bit için `n × 255 / 3` kullanır. Son iki satır 2 mod × 3 kanal × 11 kazanç (%50–150) × 256 giriş, toplam 16.896 karşılaştırmadır.

- Siyah RGB888'de `0x000000`, RGB565'te `0x0000` ve RGB332'de **00**, beyaz **FF**, kırmızı **E0**, yeşil **1C**, mavi **03**, sarı **FC**, camgöbeği **1F**, macenta **E3**.
- Gri rampasının kodları **00 · 24 · 49 · 6D · 92 · B6 · DB · FF**. R ve G sekiz, B dört farklı dijital seviyeye sahiptir. Gri rampasında B değeri iki basamakta bir artar. Optik nötrlük analog çıkışa da bağlıdır.
- Kod sırası genel bir parlaklık ölçeği değildir. Örneğin `1F → 20` geçişinde yeşil ve mavi sıfırlanır. Parlaklık sırası diğer iki kanal sabit tutulduğunda sınanır.
- Dönüşüm eşikleri değişti. Örneğin 8 bitlik gri 20–23 girişleri önce yeşil `04` koduna düşüyordu. Yeni RGB565 eşiğinde `0x00A0` artık `00`, `0x0100` ise gerçek G0 olan `04` verir. Önceki testlerdeki koyu lacivert `0x1127` örneği artık `04`, yanındaki `0x1128` ise `05` üretir. RGB332'nin sınırlı hassasiyeti nedeniyle birbirine yakın koyu tonlarda bu fark görülebilir. %100 ölçekte piksel konumları bire bir kalır.

## 2. Blok sınırları ve piksel kalıntısı

Masaüstünün 640×480 kaynağı küçültülürken iki düz şeridin sınırında alan ortalaması üçüncü bir renk oluşturabiliyordu. Yeni kod yatay örnek aralığının tamamında sınırın iki yanında ikişer eş renkli satır arar. Bu koşulda hedef pikselin merkezindeki satırı seçer. %85'te üç satıra yayılan örnek ayrıca ele alınır. İnce çizgilerde, yazı ayrıntılarında ve desenlerde ağırlıklı örnekleme devam eder. Komşu satırlar da okunduğundan, kısmi çizim bölgesi üstte ve altta birer kaynak satırı genişler.

| Boyut | Etkin içerik | Sol / üst pay | 16 piksel şerit, önce → sonra | 2 piksel şerit, önce → sonra | Kaybolan tek piksel çizgiler |
|---:|---:|---:|---:|---:|---:|
| %80 | 512×384 | 64 / 48 px | 474 → 0 | 760 → 0 | 0 / 1.120 |
| %85 | 544×408 | 48 / 36 px | 504 → 0 | 808 → 0 | 0 / 1.120 |
| %90 | 576×432 | 32 / 24 px | 534 → 0 | 856 → 0 | 0 / 1.120 |
| %95 | 608×456 | 16 / 12 px | 507 → 0 | 812 → 0 | 0 / 1.120 |
| %100 | 640×480 | 0 / 0 px | 0 → 0 | 0 → 0 | 0 / 1.120 |

Şerit testi kırmızı ve yeşil arasında dönüşümlü geçişler kullanır. Sayılar 16 piksellik şerit için 20, iki piksellik şerit için dört başlangıç kaydırması boyunca oluşan fazladan renkli satırların toplamıdır. Kenarda tek satıra kırpılabilecek bölgeler bu sayımdan çıkarılır. Ayrı çizgi testi 640 sütunun ve 480 satırın her birini tarar. %100 ölçekte ve ham C4 ekranında küçültme filtresi çalışmaz. Bu iki durumda sürekli görülen bir çizgiyi küçültmeye bağlamak için kanıt yoktur.

**Başarısız kare deneyi.** Siyah masaüstünde iki kare tamponu hazırlandı. Ham C4 deseni arka tampona yazıldıktan sonra sürücüye gönderim yapay olarak reddedildi. Sonraki 1×1 piksellik güncellemede eski kodda 307.200 pikselin 143.091'i siyah değildi. Yeni kodda sayı sıfırdır. Sürücü, gönderim başarısız olduğunda kısmi çizim geçmişini geçersiz sayar. Geçersiz sayıda değişiklik dikdörtgeni de tam çizime döner. Yük altında gerçek DMA gecikmesi bu deneyle ölçülmedi.

## 3. GPIO ve direnç ağı

V1.0 bağlantısı ve bit sırası değişmedi. Tablo varsayılan kurulum içindir. Özel GPIO kaydı olan kartlarda fiziksel kabloları kurulum kaydıyla karşılaştır. [Pin bağlantıları](../VGA_DISPLAY_TR.md) ve [kurucu ayarları](INSTALLER_GPIO_TR.md) ayrıntıları içerir.

| Veri | Kanal | Kod | GPIO | Sayısal ağırlık | Direnç | Tek bit için model |
|---|---|---|---:|---:|---:|---:|
| D0 | B0 | 01 | 41 | 1 | 1.500 Ω | 142,21 mV |
| D1 | B1 | 02 | 8 | 2 | 680 Ω | 313,69 mV |
| D2 | G0 | 04 | 13 | 1 | 2.200 Ω | 90,45 mV |
| D3 | G1 | 08 | 14 | 2 | 1.000 Ω | 199,00 mV |
| D4 | G2 | 10 | 2 | 4 | 510 + 47 Ω | 357,26 mV |
| D5 | R0 | 20 | 42 | 1 | 2.200 Ω | 90,45 mV |
| D6 | R1 | 40 | 40 | 2 | 1.000 Ω | 199,00 mV |
| D7 | R2 | 80 | 39 | 4 | 510 + 47 Ω | 357,26 mV |

**Hesaplanan gerilimler.** Her kanalda 75 Ω sonlandırma, ideal 0 / 3,3 V GPIO çıkışı ve düşük seviyedeki hatların da akım çektiği varsayıldı. `V = 3,3 × Σ(bitᵢ / Rᵢ) / (1/75 + Σ(1/Rᵢ))`.

- R/G için 0 · 90,45 · 199,00 · 289,45 · 357,26 · 447,72 · 556,26 · 646,71 mV.
- B için 0 · 142,21 · 313,69 · 455,89 mV.
- Gerçek direnç oranları R/G'de 1 / 2,20 / 3,95, B'de 1 / 2,21 iletkenlik oranı verir. En küçük R/G aralığı 3 → 4 geçişinde yaklaşık 67,82 mV. ±%5 direnç toleransı uç kombinasyonlarında bu aralık 35,59 mV'a kadar daralabilir. Modelde hiçbir seviye tersine dönmedi.
- Mavi tam ölçek modelde R/G'den yaklaşık %29,5 daha düşük. Bu, beyaz dengesine ve gri görünümüne etki edebilir. Gerçek GPIO çıkış direnci, ortak TFT yükü, kablo ve monitör giriş devresi bu hesapta yer almaz. Direnç değiştirmeden önce ölçüm gerekir.

## 4. Saatler, senkron ve DMA

Etkin tarama 640×480, toplam 800×525. Yatay sıra etkin 640, ön boşluk 16, HSYNC 96, arka boşluk 48 piksel. Dikey sıra etkin 480, ön boşluk 10, VSYNC 2, arka boşluk 33 satır. HSYNC GPIO47 ve VSYNC GPIO48 boşta yüksek ve darbe sırasında düşük. PCLK LCD_CAM içinde üretilir. PCLK ve DE için harici GPIO atanmaz.

| Menü MHz | Hesaplanan MHz | HSYNC kHz | VSYNC Hz | H darbe µs | V darbe µs | 24 / 20 satır süresi µs |
|---:|---:|---:|---:|---:|---:|---:|
| 24 | 24,000000 | 30,000 | 57,143 | 4,000 | 66,667 | 800,00 / 666,67 |
| 25 | 25,000000 | 31,250 | 59,524 | 3,840 | 64,000 | 768,00 / 640,00 |
| 25,175 (varsayılan) | 25,177665 | 31,472 | 59,947 | 3,813 | 63,548 | 762,58 / 635,48 |
| 26 | 26,000000 | 32,500 | 61,905 | 3,692 | 61,538 | 738,46 / 615,38 |

ESP-IDF 5.4.4 HAL ve LL kodu, 160 MHz kaynağı ve kesirli bölücülerle bilgisayarda çalıştırıldı. Hesaplanan tarama hızı uygulamanın FPS ölçümü değildir. IDF aktif alanın dışındaki porch sürelerini üretir. Kare içindeki siyah kenarlıkların sıfırlandığı sınandı. Harici blanking sırasındaki RGB gerilimi fiziksel ölçüm gerektirir.

| Saat | %80 | %85 | %90 | %95 | %100 |
|---|---|---|---|---|---|
| 24 MHz | Geçti | Geçti | Geçti | Geçti | Geçti |
| 25 MHz | Geçti | Geçti | Geçti | Geçti | Geçti |
| 25,175 MHz | Geçti | Geçti | Geçti | Geçti | Geçti |
| 26 MHz | Geçti | Geçti | Geçti | Geçti | Geçti |

Her hücre, OS ve Doom görüntü yollarının bilgisayardaki test sonucunu gösterir. C4 çubuklarında ilk ve son satırlar dâhil her satır, siyah boşluklar ve 256 kodlu ızgara bağımsız bir referansla karşılaştırıldı. Saat değişimi renk kodlarını, görüntü boyutu ise saat ve porch değerlerini değiştirmedi. Soğuk başlatma üç tampon biçiminde 60 birleşimi kapsadı. ESP-IDF modelinde 4 başlangıç × 4 hedef × 3 aktarım biçimi için tamponların bütün baytları, kare geçişi, eksik EOF ve VSYNC toparlanması sınandı. Doom normalde saati açılışta okur.

| Yol | Satır uzunluğu | İki PSRAM karesi | İki dahili DMA tamponu | Dolum / kare |
|---|---:|---:|---:|---:|
| OS, 24 satır | 640 B | 614.400 B | 30.720 B | 20 |
| OS, düşük bellek, 20 satır | 640 B | 614.400 B | 25.600 B | 24 |
| Doom, 20 satır | 1.280 B | 1.228.800 B | 51.200 B | 24 |

Bunlar yapılandırmadan hesaplanan görüntü tamponlarıdır. Tahsis üst verilerini, uygulama belleğini ve diğer sürücüleri kapsamaz. Ek kare tamponu ayrılmadı. OS bir bayt, Doom üst baytı sıfır olan iki bayt aktarır. D8–D15 kullanılmaz. Her satır ve dolum 64 baytlık aktarımın tam katıdır. Dahili tamponları IDF hizalar. Kaynak karelerin boş olmadığı, dört bayta hizalandığı ve çakışmadığı temizlemeden önce denetlenir. Ön tampon ancak sürücünün kare tamamlama bildirimiyle serbest kalır.

Varsayılan frekansta teorik tek yönlü görüntü okuması OS için 18,42 MB/s, Doom için 36,83 MB/s. 26 MHz'de bunlar 19,02 ve 38,03 MB/s olur. Kareleri üretmenin ve diğer bileşenlerin maliyeti buna eklenir. Kesme gecikmesi veya PSRAM yoğunluğu sırasında fiziksel çıkış ayrıca kontrol edilmelidir.

## 5. Yerel derlemeler ve bellek

Bütün değerler bayt cinsindendir. Önceki ve son ELF bölüm boyutları `xtensa-esp32s3-elf-size -A` ve linker MAP ile karşılaştırıldı. Statik dahili veri RAM'i `.dram0.data + .dram0.bss`, statik harici veri `.ext_ram.bss` toplamıdır. BIN sütunu dosyanın Flash'ta kaplayacağı imaj boyutudur. Her imajın kapasitesi kendi bölümüne göre hesaplandı.

| İmaj | Önce BIN | Sonra BIN | Fark | Boş alan | DRAM önce → sonra | Statik PSRAM önce → sonra |
|---|---:|---:|---:|---:|---:|---:|
| OS VGA | 1.761.120 | 1.761.760 | +640 | 2.432.544 | 78.368 → 78.368 | 148.080 → 148.080 |
| OS ILI9341 | 1.760.976 | 1.761.584 | +608 | 2.432.720 | 78.368 → 78.368 | 148.080 → 148.080 |
| OS ILI9488 | 1.760.400 | 1.761.008 | +608 | 2.433.296 | 78.576 → 78.576 | 148.512 → 148.512 |
| Doom VGA | 773.168 | 773.168 | 0 | 144.336 | 119.312 → 119.312 | 0 → 0 |
| Doom ILI9341 | 773.104 | 773.120 | +16 | 144.384 | 119.312 → 119.312 | 0 → 0 |
| Doom ILI9488 | 773.104 | 773.104 | 0 | 144.400 | 119.792 → 119.792 | 0 → 0 |

Statik PSRAM hiçbir profilde artmadı. Statik dahili RAM de tüm imajlarda aynı kaldı. OS 1.6.3 referansına göre VGA, ILI9341 ve ILI9488 için sırasıyla 30.824 / 30.824 / 30.832 bayt statik dahili RAM tasarrufu korunuyor. Wi-Fi, lwIP ve Bluetooth bileşenlerinin harici BSS yerleşimi her üç OS imajında ELF ve MAP üzerinden denetlendi.

| İmaj | IRAM kodu önce → sonra | Flash kodu önce → sonra | Flash sabit veri önce → sonra |
|---|---:|---:|---:|
| OS VGA | 119.027 → 119.027 | 1.381.756 → 1.382.384 | 233.036 → 233.052 |
| OS ILI9341 | 119.027 → 119.027 | 1.381.660 → 1.382.248 | 232.988 → 233.004 |
| OS ILI9488 | 119.027 → 119.027 | 1.381.124 → 1.381.712 | 232.956 → 232.972 |
| Doom VGA | 69.791 → 69.791 | 435.928 → 435.920 | 216.440 → 216.456 |
| Doom ILI9341 | 69.791 → 69.791 | 435.904 → 435.896 | 216.408 → 216.424 |
| Doom ILI9488 | 69.791 → 69.791 | 435.884 → 435.876 | 216.424 → 216.440 |

**Yığın kullanımı.** Xtensa ELF kodundaki `entry a1` komutu OS için `reduce_desktop` işlevinde 128 → 144 bayt, `freslest_video_regions` işlevinde 224 → 192 bayt ve `freslest_video_color_test` işlevinde 64 → 48 bayt ayırıyor. Üç OS profilinde de aynı değerler görülüyor. Doom renk testinde 32 → 48 bayt, ana kare dönüştürücüsünde 112 → 112 bayt ölçüldü. `on_frame` ve `on_vsync` iki projede de dahili IRAM'de kaldı. Bu karşılaştırma tek işlevin girişinde ayrılan alanı gösterir. Tüm çağrı zincirinin en yüksek yığın tüketimi ancak çalışan görev üzerinde belirlenebilir.

**Gerçek kartta ölçülmedi.** Serbest heap, en düşük serbest heap, en büyük blok, görev yığınlarının kalan alanı, dinamik PSRAM, uygulama FPS'i ve kesme gecikmeleri için bu tablodan sayısal sonuç çıkarılamaz. Doom'un statik PSRAM değerinin sıfır olması çalışma sırasında PSRAM kullanmadığı anlamına gelmez.

A/B v3 tablosu bütün imajlarda önceki sürümle bayt bayt aynı. Tablo SHA-256 değeri `62762ff2c245172254203fe81902ba12f155b82d120653713651eff932875a73`. OS A `0x100000` ve OS B `0x500000` konumunda, her biri 4 MiB. Doom `0x020000` adresinde 896 KiB. WAD `0x900000` konumunda 4 MiB, LittleFS `0xDB0000` konumunda 320 KiB ve kayıtlar `0xE00000` konumunda 2 MiB olarak korundu. NVS, kart ayarları ve OTA seçici değişmedi. Ayrıntılar [A/B v3 yerleşiminde](1_6_6_TR.md).

**Derleme uyarıları.** Değişen görüntü kaynaklarında derleyici uyarısı görülmedi. Önceki 1.6.6 günlüklerinde de bulunan kullanılmayan NES, tarayıcı ve PrBoom simgeleri ile Doom FATFS yapılandırma uyarıları bu değişikliğin dışında kaldı. ESP-IDF, OS imajını üç uygulama bölümüyle de karşılaştırdığı için 1/3 uyarısı verdi. Küçük olan 896 KiB bölüm yalnız Doom içindir. OS, 4 MiB boyutlu A ve B yuvalarının ikisine de sığıyor. Doom imajları kendi bölümlerine sığıyor. Aynı altı profil birlikte karşılaştırıldığında yeni uyarı türü çıkmadı.

## 6. Doğrulama ve imaj kimliği

Derlemeler yerel ESP-IDF ile yapıldı. GitHub Actions çalıştırılmadı. Her OS ve Doom imajının proje adı, sürümü, ESP32-S3 hedefi, profili, v3 işareti, bölüm sınırı, ESP imaj sağlama toplamı ve gömülü özeti kontrol edildi. Uygulama tanımlayıcısındaki ELF SHA-256 ile aynı derlemenin ELF dosyası eşleşti.

| İmaj | BIN SHA-256 |
|---|---|
| OS VGA | `222792869a5b3b5586e4f967be65d72a505fdeb7f88b55b7e8a84237a33c3efc` |
| OS ILI9341 | `53c268e4d5ea172944aa75aa5d780215cd4aa298a6153186465c6a2fa8beef22` |
| OS ILI9488 | `a2a2b8612ce368efd3cacf9a7cdf0e7aa5c42c91c3a39fabde254ac144440302` |
| Doom VGA | `254349049d28382198716404a999f474d1df11d8a03d13be07c256758935e3fc` |
| Doom ILI9341 | `c7714dadefea40fb5d8a7385fed712ede6db3c0101eb73256f1c2f998f581668` |
| Doom ILI9488 | `a21f788e7e2a20ed757d1a3962c2d86d008ba1059d51532b9026a0fc4520beed` |

- ASan ve UBSan ile renkler, desenler, sınır pikselleri, kısmi güncellemeler, kaydırma ve imleç kontrol edildi. Tampon çakışması ve bozuk hizalama benzetimlerinde başlatma güvenli biçimde durdu. Kaydedilen ayarı reddetme ve önizlemeyi geri alma testleri geçti.
- LCD profilleri, grafik tuvali, ekran seçimi, masaüstü, USB ekran yansıtma, giriş, güç kurtarma, CoreBoost, OTA kimliği, Doom başlatma, menü, palet ve çizim yolları için bilgisayar testleri geçti. Dinamik bellek sızıntısı ölçümü yapılmadı.
- USB paketleri için cihaz okuyucusunun 45 senaryosu ve v2/v3 arasında 24 kabul veya ret senaryosu sınandı. Üç profilin ayrı OS ve Doom paketleri yerel çalışma zamanı testinde kontrol edildi. Kurucunun çevrimdışı tanı modülü üç profilde altışar dosyayı doğruladı. EXE oluşturulmadı. Hiçbir fiziksel kart güncellenmedi.
- Eski `test_firmware_version.py` güncel kaynak ağacında bulunmayan 1.1 dosyalarını aradığı için ilk çalışmada hata verdi. Aynı test dosyası korunmuş 1.1 verileriyle ayrı dizinde tekrar çalıştırıldı ve 16 test geçti. Güncel imaj doğrulaması yukarıdaki altı gerçek derlemeden yapıldı.

### Tekrar çalıştırma

ESP-IDF 5.4.4 ortamı yüklü bir Linux sisteminde depo kökünden aşağıdaki testler çalıştırılabilir. ASan ve UBSan kullanan testler bilgisayarın belleğinde çalışır.

```sh
python tests/test_vga_transition.py -v
python tests/test_vga_clocks.py -v
python tests/run_vga_idf_tests.py
python tests/run_vga_dac_tests.py
python -m unittest discover -s doom_updater -p 'test_*.py' -v
python -m unittest discover -s tests -p 'test_lcd_profiles.py' -v
```

### Değişen üretim kodu

- [vga_tuning.h](../shared_components/freslest_video/include/vga_tuning.h) içinde `vga_channel` ve `vga_palette_color`, tam renkli girişlerde aynı eşikleri kullanır.
- [vga_pixels.c](../shared_components/freslest_video/vga_pixels.c) içinde `vga_os_tune` ve `vga_convert_fit` ortak kanal tablolarını kullanır. `reduce_desktop` ve `filter_85` düz blok sınırlarını korur. `vga_convert_regions` komşu satırları da hesaba katar.
- [vga_scanout.h](../shared_components/freslest_video/include/vga_scanout.h) içinde `vga_configure_scanout`, `vga_frame_pair` ve `vga_test_pixel` OS ve Doom için ortak saat, pin, tampon ve ham desen kontrolleridir.
- [freslest_video.c](../shared_components/freslest_video/freslest_video.c) içinde `freslest_video_begin`, `publish_frame`, `freslest_video_regions`, `freslest_video_drag` ve `raw_test_pattern` güncellendi.
- [doom_video.c](../Doom/components/freslest_video/doom_video.c) içinde `freslest_video_begin` ve `raw_test_pattern` ortak yapılandırma ve test ekranına geçti. Oyun kuralları, ses ve kayıt kodu değiştirilmedi.

**Test dosyaları**

- `doom_updater/test_runtime.py`
- `tests/run_vga_dac_tests.py`
- `tests/test_vga_backend.c`
- `tests/test_vga_clocks.c`
- `tests/test_vga_fit.c`
- `tests/test_vga_signal.c`
- `tests/test_vga_transition.py`
- `tests/vga_idf_model.c`
- `tests/vga_stubs/vga_host.h`

**Belgeler**

`README.md`, `README_TR.md`, `VGA_DISPLAY_TR.md`, `docs/1_6_6_TR.md`, `docs/VGA_1_6_6_TR.md`.

## 7. Kart üzerinde nasıl ayırt edilir?

1. **Ham veriyi kontrol et.** VGA açıkken **Settings → Display → FIRE** yolunu kullan. OS veya Doom VGA açılışında **RIGHT** basılı tutmak da C4 ekranını getirir. Süre 10 saniye. Erken çıkış için **BACK** kullan. Üst çubuklar beyaz, sarı, camgöbeği, yeşil, macenta, kırmızı, mavi ve siyah sırasındadır. Altında R, G, B, gri ve tekil D0–D7 basamakları bulunur. En alttaki yeni 32×8 ızgarada 00–FF kodları vardır. Bu desen kazancı, paleti ve ölçeklemeyi atlar.
2. **Renk basamaklarını ölç.** Uygun ölçüm ekipmanıyla DB15 üzerinde kırmızı 1, yeşil 2, mavi 3 çıkışlarını kontrol et. Mevcut 75 Ω monitör girişine ikinci bir 75 Ω yük bağlama. Siyah sırasında RGB düşük olmalı. R/G 3 → 4 ve B 1 → 2 geçişleri ileri gitmeli. Tek bit testinde yüksek ağırlık daha büyük gerilim üretmeli. Sıra tersse pinleri ve dirençlerin gerçek değerlerini enerjiyi keserek kontrol et.
3. **Ortak hatları ayır.** Varsayılan B0 GPIO41 TFT arka ışığı, B1 GPIO8 TFT RESET ile paylaşılabilir. Eski kartta SD MISO GPIO13 ise G0 ile çakışabilir. Güncel varsayılan MISO GPIO46'dır. Kartın gerçek bağlantılarına, ortak toprağa, kabloya ve beslemeye bak. GPIO'ları doğrudan birbirine veya VGA renk uçlarına bağlama.
4. **Çizgiyi karşılaştır.** C4, %100 masaüstü ve küçültülmüş masaüstünü ayrı gözle. C4'te de çizgi varsa uygulama paleti ve ölçekleyici devre dışıdır. HSYNC'i DB15 pin 13, VSYNC'i pin 14 üzerinden, renk seviyelerini satır başı ve boşlukta osiloskopla kontrol et. Monitörün otomatik ayarı, fazı ve kısa kabloyla farkı kaydet.
5. **Yük deneyi yap.** Dört saat ve beş boyutta önce sabit ekranı, sonra pencere sürükleme, Doom, video, SD, USB ve Wi-Fi etkinliğini karşılaştır. Manager'da bellek değişimini izle. Yükte belirginleşen parazitte zamanlama ve PSRAM erişimi ayrıca incelenmeli. ILI9341 ve ILI9488'de fiziksel açılış, geri dönüş ve görüntü kontrolü de bekliyor.

**Kurulum.** USB paketleri yalnız A/B v3 içindir. Paket dış arşivini aç, kurulu profil için OS ZIP'ini ve etkin Doom çıkışı için Doom ZIP'ini ayrı kullan. Örneğin doğrudan VGA kurulumu için `OSVGA.ZIP` ve `DOOMVGA.ZIP` seçilir. Kart v2 ise [yedekli geçiş kılavuzunu](1_6_6_TR.md) izle. Ham BIN dosyalarını topluca yazmak mevcut kullanıcı verilerini tehlikeye atabilir. Bu çalışma OTA sunucusunu değiştirmez ve aynı sürümü Wi-Fi üzerinden yeni sürüm olarak sunmaz.
