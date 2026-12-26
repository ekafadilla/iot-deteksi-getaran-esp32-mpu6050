/*
 * ============================================================================
 * SISTEM DETEKSI GETARAN TANAH SEBAGAI INDIKATOR AKTIVITAS SEISMIK
 * BERBASIS IoT MENGGUNAKAN ESP32 DAN SENSOR MPU6050 BERBASIS WEBSITE
 * ============================================================================
 * Kelompok Cemara — D3 Teknik Informatika, Politeknik Negeri Indramayu (2026)
 *
 * Mapping Pin Wajib (Komunikasi I2C):
 *   MPU6050 VCC  -->  ESP32 3V3      (Kabel Merah)
 *   MPU6050 GND  -->  ESP32 GND      (Kabel Hitam)
 *   MPU6050 SDA  -->  ESP32 GPIO 21  (Kabel Biru)
 *   MPU6050 SCL  -->  ESP32 GPIO 22  (Kabel Kuning)
 *
 * Library yang diperlukan di Arduino IDE:
 *   1. Board ESP32 by Espressif Systems (sudah termasuk WiFi, WebServer, ESPmDNS, Wire)
 *   2. MPU6050 by Electronic Cats (install via Library Manager)
 *
 * Cara Penggunaan:
 *   1. Ubah WIFI_SSID dan WIFI_PASSWORD sesuai jaringan Wi-Fi Anda.
 *   2. Pilih Board: "ESP32 Dev Module" & Port COM yang sesuai di Arduino IDE.
 *   3. Upload kode, lalu buka Serial Monitor (115200 baud) untuk melihat alamat IP ESP32.
 *   4. Buka http://<IP_ESP32> atau http://getaran-esp32.local di browser laptop/smartphone.
 * ============================================================================
 */

#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <MPU6050.h>
#include <math.h>
#include "web_page.h"

// ==================== KONFIGURASI WI-FI (UBAH SESUAI JARINGAN) ====================
const char* WIFI_SSID         = "NAMA_WIFI_ANDA";
const char* WIFI_PASSWORD     = "PASSWORD_WIFI_ANDA";
const char* MDNS_HOSTNAME     = "getaran-esp32";  // Akses via http://getaran-esp32.local
// Opsional: isi URL server database Python (misal "http://192.168.1.10:8080/api/ingest")
// Biarkan kosong "" jika ESP32 dijalankan berdiri sendiri tanpa server database.
const char* SERVER_INGEST_URL = "";

// ==================== KONFIGURASI PIN HARDWARE ====================
#define I2C_SDA_PIN 21
#define I2C_SCL_PIN 22
#define LED_STATUS_PIN 2  // LED onboard ESP32 (tidak perlu kabel tambahan)

// ==================== PARAMETER SAMPLING & DETEKSI ====================
const float ACCEL_SCALE_LSB_PER_G   = 16384.0f;  // Default sensitivitas MPU6050 ±2g
const unsigned long SAMPLE_MS       = 20;        // 50 Hz sampling rate
const int WINDOW_SAMPLES            = 25;        // 25 sampel x 20 ms = 500 ms per pembaruan RMS
const int HISTORY_SIZE              = 60;        // 60 data terakhir (~30 detik)
const unsigned long ALERT_COOLDOWN_MS = 3000;    // Cooldown 3 detik agar status peringatan stabil

// Batas threshold default (dapat diubah langsung melalui dashboard website)
float warnThreshold   = 0.05f;  // >= 0.05 g -> WASPADA
float dangerThreshold = 0.15f;  // >= 0.15 g -> BAHAYA

// ==================== OBJEK & VARIABEL GLOBAL ====================
MPU6050 mpu;
WebServer server(80);

bool sensorReady = false;
float baselineG  = 1.00f;  // Nilai gravitasi rata-rata saat sensor diam (~1.00 g)

// Pembacaan terbaru
float latestAx        = 0.0f;
float latestAy        = 0.0f;
float latestAz        = 1.0f;
float latestResultant = 1.0f;
float latestRms       = 0.0f;
float peakRms         = 0.0f;
String currentStatus  = "AMAN";

