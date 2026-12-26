> **Arşiv** · Güncel kurulum ve dosya seçimi için [Freslest OS 1.5.8 kılavuzuna](UPDATE_1_5_8_TR.md) bak.

# Freslest OS 1.5.2 önizlemesi

ESP32-S3 N16R8 için hazırlanan bu sürümde FMUI, VGA kablo seçimi, Terminal, güç yönetimi ve ilk kurulum birlikte çalışır. Kart üzerindeki 16 MiB fiziksel flash kapasitesini **Dosyalar → Dahili**, **Sistem bilgisi**, **Yönetici → Depolama yönetimi** ve Terminal üzerinden kontrol edebilirsin.

## Kurulum ve ekran

Mevcut A/B v2 kurulumunda önce dahili dosyalarını ve Doom kayıtlarını yedekle. USB güncelleme paketinin dış ZIP'ini aç. Kurulu OS profiline uygun iç ZIP'i açmadan FAT16 veya FAT32 belleğin kök dizinine kopyala. USB Host modundaki kartta **Freslest Update → OS Update** ile yükle. OS güncellemesi tek başına Doom programını değiştirmez. Yeni kablo eşlemesi ve iki çekirdeğin birlikte çalışması için **Doom Update** ile oyun çıkışına uygun ikinci ZIP'i de yükle. Doom imajının mevcut sürüm etiketi 6.10 olarak kalır.

| Ekran profili | OS paketi | Doom paketi |
|---|---|---|
| VGA | OSVGA.ZIP | DOOMVGA.ZIP |
| ILI9341 | OS41.ZIP | DOOM41.ZIP |
| ILI9488 | OS88.ZIP | DOOM88.ZIP |

LCD profilli kartta ayarlardan VGA açıldıysa OS için kurulu LCD profilini, Doom için seçilen görüntü çıkışını kullan. Yeni karta kurulum için Windows x64 paketini çıkar ve **Freslest Installer.exe** dosyasını çalıştır. Tam kurulum yedi imajı yazar ve dahili dosya sisteminin üzerine kaydeder. Kurulum sırasında kabloyu çıkartma. Mevcut Windows yükleyicisi tüm çipi silmez. Daha önce kaydedilmiş kurulum durumu korunabilir.

### VGA'da renkler bozuksa

Kırmızı, yeşil ve mavi sırasıyla GPIO39, GPIO40 ve GPIO42'ye bağlıysa **Settings → Display** veya **Ayarlar → Ekran** bölümünün son satırında sağ veya sol tuşuyla **VGA RGB: R39 G40 B42** seç. OK tuşuna basıp kaydı onayla. VGA etkinse cihaz yeniden başlar. VGA açıkken Ekran sayfasında FIRE tuşu renk çubuklarını gösterir. Görüntüyü okuyamıyorsan karttaki yüklü LCD modeli bağlıyken BACK basılı tutup RESET ile dahili ekrana dön. VGA paketindeki kurtarma sürücüsü ILI9341'dir.

Üç GPIO, kanal başına tek bit ile 8 renk verir. Bu modda GPIO41 arka ışığı ve GPIO8 TFT reseti düşük tutulur. Arka ışığın kapanması kartın BL bağlantısına bağlıdır. Sekiz hatlı RGB332 direnç ağı 256 renk verir ve varsayılan bağlantıdır. Her iki düzende senkron pinleri GPIO47 ve GPIO48 olarak kalır. [Diğer bağlantılar ve renk testi](../VGA_DISPLAY_TR.md)

## Terminal

USB klavyeyle yaz veya FIRE ile ekran klavyesini aç. OK komutu çalıştırır. Yukarı ve aşağı tuşları geçmişi, sağ ve sol tuşları çıktı konumunu değiştirir. BACK uzun işlemi iptal eder. Boşluk içeren yolları tırnak içine al.

