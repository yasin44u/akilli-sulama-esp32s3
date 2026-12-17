#include <WiFi.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>
#include <Preferences.h>
#include "time.h"
#include "config.h"

#define NEM_PIN     7
#define SERVO_PIN   5
#define BUTON_PIN   4

int KURU_DEGER  = 3050;
int ISLAK_DEGER = 500;
const int NEM_ALT_ESIK = 40;
const int NEM_UST_ESIK = 55;

WiFiClient espClient;
PubSubClient mqtt(espClient);
Servo vanaServo;
Preferences prefs;

int mevcutAci = -1;
bool manuelMod = false;
bool manuelVanaAcik = false;
bool suKesik = false;
float yumusakNem = -1.0;

bool sulamaAktif = false;
unsigned long sulamaBaslangicMs = 0;
float sonSulamaDakika = 0.0;
bool sulamaSureGonder = false;

String aktifBildirim = "";
bool bildirimGonder = false;
bool hemenGonder = false;

bool sonButonDurumu = HIGH;
unsigned long sonButonZamani = 0;

unsigned long sonGonderim = 0;
unsigned long sonNvsKayit = 0;
unsigned long sonSeriYazim = 0;
const unsigned long NVS_ARALIGI = 5000UL;

int sonYazdirilanNem = -10;
String sonYazdirilanVana = "";
String sonYazdirilanMod = "";
String sonYazdirilanSu = "";

bool zamanAl(struct tm &ti, time_t &epoch) {
  if (!getLocalTime(&ti, 5000)) return false;
  time(&epoch);
  return (epoch > 1700000000);
}

String tarihFormatla(struct tm &ti) {
  char buf[20];
  strftime(buf, sizeof(buf), "%d.%m.%Y %H:%M", &ti);
  return String(buf);
}

String saatGetir() {
  struct tm ti;
  time_t ep;
  if (zamanAl(ti, ep)) {
    char buf[12];
    strftime(buf, sizeof(buf), "%H:%M:%S", &ti);
    return String(buf);
  }
  return "--:--:--";
}

String guncelTarihGetir() {
  struct tm ti;
  time_t ep;
  if (zamanAl(ti, ep)) return tarihFormatla(ti);
  return "Bilinmiyor";
}

String sureFormatla(unsigned long toplamSaniye) {
  unsigned long saat = toplamSaniye / 3600;
  unsigned long dakika = (toplamSaniye % 3600) / 60;
  unsigned long saniye = toplamSaniye % 60;
  String s = "";
  if (saat > 0) s += String(saat) + " sa ";
  if (dakika > 0) s += String(dakika) + " dk ";
  s += String(saniye) + " sn";
  return s;
}

void durumuHafizayaYaz(bool vanaAcik) {
  struct tm ti;
  time_t ep;
  if (zamanAl(ti, ep)) {
    prefs.putBool("kurulu", true);
    prefs.putULong("sonEpoch", (unsigned long)ep);
    prefs.putString("sonTarih", tarihFormatla(ti));
    prefs.putBool("sonVana", vanaAcik);
  }
}

void vanaAyarla(int hedefAci) {
  if (mevcutAci != hedefAci) {
    vanaServo.write(hedefAci);
    mevcutAci = hedefAci;
  }
}

int hamNemOku() {
  long toplam = 0;
  for (int i = 0; i < 30; i++) {
    toplam += analogReadMilliVolts(NEM_PIN);
    delay(2);
  }
  return toplam / 30;
}

void rpcGeldi(char* topic, byte* payload, unsigned int length) {
  String mesaj;
  for (unsigned int i = 0; i < length; i++) {
    mesaj += (char)payload[i];
  }

  if (mesaj.indexOf("\"setVana\"") != -1) {
    manuelMod = true;
    manuelVanaAcik = (mesaj.indexOf("true") != -1);
    Serial.println("\n[PANEL KOMUTU] Manuel Vana -> " + String(manuelVanaAcik ? "AC" : "KAPAT"));
    if (suKesik && manuelVanaAcik) {
      aktifBildirim = "UYARI: Su kesik, vana acilamadi";
      bildirimGonder = true;
    }
    hemenGonder = true;
  } else if (mesaj.indexOf("\"otoMod\"") != -1) {
    manuelMod = false;
    Serial.println("\n[PANEL KOMUTU] Otomatik Moda Gecildi");
    hemenGonder = true;
  }
}

void wifiBaglan() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.print("Wi-Fi baglaniyor");
  WiFi.begin(WIFI_SSID, WIFI_SIFRE);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" TAMAM (" + WiFi.localIP().toString() + ")");
}

