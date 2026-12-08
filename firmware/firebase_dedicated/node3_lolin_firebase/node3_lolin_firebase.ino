/*
 * =====================================================================
 * Proyek Akhir IoT: Smart Library Noise & Environmental Monitoring
 * Node 3 (Firebase Dedicated): NodeMCU LoLin ESP8266 [Teman]
 * Lokasi: Meja Diskusi Kolaboratif (Zona Diskusi - Lantai 1)
 *
 * Fitur:
 * 1. Mode WiFi fleksibel (#define USE_UNPAR_ENTERPRISE):
 *    - false: Hotspot / WiFi biasa (2.4 GHz WPA2-PSK)
 *    - true : WiFi Kampus UNPAR WPA2-Enterprise (Akun Anggota Node 3)
 * 2. Menerima data telemetri (Suara, Suhu, Kelembapan, Cahaya) dari Mega (Pin D5)
 * 3. Mengirim pembaruan sensor langsung ke Cloud Firestore REST API (nodes/node-3)
 * 4. Indikator LED Heartbeat ("lub-dub") jika WiFi & internet Firestore aktif
 *
 * Pinout ke Arduino Mega:
 * - Pin D5 LoLin (RX)  <- Pin 18 (TX1) Mega
 * - Pin D6 LoLin (TX)  -> Pin 19 (RX1) Mega
 * - Pin VIN LoLin      <- Pin 5V Mega
 * - Pin GND LoLin      <- Pin GND Mega
 * =====================================================================
 */

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <SoftwareSerial.h>

extern "C" {
  #include "user_interface.h"
  #include "wpa2_enterprise.h"
}

// --- 1. Mode & Kredensial WiFi (Isi dengan Hotspot / Akun UNPAR Anda) ---
#define USE_UNPAR_ENTERPRISE false // false = Hotspot 2.4 GHz, true = WiFi UNPAR Enterprise

const char* HOTSPOT_SSID = "NAMA_HOTSPOT_2_4GHZ";
const char* HOTSPOT_PASS = "PASSWORD_HOTSPOT";

const char* ssid         = "UNPAR";
const char* eap_identity = "NPM_NODE3@student.unpar.ac.id";
const char* eap_username = "NPM_NODE3@student.unpar.ac.id";
const char* eap_password = "PASSWORD_UNPAR_NODE3";

// --- 2. Konfigurasi Google Cloud Firestore ---
const char* FIREBASE_PROJECT_ID = "sensor-lingkungan-perpustakaan";
const char* FIREBASE_API_KEY    = "AIzaSyB5Oq0o786mN7ZRLMVASgGifUIpWlf3qwQ";
const char* NODE_ID             = "node-3";

SoftwareSerial megaSerial(D5, D6);

float latestDB           = 35.0;
float latestLAeq         = 35.0;
float latestTemp         = 25.0;
float latestHum          = 55.0;
int latestLight          = 70;
String latestLightStatus = "IDEAL";
String latestStatus      = "HENING";
int latestComfort        = 95;

unsigned long lastFirebasePush = 0;
const unsigned long PUSH_INTERVAL = 3000;
String previousStatus = "HENING";
String serialBuffer   = "";

// Indikator LED Heartbeat (ESP8266 LED_BUILTIN aktif LOW: LOW = Nyala, HIGH = Mati)
bool isInternetConnected = false;
int consecutiveHttpFails = 0;

void updateHeartbeatLED() {
  if (WiFi.status() != WL_CONNECTED || !isInternetConnected) {
    digitalWrite(LED_BUILTIN, HIGH); // Mati total jika tidak ada WiFi / internet
    return;
  }

  // Pola double-pulse heartbeat ("lub-dub") tiap 1.5 detik
  unsigned long phase = millis() % 1500;
  if ((phase < 100) || (phase >= 220 && phase < 320)) {
    digitalWrite(LED_BUILTIN, LOW);  // Nyala
  } else {
    digitalWrite(LED_BUILTIN, HIGH); // Mati
  }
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
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

#if USE_UNPAR_ENTERPRISE
  Serial.print("Menghubungkan Node 3 ke WiFi Kampus (WPA2-Enterprise): ");
  Serial.println(ssid);
  Serial.print("Identity Akun: ");
  Serial.println(eap_identity);

  wifi_station_set_wpa2_enterprise_auth(1);
  wifi_station_clear_enterprise_cert_key();
  wifi_station_clear_enterprise_ca_cert();
  wifi_station_clear_enterprise_identity();
  wifi_station_clear_enterprise_username();
  wifi_station_clear_enterprise_password();

  wifi_station_set_enterprise_identity((uint8_t*)eap_identity, strlen(eap_identity));
  wifi_station_set_enterprise_username((uint8_t*)eap_username, strlen(eap_username));
  wifi_station_set_enterprise_password((uint8_t*)eap_password, strlen(eap_password));

  WiFi.begin(ssid);
#else
  Serial.print("Menghubungkan Node 3 ke Hotspot WiFi: ");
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
    Serial.println("\n[BERHASIL] Node 3 Terkoneksi ke WiFi!");
    Serial.print("IP Address LoLin: ");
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

  // Matikan LED sejenak sebelum koneksi TLS agar tidak membeku menyala saat HTTPS berjalan
  digitalWrite(LED_BUILTIN, HIGH);
  // Matikan interrupt SoftwareSerial sementara saat TLS handshake agar tidak tabrakan dengan BearSSL
  megaSerial.enableRx(false);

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
      Serial.print(">> [FIRESTORE NODE 3 OK] LAeq: ");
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

  megaSerial.enableRx(true);
}

