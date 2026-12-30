# 4×4 deney kartı switch plakası

Bu dosyalar, kart yerleşimi tamamlanana kadar **geçici geometridir**. Kartın kesin dış ölçüleri, switch merkezleri ve M3 delik konumları doğrulanmadı; KiCad yerleşimi tamamlandığında karşılaştırıp gerekirse yeniden üretin. Kare plaka kartın elektronik uzantısını kapsamayabilir.

- `deney4x4_plaka_G1.20mm.stl`: PCB üstü–plaka altı 1,20 mm; toplam yükseklik 2,70 mm.
- `deney4x4_plaka_G1.60mm.stl`: PCB üstü–plaka altı 1,60 mm; toplam yükseklik 3,10 mm.
- `onizleme.png`: üst görünüş ve temsili yan kesit; turuncu kesikli daireler ayak sınırlarıdır.
- `plaka.py`: parametrik üretici, mm cinsinden binary STL üretir.

## Geometri

Varsayılan dış ölçü 4 × 19,05 + 2 × 6 = **88,20 × 88,20 mm**. 16 adet 14,00 × 14,00 mm switch kesiği, 19,05 mm adımla; plaka kalınlığı 1,50 mm. Sol üst (0,0), X sağa, Y aşağıya; matrisin ilk merkezi (15,525; 15,525) mm. Dört M3 geçiş deliği Ø3,40 mm; merkezleri (3,5; 3,5), (84,7; 3,5), (3,5; 84,7), (84,7; 84,7) mm. Her deliğin altında Ø6 mm ayak PCB üstüne kadar uzanır; vida delikleri plaka ve ayaktan geçer. Delikler 64 kenarlı çokgen yaklaşımdır.

**G burada plaka altı ile PCB üstü arasındaki boşluktur.** Eski 4 tuşlu plaka örneğinde G switch gövdesinin altına göre tanımlanmıştı; bu iki tanımı eşitlemeyin. Geon Raptor HE switch gövdesinin plaka altına ne kadar indiği ve klips uyumu **doğrulanmadı**. Dolayısıyla bu G değeri switch gövdesi–PCB boşluğunu veya mıknatıs yüksekliğini tek başına belirlemez; gerçek switch ile ölçülmeli ve DRV5055 boşta okumasıyla kontrol edilmelidir.

Ön yüzdeki DRV5055 ve KTM'ler switch kesikleri altında kalacak şekilde tasarlanmıştır; plakadaki katı malzeme merkez bölgelerini örtmez. Gerçek switch gövdesi, pimler, kondansatörler, ön yüzdeki diğer parçalar, ayaklar ve vida başlarıyla fiziksel çakışmasızlık **PCB ve switch geometrileri tamamlanmadan doğrulanamaz**. Özellikle 1,20 mm boşlukta parçaların gerçek yükseklik ve baskı toleranslarını kontrol edin. Önce tek switch'lik tolerans denemesi önerilir; 14,00 mm FDM baskıda sıkı olabilir.

## Üretim

Python 3 ve `numpy`, `trimesh`, `manifold3d`, `networkx`, `matplotlib` gereklidir. Örneğin sanal ortamda:

```sh
python3 -m pip install numpy trimesh manifold3d networkx matplotlib
python3 deney_karti_4x4/plaka/plaka.py
python3 deney_karti_4x4/plaka/plaka.py --help
```

Örnek olarak gerçek kart ölçüleri ve dört delik koordinatı bilindiğinde (aşağıdaki sayılar yalnızca kullanım örneğidir):

```sh
python3 deney_karti_4x4/plaka/plaka.py --genislik 90 --yukseklik 100 \
  --ilk-x 16 --ilk-y 20 --delik 3.5 3.5 --delik 86.5 3.5 \
  --delik 3.5 96.5 --delik 86.5 96.5
```

`--ilk-x` ve `--ilk-y` verilmezse matris dış dikdörtgende ortalanır. `--g`, `--kesik`, `--kalinlik`, `--delik-cap`, `--ayak-cap`, `--cikti` da değiştirilebilir. Betik geçersiz veya birbiriyle çakışan temel geometrileri reddeder. Çıktılar tekrar açılarak açık kenar, iki yüzlü olmayan kenar, yön, pozitif hacim ve tek parça kontrollerinden geçer.

Baskı için geniş düz plaka yüzeyini tablaya yatırıp ayaklar yukarı bakacak şekilde STL'yi dilimleyicide ters çevirin; böylece ayakların altındaki geniş boşluğa destek gerekmez. Deliklerin ve switch klipslerinin baskı sonrası uyumunu kontrol edin.