// Akumulator jendela RMS (25 sampel)
float sumSqDelta      = 0.0f;
int sampleCount       = 0;
unsigned long lastSampleTime = 0;

// Buffer melingkar 60 data terakhir untuk grafik website
float rmsHistory[HISTORY_SIZE];
int historyHead  = 0;
int historyCount = 0;

// Cooldown peringatan & indikator LED onboard
unsigned long lastDangerTime = 0;
unsigned long lastLedToggle  = 0;
bool ledState                = false;
unsigned long lastWifiCheck  = 0;

// ==================== FUNGSI BANTUAN ====================
void addCorsHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void pushHistory(float rmsVal) {
  rmsHistory[historyHead] = rmsVal;
  historyHead = (historyHead + 1) % HISTORY_SIZE;
  if (historyCount < HISTORY_SIZE) {
    historyCount++;
  }
}

String classifyStatus(float rmsVal) {
  if (rmsVal >= dangerThreshold) {
    lastDangerTime = millis();
    return "BAHAYA";
  }
  // Pertahankan status BAHAYA selama periode cooldown jika baru saja terjadi guncangan kuat
  if (currentStatus == "BAHAYA" && (millis() - lastDangerTime) < ALERT_COOLDOWN_MS) {
    return "BAHAYA";
  }
  if (rmsVal >= warnThreshold) {
    return "WASPADA";
  }
  return "AMAN";
}

// Kalibrasi baseline gravitasi saat alat dalam kondisi diam
void kalibrasiSensor() {
  if (!sensorReady) return;
  Serial.println("[KALIBRASI] Jangan gerakkan sensor MPU6050...");

  const int numSamples = 100;
  float totalA = 0.0f;
  for (int i = 0; i < numSamples; i++) {
    int16_t rawX, rawY, rawZ;
    mpu.getAcceleration(&rawX, &rawY, &rawZ);
    float gx = rawX / ACCEL_SCALE_LSB_PER_G;
    float gy = rawY / ACCEL_SCALE_LSB_PER_G;
    float gz = rawZ / ACCEL_SCALE_LSB_PER_G;
    totalA += sqrtf(gx * gx + gy * gy + gz * gz);
    delay(5);
  }

  baselineG = totalA / numSamples;
  peakRms   = 0.0f;
  Serial.printf("[KALIBRASI] Selesai. Baseline gravitasi = %.4f g\n", baselineG);
}

// ==================== ENDPOINT WEB SERVER (HTTP / JSON) ====================
void handleRoot() {
  server.send_P(200, "text/html; charset=utf-8", WEB_PAGE_HTML);
}

void handleOptions() {
  addCorsHeaders();
  server.send(204);
}

void handleApiData() {
  addCorsHeaders();

  bool inCooldown = (millis() - lastDangerTime) < ALERT_COOLDOWN_MS;
  char jsonBuf[384];
  snprintf(
    jsonBuf, sizeof(jsonBuf),
    "{\"rms\":%.4f,\"peak\":%.4f,\"ax\":%.3f,\"ay\":%.3f,\"az\":%.3f,"
    "\"resultant\":%.4f,\"baseline\":%.4f,\"warnThreshold\":%.3f,"
    "\"dangerThreshold\":%.3f,\"status\":\"%s\",\"sensorReady\":%s,"
    "\"alertCooldown\":%s,\"uptimeSec\":%lu,\"rssi\":%d,\"ip\":\"%s\"}",
    latestRms,
    peakRms,
    latestAx,
    latestAy,
    latestAz,
    latestResultant,
    baselineG,
    warnThreshold,
    dangerThreshold,
    currentStatus.c_str(),
    sensorReady ? "true" : "false",
    inCooldown ? "true" : "false",
    millis() / 1000UL,
    WiFi.RSSI(),
    WiFi.localIP().toString().c_str()
  );

  server.send(200, "application/json", jsonBuf);
}

