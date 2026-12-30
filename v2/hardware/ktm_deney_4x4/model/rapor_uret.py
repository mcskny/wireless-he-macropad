import json,pathlib
p=pathlib.Path(__file__).resolve().parent; d=json.loads((p/'tus_tahmin.json').read_text())['tuslar']; l=json.loads((p/'yerlesim.json').read_text())['sira']
f=lambda v:'—' if v is None else f'{v:.3f}'.replace('.',',')
s='''# 4×4 KTM yerleşim hesabı — model, doğrulanmadı

**Geometri engeli:** Şartnamedeki Ø4 merkez delik, merkezdeki DRV5055 ve onun bakır pedleriyle fiziksel olarak çakışır. Ayrıca r=3 güney S4 KTM gövdesi/avlusu deliğe girer. Dolayısıyla verilen şartların tamamını sağlayan bir kart gösterilemiyor; aşağıdaki sonuçlar koşullu manyetik modeldir ve bu JSON üretime hazır yerleşim değildir. Eski karttaki SW footprint'inde merkez deliği yoktur; sadece x=±5,08 mm, Ø1,75 pim delikleri bulunur. Ø4 delik korunacaksa analog yer ve S4 şartı yeniden tasarlanmalıdır; çıkarılması da kullanıcı/tasarım kararıdır.

## Konumlar ve 2B kontrol — model, doğrulanmadı

X sağa, Y aşağı; sensör açısı +X'ten +Y'ye hassas eksen; kondansatör açısı uzun kenarın aynı koordinattaki açısıdır. Hassas eksen açısı doğrudan KiCad footprint açısı değildir. Pad 1 konumu yerel Y ekseni belirtilen vektöre, yerel X=(sin(a),−cos(a)) olacak şekilde seçilmiştir; yüz aynalaması ve VDD bacağı KiCad'de doğrulanmalı.

| Sıra | Yüz | KTM dx, dy (mm); eksen | 0603 dx, dy (mm); uzun eksen | VDD–C bakır pad arası (mm) | Durum |
|---|---|---|---|---:|---|
'''
for x in l:
 c=x['dekuplaj']; s+=f"| {x['sira']} | {x['yuz']} | {x['dx']:+.1f}, {x['dy']:+.1f}; {x['aci_derece']}° | {c['dx']:+.1f}, {c['dy']:+.1f}; {c['aci_derece']}° | {f(c['gap'])} | "+('merkez delik çakışıyor' if x['sira']=='S4' else 'KTM ve C engellere göre koşullu uygun')+' |\n'
s+='''
S1 ve S2 kaynak konumları DRV/merkez delik engeliyle çakışıyor; 0,1 mm XY ızgarasında, kaynak açı sabit tutularak en yakın ayrık noktalar sırasıyla 0,2 ve 0,1 mm taşındı. S3 için kaynak açı 172° sabitken en yakın nokta (+1,4; −4,2), uzaklık 0,2 mm'dir; tek mıknatıs tipik tetiği 1,619 mm, komşulu K31 tetiği 1,860 mm'dir. Bu seçenek her tuşta S4'ten erken tetik koşulunu sağlamadığı için tabloda S3 açısı 166,4° ve nokta (+1,4; −4,3) seçildi. Bu açıdaki en yakın nokta 0,3 mm uzaktadır; açı sürekli optimize edilmedi. S3 K31 ile en erken S4 arasında yalnız yaklaşık 0,002 mm fark vardır: pratikte güvenilir bir sıralama değildir.

Engel modeli muhafazakâr: DRV ve KTM için SOT-23 avlusunu 3,86 × 3,40 mm sınırlayıcı dikdörtgen, pim/merkez deliklerini çaplarına eşit kare, C için KiCad 0603 avlusunu 2,96 × 1,46 mm dikdörtgen alır; dikdörtgen kesişimi SAT ile denenir. 0603 bakır padleri ve KTM VDD padinin dikdörtgenlerine göre en kısa mesafe gösterilir; bu mesafe iz uzunluğu değildir. C araması 0,1 mm ve 0°/90° ızgarasında, KiCad DRC, gerçek plastik ve montaj toleransı kontrolü yapılmadan gerçekleştirilmiştir. Yalnız yukarıdaki yerel engeller incelendi. Üçüncü parti footprint boyutları ve devre bağlantıları doğrulanmalıdır.

S4 güney seçildi: düzgün simetrik 4×4 dizide kuzeye yansıtma alanları satırlar arasında yansıtır; fark yalnız hangi kenarın daha çok katkı gördüğüdür. Güney ürünle aynı yönü korur, ancak burada delik engeli çözülmüş değildir.

## Tuş başına alanlar ve geçişler — model, doğrulanmadı

Alan mT, derinlik mm. T0 ve B0 tek mıknatıs tipik tetik/bırakma; T ve B tüm komşular boşta iken tipik tetik/bırakma. T geç = 5,0 mT, alan −%5,4 ve komşuların bağımsız stroklarıyla en geç tetik; B erken = 3,1 mT, −%5,4, en az komşu katkısı; B geç = 4,1 mT, +%5,4, en fazla katkı. Erken/geç bırakma, basılmış durumdan yukarı dönerken geçişin basılı konumdan ölçülen derinliğidir. 0,000, eşik zaten boşta aşıldığından bırakma gerçekleşmeyebileceğini belirtir. T ve B geçişleri ilk yükselen eşik kesişimidir.

| Tuş | Komşu | Boş tek | Boş tümü | T0 | T | T geç | B0 | B | B erken | B geç | Takılma min/tip | Yanlış tetik |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
'''
for x in d:
 risk=('evet' if x['takili_bos_min'] else 'hayır')+'/'+('evet' if x['takili_bos_tip'] else 'hayır')
 vals=[x[k] for k in ['bos_tek_mT','bos_komsulu_mT','tetik_tek_tip_mm','tetik_komsulu_tip_mm','tetik_en_gec_mm','birakma_tek_tip_mm','birakma_komsulu_tip_mm','birakma_en_erken_mm','birakma_en_gec_mm']]
 s+=f"| {x['tus']} | {x['komsu_sayisi']} | "+' | '.join(map(f,vals))+f" | {risk} | "+('var' if x['yanlis_tetik_en_kotu'] else 'yok')+' |\n'
