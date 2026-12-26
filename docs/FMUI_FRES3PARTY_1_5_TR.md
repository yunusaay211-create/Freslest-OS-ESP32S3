# Freslest OS 1.6 kurulumu ve Fres3Party

> [1.6 kaynak değişiklikleri ve doğrulama](1_6_TR.md) · Bu dal için derleme yapılmadı. 1.5.8 indirmeleri eski sürüme aittir.

## Hangi paketi kullanmalıyım?

Boş bir ESP32-S3 N16R8 için [yayımlanmış kurucunun](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases) sürümünü kontrol et. Veri kablosunu programlama/UART portuna tak. **Freslest Installer.exe** içinde COM portunu ve ekran profilini seç. Tam kurulum dahili dosya sistemini ve Doom bölümünü de yazar. Koruyacağın dosyalar veya kayıtlar varsa önce dışarı aktar.

Mevcut Freslest A/B v2 kurulumunda `Freslest_1.5.8_USB.zip` dosyasını bilgisayarda çıkar. Kurulu profiline ait OS ZIP’ini açmadan FAT16/FAT32 USB belleğin köküne kopyala. Cihazı UART portundan besle ve belleği USB Host modundaki native USB/OTG portuna tak. **Freslest Update → OS Update** ile güncelle ve normal açılışı bekle. Bu işlem pasif OS yuvasına yazar. Kartındaki Doom, WAD ve kayıtlar korunur.

| Ekran | Masaüstü | OS Update | Doom Update |
| --- | --- | --- | --- |
| ILI9488 | 480 × 320 | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | 320 × 240 | `OS41.ZIP` | `DOOM41.ZIP` |
| VGA | 640 × 480 | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

Doom’u her üç ekranda da **Games → Doom → Start Doom** yoluyla aç. Kartında başka bir ekrana ait Doom imajı yüklüyse, oyun için kullanacağın çıkışı Ayarlar’dan seç. Bu çıkışın Doom ZIP’ini belleğe kopyalayıp **Freslest Update → Doom Update** ile yükle. Bu işlem yalnızca Doom uygulama bölümüne yazar. Ayarlardan VGA’ya alınmış bir LCD kurulumunda OS için kurulu LCD profilinin ZIP’i, Doom için oyun çıkışının ZIP’i kullanılır.

[OS 1.5.8 Wi-Fi güncellemesi ve erişim sorunları](UPDATE_1_5_8_TR.md)

## Uygulama kurma ve yayımlama

**İlk kurulum.** [Bağımsız sunucu paketini](../fres3party/standalone/OKU-BENI.md) aç. BASLAT.cmd ile yönetici parolanı belirle. Yerel mağaza aynı bilgisayarda http://127.0.0.1:8787 üzerinden açılır. ESP32 için en az Freslest OS 1.5.4 gerekir. Mevcut 1.5.3 kurulumunda yalnız OS güncellemesi yeterlidir.

**Mağaza eşleştirme.** Kartta **Fres3Party → USB → Enable USB transfer** seç. Kart yeniden başlayınca aynı ekrana dön. Veri kablosunu native USB/OTG portuna tak. Masaüstünde Edge veya Chrome ile **Device manager → Connect device → Link store** seç. Sunucu penceresi ile kartta görünen adresi ve anahtar özetini karşılaştır. İkisi de doğruysa kartın fiziksel OK düğmesiyle onayla. Bir saniye bekledikten sonra 60 saniye içinde onay verebilirsin. BACK işlemi iptal eder.

**USB ile kurulum.** Yeniden bağlanıp **App details → Install on device** seç. Uygulamayı dahili depolamaya veya SD karta kur. USB bellek veya giriş aygıtları için **Return to USB Host** seçeneğini kullan.

**Wi-Fi ile kurulum.** Kendi HTTPS alan adını etkinleştirdikten sonra kartı bu adresle eşleştir. Kablosuz ağa bağlanıp **Fres3Party** üzerinden uygulamayı ve uyumlu bir depolama alanını seç. Kurulan uygulamaları **Installed Apps** bölümünde bulabilirsin. Uygulama mağazası ve OS güncelleme servisi birbirinden bağımsız çalışır.

