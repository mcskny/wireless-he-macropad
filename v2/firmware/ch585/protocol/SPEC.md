# CH585 kablosuz protokol taslağı

Bu sürüm, eski ESP-NOW biçimleriyle tel uyumlu değildir. `ref/sensor_v3.h` sensör istatistikleri, `light_sync.h` dört adet 7 baytlık ışık profili ve saat, `light_control.h` işlemler ve `app_presence.h` uygulama varlığı için örnek anlambilim sağlar. Bunların tüm alanları hızlı pakete sığmaz; Studio/vendor kanalına ve kontrol çerçevelerine taşınmalıdır. Bu belge radyo sürücüsü, eşleştirme ve USB yapılandırmasının uygulandığını iddia etmez. Çok baytlı sayılar little-endian'dır.

## Hızlı yukarı yön

Her 125 µs'de 7 bayt: `[seq:1][tuş:2][slot:4]`. `seq` her gönderim fırsatında, paket kaybolsa da, modulo 256 artar. Tuş alanı bit 0–11 fiziksel tuşlar, bit 12 layer tuşu, bit 13 enkoder düğmesi, bit 14–15 sıfırdır. Bu ham durum host HID tuş kodu değildir; dongle profil eşlemesini uygular. Her pakette güncel tam durum bulunur; kayıp, sonraki başarılı pakette düzelir.

| seq & 7 | Slot içeriği |
|---|---|
| 0, 4, 7 | joystick: X, Y, Z, Rz, sırasıyla işaretli 8 bit, -127..127, merkez 0; -128 ayrılmış |
| 1 | telemetri: tuş konumları 0–3, 8 bit |
| 2 | telemetri: tuş konumları 4–7 |
| 3 | telemetri: tuş konumları 8–11 |
| 5 | pil/durum: yüzde 0–100 veya 255 bilinmiyor; bayraklar (bit 0 şarj, bit 1 USB, diğerleri sıfır); 2 bayt mV (0 bilinmiyor) |
| 6 | enkoder: işaretli 16 bit little-endian delta; son iki bayt sıfır |

Telemetri gönderici 1. parçadan önce 12 değeri tek bir anlık görüntü olarak dondurur ve 1–3 yuvalarında aynısını kullanır. Alıcı yalnız sırasıyla ardışık seq değerli 1, 2, 3 parçalarını birleştirir; eksik, tekrar, sıra dışı veya araya giren paket diziyi iptal eder. Yeniden başlangıç bir sonraki 1. parçadır. Bu kural `packet.c` içinde uygulanır; kod çözücüye alınan her hızlı paket sırayla verilmelidir. 256 etrafında da 8 yuvalı döngü korunur. Tek yön gecikmesi veya tekrarların 256 paket (32 ms) sonrasına taşınmaması ve bağlantı kesilince alıcı durumunun sıfırlanması gerekir; aksi halde 8 bit seq eski paketi ayıramaz. Joystick 3 kHz, pil ve enkoder 1 kHz, tam telemetri 1 kHz nominaldir. Enkoder bağıl olduğundan kaybolan delta salt sonraki durumla düzeltilemez; güvenilir sayım gerekiyorsa aşağıdaki onaylı aktarım kullanılmalıdır.

## Radyo bütçesi

WCH'nin 4 bayt paket başlığını ve verilen 251 bayt sınırını esas alıyoruz. 2M için sadece hesap varsayımı: 2 B preamble + 4 B access address + 4 B WCH başlık + 7 B veri + 3 B radyo CRC = 20 B = 160 bit = **80 µs**. Preamble/access address/CRC uzunlukları ve bunların WCH başlığıyla örtüşüp örtüşmediği, turnaround ve ACK mekanizması kullanılan WCH SDK/radyo ayarları ve ölçümle doğrulanmalıdır; bu BLE paket biçiminin otomatik olarak WCH biçimi olduğu anlamına gelmez. Başlık bu alanları içeriyorsa veya farklı uzunluk kullanılırsa süreyi yeniden hesaplayın.

ACK'siz 125 − 80 = 45 µs radyo hazırlığı, saat toleransı, kanal koruması ve olası karşı yön için kalır. Varsayımsal boş ACK aynı 2+4+4+0+3=13 B ile 52 µs sürer: 80+52=132 µs, yön değiştirme dahil edilmeden bile 125 µs'yi aşar. Dolayısıyla bu varsayımlarla her hızlı pakete ACK ve 8 kHz garanti edilemez. ACK payload daha da uzatır. Daha kısa gerçek ACK biçimi ve turnaround ölçülmeden vaat edilmez; bütçe `T_up + T_turn + T_ack + guard <= 125 µs` olmalıdır. 1M'de varsayımsal yukarı paket 160 µs olup 8 kHz tek radyo fırsatına sığmaz. Radyo CRC etkinse hızlı pakete ek uygulama CRC'si eklemek genellikle gereksiz airtime harcar; radyo CRC uygulama belleği hatalarını, yanlış eşleşmeyi veya saldırıyı engellemez. Kritik yapılandırmada uçtan uca CRC ve kimlik doğrulama ayrıca değerlendirilmelidir.

