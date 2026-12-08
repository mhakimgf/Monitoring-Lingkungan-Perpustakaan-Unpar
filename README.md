# Monitoring Lingkungan Perpustakaan UNPAR (4-Node IoT System)

Sistem pemantauan kualitas lingkungan area baca Perpustakaan UNPAR berbasis **4-Node Wireless Sensor Network (WSN)**, **Google Cloud Firestore**, **Firebase Authentication**, dan **Web Dashboard React (Vite)**.

---

## 📌 1. Arsitektur 4 Node Sensor

| Node ID | Lokasi / Zona | Hardware & Sensor | Firmware Sensor (Mega/Uno) | Firmware WiFi & Firebase |
|---|---|---|---|---|
| **`node-1`** | Meja Belajar Mandiri A (Lt. 2 Barat) | **ESP32** + SY-M213 + DHT11 + LM393 | *(Terintegrasi di ESP32)* | `firmware/firebase_dedicated/node1_esp32_firebase` |
| **`node-2`** | Meja Belajar Mandiri B (Lt. 2 Timur) | **Arduino Mega** + **NodeMCU LoLin** + MAX9814 + DHT11 + LM393 | `firmware/nodes_sensor/node2_mega_max9814_dht11` | `firmware/firebase_dedicated/node2_lolin_firebase` |
| **`node-3`** | Meja Diskusi Kolaboratif (Lt. 1) | **Arduino Mega** + **NodeMCU LoLin** + MAX9814 + DHT11 + LM393 | `firmware/nodes_sensor/node3_mega_max9814_dht11` | `firmware/firebase_dedicated/node3_lolin_firebase` |
| **`node-4`** | Meja Layanan Sirkulasi (Lt. 1) | **Arduino Uno R3** + **NodeMCU LoLin** + SY-M213 + DHT11 | `firmware/nodes_sensor/node4_uno_sym213_dht11` | `firmware/firebase_dedicated/node4_lolin_firebase` |

---

## 💻 2. Cara Menjalankan Web App Dashboard (`webapp/`)

Pastikan **Node.js** sudah terpasang, lalu jalankan:

```bash
cd webapp
npm install
npm run dev
```

Buka browser ke **`http://localhost:5173`**.

Fitur utama di dashboard:
- **Realtime Sync (Cloud Firestore)**: Memantau ke-4 node sekaligus (`nodes/node-1` s/d `nodes/node-4`).
- **4 Grafik Unit Sensor per Node**: Suara ($L_{Aeq}$ 3 detik & dB Sesaat), Suhu (°C), Kelembapan (% RH), dan Intensitas Cahaya (%).
- **Indeks Kenyamanan Ruang (IEQ)**: Skor gabungan 0–100%.
- **Firebase Auth**: Login dengan Google Sign-In maupun Email/Password.

---

## 📶 3. Mengatur Mode WiFi Firmware (`Hotspot` vs `WiFi UNPAR`)

Setiap sketch di `firmware/firebase_dedicated/` mendukung **2 mode WiFi** lewat satu saklar di bagian atas kode:

```cpp
#define USE_UNPAR_ENTERPRISE false // false = Hotspot 2.4 GHz, true = WiFi UNPAR Enterprise
```

1. **Mode Hotspot HP / Router Biasa (`USE_UNPAR_ENTERPRISE false`)** — cocok untuk demo/pengujian cepat:
   - Pastikan hotspot diset ke pita **2.4 GHz (WPA2-Personal)**.
   - Isi `HOTSPOT_SSID` dan `HOTSPOT_PASS` dengan nama dan password hotspot Anda.
2. **Mode WiFi Kampus UNPAR (`USE_UNPAR_ENTERPRISE true`)** — login WPA2-Enterprise langsung dari mikrokontroler:
   - Ubah `#define USE_UNPAR_ENTERPRISE true`.
   - Isi `eap_identity`, `eap_username` (`NPM@student.unpar.ac.id`), dan `eap_password` dengan akun mahasiswa masing-masing penanggung jawab node.

> **Indikator LED Heartbeat (`LED_BUILTIN`)**:
> Jika LoLin / ESP32 berhasil konek WiFi dan sukses mengirim data ke Firestore (`HTTP 200 OK`), LED biru akan berkedip dengan irama **double-pulse (*"lub-dub"*)**. Jika WiFi atau internet terputus, LED mati total.

---

## 🔌 4. Ringkasan Wiring Hardware

* **Node 1 (ESP32 Standalone)**:
  * SY-M213 `AO` $\rightarrow$ `GPIO 34` (ADC1) | LM393 `AO` $\rightarrow$ `GPIO 35` (ADC1) | DHT11 `DATA` $\rightarrow$ `GPIO 4`
* **Node 2 & Node 3 (Arduino Mega + LoLin ESP8266)**:
  * MAX9814 `Out` $\rightarrow$ `A0` Mega (`Gain` & `AR` dibiarkan kosong untuk mode 60 dB)
  * LM393 `AO` $\rightarrow$ `A1` Mega (`DO` kosong)
  * DHT11 `DATA` $\rightarrow$ `Pin 2` Mega
  * Mega `Pin 18 (TX1)` $\rightarrow$ LoLin `D5` | Mega `GND` $\leftrightarrow$ LoLin `GND`
* **Node 4 (Arduino Uno R3 + LoLin ESP8266)**:
  * SY-M213 `AO` $\rightarrow$ `A0` Uno | DHT11 `DATA` $\rightarrow$ `Pin 2` Uno
  * Uno `Pin 11 (TX SoftwareSerial)` $\rightarrow$ LoLin `D5` | Uno `GND` $\leftrightarrow$ LoLin `GND`

---

## 📂 5. Struktur Repositori

```text
├── firebase.json                # Konfigurasi Firebase Auth, Firestore Rules, & Hosting
├── firestore.rules              # Aturan akses Cloud Firestore
├── firmware/
│   ├── firebase_dedicated/      # Firmware WiFi (Hotspot / UNPAR) + Firestore untuk Node 1–4
│   └── nodes_sensor/            # Firmware pembacaan sensor untuk Mega (Node 2, 3) & Uno (Node 4)
└── webapp/                      # Aplikasi Web Dashboard (React + Vite + Firebase SDK)
```
