
#include <WiFi.h>
#include <PubSubClient.h>

// --- PIN ---
#define SOIL_PIN  34
#define RELAY_PIN 25

const bool RELAY_ACTIVE_LOW = true;

// --- KALIBRASI SENSOR TANAH ---
#define SOIL_KERING_UDARA 2900
#define SOIL_BASAH_AIR    1350

// Batas kelembapan untuk penyiraman
const int BATAS_SIRAM = 40;

// --- WIFI ---
const char* WIFI_SSID = "Host";
const char* WIFI_PASS = "14200514ls";

// --- MQTT ---
const char* MQTT_TOPIC = "ArHydroSense/data";
const char* MQTT_BROKER = "broker.emqx.io";
const int MQTT_PORT = 1883;
const char* MQTT_CLIENT_ID = "esp32-ArHydroSense";

WiFiClient espClient;
PubSubClient client(espClient);

bool pompaNyala = false;
unsigned long lastSend = 0;

// ======================================
// KONTROL POMPA
// ======================================

void nyalakanPompa(bool nyala) {
  pompaNyala = nyala;

  if (nyala) {
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, RELAY_ACTIVE_LOW ? LOW : HIGH);
  } else {
    if (RELAY_ACTIVE_LOW) {
      pinMode(RELAY_PIN, INPUT);
    } else {
      pinMode(RELAY_PIN, OUTPUT);
      digitalWrite(RELAY_PIN, LOW);
    }
  }
}

// ======================================
// MEMBACA SENSOR TANAH
// ======================================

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

// ======================================
// KONEKSI WIFI
// ======================================

void connectWiFi() {
  Serial.println("\n================================");
  Serial.println("       KONEKSI WIFI");
  Serial.println("================================");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Menghubungkan");

  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(300);
  }

  Serial.println("\nWiFi berhasil terhubung!");
  Serial.print("SSID       : ");
  Serial.println(WIFI_SSID);

  Serial.print("IP Address : ");
  Serial.println(WiFi.localIP());

  Serial.println("================================");
}

// ======================================
// KONEKSI MQTT
// ======================================

void connectMQTT() {
  while (!client.connected()) {
    Serial.print("Menghubungkan ke MQTT... ");

    if (client.connect(MQTT_CLIENT_ID)) {
      Serial.println("BERHASIL");
      Serial.print("Broker : ");
      Serial.println(MQTT_BROKER);

      Serial.print("Topic  : ");
      Serial.println(MQTT_TOPIC);
    } else {
      Serial.print("GAGAL, rc=");
      Serial.println(client.state());

      Serial.println("Mencoba kembali dalam 3 detik...");
      delay(3000);
    }
  }
}

// ======================================
// SETUP
// ======================================

void setup() {
  Serial.begin(115200);

  delay(1000);

  Serial.println("\n\n");
  Serial.println("========================================");
  Serial.println("          ArHydroSense ESP32");
  Serial.println("     SISTEM PENYIRAMAN OTOMATIS");
  Serial.println("========================================");

  nyalakanPompa(false);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  connectWiFi();

  client.setServer(MQTT_BROKER, MQTT_PORT);

  connectMQTT();

  Serial.println("\nSistem berhasil diinisialisasi!");
  Serial.println("Memulai monitoring sensor...");
}

// ======================================
// LOOP
// ======================================

void loop() {

  // Periksa koneksi WiFi
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  // Periksa koneksi MQTT
  if (!client.connected()) {
    connectMQTT();
  }

  client.loop();

  // Baca sensor
  int rawSoil = bacaSoilMedian();

  // Deteksi sensor terlepas
  bool sensorLepas = (rawSoil <= 5 || rawSoil >= 4090);

  // Konversi nilai menjadi persentase
  int persenSoil = map(
    rawSoil,
    SOIL_KERING_UDARA,
    SOIL_BASAH_AIR,
    0,
    100
  );

  persenSoil = constrain(persenSoil, 0, 100);

  const char* statusPompa;
  const char* statusAkhir;

  // Logika penyiraman otomatis
  if (sensorLepas) {

    nyalakanPompa(false);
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

  // ======================================
  // TAMPILAN SERIAL MONITOR
  // ======================================

  Serial.println("\n");
  Serial.println("========================================");
  Serial.println("          MONITORING SENSOR");
  Serial.println("========================================");

  Serial.print("Nilai ADC          : ");
  Serial.println(rawSoil);

  Serial.print("Kelembapan Tanah   : ");
  Serial.print(persenSoil);
  Serial.println(" %");

  Serial.print("Batas Penyiraman   : ");
  Serial.print(BATAS_SIRAM);
  Serial.println(" %");

  Serial.print("Status Pompa       : ");
  Serial.println(statusPompa);

  Serial.print("Status Sistem      : ");
  Serial.println(statusAkhir);

  Serial.print("Koneksi WiFi       : ");
  Serial.println(WiFi.status() == WL_CONNECTED ? "TERHUBUNG" : "TERPUTUS");

  Serial.print("Koneksi MQTT       : ");
  Serial.println(client.connected() ? "TERHUBUNG" : "TERPUTUS");

  Serial.println("========================================");

  // ======================================
  // KIRIM DATA MQTT SETIAP 5 DETIK
  // ======================================

  if (millis() - lastSend >= 5000) {

    char payload[128];

    snprintf(
      payload,
      sizeof(payload),
      "{\"soil\":%d,\"soil_raw\":%d,\"pump\":\"%s\",\"status\":\"%s\"}",
      persenSoil,
      rawSoil,
      statusPompa,
      statusAkhir
    );

    bool berhasil = client.publish(MQTT_TOPIC, payload);

    Serial.println("\n----------- MQTT PUBLISH --------------");

    Serial.print("Topic   : ");
    Serial.println(MQTT_TOPIC);

    Serial.print("Payload : ");
    Serial.println(payload);

    Serial.print("Hasil   : ");
    Serial.println(berhasil ? "BERHASIL DIKIRIM" : "GAGAL DIKIRIM");

    Serial.println("---------------------------------------");

    lastSend = millis();
  }

  delay(500);
}
