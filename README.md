# Hobi Bahçeleri İçin Tahmin Tabanlı Otonom Sulama Sistemi

BİL303S Nesnelerin İnterneti (IoT) dersi kapsamında ESP32-S3 ve ThingsBoard Cloud kullanılarak geliştirilen otonom sulama sistemi.

## Özellikler

- **Filtreleme ve Histerezis:** 30 örnek ortalaması ve üstel hareketli ortalama (`0.7 * eski + 0.3 * yeni`). Nem `%40` altında vana açılır (`90°`), `%55` ve üzerinde kapanır (`0°`).
- **Su Kesintisi Koruması:** GPIO 4 test butonu ile su kesintisi simüle edilir; su kesikken sistem `SU_KESIK_KORUMA` moduna geçer, vanayı kapatır ve manuel açmayı engeller.
- **Elektrik Kesintisi Kurtarma (NVS + NTP):** `Preferences` ile son zaman damgası, tarih ve vana durumu 5 saniyede bir kaydedilir; gerçek güç kesintisi sonrası kesinti süresi hesaplanıp ThingsBoard'a bildirilir.
- **Çift Yönlü Bulut Kontrolü (MQTT + RPC):** `setVana` (manuel aç/kapa) ve `otoMod` (otomatik moda dönüş) komutları ile ThingsBoard dashboard üzerinden kontrol sağlanır.
- **Sulama Süresi Takibi ve Masaüstü Bildirimi:** Tamamlanan sulamanın süresi (`sulamaSure`, dk) ve olay bildirimleri panele gönderilir; özel HTML/JS widget ile tarayıcı Notification API bildirimleri üretilir.

## Donanım ve Pin Bağlantıları

| Bileşen | ESP32-S3 Pin | Açıklama |
| :--- | :--- | :--- |
| Analog Toprak Nem Sensörü (AO) | GPIO 7 | 12-bit ADC, 11dB (`3050 mV` kuru / `500 mV` ıslak) |
| Servo Motor (SG90 Vana) | GPIO 5 | 50 Hz PWM, 500–2400 µs (`0°` kapalı / `90°` açık) |
| Su Kesintisi Test Butonu | GPIO 4 | `INPUT_PULLUP` (GND'ye bağlı, 300 ms debounce) |

## Kurulum ve Çalıştırma

1. Arduino IDE'de `WiFi`, `PubSubClient`, `ESP32Servo`, `Preferences` kütüphanelerinin kurulu olduğundan emin olun ve kart olarak **ESP32S3 Dev Module** seçin.
2. `config.example.h` dosyasını `config.h` olarak kopyalayıp kendi Wi-Fi ve ThingsBoard Access Token bilgilerinizi girin (`config.h` dosyası `.gitignore` nedeniyle depoya yüklenmez).
3. `akilli_sulama.ino` dosyasını **aynı adlı bir klasör (`akilli_sulama/`) içine** `config.h` ile birlikte koyup karta yükleyin.
4. Serial Monitor'ü `115200` baud hızında açıp bağlantıyı doğrulayın.

## Notlar ve Kapsam

- Su kesintisi senaryosu fiziksel akış sensörü yerine GPIO 4 test butonu ile simüle edilir.
- Harici hava durumu tahmin API'si entegrasyonu mevcut sürümde yer almamakta olup gelecek çalışma olarak planlanmıştır.

## Teslim Bağlantıları

- **Proje Tanıtım ve Donanım Demo Videosu:** [YouTube (Liste Dışı)](https://youtu.be/ml0OD7KnTmE)
- **Kod Anlatım Videosu (Yatay HD):** [YouTube (Liste Dışı)](https://youtu.be/5tW8jyDnvCo)
- **Proje Raporu:** `Hobi Bahçeleri İçin Tahmin Tabanlı Otonom Sulama Sistemi - Proje Raporu.pdf`