| Komutlar | İşlev |
|---|---|
| `help [komut]`, `ver`, `sysinfo`, `info` | Kullanım, firmware ve çip bilgileri |
| `cpu`, `tasks`, `mem`, `uptime` | Ortak saat, çekirdek yükü, görevler, bellek ve çalışma süresi |
| `storage`, `pwd`, `ls [yol]`, `cd [yol]` | Hacimleri ve klasörleri görüntüleme |
| `cat`, `mkdir`, `touch`, `cp`, `mv`, `rm` | Dosyaları okuma, oluşturma, kopyalama, taşıma ve onaylı silme |
| `wifi status`, `usb`, `vga` | Ağ durumu, USB ve görüntü tanılaması |
| `lang [tr\|en]`, `coreboost status\|on\|off` | Kalıcı dil seçimi ve CoreBoost yönetimi |
| `sleep`, `restart`, `reboot`, `factory-reset` | Onay ekranlarını açma |
| `clear`, `exit` | Ekranı temizleme ve çıkış |

Dosya komutları `/internal`, `/sd` ve `/usb` altında çalışır. Sistem dizinlerine yazma, mevcut hedefin üzerine kopyalama ve dizin geçişi engellenir. Silme onayında hedef değişmişse işlem reddedilir. `cd ..` doğrudan üst dizine döner. Wi-Fi parolası Terminal çıktısına yazılmaz.

## Görev dağılımı

| Görev | Çekirdek | Davranış |
|---|---|---|
| Arduino ana döngüsü | 1 | FMUI, giriş, uygulama mantığı |
| Terminal ve ağ güncelleme işçileri | 0 | Kuyruğu ve kullanıcı arayüzünü bekletmeden dosya veya ağ işi |
| CoreBoost | FreeRTOS zamanlayıcısı | İki çekirdeğin boşta kalma sürelerini ve bellek verilerini örnekler |
| Dosyalar | Yüke göre 0 veya 1 | CoreBoost ölçümü geçerliyse daha az yüklü çekirdeği tercih eder |
| Doom motoru | 1 | Oyun döngüsü ve özgün kareyi üretme |
| Doom görüntü görevi | 0 | Tamamlanan karenin kopyasını dönüştürme ve ekran aktarımı |

FreeRTOS iki çekirdekle yapılandırıldı. CPU frekansı ortaktır. Ölçüm alınamazsa kullanım yüzdesi yerine N/A gösterilir. Doom görüntü görevi 76.800 baytlık ayrı kare kopyası kullanır. Kuyruk cevabı gelmeden kopyanın üzerine yazılmaz. Bellek veya görev oluşturma başarısız olursa eşzamanlı aktarım kullanılır. FPS artışı fiziksel ölçüm gerektirir.

## İlk açılış, dil ve güç

Boş cihazda karşılama, dil, ekran ve isteğe bağlı Wi-Fi adımlarından geçilir. Son adım `fl_setup` içinde `locale`, `schema` ve `complete` alanlarını yazar. NVS kaydı başarısızsa kurulum tamamlanmaz. Geçerli kayıtla tekrar açılışta masaüstüne dönülür. Önceki sürümde tema anahtarı kayıtlıysa ilk kurulum bilgisi taşınır. Yarım kalan kurulum yeniden başlar. Tutarsız şema veya okuma hatası için hata ekranı açılır.

İngilizce ilk dildir. Türkçe seçiminde masaüstü, ayarlar, güç işlemleri, dosya ve sistem bilgileri ile Terminal'in temel iletileri Türkçeleşir. Bazı eski uygulama iletileri, sürücü hata metinleri ve mağaza içeriği İngilizce kalabilir. Fres3Party kaynakları ve hizmeti bu çalışmanın dışındadır.

**Güç** menüsündeki iki eylem **Derin Uyku** ve **Yeniden Başlat**. İkisi de onay ister. Başlangıç kontrolünü bekle, aktarımları bitir ve USB depolamayı çıkar. Uyku için fiziksel OK (GPIO15) veya BACK (GPIO16) kullanılır. Ayarlar kaydedilemezse veya uyandırma kaynağı kurulamazsa sistem uykuya geçmez.

## Flash düzeni ve sıfırlama

