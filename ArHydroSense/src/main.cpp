#include <WiFi.h>
#include <PubSubClient.h>

// --- PIN ---
#define SOIL_PIN  34
#define RELAY_PIN 25   // kalau mau tes pin lain, ganti di sini (kode orang itu pakai 23)

const bool RELAY_ACTIVE_LOW = true;

// --- KALIBRASI SENSOR TANAH (sesuaikan dengan hasil ukur) ---
#define SOIL_KERING_UDARA 2900   // nilai mentah saat sensor di udara
#define SOIL_BASAH_AIR    1350   // nilai mentah saat sensor di air

// Pompa nyala kalau kelembapan tanah di bawah angka ini (%)
const int BATAS_SIRAM = 40;

// --- GANTI BAGIAN INI ---
const char* WIFI_SSID = "Host";
const char* WIFI_PASS = "14200514ls";
const char* MQTT_TOPIC = "ArHydroSense/data";
// -------------------------

const char* MQTT_BROKER = "broker.emqx.io";
const int   MQTT_PORT = 1883;
const char* MQTT_CLIENT_ID = "esp32-ArHydroSense";

WiFiClient espClient;
PubSubClient client(espClient);

bool pompaNyala = false;
unsigned long lastSend = 0;

void nyalakanPompa(bool nyala) {
  pompaNyala = nyala;
  if (nyala) {
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, RELAY_ACTIVE_LOW ? LOW : HIGH);
  } else {
    if (RELAY_ACTIVE_LOW) {
      pinMode(RELAY_PIN, INPUT);        // dilepas, modul relay menarik ke HIGH
    } else {
      pinMode(RELAY_PIN, OUTPUT);
      digitalWrite(RELAY_PIN, LOW);
    }
  }
}

// Baca 10 kali, urutkan, ambil nilai tengah
int bacaSoilMedian() {
  int bacaan[10];
  for (int i = 0; i < 10; i++) {
    bacaan[i] = analogRead(SOIL_PIN);
    delay(50);
  }
  for (int i = 0; i < 9; i++) {
    for (int j = i + 1; j < 10; j++) {
      if (bacaan[i] > bacaan[j]) {
        int t = bacaan[i];
        bacaan[i] = bacaan[j];
        bacaan[j] = t;
      }
    }
  }
  return bacaan[5];
}

void connectWiFi() {
  Serial.print("Menghubungkan ke WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(300);
  }
  Serial.print(" Terhubung! IP: ");
  Serial.println(WiFi.localIP());
}

void connectMQTT() {
  while (!client.connected()) {
    Serial.print("Menghubungkan ke MQTT server... ");
    if (client.connect(MQTT_CLIENT_ID)) {
      Serial.println("Terhubung!");
    } else {
      Serial.print("gagal, rc=");
      Serial.print(client.state());
      Serial.println(" coba lagi 3 detik");
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  nyalakanPompa(false);   // pompa mati di awal

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);   // baca 0-3.3V

  connectWiFi();
  client.setServer(MQTT_BROKER, MQTT_PORT);
  connectMQTT();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!client.connected()) connectMQTT();
  client.loop();

  int rawSoil = bacaSoilMedian();

  // Deteksi sensor lepas / kabel putus
  bool sensorLepas = (rawSoil <= 5 || rawSoil >= 4090);

  int persenSoil = map(rawSoil, SOIL_KERING_UDARA, SOIL_BASAH_AIR, 0, 100);
  persenSoil = constrain(persenSoil, 0, 100);

  const char* statusPompa;
  const char* statusAkhir;

  if (sensorLepas) {
    nyalakanPompa(false);          // aman: pompa mati kalau sensor bermasalah
    statusPompa = "MATI";
    statusAkhir = "SENSOR LEPAS";
  } else if (persenSoil < BATAS_SIRAM) {
    nyalakanPompa(true);
    statusPompa = "NYALA";
    statusAkhir = "SIRAM ON";
  } else {
    nyalakanPompa(false);
    statusPompa = "MATI";
    statusAkhir = "AMAN";
  }

  Serial.println("\n--- Membaca Sensor ---");
  Serial.print("Nilai mentah     : ");
  Serial.println(rawSoil);
  Serial.print("Kelembapan Tanah : ");
  Serial.print(persenSoil);
  Serial.println(" %");
  Serial.print("Status Pompa     : ");
  Serial.println(statusPompa);
  Serial.print("Status           : ");
  Serial.println(statusAkhir);

  // Kirim ke MQTT tiap 5 detik
  if (millis() - lastSend > 5000) {
    char payload[128];
    snprintf(payload, sizeof(payload),
             "{\"soil\":%d,\"soil_raw\":%d,\"pump\":\"%s\",\"status\":\"%s\"}",
             persenSoil, rawSoil, statusPompa, statusAkhir);
    client.publish(MQTT_TOPIC, payload);
    Serial.println("Data dikirim ke MQTT.");
    lastSend = millis();
  }

  delay(500);
}