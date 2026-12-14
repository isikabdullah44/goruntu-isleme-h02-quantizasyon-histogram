# Görüntü İşleme H2: Quantizasyon ve Histogram

C++17, OpenCV 4 ve `std::thread`. OpenCV yalnızca resim okuma/yazma, yeniden boyutlandırma ve çizim için kullanıldı. Nicemleme, parlaklık değiştirme ve histogram hesabı piksel piksel kendi kodumuz.

## Ödev maddeleri

1. Tek kanallı (gri seviye) görüntü üzerinde 8 bitten 6 bite parlaklık nicemleme (quantization).
2. Görüntünün 4 parçaya bölünüp 4 ayrı iş parçacığı (thread) ile farklı parlaklık değerlerine ayarlanması.
3. Parlaklık değiştirmenin 1 thread ile 4 thread arasındaki çalışma süresi farkının karşılaştırılması.
4. Görüntü 4 parçaya bölünüp her parçanın histogramının 4 thread ile paralel hesaplanması ve birleştirilerek ana histogramın elde edilmesi.
5. Histogram hesabının 1 thread ile 4 thread arasındaki süre farkının karşılaştırılması.
6. Piksel değerlerini 0.75 ile çarpıp 20 ekleme; sonucun yalnızca 0.75 ile çarpılan durumla görsel ve sayısal karşılaştırılması.

## Derleme ve çalıştırma

```
g++ -O2 -std=c++17 -pthread main.cpp -o lab2 `pkg-config --cflags --libs opencv4`
./lab2              # goruntu.png ile (sisli dağlar)
./lab2 dama.png     # eğri dama tahtası ile
./lab2 resim.jpg     # başka bir resimle
```

Varsayılan görüntü `goruntu.png`: gri tonlu, sisli sıradağlar (1066 × 1600). Seçilme nedeni: gökyüzündeki yumuşak geçişler nicemlemede oluşan basamakları görmeyi kolaylaştırıyor, öndeki koyu dağlarla açık gökyüzü birlikte olduğu için histogram geniş bir aralığa yayılıyor. Resim her durumda gri seviye olarak okunur. Dosya bulunamazsa program yumuşak geçişli bir test resmi üretir (`sonuclar/test_resmi.png`).

İkinci görüntü `dama.png`: eğri dama tahtası (1600 × 1066). Bu görüntü neredeyse yalnızca siyah ve beyazdan oluşuyor, ara tonlar sadece karelerin kenarlarında ve kâğıt kıvrımlarında var. Bu yüzden 6 bitlik nicemlemede gözle görülür bir değişiklik olmaz ve histogram iki uçta iki tepeden oluşur. İki görüntü birlikte, nicemlemenin etkisinin görüntünün içeriğine bağlı olduğunu gösteriyor: yumuşak geçişli görüntüde basamaklar oluşur, iki tonlu görüntüde hemen hiçbir şey değişmez. Sonuç resimleri `sonuclar/` klasörüne kaydedilir; süreler ve sayısal karşılaştırmalar ekrana yazdırılır.

## 1. 8 bitten 6 bite nicemleme

8 bitte 256 parlaklık seviyesi, 6 bitte 64 seviye var. Her 6 bitlik seviye 4 tane 8 bitlik değeri karşılıyor (256 / 64 = 4).

- Ham 6 bitlik değer: `v = p >> 2` (son 2 bit atılır, 0–63).
- Göstermek için her seviye kendi aralığının ortasına geri taşınır: `v · 4 + 2`. Örneğin 100, 101, 102, 103 değerlerinin hepsi v = 25 olur ve 102 olarak gösterilir.

Aralığın ortası seçildiği için hata en fazla 2 (`v · 4` seçilseydi 3 olurdu). Program seviye sayısını, MSE'yi, PSNR'ı ve en büyük hatayı yazdırır. Fark görüntüsü 60 ile çarpılarak kaydedilir (`m1_fark_x60.png`), çünkü 0–2 arasındaki fark doğrudan bakıldığında görünmez.

6 bitlik görüntü gözle orijinalden ayırt edilemez. Farkı görmek için 4 bit (16 seviye) ve 2 bit (4 seviye) de üretildi. Bit azaldıkça yumuşak geçişler basamaklara (banding) dönüşür (`m1_panel.png`).

## 2. 4 parçada farklı parlaklık (4 thread)

Görüntü dört çeyreğe bölünür. Her çeyreğe ayrı bir ofset eklenir: sol üst −60, sağ üst −20, sol alt +20, sağ alt +60. Sonuç 0–255 aralığında sınırlanır. Her parça ayrı bir `std::thread` ile işlenir.

Her thread yalnızca kendi dikdörtgenine yazıyor ve parçalar örtüşmüyor. Bu yüzden kilit (mutex) gerekmiyor ve iş parçacıkları birbirini beklemiyor. Program 1 thread ile 4 thread sonucunu karşılaştırır; farklı piksel sayısının 0 olması gerekir.