| Bölüm | Başlangıç | Boyut | Fabrika sıfırlaması |
|---|---|---:|---|
| NVS | 0x9000 | 24 KiB | Bilinen kullanıcı alanları temizlenir |
| PHY ve OTA verileri | 0xF000 ve 0x10000 | 4 ve 8 KiB | Korunur |
| Doom | 0x20000 | 896 KiB | Korunur |
| OS A ve OS B | 0x100000 ve 0x2B0000 | Her biri 1728 KiB | Korunur |
| WAD | 0x460000 | 9536 KiB | Korunur |
| LittleFS (spiffs) | 0xDB0000 | 320 KiB | Temizlenir, biçimlendirilir ve fabrika kılavuzu geri yazılır |
| Doom kayıtları | 0xE00000 | 2048 KiB | Silinir ve doğrulanır |

Fiziksel kapasite ESP-IDF üzerinden okunur. Dosyaların toplam ve boş alanı bağlı LittleFS üzerinden ölçülür. 16 MiB'nin tamamı kullanıcı dosyalarına açık değildir. 512 KiB veya 320 KiB gibi dosya birimi değerleri kart kapasitesi olarak kullanılmaz. Büyük dosyalar için SD kart kullanılabilir.

**Ayarlar → Fabrika ayarları** ve `factory-reset` aynı iki aşamalı onayı açar. Önceki ayar temizliği tüm veri bölümlerini kapsamıyordu. Yeni işlem düzeni doğrular ve `fl_reset/pending` işaretini kaydeder. Sonraki açılışta SD, USB ve ağ servisleri başlamadan önce yalnızca belirtilen dahili veri bölümleri temizlenir. Yeniden bağlama ve doğrulama tamamlandıktan sonra işaret kaldırılır. Kesinti olursa açılışta yeniden denenir. SD ve USB içerikleri, bootloader, bölüm tablosu, güncelleme kaydı ve tanınmayan NVS alanları korunur. Sıfırlama sonrasında kurulum yeniden gösterilir.

## Yerel doğrulama

ESP-IDF 5.4.4 ve ESP32-S3 araç zinciriyle üç OS ve üç Doom imajı üretildi. Yerel derlemede `FRESLEST_VGA_PROFILE` için `vga` veya `lcd`, `FRESLEST_LCD_MODEL` için `9341` veya `9488` kullanılır. VGA derlemesi 9341 kurtarma profiliyle üretilir.

| Profil | OS bayt | OS yuvasında boş bayt | Doom bayt | Doom yuvasında boş bayt |
|---|---:|---:|---:|---:|
| VGA | 1766928 | 2544 | 892288 | 25216 |
| ILI9341 | 1766688 | 2784 | 892240 | 25264 |
| ILI9488 | 1766160 | 3312 | 892224 | 25280 |

Kaynak değişiklikleri VGA için `shared_components/freslest_video` ve `Doom/components/freslest_video`, kare aktarımı için `Doom/components/prboom-esp32-compat`, sistem için `OS/freslest/src/freslest` altında bulunur. `terminal.cpp`, `terminal_fs.h`, `terminal_io.h`, `system_actions.cpp`, `system_labels.cpp`, `power_recovery.cpp`, `flash_capacity.h` ve `factory_reset.cpp` ana giriş noktalarıdır. Windows ve USB paketlerini `tools/package_fmui_release.py` hazırlar.

Yerel testler ekran ve kablo seçimini, FMUI yerleşimini, Terminal yollarını, iki aşamalı onayı, kurulum kaydını, ayar yazma hatalarını, kesilen sıfırlamayı ve 60 karelik eşzamanlı aktarımı kapsar. Kartta gerçek açılış, GPIO ile uyanma, analog VGA renkleri, flash kapasitesi, PSRAM ve görev yükü ölçümü, OTA sonrasında ayarların korunması, Doom FPS, ses, giriş ve kayıt yükleme henüz doğrulanmadı. Sıfırlama testi için yalnızca yedeklenmiş bir deneme kartı kullan.