void handleApiHistory() {
  addCorsHeaders();

  String out;
  out.reserve(600);
  out += "{\"history\":[";

  int startIdx = (historyHead - historyCount + HISTORY_SIZE) % HISTORY_SIZE;
  for (int i = 0; i < historyCount; i++) {
    int idx = (startIdx + i) % HISTORY_SIZE;
    if (i > 0) out += ",";
    out += String(rmsHistory[idx], 4);
  }
  out += "]}";

  server.send(200, "application/json", out);
}

void handleApiConfig() {
  addCorsHeaders();

  if (server.hasArg("warn") && server.hasArg("danger")) {
    float newWarn   = server.arg("warn").toFloat();
    float newDanger = server.arg("danger").toFloat();
    if (newWarn > 0.005f && newDanger > newWarn && newDanger <= 4.0f) {
      warnThreshold   = newWarn;
      dangerThreshold = newDanger;
      Serial.printf("[CONFIG] Threshold diperbarui -> Waspada: %.3f g | Bahaya: %.3f g\n",
                    warnThreshold, dangerThreshold);
      server.send(200, "application/json", "{\"ok\":true}");
      return;
    }
  }
  server.send(400, "application/json", "{\"ok\":false,\"error\":\"Parameter threshold tidak valid\"}");
}

void handleApiResetPeak() {
  addCorsHeaders();
  peakRms = 0.0f;
  Serial.println("[INFO] Nilai puncak (peak) direset.");
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiCalibrate() {
  addCorsHeaders();
  kalibrasiSensor();
  server.send(200, "application/json", "{\"ok\":true}");
}

// ==================== KONEKSI WI-FI ====================
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[WIFI] Menghubungkan ke %s", WIFI_SSID);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("==========================================");
    Serial.print("[WIFI] Terhubung! Alamat IP ESP32: http://");
    Serial.println(WiFi.localIP());
    if (MDNS.begin(MDNS_HOSTNAME)) {
      Serial.printf("[mDNS] Dapat juga diakses di: http://%s.local\n", MDNS_HOSTNAME);
    }
    Serial.println("==========================================");
  } else {
    Serial.println("[WIFI] Gagal terhubung. ESP32 akan mencoba menyambung ulang otomatis.");
  }
}

