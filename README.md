# KENE Scratch Generator 1.0.0

Yüklenen sesten scratch efekti üreten, dinleten ve WAV olarak dışa aktaran VST3 efekt eklentisi.
Tüm işlem yerel C++ DSP ile yapılır; AI veya bulut API yoktur.

## Windows'ta VST3 ve KENE_Setup.exe üretme

Bu pakette hazır Windows ikilisi **yoktur**; aşağıdaki iki yoldan biriyle üretilir.

### A) Kendi bilgisayarınızda
1. Visual Studio 2022 veya daha yenisi ("Desktop development with C++" bileşeni), CMake 3.22+, Git.
2. Kurulum dosyası için [Inno Setup](https://jrsoftware.org/isdl.php) 6.3+.
3. Projeyi kısa bir yola açın (ör. `C:\KENE`), `build_windows.bat` dosyasını çalıştırın.

Çıktılar:
- `build\KeneScratchGenerator_artefacts\Release\VST3\KENE Scratch Generator.vst3`
- `Installer\Output\KENE_Setup.exe`

İlk çalıştırmada JUCE 9.0.6 indirilir (internet gerekir). Hazır bir JUCE klasörünüz varsa:
`cmake -S . -B build -A x64 -DKENE_JUCE_PATH=C:\yol\JUCE`

### B) GitHub Actions (bilgisayara bir şey kurmadan)
Klasörün içeriğini bir GitHub deposunun köküne yükleyin (gizli `.github` klasörü dahil).
**Actions → Windows VST3** işi bitince `KENE_Setup` ve `KENE_VST3` dosyalarını indirin.
İş akışı derleme, testler, pluginval ve kurulum dosyası adımlarını çalıştırır.

## FL Studio'da kullanım
1. `KENE_Setup.exe` ile kurun (hedef: `C:\Program Files\Common Files\VST3`).
2. **Options → Manage plugins → Find installed plugins**.
3. Eklenti bir **efekt**tir: bir Mixer insert yuvasına ekleyin. Gelen ses değişmeden geçer, önizleme üzerine eklenir.
4. Ses yükleyin → isterseniz dalga formunda bölge seçin → mod seçin → **GENERATE** → **PREVIEW**.
5. **EXPORT WAV** ile kaydedip Playlist'e sürükleyin.

Önizleme FL Studio'nun transport'una bağlı değildir ve MIDI ile tetiklenmez. Parçada kullanmak için WAV dışa aktarın.

## Kontroller
| Kontrol | İşlev |
|---|---|
| LOAD AUDIO / sürükle-bırak | WAV, MP3, AIFF (en fazla 10 dk, 16 kanal dosya) |
| Dalga formu | Sürükle: bölge seç · çift tık: tamamı · seçim içine tık: atla |
| Yuvarlak ▶ | Orijinali dinle |
| ANALYZE / BPM | Tepe, RMS, transient, sessizlik; BPM açıksa tempo ve tempoya kilitli zamanlama |
| GENERATE / REGENERATE | Scratch üret / yeni varyasyon (aynı düğme) |
| PREVIEW · A · B | İşlenmişi dinle · A orijinal · B scratch |
| Amount / Speed / Variation | Zaman çizgisinin ne kadarı / hareket sıklığı / çeşitlilik |
| Dry / Wet | Gerçek zamanlı karışım; export da bunu kullanır |
| ‹ › · Presets | 8 fabrika preseti, kullanıcı preseti kaydet/sil |
| ⚙ | Loop, BPM, 16/24/32-bit, normalize, tüm dosyayı export, pencere boyutu |

## Mimari

```
Arayüz iş parçacığı      İşçi iş parçacığı                       Ses callback'i
PluginEditor        ->   PluginProcessor (iş kuyruğu)       ->   PreviewPlayer
WaveformDisplay          AudioFileManager  (oku/çöz)             yalnız hazır tampon okur;
KeneLookAndFeel          AudioAnalyzer     (seviye/BPM)          bellek ayırmaz, dosya açmaz,
                         ScratchEngine     (offline render)      bekleten kilit almaz
                         ExportManager     (WAV yaz)
                         PresetManager (arayüzden, küçük XML)
```

- Scratch çıktısı seçimle aynı uzunlukta ve zaman hizalıdır; A/B ve Dry/Wet bu sayede örnek hassasiyetindedir.
- Plak hareketi hız-uyarlamalı windowed-sinc ile okunur (hızlı hareketlerde aliasing'i azaltır).
- Aynı dosya + seçim + ayar + seed her zaman aynı sonucu verir; proje yeniden açılınca scratch aynen gelir.
- Bus düzenleri: giriş = çıkış, 1–8 kanal. Export, dosyanın kanal sayısını ve örnekleme hızını korur.

## Referans tasarımdan farklar
- Görselin üstündeki araç çubuğu host'a ait olduğu için çizilmedi.
- "–" ve "×" kaldırıldı: VST3 penceresini host kapatır. Sağ üst ikonlar o boşluğa kaydırıldı.
- Mod listesi istenen 8 moda çıkarıldı. A/B, Loop ve BPM düğmeleri eklendi.
- Logo vektör olarak yeniden çizildi; yazı tipi Inter (görseldekine yakın, birebir aynı olmayabilir).

## Bilinen sınırlar
- Amount, Speed, Variation, Mode değişince ses arka planda yeniden üretilir: otomasyonları örnek hassasiyetinde **değildir**. Dry/Wet gerçek zamanlıdır.
- Ses dosyası projeye gömülmez; yalnız yolu saklanır. Dosyayı taşırsanız yeniden yükleyin.
- Dakikalarca süren dosyalarda yeniden üretim birkaç saniye sürebilir; eklenti bu sırada kapatılırsa işin bitmesini bekler. Kısa bölge seçmek hızlandırır.
- BPM tahmini 70–180 aralığında ve en az 4 sn ritmik ses ister; yarı/çift tempo verebilir.
- "Vocal Scratch" vokal ayırmaz; transient noktalarına yaslanan yavaş hareketler kullanır.

## Test durumu

**Yapıldı (Linux x86_64, JUCE 9.0.6):**
- GCC ile VST3 derlemesi; GCC ve Clang ile `KeneTests`: 376 kontrol, 0 hata.
- `processBlock` içinde sıfır malloc/free (parametre değişirken arka planda render sırasında da).
- `pluginval`, strictness 10: SUCCESS (gömülü Steinberg VST3 validator kapalıydı).
- `KeneSnapshot`: ekran görüntüleri; düğmeler, mod seçimi, knob'lar, dalga formu seçimi ve sürükle-bırak işleyicisi programla tetiklendi.

**Yapılmadı:**
- Windows/MSVC derlemesi, `build_windows.bat`, GitHub Actions iş akışı ve Inno Setup betiği hiç çalıştırılmadı.
- FL Studio veya başka bir DAW'da deneme; gerçek ses kartından kulakla dinleme.
- Dosya seçme pencereleri, açılır menüler, gerçek fare ve işletim sistemi sürükle-bırakı, yüksek DPI.

Scratch karakterini beğenip beğenmediğiniz ancak dinleyerek anlaşılır; ayarlar `Source/ScratchEngine.cpp` içindeki `makeGesture` fonksiyonundadır.

## Lisanslar
- **JUCE** AGPLv3 veya ticari JUCE lisansı ile kullanılır. Eklentiyi kapalı kaynak dağıtacak veya satacaksanız
  [JUCE 9 lisansını](https://juce.com/legal/juce-9-licence/) inceleyin; ticari lisans gerekebilir.
- VST3 SDK (JUCE ile gelir): MIT. VST adı ve logosu için Steinberg kullanım kurallarına bakın.
- Inter yazı tipi: SIL OFL 1.1 (`Resources/Inter-LICENSE.txt`).
- `KENE_Setup.exe` imzasızdır; Windows SmartScreen uyarı gösterebilir. Dağıtım için kod imzalama sertifikası gerekir.