## 3. Parlaklık değiştirme süresi: 1 thread / 4 thread

1 thread sürümü aynı dört parçayı sırayla işliyor, yani iki sürüm aynı işi yapıyor. Süre `std::chrono::steady_clock` ile ölçülür. Önce bir ısınma turu yapılır, sonra 21 tekrarın medyanı alınır. Medyan kullanılıyor, çünkü işletim sisteminin araya girdiği tek tük yavaş ölçümleri dışarıda bırakıyor.

Ölçüm iki boyutta yapılır: resmin kendi boyutu ve 7680 × 4320'ye (8K) büyütülmüş hali. Küçük resimde dört thread açıp kapatmanın maliyeti işin kendisine yakın olduğu için hızlanma az olabilir, hatta 4 thread daha yavaş çıkabilir. 8K resimde işin payı büyür ve hızlanma belirginleşir.

Hızlanmanın tam 4 olmaması beklenir. Piksel başına iş çok küçük (bir toplama ve sınırlama), bu yüzden süreyi daha çok belleğin okunup yazılma hızı belirliyor. Dört çekirdek aynı bellek yolunu paylaşıyor.

## 4. Histogramın 4 thread ile paralel hesaplanması

Her thread kendi çeyreğinin histogramını kendi 256 elemanlı dizisine (`yerel[i]`) yazar. Thread'ler bittikten sonra dört dizi kutu kutu toplanır:

```
ana[k] = yerel[0][k] + yerel[1][k] + yerel[2][k] + yerel[3][k]
```

Thread'ler ortak bir histogram dizisine yazsaydı aynı kutuya aynı anda yazmaya çalışırlar ve sayımlar kaybolurdu (yarış durumu). Bunu önlemek için kilit ya da atomik işlem gerekirdi, o da her piksel başına bekleme demek. Her thread'e ayrı dizi verip sonunda toplamak bu sorunu tamamen ortadan kaldırıyor; birleştirme yalnızca 4 × 256 toplama.

Program 4 thread sonucunu 1 thread sonucuyla kutu kutu karşılaştırır (farkın 0 olması gerekir) ve histogram toplamının piksel sayısına eşit olduğunu kontrol eder.

## 5. Histogram süresi: 1 thread / 4 thread

Ölçüm 3. maddedekiyle aynı şekilde yapılır (ısınma + 21 tekrarın medyanı, iki boyut). Histogramda her piksel için yalnızca bir okuma ve bir sayaç artırma var. 4 thread sürümünde bunun üstüne 4 thread'in açılıp kapanması ve birleştirme adımı ekleniyor. Bu yüzden küçük resimde hızlanma sınırlı, 8K resimde daha belirgin olması beklenir.

## 6. 0.75 · p + 20 ile 0.75 · p

İki görüntü üretilir (sonuç en yakın tam sayıya yuvarlanır ve 0–255 aralığında sınırlanır):

- `0.75 · p`: hem parlaklık hem kontrast azalır. Değer aralığı 0–255'ten 0–191'e (0.75 · 255 = 191.25) iner, görüntü koyulaşır.
- `0.75 · p + 20`: kontrast yine 0.75 oranında azalır, ama bütün değerler 20 yukarı kayar. Aralık 20–211 olur. Siyahlar artık tam siyah değil, koyu gri.

İki sonuç arasındaki fark her pikselde tam 20'dir. En büyük değer 0.75 · 255 + 20 = 211.25 olduğu için 255'e ulaşan, yani kırpılan piksel yok. Bir sayıya 20 eklemek yuvarlamayı da değiştirmiyor. Program bu farkın en küçük ve en büyük değerini yazdırarak bunu doğrular.

Sayısal karşılaştırma için her görüntünün ortalaması, standart sapması, en küçük ve en büyük değeri ve seviye sayısı yazdırılır:

- **Ortalama:** `0.75 · p`'de orijinalin 0.75 katı, `+20`'li halde bundan 20 fazla.
- **Standart sapma (kontrast):** İki sonuçta aynı, orijinalin yaklaşık 0.75 katı. 20 eklemek kontrastı değiştirmez, yalnızca bütün değerleri kaydırır.
- **Seviye sayısı:** İkisinde de aynı. 256 değer 192 farklı değere sıkışıyor, yani 0.75 ile çarpmak bilgi kaybettiriyor. 20 eklemek bu kaybı geri getirmiyor.

Histogramlarda (`m6_histogramlar.png`) `0.75 · p` histogramı sola sıkışır. `+20`'li histogram aynı şekli korur ve 20 sağa kayar. Yani `+20` görüntüyü aydınlatır ama `0.75` ile kaybedilen kontrastı geri getirmez. Kontrastı geri kazanmak için çarpanın 1'in üstüne çıkması gerekir.
