/*
 * ============================================================================
 * SISTEM DETEKSI GETARAN TANAH SEBAGAI INDIKATOR AKTIVITAS SEISMIK
 * BERBASIS IoT MENGGUNAKAN ESP32, ADXL345, OLED SSD1306 & MYSQL (PHPMYADMIN)
 * ============================================================================
 * Kelompok Cemara — D3 Teknik Informatika, Politeknik Negeri Indramayu (2026)
 *
 * Mapping Pin Wajib (2 Jalur I2C Terpisah — Tidak Perlu Gabung Kabel SDA/SCL):
 *   OLED VCC     -->  ESP32 3V3      (atau rel + merah breadboard)
 *   OLED GND     -->  ESP32 GND      (atau rel - biru breadboard)
 *   OLED SDA     -->  ESP32 GPIO 21  (D21 — Wire / I2C0, alamat 0x3C)
 *   OLED SCL     -->  ESP32 GPIO 22  (D22 — Wire / I2C0, alamat 0x3C)
 *
 *   ADXL345 VCC  -->  ESP32 3V3      (atau rel + merah breadboard / VIN)
 *   ADXL345 GND  -->  ESP32 GND      (pin GND satunya / rel - biru breadboard)
 *   ADXL345 SDA  -->  ESP32 GPIO 18  (D18 — Wire1 / I2C1, alamat 0x53)
 *   ADXL345 SCL  -->  ESP32 GPIO 19  (D19 — Wire1 / I2C1, alamat 0x53)
 *   (Pin CS, SDO, INT1, INT2 tidak perlu disambung; CS opsional ke 3V3)
 *
 * Library yang diperlukan di Arduino IDE (install via Library Manager):
 *   1. Board ESP32 by Espressif Systems (WiFi, WebServer, HTTPClient, ESPmDNS, Wire)
 *   2. Adafruit SSD1306 by Adafruit
 *   3. Adafruit GFX Library by Adafruit
 *   4. PubSubClient by Nick O'Leary (untuk komunikasi MQTT dua arah)
 *   (ADXL345 dibaca langsung via I2C/Wire1 — tidak perlu install library tambahan!)
 *
 * Cara Penggunaan:
 *   1. Ubah WIFI_SSID, WIFI_PASSWORD, dan SERVER_INGEST_URL sesuai IP laptop XAMPP Anda.
 *   2. Pilih Board: "ESP32 Dev Module" & Port COM yang sesuai di Arduino IDE.
 *   3. Upload kode, lalu lihat status berita getaran langsung di layar OLED,
 *      kontrol via MQTT dari Dashboard Website, dan cek histori di phpMyAdmin.
 * ============================================================================
 */

#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <PubSubClient.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <math.h>
#include "web_page.h"

// ==================== KONFIGURASI WI-FI, MQTT & SERVER XAMPP ====================
const char* WIFI_SSID         = "Mahasiswa";
const char* WIFI_PASSWORD     = "@Polindra2026";
const char* MDNS_HOSTNAME     = "getaran-esp32";  // Akses via http://getaran-esp32.local
// Isi dengan IP Laptop/PC yang menjalankan XAMPP (cek lewat 'ipconfig' di CMD):
const char* SERVER_INGEST_URL = "http://10.0.162.165/getaran_iot/web/api/ingest.php";

// Broker MQTT publik (gratis, langsung jalan tanpa install broker lokal)
const char* MQTT_BROKER          = "broker.emqx.io";
const uint16_t MQTT_PORT         = 1883;
const char* MQTT_TOPIC_TELEMETRY = "cemara/getaran/telemetry";
const char* MQTT_TOPIC_STATUS    = "cemara/getaran/status";
const char* MQTT_TOPIC_CMD       = "cemara/getaran/cmd";

