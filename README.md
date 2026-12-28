# Sistem Deteksi & Kontrol Getaran Tanah Berbasis IoT (ESP32, ADXL345, OLED SSD1306, MQTT, Website & MySQL/phpMyAdmin)

**Kelompok Cemara — Program Studi D3 Teknik Informatika, Politeknik Negeri Indramayu (2026)**

Prototipe sistem pemantauan dan kontrol getaran tanah berbasis Internet of Things (IoT) menggunakan mikrokontroler **ESP32**, sensor **ADXL345 (3-Axis Digital Accelerometer)**, dan layar **OLED 0.96" SSD1306 (I2C)** sebagai penunjuk berita/peringatan langsung pada alat. Sistem menggunakan **MQTT** sebagai penghubung *real-time* dua arah antara ESP32 dan **Dashboard Website**, serta menyimpan riwayat data & catatan insiden pada **MySQL (phpMyAdmin / XAMPP)**.

## Arsitektur Sistem
```text
ADXL345 (I2C1: GPIO 18/19) ──┐                   ┌──▶ MQTT Broker (broker.emqx.io) ◀──▶ Dashboard Website (MQTT.js)
                             ├──▶ ESP32 (Wi-Fi) ─┤          (Kontrol 2 Arah & OLED)
OLED SSD1306 (I2C0: 21/22) ◀─┘                   └──▶ PHP REST API (XAMPP) ──▶ MySQL / phpMyAdmin (getaran_iot)
     (Penunjuk Berita)
```

## Topik MQTT
- **`cemara/getaran/telemetry`** *(ESP32 → Web)*: data sensor *real-time* (`rms`, `peak`, `ax`, `ay`, `az`, `status`, `oledMessage`, `rssi`, `ip`).
- **`cemara/getaran/status`** *(ESP32 → Web, Retained / LWT)*: status `ONLINE` / `OFFLINE`.
- **`cemara/getaran/cmd`** *(Web → ESP32)*: perintah jarak jauh (`oled_msg`, `oled_auto`, `test_alarm`, `threshold`, `calibrate`, `reset_peak`, `reboot`).

## Fitur Dashboard Website
1. **Monitoring Real-Time via MQTT** (grafik 60 data, status banner 3 zona warna, alarm suara browser).
2. **Kirim Berita Custom ke Layar OLED** langsung dari website (beserta tombol preset & kembali ke mode otomatis).
3. **Kontrol & Simulasi Perangkat Jarak Jauh** via MQTT: Tes Alarm WASPADA/BAHAYA, Matikan Tes, Kalibrasi ADXL345, Reset Peak, dan Restart ESP32.
4. **Live MQTT Console**: memantau lalu lintas pesan JSON masuk & perintah keluar secara langsung.
5. **Statistik & Analisis MySQL**: total rekaman, rata-rata RMS, puncak tertinggi, jumlah WASPADA/BAHAYA, dan waktu bahaya terakhir.
6. **Manajemen Riwayat Insiden**: filter (Semua / WASPADA / BAHAYA), edit **Catatan Insiden** ke phpMyAdmin, **Export CSV**, dan **Cetak Laporan**.

## Mapping Pin Hardware (2 Jalur I2C Terpisah)
| Komponen | Pin Modul | Pin ESP32 | Jalur I2C |
| :--- | :--- | :--- | :--- |
| **OLED 0.96" SSD1306** | `VCC` | `3V3` | Power 3.3V |
| **OLED 0.96" SSD1306** | `GND` | `GND` | Ground |
| **OLED 0.96" SSD1306** | `SDA` | `GPIO 21` (`D21`) | `Wire` (I2C0, `0x3C`) |
| **OLED 0.96" SSD1306** | `SCL` | `GPIO 22` (`D22`) | `Wire` (I2C0) |
| **ADXL345** | `VCC` | `VIN` / `3V3` | Power (ada regulator 3.3V onboard) |
| **ADXL345** | `GND` | `GND` | Ground |
| **ADXL345** | `SDA` | `GPIO 18` (`D18`) | `Wire1` (I2C1, `0x53`) |
| **ADXL345** | `SCL` | `GPIO 19` (`D19`) | `Wire1` (I2C1) |

## Cara Menjalankan
### 1. XAMPP & phpMyAdmin
1. Jalankan **Apache** dan **MySQL** di XAMPP.
2. Import `database/getaran_iot.sql` di `http://localhost/phpmyadmin`.
3. Salin folder `web/` ke `C:\xampp\htdocs\getaran_iot\web\`.

### 2. Upload Firmware ke ESP32 (Arduino IDE)
1. Install library berikut via **Library Manager**:
   - **Adafruit SSD1306** by Adafruit
   - **Adafruit GFX Library** by Adafruit
   - **PubSubClient** by Nick O'Leary
2. Buka `esp32_getaran_mpu6050/esp32_getaran_mpu6050.ino`, pastikan `WIFI_SSID`, `WIFI_PASSWORD`, dan `SERVER_INGEST_URL` sesuai jaringan Anda, lalu **Upload**.
3. Buka Dashboard di `http://localhost/getaran_iot/web/` dan phpMyAdmin di `http://localhost/phpmyadmin`.
