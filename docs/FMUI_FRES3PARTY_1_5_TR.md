# Freslest OS 1.5 kurulumu ve Fres3Party

## Hangi paketi kullanmalıyım?

Boş bir ESP32-S3 N16R8 için `Freslest_OS_1.5_Windows_Installer.zip` dosyasını bilgisayarda çıkar. Veri kablosunu programlama/UART portuna tak. **Freslest Installer.exe** içinde COM portunu ve ekran profilini seç. Tam kurulum dahili dosya sistemini ve Doom bölümünü de yazar. Koruyacağın dosyalar veya kayıtlar varsa önce dışarı aktar. İsteğe bağlı **Freslest USB Viewer.exe** aynı arşivdedir.

Mevcut Freslest A/B v2 kurulumunda `Freslest_OS_1.5_USB_Updates.zip` dosyasını bilgisayarda çıkar. Kurulu profiline ait OS ZIP’ini açmadan FAT16/FAT32 USB belleğin köküne kopyala. Cihazı UART portundan besle ve belleği USB Host modundaki native USB/OTG portuna tak. **Freslest Update → OS Update** ile güncelle ve normal açılışı bekle. Bu işlem pasif OS yuvasına yazar. Kartındaki Doom, WAD ve kayıtlar korunur.

| Ekran | Masaüstü | OS Update | Doom Update |
| --- | --- | --- | --- |
| ILI9488 | 480 × 320 | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | 320 × 240 | `OS41.ZIP` | `DOOM41.ZIP` |
| VGA | 640 × 480 | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

Doom’u her üç ekranda da **Games → Doom → Start Doom** yoluyla aç. Kartında başka bir ekrana ait Doom imajı yüklüyse, oyun için kullanacağın çıkışı Ayarlar’dan seç. Bu çıkışın Doom ZIP’ini belleğe kopyalayıp **Freslest Update → Doom Update** ile yükle. Bu işlem yalnızca Doom uygulama bölümüne yazar. Ayarlardan VGA’ya alınmış bir LCD kurulumunda OS için kurulu LCD profilinin ZIP’i, Doom için oyun çıkışının ZIP’i kullanılır.

## Uygulama kurma ve yayımlama

**Wi-Fi ile kurulum.** Cihazı kablosuz ağa bağlayıp masaüstünden **Fres3Party**’yi aç. Katalogdan uygulamayı ve kurulum konumunu seç. Uyumlu ve yeterli alana sahip dahili depolama, SD kart ve USB Host modunda bağlı USB bellek seçenekleri cihazdan okunur. Dahili depolama yetersizse uygun SD kart seçilir. Kurulum tamamlandığında uygulama **Installed Apps** listesinde görünür.

**Bilgisayardan USB ile kurulum.** Kart üzerinde **Fres3Party → USB → Enable USB transfer** seçeneğini aç. Kart yeniden başlayınca veri kablosunu native USB/OTG portuna tak. Web Serial destekleyen bir masaüstü tarayıcısında mağazayı aç ve **Connect device** düğmesiyle portu seç. Uygulamayı ve hedefi seçip kurulumu başlat. Bu modda dahili depolama ve SD kart kullanılabilir. USB bellek veya USB giriş aygıtları için **Return to USB Host** seçeneğini kullan. [Fres3Party mağazası](https://fres3party.cladthrush8.chatgpt.site/)

**Yayınlama.** Mağazada **Publish** bölümünde uygulamanın ZIP dosyasını yükle, önizlemeyi kontrol et ve yayınla. İlk yayından dönen sahiplik anahtarını sakla. Bir sürümü güncellerken aynı uygulama kimliğini, daha yüksek sürüm numarasını ve sahiplik anahtarını kullan. Mağaza bağımsız bir HTTPS servisidir. Raspberry Pi yalnızca kendi imzalı OS güncellemelerini sunmak isteyenler için isteğe bağlıdır.

## Cihaz, paket ve depolama sınırları

Bu sürüm imzalı Freslest uygulama kartlarını ve kartın bildirdiği isteğe bağlı veri dosyasını destekler. Kart içindeki satırlar mevcut cihaz okuyucusunda açılır. Kurulum, dışarıdan gelen yerel makine kodunu yürütmez. Özgün ZIP web üzerinden indirilebilir. Sunucu en fazla 32 MiB ZIP, 40 MiB açılmış veri ve 32 arşiv girdisi kabul eder. İmzalı katalog sekizer kayıt halinde sayfalanır.

Cihaz katalog ve kart imzalarını yerleşik P-256 yayın anahtarıyla doğrular. Ek dosyaların boyutu ve SHA-256 özeti kontrol edilir. Veri seçilen hedefe yazılır. Kart ve ek dosyanın denetimi tamamlanınca yeni sürüm görünür. Güncelleme sırasında önceki çalışan sürüm için ayrılan alan korunur. Mevcut bölüm düzeninde LittleFS toplam 320 KiB’dir ve diğer dosyalarla paylaşılır. Aktarım ekranındaki boş alan, uygulama verileri için belirlenen 500 KiB üst sınırından daha düşük olabilir.

Native USB aktarımı F3DP v1 kullanır. **HELLO** sürüm, yayıncı ve birimleri bildirir. **PLAN** cihazdaki kurulum politikasını çalıştırır. **BEGIN** aktarımı açar. **DATA** en çok 192 bayt taşır ve sıra ile CRC32 kontrol edilir. **COMMIT** kurulumu bitirir. **ABORT**, **LIST** ve **REMOVE** aktarımı iptal etme, listeleme ve kaldırma işlemleridir. SD kartın fiziksel kimliği okuma ve yazmada denetlenir. OS güncellemeleri için ayrı güven ayarı **Wi-Fi Update → FIRE** üzerinden yapılır.

## Geliştirici ve barındırma

ESP-IDF 5.4.4 ile depo kökünde `python tools/build_lcd_profiles.py` komutu üç profili hazırlar. Aşağıdaki komut, önceki resmî Windows 1.5 kurucusu ve Viewer içeren klasörü kullanır. Özgün Windows dosyalarının özetlerini ve çıkan paketlerdeki flash adreslerini doğrular. [Windows temel paketi](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/actions/runs/42897905512)

```sh
python tools/package_fmui_release.py --source windows-base --profiles firmware --output dist
npm --prefix fres3party/hosted run build
```

Herkese açık servisin kaynakları `fres3party/hosted`, arayüzü `fres3party/web` altındadır. Kendi dağıtımında üretilen Worker modülünü yayımla, katalog ve paket nesneleri için bir R2 bucket’ını **BUCKET** adıyla bağla. ECDSA P-256 özel imza anahtarını base64 PKCS#8 DER biçiminde **F3_SIGNING_KEY** secret’ında tut. Eşleşen açık anahtarı base64 SPKI DER olarak **F3_PUBLIC_KEY** ile ver. Cihaz derlemesinde HTTPS adresini ve bu açık anahtarı eşleştir. Varsayılan yayın alanı denetimi 1 GiB’dir ve **F3_QUOTA_BYTES** ile değiştirilebilir. Eşzamanlı yayınların toplamı bu ön denetimi aşabildiğinden barındırma hesabının kullanımını ayrıca izle.

Üç OS ve üç Doom imajı ESP-IDF 5.4.4 ile derlendi. USB paketleri cihazın C güncelleme okuyucusuyla, Windows kurucusunun 21 flash girdisi ve 112 SD ses dosyası paket denetleyicisiyle kontrol edildi. Fiziksel TFT/VGA görüntüsü ve Windows’tan karta yazma için donanım testi gerekir.
