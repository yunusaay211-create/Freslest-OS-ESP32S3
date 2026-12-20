> **Arşiv** · Güncel kurulum ve dosya seçimi için [Freslest OS 1.5.5 kılavuzuna](UPDATE_1_5_5_TR.md) bak.

# Freslest OS 1.5.4 ve Doom 6.11

ESP32-S3 N16R8, Freslest A/B v2, ESP-IDF 5.4.4. Donanım deneyi bekleyen geliştirme sürümüdür. Aynı 1.5.4 numarasını taşıyan eski bir derlemede FPM veya Doom Wi-Fi desteği bulunmayabilir. Yeni OS sürümünü Wi-Fi ile dağıtmak için hedef kanalda daha düşük bir sürüm bulunmalıdır. Aynı sürümü yeniden kurmak için USB kullanın.

## Dosya seçimi

| Kartta yüklü profil | OS paketi | Etkin çıkış | Doom paketi |
| --- | --- | --- | --- |
| ILI9488 | OS88.ZIP | VGA | DOOMVGA.ZIP |
| ILI9488 | OS88.ZIP | LCD | DOOM88.ZIP |
| ILI9341 | OS41.ZIP | VGA | DOOMVGA.ZIP |
| ILI9341 | OS41.ZIP | LCD | DOOM41.ZIP |
| VGA profil derlemesi, ILI9341 kurtarma ekranı | OSVGA.ZIP | VGA | DOOMVGA.ZIP |

OS seçiminde Ayarlar → Ekran bölümündeki yüklü LCD modeli ve kurulan profil önemlidir. 1.5.3 yüklü A/B v2 kartlar için önce OS güncellemesi yapın. Üç kablolu ve özel pinli kurulumlarda Installer kaydı korunur. Güncelleme yolu yeni kartta ilk kurulum yapmaz.

1. Kişisel verileri ve oyun kayıtlarını yedekleyin. SHA256SUMS.txt ile karşılaştırın. PowerShell örneği `Get-FileHash .\OS88.ZIP -Algorithm SHA256`.
2. Yalnız seçilen ZIP'i açmadan FAT16 veya FAT32 USB belleğin köküne kopyalayın. USB PC Viewer kapalı ve yerel USB host etkin olmalı. Yerel USB/OTG depolama bağlantısını ve kararlı kart beslemesini kullanın.
3. Masaüstünde USB güncelle → ilgili OS paketini seçin. OK ile onaylayın. Yazma bitene ve sistem açılana kadar gücü veya USB'yi kesmeyin. OS, etkin olmayan yuvayı kullanır. İlk açılış kontrolü tamamlanana kadar bekleyin.
4. Doom güncellemesini ayrıca seçin. Doom için tek bölüm vardır. Güç kesintisi oyunun yeniden yüklenmesini gerektirebilir. Oyun verisi, WAD, kullanıcı kayıtları, GPIO ve ayarlar güncelleme hedefleri dışındadır. Uyumlu oyun verisi kartta önceden bulunmalıdır.
5. Dosya reddedilirse doğru ekran profilini ve SHA-256'yı kontrol edin. Yazmayı zorlamayın. Başlangıç sorunu için LEFT + RIGHT basılı tutarak RESET ile Recovery açın. Doğrulanmış eski OS varsa geri dönün. Gerekirse yedekle birlikte doğru profilde tam Installer kullanın. Tam kurulum dahili verileri değiştirebilir.

## VGA

Ayarlar → Ekran → VGA renk ve MHz. Sol ve sağ tuşlarıyla Auto, RGB332, RGB221 veya RGB111 seçin. RGB221, R ve G kanallarında ikişer bit ile tek mavi bit için denenebilir. Farklı direnç ve bağlantılarda sonuç değişir. GPIO seçimi Installer'da kalır. R, G ve B kazançları ayrı ayrı %50–150 arasında değişir. Fabrika değeri %100. Piksel saati hedefleri 24, 25, 25,175 ve 26 MHz. İlk denemede 25,175 MHz kullanın. Gerçek frekans donanım bölücüsüne bağlıdır.

OK ile 12 saniyelik testi başlatın. Görüntü düzgünse tekrar OK ile kaydedin. Aksi durumda bekleyin veya BACK kullanın. BACK + RESET desteklenen kartta LCD kurtarma çıkışını ve varsayılan VGA ayarlarını açar. Varsayılanları kalıcı yapmak için VGA ayarlarını sıfırla seçeneğinden sonra test edip kaydedin. FIRE ile C4 ham testini açın. Bu ekran renk ayarlarını bilerek atlar. Kablolama kaynaklı eksik renk bitlerini yazılım geri getiremez.

Pencere sürükleme ve boyutlandırmada çerçeve taşınır. Bırakıldığında içerik yeniden çizilir. Tam ekranı her fare hareketinde dönüştürme maliyetini azaltmak için arka tamponların her birinde önceki çerçeve geri alınır ve işaretçi bölgesi yenilenir.

## Wi-Fi ve uygulamalar

Panelde işletim sistemi ile Doom için ayrı kanallar bulunur. OS profilini seçip o profile ait paketi yayımlayın. Doom kanalı için aynı kurulum profiline ait Doom imajını seçin. VGA açık bir ILI9488 derlemesi Wi-Fi üzerinde ili9488 kimliğini kullanır. USB'deki Doom doğrulaması etkin çıkışa bağlıdır. Kartta Wi-Fi güncelle bölümünde FIRE ile OS ve Doom arasında geçin. Yalnız güncel sürümden yüksek ve imzası doğrulanmış sürümler sunulur. Kullanıcı onayı gerekir. Tek Doom yuvasına yazma başladıktan sonra güç kesilmemelidir.

Dosyalar → SD veya USB → .fpm → OK çalıştırır. Sol ve sağ ile kurulum konumunu seçin, FIRE ile kurun. İmzasız yerel uygulamaları yalnız kaynağına güveniyorsanız çalıştırın. Aynı kimlikle yerel yeniden kurulum için önce önceki kopyayı kaldırın. Mağaza imzası ve uygulama özeti açılışta yeniden doğrulanır.

## Yerel doğrulama

ESP-IDF kurulumunu etkinleştirin. Depo kökünde aşağıdaki komutları kullanın. Farklı denemeler için boş çıktı dizini seçin.

```sh
python tools/local_firmware_release.py --output dist/OS154
python tools/local_doom_boards.py dist/doom611
python Doom/tests/run_update_output_tests.py
python tools/local_fpm_usb.py dist/OS154 dist/doom611 dist/USB
python tests/run_display_menu_tests.py
python tests/run_desktop_tests.py
python -m unittest discover -s tests -p test_vga_transition.py
```

Üç OS imajının kalan boşluğu sırasıyla VGA 9456, ILI9341 9632, ILI9488 10128 bayt. Doom için sırasıyla 22912, 22976, 22992 bayt. Sabit bölüm düzenini korumak için OS bileşen günlük eşiği hata düzeyine alındı. Kullanıcı arayüzündeki hata mesajları korunur. Yerel testlerde 138 çıkış ve profil, 80 hedef ve bütünlük kontrolü, 36 kesinti noktası ve 160 çerçeve hareketi sınandı. Fiziksel TV görüntüsü, FPS, güç kaybı, PSRAM ve gerçek kart kurulumu doğrulanmadı.