// Mengirim data sensor ke server backend (Database SQLite) via HTTP POST JSON
void sendToDatabaseServer() {
  if (SERVER_INGEST_URL[0] == '\0' || WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  http.setTimeout(1000);
  http.begin(SERVER_INGEST_URL);
  http.addHeader("Content-Type", "application/json");

  char payload[256];
  snprintf(
    payload, sizeof(payload),
    "{\"rms\":%.4f,\"peak\":%.4f,\"ax\":%.3f,\"ay\":%.3f,\"az\":%.3f,"
    "\"resultant\":%.4f,\"status\":\"%s\",\"rssi\":%d,\"ip\":\"%s\"}",
    latestRms, peakRms, latestAx, latestAy, latestAz, latestResultant,
    currentStatus.c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str()
  );

  http.POST(payload);
  http.end();
}

// ==================== PEMBACAAN SENSOR & PEMBARUAN LED ====================
void updateSensorSampling() {
  if (!sensorReady) return;

  unsigned long now = millis();
  if (now - lastSampleTime < SAMPLE_MS) return;
  lastSampleTime = now;

  int16_t rawX, rawY, rawZ;
  mpu.getAcceleration(&rawX, &rawY, &rawZ);

  // Konversi nilai mentah menjadi percepatan (satuan gravitasi g)
  latestAx = rawX / ACCEL_SCALE_LSB_PER_G;
  latestAy = rawY / ACCEL_SCALE_LSB_PER_G;
  latestAz = rawZ / ACCEL_SCALE_LSB_PER_G;

  // Hitung resultan percepatan: A = sqrt(x^2 + y^2 + z^2)
  latestResultant = sqrtf(latestAx * latestAx + latestAy * latestAy + latestAz * latestAz);

  // Selisih dinamis terhadap gravitasi diam
  float deltaA = fabsf(latestResultant - baselineG);
  sumSqDelta += (deltaA * deltaA);
  sampleCount++;

  if (sampleCount >= WINDOW_SAMPLES) {
    latestRms = sqrtf(sumSqDelta / WINDOW_SAMPLES);
    if (latestRms > peakRms) {
      peakRms = latestRms;
    }

    currentStatus = classifyStatus(latestRms);
    pushHistory(latestRms);
    sendToDatabaseServer();

    // Tampilkan log ringkas di Serial Monitor
    Serial.printf("[SENSOR] RMS: %.4f g | Peak: %.4f g | X:%.2f Y:%.2f Z:%.2f | Status: %s\n",
                  latestRms, peakRms, latestAx, latestAy, latestAz, currentStatus.c_str());

    sumSqDelta  = 0.0f;
    sampleCount = 0;
  }
}

void updateStatusLed() {
  unsigned long now = millis();
  if (currentStatus == "BAHAYA") {
    if (now - lastLedToggle >= 120) {
      lastLedToggle = now;
      ledState = !ledState;
      digitalWrite(LED_STATUS_PIN, ledState);
    }
  } else if (currentStatus == "WASPADA") {
    if (now - lastLedToggle >= 450) {
      lastLedToggle = now;
      ledState = !ledState;
      digitalWrite(LED_STATUS_PIN, ledState);
    }
  } else {
    if (ledState) {
      ledState = false;
      digitalWrite(LED_STATUS_PIN, LOW);
    }
  }
}

// ==================== SETUP & LOOP UTAMA ====================
void setup() {
  Serial.begin(115200);
  delay(300);
  pinMode(LED_STATUS_PIN, OUTPUT);
  digitalWrite(LED_STATUS_PIN, LOW);

  Serial.println("\n=== Sistem Monitoring Getaran Tanah IoT (ESP32 + MPU6050) ===");

  // 1. Inisialisasi komunikasi I2C pada GPIO 21 (SDA) dan GPIO 22 (SCL)
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(400000);

  // 2. Inisialisasi sensor MPU6050
  mpu.initialize();
  if (mpu.testConnection()) {
    sensorReady = true;
    Serial.println("[MPU6050] Sensor terdeteksi dan siap digunakan (I2C 0x68).");
    kalibrasiSensor();
  } else {
    sensorReady = false;
    Serial.println("[MPU6050] GAGAL terdeteksi! Periksa kabel VCC(3V3), GND, SDA(GPIO21), SCL(GPIO22).");
  }

  // 3. Hubungkan ke jaringan Wi-Fi
  connectWiFi();

  // 4. Daftarkan rute HTTP WebServer & API JSON
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/data", HTTP_GET, handleApiData);
  server.on("/api/history", HTTP_GET, handleApiHistory);
  server.on("/api/config", HTTP_POST, handleApiConfig);
  server.on("/api/reset-peak", HTTP_POST, handleApiResetPeak);
  server.on("/api/calibrate", HTTP_POST, handleApiCalibrate);

  // Dukungan CORS preflight (untuk akses dari file web lokal terpisah)
  server.on("/api/data", HTTP_OPTIONS, handleOptions);
  server.on("/api/history", HTTP_OPTIONS, handleOptions);
  server.on("/api/config", HTTP_OPTIONS, handleOptions);
  server.on("/api/reset-peak", HTTP_OPTIONS, handleOptions);
  server.on("/api/calibrate", HTTP_OPTIONS, handleOptions);

  server.begin();
  Serial.println("[WEB] HTTP Web Server berjalan di port 80.");
}

void loop() {
  server.handleClient();
  updateSensorSampling();
  updateStatusLed();

  // Cek ulang koneksi Wi-Fi setiap 15 detik jika terputus
  if (millis() - lastWifiCheck >= 15000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[WIFI] Koneksi terputus, mencoba menghubungkan ulang...");
      WiFi.reconnect();
    }
  }
}