**Yayınlama.** **Publish an app** üzerinden yerel hesabınla giriş yap veya hesap oluştur. ZIP dosyasını önizleyip yayımla. Güncelleme için aynı yayıncı hesabını ve uygulama kimliğini, daha yüksek sürüm numarasıyla kullan. Normal hesaplar yedi günde bir yayın yapabilir. Yönetici, seçtiği yayıncılara sınırsız yetki verebilir ve bu yetkiyi kaldırabilir.

## Cihaz, paket ve depolama sınırları

Bu sürüm imzalı Freslest uygulama kartlarını ve kartın bildirdiği isteğe bağlı veri dosyasını destekler. Kart içindeki satırlar mevcut cihaz okuyucusunda açılır. Kurulum, dışarıdan gelen yerel makine kodunu yürütmez. Özgün ZIP web üzerinden indirilebilir. Sunucu en fazla 32 MiB ZIP, 40 MiB açılmış veri ve 32 arşiv girdisi kabul eder. İmzalı katalog sekizer kayıt halinde sayfalanır.

Cihaz katalog ve kart imzalarını kartta onaylanan mağazanın P-256 anahtarıyla doğrular. Ek dosyaların boyutu ve SHA-256 özeti kontrol edilir. Veri seçilen hedefe yazılır. Kart ve ek dosyanın denetimi tamamlanınca yeni sürüm görünür. Güncelleme sırasında önceki çalışan sürüm için ayrılan alan korunur. Mevcut bölüm düzeninde LittleFS toplam 320 KiB’dir ve diğer dosyalarla paylaşılır. Aktarım ekranındaki boş alan, uygulama verileri için belirlenen 500 KiB üst sınırından daha düşük olabilir.

Native USB aktarımı F3DP v1 kullanır. **STORE** kullanıcı onayına bir mağaza adresi ve anahtarı sunar. **HELLO** sürüm, yayıncı ve birimleri bildirir. **PLAN** cihazdaki kurulum politikasını çalıştırır. **BEGIN** aktarımı açar. **DATA** en çok 192 bayt taşır ve sıra ile CRC32 kontrol edilir. **COMMIT** kurulumu bitirir. **ABORT**, **LIST** ve **REMOVE** aktarımı iptal etme, listeleme ve kaldırma işlemleridir. SD kartın fiziksel kimliği okuma ve yazmada denetlenir.

## Geliştirici ve barındırma

Node.js 24 ile depo kökünde aşağıdaki komutları çalıştır. Harici npm paketi gerekmez.

```sh
node fres3party/hosted/build.mjs
node --test fres3party/standalone/test.mjs
python3 tests/test_fres3party_pairing.py
node fres3party/standalone/start.mjs
```

Üretilen katalog modülü web arayüzünü de içerir. Web veya katalog kaynaklarını değiştirince ilk komutu tekrarla. Paket dışında çalıştırıldığında başlangıç kataloğu isteğe bağlıdır. Sunucu varsayılan olarak yalnızca aynı bilgisayardan erişilebilir. DNS, HTTPS, kullanıcılar ve veritabanı yedeği için [sunucu kılavuzunu](../fres3party/standalone/OKU-BENI.md) kullan. Üretim veritabanını ve yedekleri Git'e ekleme.

Windows dağıtımını yeniden paketlemek için Node.js 24.24.0 ve Caddy 2.11.9 Windows x64 dosyalarını yerel bir runtime klasörüne yerleştir. Dosyalar node.exe, caddy.exe, LICENSE-Node.txt ve LICENSE-Caddy.txt adlarını taşımalı. `python3 fres3party/standalone/package.py --runtime runtime --output dist/Fres3Party.zip` komutunu çalıştır. İstersen temiz dağıtım paketindeki seed dizinini `--seed` seçeneğiyle ekle. Paketleyici hem çalıştırılabilir dosyaların hem de başlangıç uygulamalarının SHA-256 değerini doğrular.
