/*
 * =====================================================================
 * Proyek Akhir IoT: Smart Library Noise & Environmental Monitoring
 * Node 2 (Sensor MCU): Arduino Mega 2560 + MAX9814 + DHT11 + LM393
 * Lokasi: Meja Belajar Mandiri B (Zona Sunyi - Lantai 2 Timur) [Hakim]
 *
 * Pinout Hardware:
 * - MAX9814 (Out)         -> Pin A0 Mega (Gain floating = 60 dB)
 * - LM393 Cahaya (AO)     -> Pin A1 Mega (DO tidak perlu dicolok)
 * - DHT11 (DATA)          -> Pin Digital 2 Mega
 * - Serial1 ke LoLin      :  Pin 18 (TX1) Mega -> Pin D5 (RX) LoLin
 *                            Pin 19 (RX1) Mega <- Pin D6 (TX) LoLin
 *                            Pin 5V Mega       -> Pin VIN LoLin
 *                            Pin GND Mega      -> Pin GND LoLin
 *
 * Catatan: Kode ini berlaku untuk mode Local HTML maupun Firebase Dedicated.
 * =====================================================================
 */

#include <math.h>
#include <DHT.h>

// --- Konfigurasi Sensor Suara MAX9814 ---
const int SOUND_PIN = A0;
const int SAMPLE_WINDOW = 50;  // 50 ms window per siklus

// --- Konfigurasi Sensor Cahaya LM393 (4-pin, pakai AO di A1) ---
const int LIGHT_PIN = A1;

// Kalibrasi MAX9814 (ubah jika baseline ruangan berbeda)
const float NOISE_FLOOR_P2P     = 22.0;
const float BASE_DB             = 35.0;
const float DB_SLOPE            = 25.0;
const float THRESHOLD_WARN_DB   = 48.0;
const float THRESHOLD_DANGER_DB = 55.0;

// Rolling buffer LAeq 3 detik (30 sampel @ ~100 ms)
const int NUM_SAMPLES_3S = 30;
float energyBuffer[NUM_SAMPLES_3S];
int bufferIndex = 0;

// --- Konfigurasi Sensor Suhu & Kelembapan DHT11 ---
#define DHTPIN 2
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

// Nilai fallback awal jika DHT11 belum terpasang / gagal baca
float latestTemp = 25.0;
float latestHum  = 55.0;
unsigned long lastDHTRead    = 0;
unsigned long lastSerial1Send = 0;
const unsigned long DHT_INTERVAL     = 2000;
const unsigned long SERIAL1_INTERVAL = 1000; // Kirim ke LoLin 1x/detik agar SoftwareSerial LoLin tidak kebanjiran

float calculateInstantDB(unsigned int p2p) {
  if (p2p < 5) p2p = 5;
  float ratio = (float)p2p / NOISE_FLOOR_P2P;
  if (ratio < 1.0) ratio = 1.0;
  return BASE_DB + (DB_SLOPE * log10(ratio));
}

// Baca intensitas cahaya LM393 (nilai analog LM393 terbalik: terang = kecil, gelap = besar)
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

void setup() {
  Serial.begin(115200);   // Serial USB ke Laptop (Serial Plotter / Monitor)
  Serial1.begin(9600);    // Serial1 Hardware ke NodeMCU LoLin (Pin 18 TX1)

  dht.begin();

  float initialEnergy = NOISE_FLOOR_P2P * NOISE_FLOOR_P2P;
  for (int i = 0; i < NUM_SAMPLES_3S; i++) {
    energyBuffer[i] = initialEnergy;
  }

  delay(500);
  Serial.println("Node 2 (Mega + MAX9814 + DHT11 + LM393) Siap!");
}

void loop() {
  // 1. Baca DHT11 secara Non-Blocking tiap 2 detik (fallback aman jika NaN)
  if (millis() - lastDHTRead >= DHT_INTERVAL) {
    lastDHTRead = millis();
    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (!isnan(h) && !isnan(t)) {
      latestHum  = h;
      latestTemp = t;
    }
  }

  // 2. Sampling gelombang suara Peak-to-Peak selama 50 ms
  unsigned long startMillis = millis();
  unsigned int signalMax = 0;
  unsigned int signalMin = 1024;

  while (millis() - startMillis < SAMPLE_WINDOW) {
    int sample = analogRead(SOUND_PIN);
    if (sample >= 0 && sample < 1024) {
      if ((unsigned int)sample > signalMax) signalMax = (unsigned int)sample;
      if ((unsigned int)sample < signalMin) signalMin = (unsigned int)sample;
    }
  }

  unsigned int peakToPeak = (signalMax >= signalMin) ? (signalMax - signalMin) : 0;

  // 3. Hitung dBA Sesaat & update Circular Buffer LAeq 3 Detik
  float instantDB = calculateInstantDB(peakToPeak);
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
  float laeq = BASE_DB + ((DB_SLOPE * 0.5) * log10(energyRatio));

  // 4. Baca Sensor Cahaya LM393
  int lightPct = readLightPercent();
  String lightStatus = classifyLightStatus(lightPct);

  // 5. Klasifikasi Status Suara Ruangan berdasarkan LAeq
  String status;
  if (laeq < THRESHOLD_WARN_DB) {
    status = "HENING";
  } else if (laeq < THRESHOLD_DANGER_DB) {
    status = "PERINGATAN";
  } else {
    status = "BISING";
  }

  // 6. Output untuk Arduino IDE Serial Plotter
  Serial.print("dB_Sesaat:");
  Serial.print(instantDB, 1);
  Serial.print(" LAeq_3Detik:");
  Serial.print(laeq, 1);
  Serial.print(" Suhu_C:");
  Serial.print(latestTemp, 1);
  Serial.print(" Kelembapan_%:");
  Serial.print(latestHum, 1);
  Serial.print(" Cahaya_%:");
  Serial.print(lightPct);
  Serial.print(" Batas_Bising:");
  Serial.println(THRESHOLD_DANGER_DB, 1);

  // 7. Kirim protokol terpadu ke LoLin via Serial1 (1 Hz agar tidak membanjiri SoftwareSerial)
  if (millis() - lastSerial1Send >= SERIAL1_INTERVAL) {
    lastSerial1Send = millis();
    String pesan = "DB:" + String(instantDB, 1) +
                   ";LAEQ:" + String(laeq, 1) +
                   ";STATUS:" + status +
                   ";TEMP:" + String(latestTemp, 1) +
                   ";HUM:" + String(latestHum, 1) +
                   ";LIGHT:" + String(lightPct) +
                   ";LSTATUS:" + lightStatus +
                   ";P2P:" + String(peakToPeak);
    Serial1.println(pesan);
  }

  delay(50);
}
