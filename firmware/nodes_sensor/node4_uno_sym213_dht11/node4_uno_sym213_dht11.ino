/*
 * =====================================================================
 * Proyek Akhir IoT: Smart Library Noise & Environmental Monitoring
 * Node 4 (Sensor MCU): Arduino Uno R3 + SY-M213 + DHT11
 * Lokasi: Meja Layanan Sirkulasi (Gateway Utama - Lantai 1)
 *
 * Pinout Hardware:
 * - SY-M213 (AO)          -> Pin A0 Uno R3 (DO tidak wajib dipakai)
 * - DHT11 (DATA)          -> Pin Digital 2 Uno R3
 * - SoftwareSerial ke LoLin:
 *     Pin 11 (TX) Uno R3  -> Pin D5 (RX) LoLin
 *     Pin 10 (RX) Uno R3  <- Pin D6 (TX) LoLin
 *     Pin 5V Uno R3       -> Pin VIN LoLin
 *     Pin GND Uno R3      -> Pin GND LoLin
 *
 * Catatan: Uno R3 tidak memiliki Serial1 hardware, sehingga komunikasi
 * ke LoLin menggunakan SoftwareSerial pada pin 10 (RX) & 11 (TX).
 * =====================================================================
 */

#include <math.h>
#include <DHT.h>
#include <SoftwareSerial.h>

// SoftwareSerial ke NodeMCU LoLin: Pin 10 = RX, Pin 11 = TX
SoftwareSerial espSerial(10, 11);

// --- Konfigurasi Sensor Suara SY-M213 ---
const int SOUND_PIN = A0;
const int SAMPLE_WINDOW = 50;  // 50 ms window per siklus

// Kalibrasi khusus SY-M213 (amplitudo analog SY-M213 lebih kecil dari MAX9814).
// Putar trimpot biru pada SY-M213 jika ingin menyesuaikan sensitivitas modul.
const float NOISE_FLOOR_P2P     = 8.0;
const float BASE_DB             = 35.0;
const float DB_SLOPE            = 28.0;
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
unsigned long lastDHTRead = 0;
const unsigned long DHT_INTERVAL = 2000;

float calculateInstantDB(unsigned int p2p) {
  if (p2p < 2) p2p = 2;
  float ratio = (float)p2p / NOISE_FLOOR_P2P;
  if (ratio < 1.0) ratio = 1.0;
  return BASE_DB + (DB_SLOPE * log10(ratio));
}

void setup() {
  Serial.begin(115200);     // Serial USB ke Laptop (Serial Plotter / Monitor)
  espSerial.begin(9600);    // SoftwareSerial ke NodeMCU LoLin (Pin 11 TX)

  dht.begin();

  float initialEnergy = NOISE_FLOOR_P2P * NOISE_FLOOR_P2P;
  for (int i = 0; i < NUM_SAMPLES_3S; i++) {
    energyBuffer[i] = initialEnergy;
  }

  delay(500);
  Serial.println("Node 4 (Uno R3 + SY-M213 + DHT11) Siap!");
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

  // 4. Klasifikasi Status Ruangan berdasarkan LAeq
  String status;
  if (laeq < THRESHOLD_WARN_DB) {
    status = "HENING";
  } else if (laeq < THRESHOLD_DANGER_DB) {
    status = "PERINGATAN";
  } else {
    status = "BISING";
  }

  // 5. Output untuk Arduino IDE Serial Plotter
  Serial.print("dB_Sesaat:");
  Serial.print(instantDB, 1);
  Serial.print(" LAeq_3Detik:");
  Serial.print(laeq, 1);
  Serial.print(" Suhu_C:");
  Serial.print(latestTemp, 1);
  Serial.print(" Kelembapan_%:");
  Serial.print(latestHum, 1);
  Serial.print(" Batas_Bising:");
  Serial.println(THRESHOLD_DANGER_DB, 1);

  // 6. Kirim protokol terpadu ke LoLin via Pin 11 (TX)
  String pesan = "DB:" + String(instantDB, 1) +
                 ";LAEQ:" + String(laeq, 1) +
                 ";STATUS:" + status +
                 ";TEMP:" + String(latestTemp, 1) +
                 ";HUM:" + String(latestHum, 1) +
                 ";P2P:" + String(peakToPeak);
  espSerial.println(pesan);

  delay(50);
}
