# Sistem Deteksi Getaran Tanah Berbasis IoT (ESP32, MPU6050, Website & SQLite3)

**Kelompok Cemara — Program Studi D3 Teknik Informatika, Politeknik Negeri Indramayu (2026)**

Prototipe sistem pemantauan getaran tanah berbasis Internet of Things (IoT) menggunakan mikrokontroler **ESP32** dan sensor **MPU6050 (6-Axis Accelerometer & Gyroscope)** yang menampilkan data secara *real-time* melalui **Dashboard Website** serta menyimpan riwayat pembacaan dan kejadian peringatan secara permanen pada **Database SQLite3**.

## Arsitektur Sistem
```text
MPU6050 (I2C) ──▶ ESP32 (Wi-Fi) ──▶ Server Python (HTTP/JSON) ──▶ SQLite3 Database
                                              │
                                              ▼
                                 Dashboard Website (Browser)
```

## Struktur Repository
```text
iot-deteksi-getaran-esp32-mpu6050/
├── esp32_getaran_mpu6050/
│   ├── esp32_getaran_mpu6050.ino   # Firmware utama ESP32 (Arduino IDE)
│   └── web_page.h                  # Antarmuka web tertanam (PROGMEM)
├── web/
│   ├── index.html                  # Dashboard monitoring real-time
│   ├── style.css                   # Styling dark telemetry responsif
│   └── app.js                      # Grafik Canvas 60 data, kalibrasi, & API client
├── server/
│   └── app_server.py               # Backend REST API Python 3 + SQLite3
├── JALANKAN_SERVER.bat             # Launcher cepat untuk Windows
├── .gitignore
└── README.md
```

## Mapping Pin Hardware (Protokol I2C)
| Pin MPU6050 | Pin ESP32 | Warna Kabel | Fungsi |
| :--- | :--- | :--- | :--- |
| `VCC` | `3V3` | Merah | Suplai tegangan kerja 3.3V |
| `GND` | `GND` | Hitam | Referensi ground bersama |
| `SDA` | `GPIO 21` | Biru | Jalur komunikasi data I2C |
| `SCL` | `GPIO 22` | Kuning | Jalur komunikasi clock I2C |

## Skema Basis Data SQLite3 (`database/getaran_iot.db`)
1. **`sensor_readings`**: menyimpan riwayat pembacaan sensor (`id`, `created_at`, `rms`, `peak`, `ax`, `ay`, `az`, `resultant`, `status`, `source`).
2. **`alert_events`**: menyimpan log permanen kejadian getaran **WASPADA** dan **BAHAYA** (`id`, `created_at`, `status`, `rms`, `peak`, `warn_threshold`, `danger_threshold`, `note`).
3. **`system_config`**: menyimpan parameter batas deteksi (`warn_threshold` dan `danger_threshold`).

## Klasifikasi Zona Getaran (Default)
- **AMAN (Hijau):** `RMS < 0.05 g`
- **WASPADA (Kuning):** `0.05 g ≤ RMS < 0.15 g`
- **BAHAYA (Merah):** `RMS ≥ 0.15 g`

## Cara Menjalankan
### 1. Upload Firmware ke ESP32 (Arduino IDE)
1. Instal board **ESP32 by Espressif Systems** dan library **MPU6050 by Electronic Cats**.
2. Buka `esp32_getaran_mpu6050/esp32_getaran_mpu6050.ino`.
3. Isi `WIFI_SSID`, `WIFI_PASSWORD`, dan `SERVER_INGEST_URL` (contoh: `http://192.168.1.10:8080/api/ingest`).
4. Upload ke ESP32 dan cek alamat IP pada Serial Monitor (`115200 baud`).

### 2. Jalankan Server Website & Database SQLite3
1. Klik 2x `JALANKAN_SERVER.bat` (atau jalankan `python server/app_server.py`).
2. Buka `http://localhost:8080` untuk Dashboard Monitoring, dan `http://localhost:8080/database` untuk melihat isi tabel SQLite3 secara langsung.

> **Catatan Batasan:** Alat ini merupakan prototipe pemantauan getaran lokal pada titik pemasangan sensor, tidak memprediksi gempa bumi, dan tidak menggantikan informasi resmi dari BMKG.