// ==================== KONFIGURASI PIN HARDWARE & OLED ====================
#define OLED_SDA_PIN   21   // I2C 0 (Wire) khusus OLED SSD1306
#define OLED_SCL_PIN   22
#define ADXL_SDA_PIN   18   // I2C 1 (Wire1) khusus ADXL345
#define ADXL_SCL_PIN   19
#define LED_STATUS_PIN 2    // LED onboard ESP32 (tidak perlu kabel tambahan)

#define SCREEN_WIDTH   128  // Lebar OLED SSD1306 (piksel)
#define SCREEN_HEIGHT  64   // Tinggi OLED SSD1306 (piksel) — ubah ke 32 jika pakai OLED 128x32
#define OLED_RESET     -1   // Reset pin (-1 jika berbagi pin reset ESP32)
#define OLED_I2C_ADDR  0x3C // Alamat I2C umum OLED 0.96" SSD1306 (coba 0x3D jika tidak tampil)

// ==================== PARAMETER SAMPLING & DETEKSI (ADXL345) ====================
#define ADXL345_ADDR_PRIMARY  0x53  // Alamat default saat SDO GND/kosong
#define ADXL345_ADDR_ALT      0x1D  // Alamat alternatif jika SDO ke 3V3
#define ADXL345_REG_DEVID     0x00  // Nilai wajib: 0xE5
#define ADXL345_REG_BW_RATE   0x2C
#define ADXL345_REG_POWER_CTL 0x2D
#define ADXL345_REG_DATA_FMT  0x31
#define ADXL345_REG_DATAX0    0x32

const float ACCEL_SCALE_LSB_PER_G   = 256.0f;    // ADXL345 FULL_RES ±2g = 256 LSB/g (~3.9 mg/LSB)
const unsigned long SAMPLE_MS       = 20;        // 50 Hz sampling rate
const int WINDOW_SAMPLES            = 25;        // 25 sampel x 20 ms = 500 ms per pembaruan RMS
const int HISTORY_SIZE              = 60;        // 60 data terakhir (~30 detik)
const unsigned long ALERT_COOLDOWN_MS = 3000;    // Cooldown 3 detik agar status peringatan stabil

// Batas threshold default (dapat diubah langsung melalui dashboard website)
float warnThreshold   = 0.05f;  // >= 0.05 g -> WASPADA
float dangerThreshold = 0.15f;  // >= 0.15 g -> BAHAYA

// ==================== OBJEK & VARIABEL GLOBAL ====================
uint8_t adxlAddr = ADXL345_ADDR_PRIMARY;
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
WebServer server(80);
WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

bool sensorReady  = false;
bool oledReady    = false;
bool lastDbSyncOk = false;
bool oledBlink    = false;
float baselineG   = 1.00f;  // Nilai gravitasi rata-rata saat sensor diam (~1.00 g)

// Kontrol jarak jauh via MQTT (pesan berita custom & mode tes alarm)
String customOledMsg = "";
String testAlarmMode = "";   // "", "WASPADA", atau "BAHAYA"
unsigned long lastMqttReconnect = 0;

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

// ==================== DRIVER I2C RINGAN UNTUK ADXL345 (Wire1: GPIO 18 & 19) ====================
void adxlWriteReg(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire1.beginTransmission(addr);
  Wire1.write(reg);
  Wire1.write(val);
  Wire1.endTransmission();
}

uint8_t adxlReadReg(uint8_t addr, uint8_t reg) {
  Wire1.beginTransmission(addr);
  Wire1.write(reg);
  if (Wire1.endTransmission(false) != 0) return 0x00;
  Wire1.requestFrom(addr, (uint8_t)1);
  return Wire1.available() ? Wire1.read() : 0x00;
}