void tbBaglan() {
  while (!mqtt.connected()) {
    Serial.print("ThingsBoard buluta baglaniyor... ");
    if (mqtt.connect("ESP32S3_Sulama", ACCESS_TOKEN, NULL)) {
      Serial.println("BAGLANDI!");
      mqtt.subscribe("v1/devices/me/rpc/request/+");
    } else {
      Serial.printf("Hata (%d), tekrar deneniyor...\n", mqtt.state());
      delay(3000);
    }
  }
}

void telemetriGonder(int nemYuzde, int hamNem, bool vanaAcik, String aktifMod, bool zorlaYazdir) {
  String vanaDurum = vanaAcik ? "AÇIK" : "KAPALI";
  String suDurum = suKesik ? "SU KESİK" : "NORMAL";

  String json = "{";
  json += "\"nem\":" + String(nemYuzde) + ",";
  json += "\"hamNem\":" + String(hamNem) + ",";
  json += "\"vana\":\"" + vanaDurum + "\",";
  json += "\"mod\":\"" + aktifMod + "\",";
  json += "\"suDurumu\":\"" + suDurum + "\"";

  if (sulamaSureGonder) {
    json += ",\"sulamaSure\":" + String(sonSulamaDakika, 1);
    sulamaSureGonder = false;
  }

  if (bildirimGonder) {
    json += ",\"bildirim\":\"" + aktifBildirim + "\"";
    Serial.println("\n==================================================");
    Serial.println("  BİLDİRİM: " + aktifBildirim);
    Serial.println("==================================================");
    bildirimGonder = false;
    zorlaYazdir = true;
  }
  json += "}";
  mqtt.publish("v1/devices/me/telemetry", json.c_str());

  bool degisimVar = (abs(nemYuzde - sonYazdirilanNem) >= 2) ||
                    (vanaDurum != sonYazdirilanVana) ||
                    (aktifMod != sonYazdirilanMod) ||
                    (suDurum != sonYazdirilanSu);

  if (zorlaYazdir || degisimVar || (millis() - sonSeriYazim >= 6000)) {
    sonSeriYazim = millis();
    sonYazdirilanNem = nemYuzde;
    sonYazdirilanVana = vanaDurum;
    sonYazdirilanMod = aktifMod;
    sonYazdirilanSu = suDurum;

    Serial.printf("[%s] Nem: %%%-3d | Vana: %-6s | Mod: %-15s | Su: %s\n",
                  saatGetir().c_str(), nemYuzde, vanaDurum.c_str(), aktifMod.c_str(), suDurum.c_str());
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n--- AKILLI SULAMA SISTEMI BASLATILIYOR ---");

  pinMode(BUTON_PIN, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  vanaServo.setPeriodHertz(50);
  vanaServo.attach(SERVO_PIN, 500, 2400);
  vanaAyarla(0);

  prefs.begin("sulama", false);
  bool dahaOnceCalisti = prefs.getBool("kurulu", false);
  unsigned long eskiEpoch = prefs.getULong("sonEpoch", 0);
  String eskiTarih = prefs.getString("sonTarih", "Bilinmiyor");
  bool eskiVana = prefs.getBool("sonVana", false);

  String buDerleme = String(__DATE__) + " " + String(__TIME__);
  String eskiDerleme = prefs.getString("derleme", "");
  bool yeniKodYuklendi = (buDerleme != eskiDerleme);
  if (yeniKodYuklendi) {
    prefs.putString("derleme", buDerleme);
  }

  wifiBaglan();
  configTime(3 * 3600, 0, "pool.ntp.org", "time.nist.gov");

  struct tm simdiTm;
  time_t simdiEpoch = 0;
  bool saatHazir = zamanAl(simdiTm, simdiEpoch);

  mqtt.setServer(TB_SUNUCU, 1883);
  mqtt.setCallback(rpcGeldi);
  tbBaglan();

  int ilkHam = hamNemOku();
  int ilkNem = constrain(map(ilkHam, KURU_DEGER, ISLAK_DEGER, 0, 100), 0, 100);
  yumusakNem = ilkNem;

  bool baslangicVana = (ilkNem < NEM_ALT_ESIK) || (eskiVana && ilkNem < NEM_UST_ESIK);

  esp_reset_reason_t resetSebebi = esp_reset_reason();
  bool gercekGucKesintisi = (!yeniKodYuklendi) &&
                             (resetSebebi == ESP_RST_POWERON || resetSebebi == ESP_RST_BROWNOUT);

  if (gercekGucKesintisi && dahaOnceCalisti && saatHazir && eskiEpoch > 0 && (unsigned long)simdiEpoch >= eskiEpoch) {
    unsigned long kesintiSn = (unsigned long)simdiEpoch - eskiEpoch;
    String kaldigiYer = eskiVana ? "Sulama acikti" : "Sulama kapaliydi";
    String karar = baslangicVana ? "Sulama baslatildi" : "Vana kapali";

    aktifBildirim = "ELEKTRİK KESİNTİSİ (" + eskiTarih + ", " + sureFormatla(kesintiSn) +
                    ") - " + kaldigiYer + ", " + karar;
    bildirimGonder = true;
  } else if (yeniKodYuklendi) {
    aktifBildirim = "Yeni yazilim yuklendi, sistem baslatildi (" + guncelTarihGetir() + ")";
    bildirimGonder = true;
  } else {
    aktifBildirim = "Sistem yeniden baslatildi (" + guncelTarihGetir() + ")";
    bildirimGonder = true;
  }

  vanaAyarla(baslangicVana ? 90 : 0);
  if (baslangicVana) {
    sulamaAktif = true;
    sulamaBaslangicMs = millis();
  }

  telemetriGonder(ilkNem, ilkHam, baslangicVana, "OTOMATİK", true);
  durumuHafizayaYaz(baslangicVana);
  sonGonderim = millis();
  sonNvsKayit = millis();
}

void loop() {
  wifiBaglan();
  if (!mqtt.connected()) tbBaglan();
  mqtt.loop();

  bool butonOkuma = digitalRead(BUTON_PIN);
  if (sonButonDurumu == HIGH && butonOkuma == LOW && (millis() - sonButonZamani > 300)) {
    sonButonZamani = millis();
    suKesik = !suKesik;
    String zamanStr = guncelTarihGetir();

    if (suKesik) {
      vanaAyarla(0);
      aktifBildirim = "SU KESİNTİSİ (" + zamanStr + ") - Vana kapatildi";
    } else {
      int anlikHam = hamNemOku();
      int anlikNem = constrain(map(anlikHam, KURU_DEGER, ISLAK_DEGER, 0, 100), 0, 100);
      yumusakNem = anlikNem;
      bool acilacakMi = manuelMod ? manuelVanaAcik : (anlikNem < NEM_ALT_ESIK);

      aktifBildirim = acilacakMi
        ? "SU GELDİ (" + zamanStr + ") - Nem %" + String(anlikNem) + ", vana acildi"
        : "SU GELDİ (" + zamanStr + ") - Nem %" + String(anlikNem) + ", vana kapali";
    }
    bildirimGonder = true;
    hemenGonder = true;
  }
  sonButonDurumu = butonOkuma;

  int hamNem = hamNemOku();
  int anlikYuzde = constrain(map(hamNem, KURU_DEGER, ISLAK_DEGER, 0, 100), 0, 100);

  if (yumusakNem < 0) yumusakNem = anlikYuzde;
  else yumusakNem = (yumusakNem * 0.7) + (anlikYuzde * 0.3);
  int nemYuzde = round(yumusakNem);

  bool vanaAcik;
  String aktifMod;

  if (suKesik) {
    vanaAcik = false;
    aktifMod = "SU_KESIK_KORUMA";
  } else if (manuelMod) {
    vanaAcik = manuelVanaAcik;
    aktifMod = "MANUEL";
  } else {
    bool suAnAcik = (mevcutAci == 90);
    if (nemYuzde < NEM_ALT_ESIK) {
      vanaAcik = true;
    } else if (nemYuzde >= NEM_UST_ESIK) {
      vanaAcik = false;
    } else {
      vanaAcik = suAnAcik;
    }
    aktifMod = "OTOMATİK";
  }

  bool oncekiVanaAcik = (mevcutAci == 90);

  if (vanaAcik && !oncekiVanaAcik) {
    sulamaAktif = true;
    sulamaBaslangicMs = millis();
  } else if (!vanaAcik && oncekiVanaAcik) {
    if (sulamaAktif) {
      unsigned long gecenMs = millis() - sulamaBaslangicMs;
      float gecenDakika = gecenMs / 60000.0;
      sonSulamaDakika = round(gecenDakika * 10.0) / 10.0;
      sulamaSureGonder = true;
      sulamaAktif = false;

      if (!suKesik) {
        aktifBildirim = "SULAMA TAMAMLANDI (" + guncelTarihGetir() + ") - " +
                        String(sonSulamaDakika, 1) + " dakika sulama yapıldı (Nem: %" + String(nemYuzde) + ")";
        bildirimGonder = true;
      } else {
        aktifBildirim += " (" + String(sonSulamaDakika, 1) + " dk sulandı)";
      }
    }
  }

  if (vanaAcik != oncekiVanaAcik || hemenGonder) {
    vanaAyarla(vanaAcik ? 90 : 0);
    durumuHafizayaYaz(vanaAcik);
  }

  if (millis() - sonNvsKayit >= NVS_ARALIGI) {
    sonNvsKayit = millis();
    durumuHafizayaYaz(vanaAcik);
  }

  if (hemenGonder || (millis() - sonGonderim >= 2000)) {
    bool anlikOlay = hemenGonder;
    sonGonderim = millis();
    hemenGonder = false;
    telemetriGonder(nemYuzde, hamNem, vanaAcik, aktifMod, anlikOlay);
  }
}