s+='''
Takılma min/tip, bütün komşular boşta nominal toplamın sırasıyla 3,1 / 3,6 mT'ye eşit veya yüksek olmasıdır. JSON'da ayrıca +%5,4 ve komşular hareketliyken üst sınır bayrakları bulunur. Yanlış tetik: hedef tuş boşta ve kapalı iken yalnız bir komşunun tüm strok boyunca hareketinde ulaşılan en yüksek toplam ×1,054 ≥ 4,0 mT. Tablo bu konservatif modele göredir; tüm tuşlarda yok, sıfır risk kanıtı değildir. Çoklu komşu hareketinin en kötü toplamı JSON'dadır. En geç tetik ve bırakma sınırları bağımsız komşu hareketleriyle birlikte hesaplandığı için tipik geçişlerle aynı senaryo değildir.

Sıraların en kötü komşu hareketiyle boşta üst alanları (mT): '''
s+= ' · '.join(f"S{i+1}: {f(max(x['bos_komsulu_ust_mT'] for x in d if x['tus'][1]==str(i+1)))}" for i in range(4))+'''. Bu ölçüte göre S1 > S2 > S3 > S4; ancak eşik yakınındaki risk ve sıralama ölçüm ve toleranslarla değişebilir. Tekil tuşlar arasında sıra sırası her zaman korunmaz.

## Yöntem ve sınırlar — model, doğrulanmadı

Kaynak `alan.js` sonlu silindir, `birlesik_sonuc.json` §25: Br=1289,365 mT, mıknatıs Ø2,80 × 3,37 mm, boşta alt yüz PCB +5,4884 mm, T=3,9069 mm, ön algılama z=+0,33556 mm ve arka z=−1,93556 mm. Eksen tüm mıknatıslarda aynı, X/Y merkezde; kaynak taramayla aynı işaretli yatay izdüşüm toplanır. Yalnız 8 en yakın komşu (köşe 3, kenar 5, iç 8) dahildir; daha uzak mıknatıslar, montaj varyasyonu ve farklı mıknatıs polariteleri hesaba katılmadı. Komşular bağımsız 161 nokta ile taranır; eşik geçişinde doğrusal ara değer kullanılır. +%5,4 kaynak belirsizlik çarpanıdır; en geç tetik için simetrik −%5,4 varsayımı ayrıca uygulanmıştır, bu bir ölçülmüş garanti aralığı değildir. Eşik 4,0/4,5/5,0 ve 3,1/3,6/4,1 mT. Hassas katman konumu KTM için ödünç alınan varsayımdır; gerçek ölçüm, switch iç boşluğu, termal etki ve özellikle sınırdaki boşta bırakma henüz doğrulanmadı.
'''
(p/'RAPOR.md').write_text(s)