bool initADXL345() {
  uint8_t candidates[2] = { ADXL345_ADDR_PRIMARY, ADXL345_ADDR_ALT };
  for (int i = 0; i < 2; i++) {
    uint8_t devId = adxlReadReg(candidates[i], ADXL345_REG_DEVID);
    if (devId == 0xE5) {
      adxlAddr = candidates[i];
      adxlWriteReg(adxlAddr, ADXL345_REG_BW_RATE, 0x0A);   // 100 Hz output data rate
      adxlWriteReg(adxlAddr, ADXL345_REG_DATA_FMT, 0x08);  // FULL_RES, range ±2g (256 LSB/g)
      adxlWriteReg(adxlAddr, ADXL345_REG_POWER_CTL, 0x08); // Measure mode aktif
      return true;
    }
  }
  return false;
}

bool readADXL345Raw(int16_t &rx, int16_t &ry, int16_t &rz) {
  Wire1.beginTransmission(adxlAddr);
  Wire1.write(ADXL345_REG_DATAX0);
  if (Wire1.endTransmission(false) != 0) return false;
  if (Wire1.requestFrom(adxlAddr, (uint8_t)6) != 6) return false;

  uint8_t x0 = Wire1.read();
  uint8_t x1 = Wire1.read();
  uint8_t y0 = Wire1.read();
  uint8_t y1 = Wire1.read();
  uint8_t z0 = Wire1.read();
  uint8_t z1 = Wire1.read();

  rx = (int16_t)((x1 << 8) | x0);
  ry = (int16_t)((y1 << 8) | y0);
  rz = (int16_t)((z1 << 8) | z0);
  return true;
}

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
  if (testAlarmMode == "BAHAYA") return "BAHAYA";
  if (testAlarmMode == "WASPADA") return "WASPADA";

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

// ==================== FUNGSI TAMPILAN OLED (PENUNJUK BERITA) ====================
void oledShowMessage(const char* title, const char* line1, const char* line2 = "") {
  if (!oledReady) return;
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(title);
  display.drawFastHLine(0, 10, SCREEN_WIDTH, SSD1306_WHITE);

  display.setCursor(0, 20);
  display.println(line1);
  if (line2[0] != '\0') {
    display.setCursor(0, 34);
    display.println(line2);
  }
  display.display();
}

