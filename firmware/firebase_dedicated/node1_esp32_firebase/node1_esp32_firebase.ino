/*
 * =====================================================================
 * Proyek Akhir IoT: Smart Library Noise & Environmental Monitoring
 * Node 1 (Firebase Dedicated): ESP32 Standalone + SY-M213 + DHT11 + LM393
 * Lokasi: Meja Belajar Mandiri A (Zona Sunyi - Lantai 2 Barat)
 *
 * Fitur:
 * 1. Mode WiFi fleksibel (#define USE_UNPAR_ENTERPRISE):
 *    - false: Hotspot / WiFi biasa (2.4 GHz WPA2-PSK)
 *    - true : WiFi Kampus UNPAR WPA2-Enterprise (mendukung ESP32 Core 2.x & 3.x)
 * 2. Membaca SY-M213 (GPIO 34 / ADC1), LM393 (GPIO 35 / ADC1), & DHT11 (GPIO 4)
 * 3. Mengirim telemetri ke Google Cloud Firestore REST API (nodes/node-1)
 * 4. Indikator LED Heartbeat ("lub-dub") jika WiFi & internet Firestore aktif
 *
 * Pinout Hardware (ESP32 Standalone, Tanpa LoLin):
 * - SY-M213 (VCC, GND, AO) -> 3V3, GND, GPIO 34 (ADC1_CH6)
 * - LM393   (VCC, GND, AO) -> 3V3, GND, GPIO 35 (ADC1_CH7)
 * - DHT11   (VCC, DATA, GND)-> 3V3, GPIO 4, GND
 * =====================================================================
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <DHT.h>
#include <math.h>
#include <esp_idf_version.h>
#include <esp_wifi.h>

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
  #include "esp_eap_client.h"
#else
  #include "esp_wpa2.h"
#endif

// --- 1. Mode & Kredensial WiFi (Isi dengan Hotspot / Akun UNPAR Anda) ---
#define USE_UNPAR_ENTERPRISE false // false = Hotspot 2.4 GHz, true = WiFi UNPAR Enterprise

const char* HOTSPOT_SSID = "NAMA_HOTSPOT_2_4GHZ";
const char* HOTSPOT_PASS = "PASSWORD_HOTSPOT";

const char* ssid         = "UNPAR";
const char* eap_identity = "NPM_NODE1@student.unpar.ac.id";
const char* eap_username = "NPM_NODE1@student.unpar.ac.id";
const char* eap_password = "PASSWORD_UNPAR_NODE1";

// --- 2. Konfigurasi Google Cloud Firestore ---
const char* FIREBASE_PROJECT_ID = "sensor-lingkungan-perpustakaan";
const char* FIREBASE_API_KEY    = "AIzaSyB5Oq0o786mN7ZRLMVASgGifUIpWlf3qwQ";
const char* NODE_ID             = "node-1";

// --- 3. Konfigurasi Sensor SY-M213, LM393 & DHT11 ---
const int SOUND_PIN     = 34; // GPIO 34 (ADC1, aman dengan WiFi)
const int LIGHT_PIN     = 35; // GPIO 35 (ADC1, aman dengan WiFi)
const int SAMPLE_WINDOW = 50; // 50 ms window

const float NOISE_FLOOR_P2P     = 8.0;
const float BASE_DB             = 35.0;
const float DB_SLOPE            = 28.0;
const float THRESHOLD_WARN_DB   = 48.0;
const float THRESHOLD_DANGER_DB = 55.0;

const int NUM_SAMPLES_3S = 30;
float energyBuffer[NUM_SAMPLES_3S];
int bufferIndex = 0;

#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2
#endif

float latestDB           = 35.0;
float latestLAeq         = 35.0;
float latestTemp         = 25.0;
float latestHum          = 55.0;
int latestLight          = 70;
String latestLightStatus = "IDEAL";
String latestStatus      = "HENING";
int latestComfort        = 95;

unsigned long lastDHTRead      = 0;
unsigned long lastSampleMs     = 0;
unsigned long lastFirebasePush = 0;
const unsigned long DHT_INTERVAL  = 2000;
const unsigned long PUSH_INTERVAL = 3000;
String previousStatus = "HENING";

// Indikator LED Heartbeat (ESP32 DevKit LED_BUILTIN umumnya aktif HIGH)
bool isInternetConnected = false;
int consecutiveHttpFails = 0;

void updateHeartbeatLED() {
  if (WiFi.status() != WL_CONNECTED || !isInternetConnected) {
    digitalWrite(LED_BUILTIN, LOW);
    return;
  }

  unsigned long phase = millis() % 1500;
  if ((phase < 100) || (phase >= 220 && phase < 320)) {
    digitalWrite(LED_BUILTIN, HIGH);
  } else {
    digitalWrite(LED_BUILTIN, LOW);
  }
}

float calculateInstantDB(unsigned int p2p) {
  if (p2p < 2) p2p = 2;
  float ratio = (float)p2p / NOISE_FLOOR_P2P;
  if (ratio < 1.0) ratio = 1.0;
  return BASE_DB + (DB_SLOPE * log10(ratio));
}

int readLightPercent() {
  long sum = 0;
  for (int i = 0; i < 5; i++) {
    sum += analogRead(LIGHT_PIN);
  }
  int avgRaw = (int)(sum / 5);
  return constrain(map(avgRaw, 1023, 0, 0, 100), 0, 100);
}

String classifyLightStatus(int lightPct) {
  if (lightPct < 30) return "GELAP";
  if (lightPct < 55) return "REDUP";
  if (lightPct <= 85) return "IDEAL";
  return "TERANG";
}

int calculateComfort(float laeq, float temp, float hum, int light) {
  int score = 100;
  if (laeq >= 55.0) score -= 30;
  else if (laeq >= 48.0) score -= 12;
  if (temp < 22.0 || temp > 27.0) score -= 10;
  if (hum < 40.0 || hum > 70.0) score -= 5;
  if (light < 30) score -= 15;
  else if (light < 55) score -= 8;
  if (score < 0) score = 0;
  return score;
}

void connectToWiFi() {
  Serial.println("\n-------------------------------------------");
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);
  delay(100);

#if USE_UNPAR_ENTERPRISE
  Serial.print("Menghubungkan ESP32 ke WiFi Kampus (WPA2-Enterprise): ");
  Serial.println(ssid);

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
  esp_eap_client_set_identity((uint8_t*)eap_identity, strlen(eap_identity));
  esp_eap_client_set_username((uint8_t*)eap_username, strlen(eap_username));
  esp_eap_client_set_password((uint8_t*)eap_password, strlen(eap_password));
  esp_wifi_sta_enterprise_enable();
#else
  esp_wifi_sta_wpa2_ent_set_identity((uint8_t*)eap_identity, strlen(eap_identity));
  esp_wifi_sta_wpa2_ent_set_username((uint8_t*)eap_username, strlen(eap_username));
  esp_wifi_sta_wpa2_ent_set_password((uint8_t*)eap_password, strlen(eap_password));
  esp_wifi_sta_wpa2_ent_enable();
#endif

  WiFi.begin(ssid);
#else
  Serial.print("Menghubungkan Node 1 ke Hotspot WiFi: ");
  Serial.println(HOTSPOT_SSID);
  WiFi.begin(HOTSPOT_SSID, HOTSPOT_PASS);
#endif

  int counter = 0;
  while (WiFi.status() != WL_CONNECTED && counter < 40) {
    delay(500);
    Serial.print(".");
    counter++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[BERHASIL] Node 1 Terkoneksi ke WiFi!");
    Serial.print("IP Address ESP32: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n[INFO] Belum tersambung (akan mencoba rekoneksi otomatis)...");
  }
  Serial.println("-------------------------------------------\n");
}

void pushToFirestore() {
  if (WiFi.status() != WL_CONNECTED) {
    isInternetConnected = false;
    return;
  }

  digitalWrite(LED_BUILTIN, LOW);

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient https;

  String url = "https://firestore.googleapis.com/v1/projects/";
  url += FIREBASE_PROJECT_ID;
  url += "/databases/(default)/documents/nodes/";
  url += NODE_ID;
  url += "?updateMask.fieldPaths=laeq";
  url += "&updateMask.fieldPaths=dbInstant";
  url += "&updateMask.fieldPaths=temp";
  url += "&updateMask.fieldPaths=hum";
  url += "&updateMask.fieldPaths=light";
  url += "&updateMask.fieldPaths=lightStatus";
  url += "&updateMask.fieldPaths=status";
  url += "&updateMask.fieldPaths=comfort";
  url += "&updateMask.fieldPaths=online";
  url += "&key=";
  url += FIREBASE_API_KEY;

  if (https.begin(client, url)) {
    https.addHeader("Content-Type", "application/json");

    String payload = "{";
    payload += "\"fields\":{";
    payload += "\"laeq\":{\"doubleValue\":" + String(latestLAeq, 1) + "},";
    payload += "\"dbInstant\":{\"doubleValue\":" + String(latestDB, 1) + "},";
    payload += "\"temp\":{\"doubleValue\":" + String(latestTemp, 1) + "},";
    payload += "\"hum\":{\"doubleValue\":" + String(latestHum, 1) + "},";
    payload += "\"light\":{\"integerValue\":\"" + String(latestLight) + "\"},";
    payload += "\"lightStatus\":{\"stringValue\":\"" + latestLightStatus + "\"},";
    payload += "\"status\":{\"stringValue\":\"" + latestStatus + "\"},";
    payload += "\"comfort\":{\"integerValue\":\"" + String(latestComfort) + "\"},";
    payload += "\"online\":{\"booleanValue\":true}";
    payload += "}";
    payload += "}";

    int httpCode = https.sendRequest("PATCH", payload);

    if (httpCode == HTTP_CODE_OK || httpCode == 200) {
      isInternetConnected = true;
      consecutiveHttpFails = 0;
      Serial.print(">> [FIRESTORE NODE 1 OK] LAeq: ");
      Serial.print(latestLAeq, 1);
      Serial.print(" dBA | Suhu: ");
      Serial.print(latestTemp, 1);
      Serial.print(" C | Cahaya: ");
      Serial.print(latestLight);
      Serial.print("% (");
      Serial.print(latestLightStatus);
      Serial.print(") | Comfort: ");
      Serial.print(latestComfort);
      Serial.print("% | Status: ");
      Serial.println(latestStatus);
    } else {
      consecutiveHttpFails++;
      if (consecutiveHttpFails >= 2) {
        isInternetConnected = false;
      }
      Serial.print(">> [FIRESTORE ERROR] Code: ");
      Serial.println(httpCode);
    }
    https.end();
  } else {
    consecutiveHttpFails++;
    if (consecutiveHttpFails >= 2) {
      isInternetConnected = false;
    }
  }
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  Serial.begin(115200);
  delay(500);

  analogReadResolution(10);
  analogSetAttenuation(ADC_11db);

  dht.begin();

  float initialEnergy = NOISE_FLOOR_P2P * NOISE_FLOOR_P2P;
  for (int i = 0; i < NUM_SAMPLES_3S; i++) {
    energyBuffer[i] = initialEnergy;
  }

  Serial.println("\n=======================================================");
  Serial.println("  Node 1 ESP32: WiFi + Cloud Firestore                 ");
  Serial.println("=======================================================");

  connectToWiFi();
  if (WiFi.status() == WL_CONNECTED) {
    lastFirebasePush = millis();
    pushToFirestore();
  }
}

void loop() {
  updateHeartbeatLED();

  // 1. Baca DHT11 tiap 2 detik (fallback aman jika belum terpasang)
  if (millis() - lastDHTRead >= DHT_INTERVAL) {
    lastDHTRead = millis();
    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (!isnan(h) && !isnan(t)) {
      latestHum  = h;
      latestTemp = t;
    }
  }

  // 2. Sampling suara & cahaya tiap 100 ms
  if (millis() - lastSampleMs >= 100) {
    lastSampleMs = millis();

    unsigned long startMillis = millis();
    unsigned int signalMax = 0;
    unsigned int signalMin = 1024;

    while (millis() - startMillis < SAMPLE_WINDOW) {
      int sample = analogRead(SOUND_PIN);
      if (sample >= 0 && sample < 1024) {
        if ((unsigned int)sample > signalMax) signalMax = (unsigned int)sample;
        if ((unsigned int)sample < signalMin) signalMin = (unsigned int)sample;
      }
      yield();
    }

    unsigned int peakToPeak = (signalMax >= signalMin) ? (signalMax - signalMin) : 0;
    latestDB = calculateInstantDB(peakToPeak);

    float currentEnergy = (float)peakToPeak * (float)peakToPeak;
    energyBuffer[bufferIndex] = currentEnergy;
    bufferIndex = (bufferIndex + 1) % NUM_SAMPLES_3S;

    float sumEnergy = 0.0;
    for (int i = 0; i < NUM_SAMPLES_3S; i++) {
      sumEnergy += energyBuffer[i];
    }
    float meanEnergy = sumEnergy / NUM_SAMPLES_3S;

    float baseEnergy = NOISE_FLOOR_P2P * NOISE_FLOOR_P2P;
    float energyRatio = meanEnergy / baseEnergy;
    if (energyRatio < 1.0) energyRatio = 1.0;
    latestLAeq = BASE_DB + ((DB_SLOPE * 0.5) * log10(energyRatio));

    latestLight = readLightPercent();
    latestLightStatus = classifyLightStatus(latestLight);

    if (latestLAeq < THRESHOLD_WARN_DB) {
      latestStatus = "HENING";
    } else if (latestLAeq < THRESHOLD_DANGER_DB) {
      latestStatus = "PERINGATAN";
    } else {
      latestStatus = "BISING";
    }

    latestComfort = calculateComfort(latestLAeq, latestTemp, latestHum, latestLight);
  }

  // 3. Push ke Firestore setiap 3 detik atau saat status mendadak BISING
  bool statusChangedToBising = (latestStatus == "BISING" && previousStatus != "BISING");
  if (millis() - lastFirebasePush >= PUSH_INTERVAL || statusChangedToBising) {
    lastFirebasePush = millis();
    previousStatus = latestStatus;
    pushToFirestore();
  }

  // 4. Rekoneksi otomatis jika WiFi terputus
  if (WiFi.status() != WL_CONNECTED && millis() > 30000) {
    isInternetConnected = false;
    static unsigned long lastReconnectAttempt = 0;
    if (millis() - lastReconnectAttempt > 15000) {
      lastReconnectAttempt = millis();
      WiFi.reconnect();
    }
  }
}
