# 4×4 KTM yerleşim hesabı — model, doğrulanmadı

**Geometri engeli:** Şartnamedeki Ø4 merkez delik, merkezdeki DRV5055 ve onun bakır pedleriyle fiziksel olarak çakışır. Ayrıca r=3 güney S4 KTM gövdesi/avlusu deliğe girer. Dolayısıyla verilen şartların tamamını sağlayan bir kart gösterilemiyor; aşağıdaki sonuçlar koşullu manyetik modeldir ve bu JSON üretime hazır yerleşim değildir. Eski karttaki SW footprint'inde merkez deliği yoktur; sadece x=±5,08 mm, Ø1,75 pim delikleri bulunur. Ø4 delik korunacaksa analog yer ve S4 şartı yeniden tasarlanmalıdır; çıkarılması da kullanıcı/tasarım kararıdır.

## Konumlar ve 2B kontrol — model, doğrulanmadı

X sağa, Y aşağı; sensör açısı +X'ten +Y'ye hassas eksen; kondansatör açısı uzun kenarın aynı koordinattaki açısıdır. Hassas eksen açısı doğrudan KiCad footprint açısı değildir. Pad 1 konumu yerel Y ekseni belirtilen vektöre, yerel X=(sin(a),−cos(a)) olacak şekilde seçilmiştir; yüz aynalaması ve VDD bacağı KiCad'de doğrulanmalı.

| Sıra | Yüz | KTM dx, dy (mm); eksen | 0603 dx, dy (mm); uzun eksen | VDD–C bakır pad arası (mm) | Durum |
|---|---|---|---|---:|---|
| S1 | F | -0.8, -4.6; 30° | -4.3, -2.8; 0° | 0,613 | KTM ve C engellere göre koşullu uygun |
| S2 | F | -0.6, -4.5; 26° | -3.9, -2.5; 0° | 0,605 | KTM ve C engellere göre koşullu uygun |
| S3 | F | +1.4, -4.3; 166.4° | +1.2, -7.9; 90° | 0,569 | KTM ve C engellere göre koşullu uygun |
| S4 | B | +0.0, +3.0; 90° | -2.7, +3.5; 90° | 0,550 | merkez delik çakışıyor |

S1 ve S2 kaynak konumları DRV/merkez delik engeliyle çakışıyor; 0,1 mm XY ızgarasında, kaynak açı sabit tutularak en yakın ayrık noktalar sırasıyla 0,2 ve 0,1 mm taşındı. S3 için kaynak açı 172° sabitken en yakın nokta (+1,4; −4,2), uzaklık 0,2 mm'dir; tek mıknatıs tipik tetiği 1,619 mm, komşulu K31 tetiği 1,860 mm'dir. Bu seçenek her tuşta S4'ten erken tetik koşulunu sağlamadığı için tabloda S3 açısı 166,4° ve nokta (+1,4; −4,3) seçildi. Bu açıdaki en yakın nokta 0,3 mm uzaktadır; açı sürekli optimize edilmedi. S3 K31 ile en erken S4 arasında yalnız yaklaşık 0,002 mm fark vardır: pratikte güvenilir bir sıralama değildir.

Engel modeli muhafazakâr: DRV ve KTM için SOT-23 avlusunu 3,86 × 3,40 mm sınırlayıcı dikdörtgen, pim/merkez deliklerini çaplarına eşit kare, C için KiCad 0603 avlusunu 2,96 × 1,46 mm dikdörtgen alır; dikdörtgen kesişimi SAT ile denenir. 0603 bakır padleri ve KTM VDD padinin dikdörtgenlerine göre en kısa mesafe gösterilir; bu mesafe iz uzunluğu değildir. C araması 0,1 mm ve 0°/90° ızgarasında, KiCad DRC, gerçek plastik ve montaj toleransı kontrolü yapılmadan gerçekleştirilmiştir. Yalnız yukarıdaki yerel engeller incelendi. Üçüncü parti footprint boyutları ve devre bağlantıları doğrulanmalıdır.

S4 güney seçildi: düzgün simetrik 4×4 dizide kuzeye yansıtma alanları satırlar arasında yansıtır; fark yalnız hangi kenarın daha çok katkı gördüğüdür. Güney ürünle aynı yönü korur, ancak burada delik engeli çözülmüş değildir.

## Tuş başına alanlar ve geçişler — model, doğrulanmadı

Alan mT, derinlik mm. T0 ve B0 tek mıknatıs tipik tetik/bırakma; T ve B tüm komşular boşta iken tipik tetik/bırakma. T geç = 5,0 mT, alan −%5,4 ve komşuların bağımsız stroklarıyla en geç tetik; B erken = 3,1 mT, −%5,4, en az komşu katkısı; B geç = 4,1 mT, +%5,4, en fazla katkı. Erken/geç bırakma, basılmış durumdan yukarı dönerken geçişin basılı konumdan ölçülen derinliğidir. 0,000, eşik zaten boşta aşıldığından bırakma gerçekleşmeyebileceğini belirtir. T ve B geçişleri ilk yükselen eşik kesişimidir.

