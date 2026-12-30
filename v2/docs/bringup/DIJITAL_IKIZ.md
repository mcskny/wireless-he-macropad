# Rev 2.1 Macropad dijital ikizi

Hedef, belirli bir fiziksel Rev 2.1 klavyenin ve eşleştiği dongle’ın gözlenebilir davranışını aynı firmware ile yeniden üretmek. Fiziksel örneğe kimlik verilir. PCB revizyonu, takılı bileşenler, firmware ELF özeti, emülatör sürümü ve kalibrasyon profili her ölçümle saklanır. Birden fazla kart ölçülürse üretim farkları ayrı profillerde tutulur.

## Ölçüm sırası

| Aşama | Fiziksel deney | Emülatörle karşılaştırma |
|---|---|---|
| 1. CH585M referansı | Geliştirme kartında kontrollü GPIO kenarıyla WFI beklemesini sonlandır. Kesme işleyicisinin başında boş bir çıkış pinini değiştir. İki kenarı aynı lojik analizör kaydında ölç. | Aynı ELF ve girişle VCD al. Girişten çıkışa gecikmenin ortancasını, yüzde 99 değerini, en büyük farkı ve kaç olayın kaçırıldığını raporla. Farklı kesme fazlarında tekrarla. |
| 2. Rev 2.1 tuşları | 12 tuşu konumu ölçülebilen bir düzenekle basıp bırak. Yol, analog Hall gerilimi, ham ADC ve KTM geçişini kaydet. | Her tuş için basış ve bırakış eğrilerini çıkar. Mevcut 1,66 / 1,16 mm varsayımlarını ölçümle karşılaştır. Ayrı basışlarda tahmin hatasını mm ve ADC sayımıyla ölç. |
| 3. Kart zamanlaması ve USB | Aynı basışta PB0 uyanma hattını, PB5/PB6 tarama sinyallerini ve ilk HID raporunu kaydet. PB10 RGB için bilinen bir renk dizisi gönder. | Kenar sırası, HID baytları, RGB renkleri ve darbe sürelerini karşılaştır. USB host zaman damgası kullanılıyorsa host gecikmesini ayrıca belirt. |
| 4. Güç | Pil hattında boşta, tarama, uyku, uyanış ve RGB açıkken akım dalga şeklini ölç. USB beslemesini ve LED ayarını kaydet. | Tam kart akımını ve olay başına enerjiyi karşılaştır. Çekirdeğin tahmini çip akımını ayrı göster. |
| 5. Kablosuz bağlantı | Rev 2.1 ve dongle arasında sıra numaralı raporlarla teslim, tekrar iletim, kayıp ve yeniden bağlanmayı ölç. Mesafe, kanal ve ortamı kaydet. | Aynı girişlerle alınan rapor sırasını ve gecikme dağılımını karşılaştır. RF ortamı için doğrulanan koşulları profile ekle. |

## Kabul ve tekrar oynatma

Her senaryonun girdisini, saat kaynağını, tetik noktasını ve ölçü aletinin çözünürlüğünü kaydet. Dijital raporlar için beklenen baytlar ve olay sırası belirlenir. Analog, zamanlama ve güç ölçümleri için toleranslar deneyden önce ürün gereksinimi ve ölçüm belirsizliğine göre yazılır. Modeli ayarlarken kullanılan kayıtlarla kabul kayıtlarını ayrı tut. Sonraki emülatör değişikliklerinde aynı kabul girdilerini otomatik tekrar oynat.

İlk teslim, fiziksel ve sanal WFI deneyinin iki izi ve karşılaştırma sonucudur. Fiziksel referans henüz alınmadı. Bugünkü 1× hız ve yazılım testleri, emülatör içinde doğrulanmış sonuçlardır.
