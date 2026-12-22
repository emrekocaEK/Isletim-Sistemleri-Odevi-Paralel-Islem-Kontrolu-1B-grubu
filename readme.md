# Çok İş Parçacıklı Üretici–Tüketici ve Kilitlenme (Deadlock) Tespit Simülasyonu

**Sakarya Üniversitesi – Bilgisayar Mühendisliği Bölümü**  
**2026 – 2027 Güz Yarıyılı | İşletim Sistemleri Dersi Projesi**

Bu proje, C dilinde POSIX iş parçacıkları (`pthread`), semaforlar (`sem_t`) ve karşılıklı dışlama kilitleri (`pthread_mutex_t`) kullanılarak geliştirilmiş, yapılandırılabilir bir **Üretici–Tüketici (Producer–Consumer)** simülasyonu ve **Kilitlenme (Deadlock) Tespit / Kurtarma** sistemidir.

---

## Grup Üyeleri (1B – 1. Grup)

| Öğrenci No | Ad Soyad | Sorumlu Modüller |
| :--- | :--- | :--- |
| B241210047 | Cemal Koparan | `producer.c/.h`, `consumer.c/.h` |
| B241210375 | Emre Koca | `main.c`, `monitor.c/.h` |
| B251210355 | Yasin Karaaslan | `buffer.c/.h`, `utils.c/.h`, `txtConfig.c/.h` |

*Deneylerin çalıştırılması, performans analizleri ve teknik rapor tüm ekip tarafından ortak olarak hazırlanmıştır.*

---

## Proje Özellikleri

- **Yapılandırılabilir Mimari:** Tampon boyutları (`A[5]`, `B[5]`), çalışma süresi (`t:60`), iş parçacığı bağlantıları (`P1>A`, `A>C1>B`) ve gecikme aralıkları (`ms`) düz metin dosyalarından (`configs/`) okunur.
- **Sınırlı Dairesel Tamponlar:** `Head`/`Tail` indisli dairesel kuyruk yapısı üzerinde `EmptyCount` / `FullCount` semaforları ve tampon bazlı `pthread_mutex_t` kilitleri ile yarış durumu (race condition) önlenir.
- **Kilitlenme Tespiti ve Kurtarma:**
  - **Mutex Deadlock:** Deney 3'te ters kilit sırası (`C1: A→B`, `C4: B→A`) ile oluşan döngüsel bekleme (`circular wait`) izleme iş parçacığı tarafından tespit edilir ve geri çekilme (backoff) ile çözülür.
  - **Kapasite Deadlock:** Saf tüketici bulunmayan kapalı aktarım zincirlerinde oluşan tampon doygunluğu `sem_timedwait` (250 ms) ve öğe serbest bırakma mekanizmasıyla kırılarak sistemin çalışmaya devam etmesi sağlanır.
- **Güvenli Kapanış (Graceful Shutdown):** Süre dolduğunda tüm iş parçacıkları uyandırılır, `pthread_join` ile sonlanmaları beklenir ve bellek kaynakları iade edilir.
- **Performans Raporlama:** Verim (throughput), semafor/mutex bekleme süreleri, toplam bloke olma süresi, kritik bölge süreleri, kilitlenme sayısı ve ilerleme durması uyarıları otomatik olarak raporlanır.

---

## Dizin Yapısı

```text
.
.
├── makefile
├── readme.md
├── configs/
│   ├── exp1.txt
│   ├── exp2.txt
│   ├── exp3.txt
│   ├── exp4.txt
│   ├── exp5.txt
│   └── exp6.txt
├── docs/
│   └── İşletim Sistemleri Dersi Projesi Teknik Raporu.pdf
├── include/
│   ├── buffer.h
│   ├── consumer.h
│   ├── monitor.h
│   ├── producer.h
│   ├── txtConfig.h
│   └── utils.h
├── internal_lib/
└── src/
    ├── buffer.c
    ├── consumer.c
    ├── main.c
    ├── monitor.c
    ├── producer.c
    ├── txtConfig.c
    └── utils.c
```

---

## Ubuntu / Linux'ta Derleme ve Çalıştırma

### 1. Gerekli Derleme Araçlarını Kurma
```bash
sudo apt update
sudo apt install -y build-essential gcc make
```

### 2. Derleme
```bash
make clean
make
```
Derleme sonrasında çalıştırılabilir dosya `./dist/sim` konumunda oluşturulur.

### 3. Deneyleri Çalıştırma
Her deney yapılandırma dosyası argüman olarak verilerek çalıştırılır (her biri yaklaşık **60 saniye** sürer):

```bash
./dist/sim configs/exp1.txt
./dist/sim configs/exp2.txt
./dist/sim configs/exp3.txt
./dist/sim configs/exp4.txt
./dist/sim configs/exp5.txt
```

### 4. Deney 3 Kilitlenme ve Özet Çıktısını Filtreleme
Deney 3'te tüm çıktıyı dosyaya kaydedip terminalde yalnızca kilitlenme tespiti, çözüm ve özet satırlarını görmek için:

```bash
./dist/sim configs/exp3.txt | tee exp3.log | grep -E "EXP3|WAIT|DEADLOCK|KAPASITE|OZET|Tespit Edilen|Ilerleme"
```

---

## Deney Sonuçları Özeti (t = 60 sn)

| Metrik | Deney 1 | Deney 2 | Deney 3 | Deney 4 | Deney 5 |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **Üretilen Öğe** | 11,286 | 56,617 | 1,210 | 4,704 | 3,570 |
| **Tüketilen Öğe** | 11,286 | 56,603 | 1,200 | 4,704 | 3,570 |
| **Verim (işlem/sn)** | 376.20 | 1,887.00 | 40.17 | 156.80 | 119.00 |
| **Ort. Bekleme (ms)** | 0.019493 | 0.002500 | 116.412267 | 58.208440 | 64.506583 |
| **Tespit Edilen Deadlock** | 0 | 0 | 752 | 0 | 0 |
| **İlerleme Uyarısı** | 0 | 0 | 0 | 0 | 0 |

---

## Lisans ve Akademik Not
Bu proje Sakarya Üniversitesi Bilgisayar Mühendisliği Bölümü **İşletim Sistemleri** dersi kapsamında eğitim amacıyla geliştirilmiştir.