| Tuş | Komşu | Boş tek | Boş tümü | T0 | T | T geç | B0 | B | B erken | B geç | Takılma min/tip | Yanlış tetik |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| K11 | 3 | 3,459 | 3,743 | 0,749 | 0,563 | 1,132 | 0,114 | 0,000 | 0,000 | 0,118 | evet/evet | yok |
| K12 | 5 | 3,459 | 3,555 | 0,749 | 0,687 | 1,237 | 0,114 | 0,037 | 0,000 | 0,198 | evet/hayır | yok |
| K13 | 5 | 3,459 | 3,555 | 0,749 | 0,687 | 1,237 | 0,114 | 0,037 | 0,000 | 0,198 | evet/hayır | yok |
| K14 | 3 | 3,459 | 3,330 | 0,749 | 0,830 | 1,300 | 0,114 | 0,213 | 0,000 | 0,365 | evet/hayır | yok |
| K21 | 5 | 3,038 | 3,138 | 1,089 | 1,026 | 1,578 | 0,469 | 0,391 | 0,261 | 0,548 | evet/hayır | yok |
| K22 | 8 | 3,038 | 2,825 | 1,089 | 1,219 | 1,744 | 0,469 | 0,628 | 0,509 | 0,669 | hayır/hayır | yok |
| K23 | 8 | 3,038 | 2,825 | 1,089 | 1,219 | 1,744 | 0,469 | 0,628 | 0,509 | 0,669 | hayır/hayır | yok |
| K24 | 5 | 3,038 | 2,544 | 1,089 | 1,383 | 1,819 | 0,469 | 0,826 | 0,617 | 0,864 | hayır/hayır | yok |
| K31 | 5 | 2,887 | 2,455 | 1,227 | 1,486 | 1,925 | 0,608 | 0,921 | 0,703 | 0,977 | hayır/hayır | yok |
| K32 | 8 | 2,887 | 2,724 | 1,227 | 1,327 | 1,853 | 0,608 | 0,730 | 0,599 | 0,790 | hayır/hayır | yok |
| K33 | 8 | 2,887 | 2,724 | 1,227 | 1,327 | 1,853 | 0,608 | 0,730 | 0,599 | 0,790 | hayır/hayır | yok |
| K34 | 5 | 2,887 | 3,112 | 1,227 | 1,084 | 1,643 | 0,608 | 0,431 | 0,284 | 0,635 | evet/hayır | yok |
| K41 | 3 | 2,236 | 2,489 | 1,664 | 1,535 | 1,939 | 1,159 | 0,989 | 0,801 | 1,182 | hayır/hayır | yok |
| K42 | 5 | 2,236 | 2,577 | 1,664 | 1,489 | 1,912 | 1,159 | 0,926 | 0,751 | 1,126 | hayır/hayır | yok |
| K43 | 5 | 2,236 | 2,577 | 1,664 | 1,489 | 1,912 | 1,159 | 0,926 | 0,751 | 1,126 | hayır/hayır | yok |
| K44 | 3 | 2,236 | 2,489 | 1,664 | 1,535 | 1,939 | 1,159 | 0,989 | 0,801 | 1,182 | hayır/hayır | yok |

Takılma min/tip, bütün komşular boşta nominal toplamın sırasıyla 3,1 / 3,6 mT'ye eşit veya yüksek olmasıdır. JSON'da ayrıca +%5,4 ve komşular hareketliyken üst sınır bayrakları bulunur. Yanlış tetik: hedef tuş boşta ve kapalı iken yalnız bir komşunun tüm strok boyunca hareketinde ulaşılan en yüksek toplam ×1,054 ≥ 4,0 mT. Tablo bu konservatif modele göredir; tüm tuşlarda yok, sıfır risk kanıtı değildir. Çoklu komşu hareketinin en kötü toplamı JSON'dadır. En geç tetik ve bırakma sınırları bağımsız komşu hareketleriyle birlikte hesaplandığı için tipik geçişlerle aynı senaryo değildir.

Sıraların en kötü komşu hareketiyle boşta üst alanları (mT): S1: 3,743 · S2: 3,224 · S3: 3,141 · S4: 2,577. Bu ölçüte göre S1 > S2 > S3 > S4; ancak eşik yakınındaki risk ve sıralama ölçüm ve toleranslarla değişebilir. Tekil tuşlar arasında sıra sırası her zaman korunmaz.

## Yöntem ve sınırlar — model, doğrulanmadı

Kaynak `alan.js` sonlu silindir, `birlesik_sonuc.json` §25: Br=1289,365 mT, mıknatıs Ø2,80 × 3,37 mm, boşta alt yüz PCB +5,4884 mm, T=3,9069 mm, ön algılama z=+0,33556 mm ve arka z=−1,93556 mm. Eksen tüm mıknatıslarda aynı, X/Y merkezde; kaynak taramayla aynı işaretli yatay izdüşüm toplanır. Yalnız 8 en yakın komşu (köşe 3, kenar 5, iç 8) dahildir; daha uzak mıknatıslar, montaj varyasyonu ve farklı mıknatıs polariteleri hesaba katılmadı. Komşular bağımsız 161 nokta ile taranır; eşik geçişinde doğrusal ara değer kullanılır. +%5,4 kaynak belirsizlik çarpanıdır; en geç tetik için simetrik −%5,4 varsayımı ayrıca uygulanmıştır, bu bir ölçülmüş garanti aralığı değildir. Eşik 4,0/4,5/5,0 ve 3,1/3,6/4,1 mT. Hassas katman konumu KTM için ödünç alınan varsayımdır; gerçek ölçüm, switch iç boşluğu, termal etki ve özellikle sınırdaki boşta bırakma henüz doğrulanmadı.
