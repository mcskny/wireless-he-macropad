# Rev 2.1 · KTM1301TA ön yüz yerleşimi

0,50 mm tipik tetik manyetik olarak mümkün; en elverişli iç bölge ön yüzdeki merkezî DRV5055 ile çakışıyor. On iki tuşta aynı yerleşimi kullanma koşuluyla taranan en yakın aday 0,621 mm. Bu nokta bırakma sınırında ve üretim önerisi olarak doğrulanmadı.

| Ölçüt | Merkezden X, Y (mm) | Hassas eksen | Tipik tetik / bırakma (mm) | Tek mıknatıs boşta (mT) | Komşular dahil en yüksek boşta (mT) |
|---|---|---:|---:|---:|---:|
| Tipik eşikle en yakın | −0,8; −4,4 | 30° | 0,621 / 0,013 | 3,583 | 3,917 |
| Tek mıknatıs boşta < 3,1 mT | −0,6; −4,4 | 26° | 1,017 / 0,413 | 3,090 | 3,425 |
| Komşular ve boşta +%5,4 alan ile < 3,1 mT | +1,4; −4,0 | 172° | 1,411 / 0,833 | 2,609 | 2,936 |

X sağa, Y aşağıya (KiCad üst görünüşü). Açı +X'ten +Y'ye doğru, paketin 1–2 bacak sırası boyunca ölçülür. Üçüncü adayda en yüksek boşta alan 1,054 ile çarpılınca 3,095 mT olur; kalan 0,005 mT pay yerleşim hatasını karşılamaz. Eşik uçları ve diğer 11 tuşun konumları hesaba katıldığında, nominal mıknatısla tetik bu adayda 0,89–1,93 mm arasında. Bunlar ölçülmüş dağılımlar değildir.

## Model ve tekrarlama

- Ölçüme uydurulmuş sonlu silindir modeli ve alan fonksiyonu kardeş Tubitak-Hall-power-management projesinden okunur. Mıknatıs Ø2,80 × 3,37 mm, Br 1289 mT, boşta alt yüz PCB'den 5,488 mm, yol 3,907 mm. KTM algılama katmanı PCB'den 0,336 mm varsayıldı. Mıknatıs ekseni switch merkezinde kabul edildi. Arka yüz r=3 mm kontrolü 1,664 mm.
- Her iki eksende ±9,4 mm, 0,2 mm adım, 0–178° arası 2° adım; strok boyunca 81 örnek ve eşik geçişinde doğrusal ara değer. Açı alanın yatay bileşeninin izdüşümünü değiştirir. Nominal tetik ve bırakma için 4,5 ve 3,6 mT kullanılır. 12 ön yüz yerleşimine ortak bir ofset aranır. KiCad avluları, delikler ve kart sınırı 2B kontrol edilir. Eğik veya düzensiz engellerin eksenel kutusu gerçek engelden daha büyük olabilir.
- Komşuların işaretli alanları toplanır; her komşunun taranan strok boyunca alt ve üst katkısı ayrı alınır. Tüm mıknatıslar aynı kutup yönünde varsayıldı. Tablodaki tipik yol tek mıknatıs içindir.
- Engelsiz ek kontrolde tüm eksen açılarına izin verip yarıçap 0,01 mm adımla tarandı. Boşta 3,6 mT sınırıyla 0,5 mm basışta en çok 4,86 mT (r=1,24 mm); boşta 3,1 mT sınırıyla en çok 4,20 mT (r=1,04 mm). İkinci durumda nominal 4,5 mT tetik eşiğine bile ulaşılamıyor.
- Switch altındaki gerçek plastik boşluğu, KTM'nin bilinmeyen algılama merkezi, XY/Z montaj sapmaları, sıcaklık ve yeni bakır rotalar doğrulanmadı. Adayların fiziksel montajı ve güvenilir bırakması için gerçek switch altında paket boşluğu ve numune basış/bırakma ölçümü gerekir.
- KiCad Python ile `geometri.py <rev2.1.kicad_pcb>` geometri girdisini hazırlar. `node tarama.cjs` sonuçları JSON olarak yazar. Kardeş araştırma klasörü farklı yerdeyse yolu ilk argüman olarak verilebilir.