## Kontrol ve güvenilirlik

Karşı yön çerçevesi önerisi: `[version=1:1][type:1][transaction_id:2 LE][length:1][data:length]`, en fazla 246 veri baytı ve toplam en fazla 251 bayt. Türler: 1 ışık profili (profil indeksi + 7 profil baytı), 2 aktif katman (1 bayt), 3 Studio komutu (op + op verisi), 4 profil yazma parçası (profil ID, toplam uzunluk u16, ofset u16, parça verisi), 5 uygulama sonucu (transaction_id ile ilişkili durum). Profil verisinin biçimi/sınırları ürün şemasında sürümlenmelidir. Her parça sınır ve toplam uzunluk doğrulamasından geçer; yalnız tüm parçalar ve tüm nesne CRC-32 doğrulanınca atomik etkinleştirilir. transaction_id tekrarları aynı sonucu döndürür, flash'a tekrar yazmaz. Kimlik doğrulama ve eşleştirme bu taslağın dışındadır; CRC güvenlik sağlamaz.

ACK payload desteklenir ve ölçülen bütçeye sığarsa küçük kontrol parçaları seçilmiş hızlı paketlerin ACK'sine konabilir; yukarıdaki örnek bütçede bu mümkün değildir. Genel çözüm: seyrek planlı ayrı çift yönlü zaman dilimi ayır, o fırsatta hızlı aktarımı atla; iki uç rezervasyon takvimini önceden bilir. Büyük çerçeveleri parçalara böl, yukarı yön tuş durumu için sonraki fırsatı önceliklendir. Boş dönemlerde daha fazla dilim ayrılabilir. Atlanan fırsatta seq yine artar; bu nedenle 8 kHz kesintisiz radyo teslimi kontrol trafiğiyle garanti edilmez. Saat kayması, çakışma, kanal atlama ve maksimum kontrol dilimi gerçek SDK ölçümleriyle belirlenmelidir.

Hızlı durum paketini yeniden gönderme: eski durum yerine güncel durum gönder; seq boşluğu kayıp sayacını artırır. Seq farkı 1..127 ileri kabul edilebilir; 0 tekrar, 128 belirsiz, 129..255 eski olarak işlenir; 127'den fazla fırsat sessizliğinde bağlantı yeniden eşzamanlanmalıdır. Kaybolan kısa basma/bırakma iki örnek arasında tamamen oluşursa kurtarılamaz. Enkoder için onaylı modda delta, benzersiz işlem numarasıyla biriktirilir; uygulama onayı gelince sıfırlanır, yinelenen numara ikinci kez uygulanmaz. Onaysız modda kayıp delta açıkça kaybolur. Kontrol için zaman aşımında aynı transaction_id ile sınırlı tekrar, üstel geri çekilme ve başarısızlık bildirimi kullanılır; kontrol başarısını radyo ACK'si değil uygulama sonucu belirtir. Bağlantı kesilince makul zaman aşımında HID durumları serbest bırakılır; kesin eşikler entegrasyonda belirlenir.

## BLE ve USB

BLE'de aynı mantıksal tuş/slot ve kontrol şeması kullanılabilir; bağlantı aralığı ve olay başına paket sınırı nedeniyle 125 µs güncelleme veya 8 kHz BLE aktarımı vaat edilmez. Birden fazla örnek ancak MTU/bağlantı parametreleri izin verirse paketlenir, en güncel durum önceliklidir; kontrol onayı ve kopma davranışı aynıdır. BLE GATT/HID servisleri, güvenlik ve parçalama bağlantı yapılandırmasına bağlıdır.

`hid_descriptors.h` dört ayrı HID arayüzü önerir: klavye, consumer, gamepad ve vendor. Her biri Report ID kullanmaz; Windows/macOS standart sınıf sürücüleriyle ayrık üst düzey koleksiyonları daha kolay ayırt eder, vendor uygulaması kendi arayüzünü açar. Tek arayüzde ID'ler ve daha az endpoint mümkündür ancak arayüz/OS erişimi ve rapor zamanlaması daha karmaşıktır. Bu örnek boot klavye değildir. HS interrupt IN `bInterval=1` 125 µs anlamındadır; HID tanımlayıcıları tek başına USB HS yapılandırmasını oluşturmaz. FS'de aynı değer 1 ms'dir; HS desteği ve yeterli endpoint donanımı doğrulanmalıdır.

Her poll dolu rapor varsayımıyla IN: klavye 16 B = 128 kB/s, consumer 2 B = 16 kB/s, gamepad 8 B = 64 kB/s, vendor 64 B = 512 kB/s; toplam 720 kB/s. Vendor OUT 64 B = 512 kB/s ekleyebilir. Bunlar uygulama verisidir, USB token/handshake/bit stuffing dahil değildir; boş endpoint NAK dönebilir. Pratikte consumer ve vendor sadece değişimde veya gerektiğinde, gamepad mevcut örnek hızında yollanır; 8 kHz USB poll, 8 kHz yeni radyo verisi garantisi değildir. Endpoint yapılandırması ve gerçek host davranışı ayrıca test edilmelidir.
