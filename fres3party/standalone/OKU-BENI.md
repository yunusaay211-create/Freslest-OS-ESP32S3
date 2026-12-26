# Fres3Party · Bağımsız sunucu

Bu paket Windows x64 için Node.js ve Caddy içerir. Yerel kullanımda ek kurulum gerekmez. Mağaza hesabı, yayın yetkileri, uygulamalar ve imza anahtarı senin sunucunda saklanır. İşletim sisteminin Wi-Fi Update hizmeti ayrıdır. Bu sunucu işletim sistemi güncellemesi yayımlamaz.

## İlk çalıştırma

1. ZIP'i yazma iznin olan kalıcı bir klasöre tamamen çıkar. **BASLAT.cmd** dosyasını çalıştır.
2. İlk çalıştırmada **yunusaay211** hesabı için 12–128 karakterlik bir parola yaz. Enter'a basıp parolayı tekrarla. Yazdığın karakterlerin görünmemesi normal.
3. Tarayıcı kendiliğinden açılmazsa aynı bilgisayardan [yerel mağazaya](http://127.0.0.1:8787) gir. Sunucu penceresi açık kalmalı.
4. İlk açılışta Card Craft v1 içe aktarılır ve sunucunun kendi anahtarıyla imzalanır. Sonraki açılışlarda eski verilerinin üzerine yazılmaz.
5. **Publish an app → Sign in** yoluyla giriş yap. Diğer yayıncılar **Create account** ile kendi hesaplarını açar. Uygulama aramak ve indirmek için hesap gerekmez.

## ESP32-S3 bağlantısı

Karta Freslest OS 1.5.8 yükle. 1.5.3 yüklüyse doğru ekran profiline ait USB OS güncellemesi yeterlidir. VGA için OSVGA.ZIP, ILI9341 için OS41.ZIP, ILI9488 için OS88.ZIP kullan. Doom'u veya pin ayarlarını yeniden yüklemen gerekmez.

1. Kartta **Fres3Party → USB → Enable USB transfer** seç. USB ekranı otomatik açılmışsa doğrudan USB aktarımını etkinleştir. Yeniden başlayınca aynı ekrana dön. İleride USB ekranına katalogdan FIRE ve SOL tuşlarıyla ulaşabilirsin.
2. Kartın native USB/OTG bağlantısını veri kablosuyla bilgisayara tak. Edge veya Chrome üzerinden mağazada **Device manager → Connect device → Link store** seç.
3. Kartta gösterilen adresi ve 16 karakterlik mağaza anahtarını sunucu penceresindeki değerlerle karşılaştır. Eşleşiyorsa bir saniye bekleyip 60 saniye içinde karttaki fiziksel OK tuşuna bas. BACK işlemi iptal eder.
4. Kart yeniden başlayınca tarayıcıdan tekrar bağlan. **App details → Install on device** ile kurulum yap. Yerel modda mağaza bağlantısı USB olarak görünür. İnternet moduna geçtiğinde aynı adımlarla HTTPS adresini kaydet. İlk eşleştirme sonrasında Wi-Fi üzerinden katalog için kablo gerekmez.

Eski mağazadan yüklenen kartlar eski imza anahtarıyla okunabilir. Başka bir mağazanın imzası yeni uygulama kurma yetkisi vermez. Fabrika sıfırlaması mağaza bağlantısını siler. GPIO düzenleme yalnızca tam OS kurulumunda Installer içindedir.

## Alan adınla internete açma

Bu adım isteğe bağlıdır. Yerel mod yalnızca sunucu bilgisayarında açılır. İnternet modunda katalog ve hesap kaydı herkese açılır. Bilgisayar ve sunucu çalıştığı sürece yayın devam eder.

1. Denetimindeki bir alan adı veya alt alan adı kullan. DNS kaydını sunucuya yönlendir. 80 ve 443 numaralı TCP bağlantılarının doğru sunucuya erişmesi gerekir. 8787 yalnızca yerel uygulama bağlantısıdır. CGNAT arkasındaysan dışarıdan ulaşılabilen bir sunucu veya kendi HTTPS ters vekilini kullan.
2. Yerel sunucuyu Ctrl+C ile durdur. **INTERNET.cmd** dosyasını çalıştır. Alan adını gir ve paylaşım kararını EVET yazarak onayla. Caddy HTTPS sertifikasını almayı deneyecek. Adres açılmıyorsa sunucu konsolundaki DNS ve sertifika uyarılarına bak.
3. Başka bir ağdan HTTPS adresini kontrol et. ESP32'deki bağlantıyı bu adresle yenile. Eşleştirme, internet yayınının başarılı olduğunu tek başına doğrulamaz.

Kendi ters vekilini kullanıyorsan server.json içindeki publicOrigin değerine yalnız HTTPS kök adresini yaz. Alan adı ve port dışında yol ekleme. Caddyfile.example örneğindeki adı değiştir. Normal başlatma komutunu kullan. Uygulama 127.0.0.1 üzerinde çalışır. Vekil sunucu gerçek Host değerini korumalı, X-Forwarded-Proto için https ve X-Real-IP için bağlantı adresini atamalı. [Caddy HTTPS belgeleri](https://caddyserver.com/docs/automatic-https)

## Yayıncılar ve veriler

- Normal hesap bir uygulama veya yeni sürüm yayımladıktan sonra yedi gün bekler. Yönetici ve izin verdiği hesaplar için bu sınır yoktur.
- Yayıncı kendi panelindeki Publisher ID değerini sana iletir. **Manage unlimited publishers** bölümünden izin ver veya kaldır. Yalnızca yönetici bu yetkiyi değiştirebilir.
- Eski servisin kullanıcı oturumları veya hesapları aktarılmadı. Başlangıç kataloğu yeni sunucunun yöneticisine aittir.
- **YEDEKLE.cmd** tek bir SQLite yedeği oluşturur. Bu dosya özel imza anahtarını, hesap verilerini ve oturumları içerir. Sunucu klasörünü veya yedeği başkalarına gönderme. Dağıtım için boş, orijinal ZIP'i kullan.
- Taşırken sunucuyu kapatıp store-data klasörünün tamamını ve server.json dosyasını yeni sunucuya taşı. Bir yedeği geri almak için sunucuyu kapat, eski store-data klasörünü ayrı bir yerde sakla ve yeni bir store-data klasörü oluştur. Yedek dosyasını içine store.sqlite adıyla kopyala.
- **PAROLA_SIFIRLA.cmd** yerel yönetici parolasını yeniler ve onun önceki oturumlarını kapatır. Sunucu klasörüne erişimi sınırla.
- Linux üzerinde Node.js 24 ile `node start.mjs` çalıştır. Hazır katalog modülü pakette bulunur. Yedek için `node start.mjs --backup`, parola yenilemek için `node start.mjs --reset-owner` kullan. İnternet modu için sistemde Caddy kurulu olmalı ve `node start.mjs --public` komutu kullanılmalı.
