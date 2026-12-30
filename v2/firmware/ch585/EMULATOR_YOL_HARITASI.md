# CH585M emülatörü — genel istek listesi

Bu liste **yalnız çip seviyesinde**. Emülatörün hangi kartta, hangi üründe kullanılacağını bilmesi gerekmiyor. Kartlar ve çevre devreler kullanıcı tarafında, emülatörün açık API'si üzerine kurulacak.
İlke: emülatör gerçek bir CH585M çipi gibi davransın. Dış dünya (pinlere bağlı devreler, radyo karşı tarafı, USB/BLE ana makinesi) dışarıdan takılabilir olsun. Belgede olmayan davranışlar `ASSUMPTIONS.md`'ye gerekçesiyle yazılsın.

## 1. Dış devre takma arayüzü (en önemli)
- **Pin olayı geri çağırması:** herhangi bir GPIO'nun çıkış seviyesi, yönü ya da çekme direnci değişince dış koda haber verilsin (zaman damgasıyla). Böylece bit-bang protokoller (kaydırma yazmacı, tek telli LED protokolleri, özel seri hatlar) dışarıda modellenebilir.
- **Dışarıdan sürme:** pinler ve ADC girişleri komut arasında, anlık değiştirilebilsin (zaten var; geri çağırma içinden de çağrılabilsin).
- **Zaman geri çağırması:** dış koda belirli bir emülasyon zamanında çağrı ("200 µs sonra beni uyandır") — dış devrelerin kendi zamanlaması için.
- **Analog pin modeli:** pin başına kaynak direnci / yük (isteğe bağlı) ve çıkış sürülen pinin gerilimi (sürme gücü 5 mA/20 mA ayarına göre basit model).
- **Proje veya karta özel kod emülatörün çekirdeğinde olmasın.** Var olan kart profilleri ayrı bir örnek/eklenti katmanına taşınabilir; çekirdek API genel kalsın.

## 2. Çok çipli benzetim
- Aynı süreçte birden fazla CH585M makinesi, ortak zaman ekseninde senkron adımlansın.
- Makineler arasında **sanal 2,4 GHz ortamı**: kütüphanenin RF API'si (`wchrf.h` gönderme/alma, bağlama/eşleştirme, 1–8 kHz çalışma modları ve geri çağırmaları) bir makinenin gönderdiğini diğerinin alma yoluna iletsin.
  - Ortam ayarları: paket kaybı oranı, gecikme, titreşim, kanal başına parazit, bağlantı kopması olayları.
- Makineler arası GPIO/UART kabloları bağlanabilsin (iki çipin UART'ı birbirine).

## 3. BLE karşı tarafı
- Sanal merkez cihaz:
  - tara → bağlan → eşleş/bağla (bağlama bilgisi çipin flaşına yazılsın) → GATT/HID raporlarını oku → bağlantıyı kopar → yeniden bağlan
  - bağlantı parametresi değişimi
- TMOS zamanlayıcılarının ve kütüphanenin uyku yönetiminin (`LowPower_*`) çip uyku modlarıyla doğru etkileşimi.
- Zaman damgalı olay ve rapor kaydı.

## 4. Güç, reset ve flaş
- Zamanlı olaylar:
  - pin reset
  - besleme kesme/geri verme (SRAM silinsin, saklama ayarlarına uygun)
  - besleme gerilimi değişimi (VDD; BOR/LVR eşikleri ve reset)
  - watchdog reset'i
- Reset nedeni yazmacı her durumda doğru olsun.
- **Flaş kalıcılığı:** kod flaşı ve DataFlash içeriği dosyaya yazılıp okunabilsin (`--flash-in` / `--flash-out`).
- **Yazma/silme ortasında besleme kesme** olayı; yarım kalmış sayfanın gerçekçi durumu (belirsiz/silinmiş).
- Çip akım tahmini: mod başına mevcut; ayrıca çevre birimi başına katkı (ADC, USB PHY, RF açıkken) ayrı raporlansın.
- **Uykuda zaman atlama:** çip uykudayken bir sonraki uyanma olayına kadar komut çalıştırmadan ilerlesin; saatlik senaryolar hızlı koşsun.

## 5. Zamanlama ve doğruluk ayarları (sonradan gerçek çiple kalibrasyon için)
- Zamanlama modeli dosyadan:
  - flaştan çalıştırma bekleme durumları, `__HIGH_CODE` (RAM) ile flaş farkı
  - dallanma cezası, yükleme/saklama ek döngüleri
  - kesme giriş/çıkış gecikmesi
  - DMA bus paylaşımı
  - Varsayılan şimdiki gibi kalabilir.
- ADC için kanal ve kazanç başına ölçüm eğrisi tablosu dosyadan (doğrusallık, ofset, kazanç hatası); örnekleme süresine bağlı yerleşme hatası (kaynak direnci yüksekse).
- Çip akım tablosu dosyadan.
- **Fark testi kolaylığı:** UART/USB/GPIO çıktılarının sabit, makinece okunur biçimi; böylece aynı program gerçek çipte ve emülatörde çalıştırılıp karşılaştırılabilir.

## 6. Araçlar
- `--json` ile tüm çıktı makinece okunur.
- VCD dalga biçimi (seçilen pinler ve iç olaylar: kesmeler, DMA, USB işlemleri).
- ELF sembollerine göre profil: fonksiyon ve kesme başına süre, en uzun kesme, en derin yığın ve taşma uyarısı.
- Emülasyon hızı (gerçek zamana oran) çıktıda.
- Rust kütüphanesi olarak kullanım: dış projeler `ch585-core`'u path bağımlılığıyla kullanacak; açık API'nin (makine, pin, ADC, USB host, BLE merkez, RF ortam, geri çağırmalar) belgeli ve kararlı olması.

## Kabul
Her madde için Rust testi, CLI örneği (uygunsa) ve `ASSUMPTIONS.md` notu. Mevcut testler bozulmasın, `UnknownMMIO=[]`.