void updateOledDisplay() {
  if (!oledReady) return;

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // 1. Header atas: Judul + Status WiFi/DB
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("GETARAN IoT");

  display.setCursor(74, 0);
  if (WiFi.status() == WL_CONNECTED) {
    if (mqttClient.connected() && lastDbSyncOk) {
      display.print("MQ+DB");
    } else if (mqttClient.connected()) {
      display.print("MQ:OK");
    } else if (lastDbSyncOk) {
      display.print("DB:OK");
    } else {
      display.print("WF:OK");
    }
  } else {
    display.print("WF:--");
  }
  display.drawFastHLine(0, 10, SCREEN_WIDTH, SSD1306_WHITE);

  // 2. Kotak Status Utama (Penunjuk Berita)
  if (!sensorReady) {
    display.setTextSize(1);
    display.setCursor(8, 22);
    display.println("SENSOR ADXL345 ERROR");
    display.setCursor(8, 36);
    display.println("Cek kabel SDA/SCL!");
    display.display();
    return;
  }

  const char* beritaLine = "Kondisi Normal";
  if (currentStatus == "BAHAYA") {
    oledBlink = !oledBlink;
    if (oledBlink) {
      display.fillRect(0, 13, SCREEN_WIDTH, 20, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.drawRect(0, 13, SCREEN_WIDTH, 20, SSD1306_WHITE);
      display.setTextColor(SSD1306_WHITE);
    }
    display.setTextSize(2);
    display.setCursor(16, 16);
    display.print("BAHAYA!!");
    display.setTextColor(SSD1306_WHITE);
    beritaLine = "AWAS! SEGERA EVAKUASI";
  } else if (currentStatus == "WASPADA") {
    display.fillRect(0, 13, SCREEN_WIDTH, 20, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK);
    display.setTextSize(2);
    display.setCursor(16, 16);
    display.print("WASPADA!");
    display.setTextColor(SSD1306_WHITE);
    beritaLine = "Berita: Ada Getaran!";
  } else {
    display.drawRect(0, 13, SCREEN_WIDTH, 20, SSD1306_WHITE);
    display.setTextSize(2);
    display.setCursor(40, 16);
    display.print("AMAN");
    beritaLine = "Berita: Kondisi Aman";
  }

  // 3. Baris Berita / Informasi Singkat (pakai pesan custom MQTT jika ada)
  display.setTextSize(1);
  display.setCursor(0, 36);
  if (customOledMsg.length() > 0) {
    display.print(customOledMsg.substring(0, 21));
  } else {
    display.print(beritaLine);
  }

  // 4. Data Numerik RMS & Peak
  char lineMetric[32];
  snprintf(lineMetric, sizeof(lineMetric), "RMS:%.3fg PK:%.3fg", latestRms, peakRms);
  display.setCursor(0, 46);
  display.print(lineMetric);

  // 5. Footer: Alamat IP ESP32
  display.setCursor(0, 56);
  if (WiFi.status() == WL_CONNECTED) {
    display.print("IP:");
    display.print(WiFi.localIP());
  } else {
    display.print("WiFi Terputus...");
  }

  display.display();
}

// Kalibrasi baseline gravitasi saat alat dalam kondisi diam
void kalibrasiSensor() {
  if (!sensorReady) return;
  Serial.println("[KALIBRASI] Jangan gerakkan sensor ADXL345...");
  oledShowMessage("KALIBRASI SENSOR", "Jangan gerakkan alat", "Mohon tunggu...");

  const int numSamples = 100;
  float totalA = 0.0f;
  int validCount = 0;
  for (int i = 0; i < numSamples; i++) {
    int16_t rawX, rawY, rawZ;
    if (readADXL345Raw(rawX, rawY, rawZ)) {
      float gx = rawX / ACCEL_SCALE_LSB_PER_G;
      float gy = rawY / ACCEL_SCALE_LSB_PER_G;
      float gz = rawZ / ACCEL_SCALE_LSB_PER_G;
      totalA += sqrtf(gx * gx + gy * gy + gz * gz);
      validCount++;
    }
    delay(5);
  }

  if (validCount > 0) {
    baselineG = totalA / validCount;
  }
  peakRms = 0.0f;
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

// ==================== KOMUNIKASI MQTT DUA ARAH ====================
String extractJsonString(const String& json, const char* key) {
  String pattern = String("\"") + key + "\":\"";
  int start = json.indexOf(pattern);
  if (start < 0) return "";
  start += pattern.length();
  int end = json.indexOf("\"", start);
  if (end < 0) return "";
  return json.substring(start, end);
}

void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String msg;
  msg.reserve(length + 1);
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  Serial.printf("[MQTT CMD] %s -> %s\n", topic, msg.c_str());

  String cmd = extractJsonString(msg, "cmd");
  if (cmd == "oled_msg") {
    customOledMsg = extractJsonString(msg, "text");
    updateOledDisplay();
  } else if (cmd == "oled_auto") {
    customOledMsg = "";
    updateOledDisplay();
  } else if (cmd == "test_alarm") {
    String level = extractJsonString(msg, "level");
    if (level == "BAHAYA" || level == "WASPADA") {
      testAlarmMode = level;
      currentStatus = level;
    } else {
      testAlarmMode = "";
      currentStatus = classifyStatus(latestRms);
    }
    updateOledDisplay();
  } else if (cmd == "threshold") {
    int wIdx = msg.indexOf("\"warn\":");
    int dIdx = msg.indexOf("\"danger\":");
    if (wIdx >= 0 && dIdx >= 0) {
      float newWarn   = msg.substring(wIdx + 7).toFloat();
      float newDanger = msg.substring(dIdx + 9).toFloat();
      if (newWarn > 0.005f && newDanger > newWarn && newDanger <= 4.0f) {
        warnThreshold   = newWarn;
        dangerThreshold = newDanger;
        Serial.printf("[MQTT] Threshold diperbarui -> Waspada: %.3f g | Bahaya: %.3f g\n",
                      warnThreshold, dangerThreshold);
      }
    }
  } else if (cmd == "calibrate") {
    kalibrasiSensor();
    updateOledDisplay();
  } else if (cmd == "reset_peak") {
    peakRms = 0.0f;
    updateOledDisplay();
  } else if (cmd == "reboot") {
    oledShowMessage("RESTART ESP32...", "Perintah dari Web", "Mohon tunggu...");
    delay(600);
    ESP.restart();
  }
}

void ensureMqttConnected() {
  if (WiFi.status() != WL_CONNECTED || mqttClient.connected()) return;

  unsigned long now = millis();
  if (now - lastMqttReconnect < 5000) return;
  lastMqttReconnect = now;

  String clientId = "esp32_getaran_" + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.printf("[MQTT] Menghubungkan ke %s:%d...\n", MQTT_BROKER, MQTT_PORT);

  if (mqttClient.connect(clientId.c_str(), nullptr, nullptr, MQTT_TOPIC_STATUS, 0, true, "OFFLINE")) {
    Serial.println("[MQTT] Terhubung ke broker!");
    mqttClient.publish(MQTT_TOPIC_STATUS, "ONLINE", true);
    mqttClient.subscribe(MQTT_TOPIC_CMD);
    Serial.printf("[MQTT] Subscribe perintah: %s\n", MQTT_TOPIC_CMD);
  } else {
    Serial.printf("[MQTT] Gagal konek (rc=%d), coba lagi 5 detik...\n", mqttClient.state());
  }
}

void publishMqttTelemetry() {
  if (!mqttClient.connected()) return;

  String safeOled = customOledMsg;
  safeOled.replace("\"", "'");

  char payload[420];
  snprintf(
    payload, sizeof(payload),
    "{\"rms\":%.4f,\"peak\":%.4f,\"ax\":%.3f,\"ay\":%.3f,\"az\":%.3f,"
    "\"resultant\":%.4f,\"warnThreshold\":%.3f,\"dangerThreshold\":%.3f,"
    "\"status\":\"%s\",\"oledMessage\":\"%s\",\"rssi\":%d,\"ip\":\"%s\",\"uptimeSec\":%lu}",
    latestRms, peakRms, latestAx, latestAy, latestAz, latestResultant,
    warnThreshold, dangerThreshold, currentStatus.c_str(), safeOled.c_str(),
    WiFi.RSSI(), WiFi.localIP().toString().c_str(), millis() / 1000UL
  );
  mqttClient.publish(MQTT_TOPIC_TELEMETRY, payload);
}

// Mengirim data sensor ke server PHP + MySQL (phpMyAdmin) via HTTP POST JSON
void sendToDatabaseServer() {
  if (SERVER_INGEST_URL[0] == '\0' || WiFi.status() != WL_CONNECTED) {
    lastDbSyncOk = false;
    return;
  }

  HTTPClient http;
  http.setTimeout(1200);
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

  int httpCode = http.POST(payload);
  lastDbSyncOk = (httpCode == 200);

  // Sinkronkan batas threshold jika diubah dari Dashboard Website / MySQL
  if (httpCode == 200) {
    String resp = http.getString();
    int wIdx = resp.indexOf("\"warnThreshold\":");
    int dIdx = resp.indexOf("\"dangerThreshold\":");
    if (wIdx >= 0 && dIdx >= 0) {
      float newWarn   = resp.substring(wIdx + 16).toFloat();
      float newDanger = resp.substring(dIdx + 18).toFloat();
      if (newWarn > 0.005f && newDanger > newWarn && newDanger <= 4.0f) {
        warnThreshold   = newWarn;
        dangerThreshold = newDanger;
      }
    }
  }
  http.end();
}

// ==================== PEMBACAAN SENSOR & PEMBARUAN LED ====================
void updateSensorSampling() {
  if (!sensorReady) return;

  unsigned long now = millis();
  if (now - lastSampleTime < SAMPLE_MS) return;
  lastSampleTime = now;

  int16_t rawX, rawY, rawZ;
  if (!readADXL345Raw(rawX, rawY, rawZ)) return;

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
    publishMqttTelemetry();
    sendToDatabaseServer();
    updateOledDisplay();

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

  Serial.println("\n=== Sistem Monitoring Getaran Tanah IoT (ESP32 + ADXL345 + OLED) ===");

  // 1. Inisialisasi 2 jalur I2C terpisah:
  //    Wire  (GPIO 21/22) -> OLED SSD1306
  //    Wire1 (GPIO 18/19) -> Sensor ADXL345
  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);
  Wire.setClock(100000);
  Wire1.begin(ADXL_SDA_PIN, ADXL_SCL_PIN);
  Wire1.setClock(100000);

  // Scan cepat kedua jalur I2C
  Serial.print("[I2C0 OLED 21/22] Terdeteksi:");
  int found0 = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf(" 0x%02X", addr);
      found0++;
    }
  }
  if (found0 == 0) Serial.print(" (tidak ada)");
  Serial.println();

  Serial.print("[I2C1 ADXL 18/19] Terdeteksi:");
  int found1 = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire1.beginTransmission(addr);
    if (Wire1.endTransmission() == 0) {
      Serial.printf(" 0x%02X", addr);
      found1++;
    }
  }
  if (found1 == 0) Serial.print(" (tidak ada)");
  Serial.println();

  // 2. Inisialisasi layar OLED SSD1306 (coba 0x3C lalu 0x3D otomatis)
  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    oledReady = true;
    Serial.println("[OLED] Layar SSD1306 terdeteksi dan siap digunakan (I2C 0x3C).");
    oledShowMessage("GETARAN IoT", "ESP32 + ADXL345", "Kelompok Cemara");
    delay(1200);
  } else if (display.begin(SSD1306_SWITCHCAPVCC, 0x3D)) {
    oledReady = true;
    Serial.println("[OLED] Layar SSD1306 terdeteksi dan siap digunakan (I2C 0x3D).");
    oledShowMessage("GETARAN IoT", "ESP32 + ADXL345", "Kelompok Cemara");
    delay(1200);
  } else {
    oledReady = false;
    Serial.println("[OLED] Tidak terdeteksi pada alamat 0x3C maupun 0x3D (lanjut tanpa OLED).");
  }

  // 3. Inisialisasi sensor ADXL345 (I2C 0x53 / 0x1D)
  if (initADXL345()) {
    sensorReady = true;
    Serial.printf("[ADXL345] Sensor terdeteksi dan siap digunakan (I2C 0x%02X).\n", adxlAddr);
    kalibrasiSensor();
  } else {
    sensorReady = false;
    Serial.println("[ADXL345] GAGAL terdeteksi! Periksa kabel VCC(3V3/VIN), GND, SDA(GPIO18), SCL(GPIO19).");
    oledShowMessage("ERROR ADXL345!", "Sensor tidak terbaca", "Cek SDA(18) SCL(19)");
    delay(1500);
  }

  // 4. Hubungkan ke jaringan Wi-Fi & siapkan MQTT
  oledShowMessage("HUBUNGKAN WIFI...", WIFI_SSID, "Mohon tunggu...");
  connectWiFi();

  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setBufferSize(512);
  mqttClient.setCallback(onMqttMessage);
  ensureMqttConnected();
  updateOledDisplay();

  // 5. Daftarkan rute HTTP WebServer & API JSON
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
  ensureMqttConnected();
  mqttClient.loop();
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