void parseTelemetryLine(const String& baris) {
  int dbIdx      = baris.indexOf("DB:");
  int laeqIdx    = baris.indexOf(";LAEQ:");
  int statusIdx  = baris.indexOf(";STATUS:");
  int tempIdx    = baris.indexOf(";TEMP:");
  int humIdx     = baris.indexOf(";HUM:");
  int lightIdx   = baris.indexOf(";LIGHT:");
  int lstatusIdx = baris.indexOf(";LSTATUS:");
  int p2pIdx     = baris.indexOf(";P2P:");

  if (dbIdx != -1 && laeqIdx != -1 && statusIdx != -1) {
    latestDB   = baris.substring(dbIdx + 3, laeqIdx).toFloat();
    latestLAeq = baris.substring(laeqIdx + 6, statusIdx).toFloat();

    if (tempIdx != -1) latestStatus = baris.substring(statusIdx + 8, tempIdx);
    else if (p2pIdx != -1) latestStatus = baris.substring(statusIdx + 8, p2pIdx);
    else latestStatus = baris.substring(statusIdx + 8);

    if (tempIdx != -1 && humIdx != -1) {
      latestTemp = baris.substring(tempIdx + 6, humIdx).toFloat();
      int humEnd = (lightIdx != -1) ? lightIdx : ((p2pIdx != -1) ? p2pIdx : baris.length());
      latestHum = baris.substring(humIdx + 5, humEnd).toFloat();
    }

    if (lightIdx != -1) {
      int lightEnd = (lstatusIdx != -1) ? lstatusIdx : ((p2pIdx != -1) ? p2pIdx : baris.length());
      latestLight = baris.substring(lightIdx + 7, lightEnd).toInt();
    }

    if (lstatusIdx != -1) {
      int lstatusEnd = (p2pIdx != -1) ? p2pIdx : baris.length();
      latestLightStatus = baris.substring(lstatusIdx + 9, lstatusEnd);
    }

    latestComfort = calculateComfort(latestLAeq, latestTemp, latestHum, latestLight);
  }
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH); // Pastikan LED mati saat boot

  Serial.begin(115200);
  megaSerial.begin(9600);

  delay(1000);
  Serial.println("\n=======================================================");
  Serial.println("  Node 3 LoLin (Teman): WiFi + Cloud Firestore         ");
  Serial.println("=======================================================");

  connectToWiFi();
  if (WiFi.status() == WL_CONNECTED) {
    lastFirebasePush = millis();
    pushToFirestore();
  }
}

void loop() {
  updateHeartbeatLED();

  // Baca data serial secara non-blocking agar loop() & heartbeat tidak pernah terblokir
  while (megaSerial.available() > 0) {
    char c = (char)megaSerial.read();
    if (c == '\n') {
      serialBuffer.trim();
      if (serialBuffer.length() > 0) {
        parseTelemetryLine(serialBuffer);
      }
      serialBuffer = "";
    } else if (c != '\r') {
      if (serialBuffer.length() < 180) {
        serialBuffer += c;
      } else {
        serialBuffer = "";
      }
    }
  }

  bool statusChangedToBising = (latestStatus == "BISING" && previousStatus != "BISING");
  if (millis() - lastFirebasePush >= PUSH_INTERVAL || statusChangedToBising) {
    lastFirebasePush = millis();
    previousStatus = latestStatus;
    pushToFirestore();
  }

  if (WiFi.status() != WL_CONNECTED && millis() > 30000) {
    static unsigned long lastReconnectAttempt = 0;
    if (millis() - lastReconnectAttempt > 15000) {
      lastReconnectAttempt = millis();
      WiFi.reconnect();
    }
  }
}
