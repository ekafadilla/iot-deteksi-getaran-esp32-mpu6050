#pragma once
#include <pgmspace.h>

// Halaman dashboard web monitoring yang disimpan di Flash (PROGMEM) ESP32
const char WEB_PAGE_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Monitoring Getaran Tanah — ESP32 &amp; MPU6050</title>
  <meta name="description" content="Dashboard web real-time sistem deteksi getaran tanah berbasis IoT menggunakan ESP32 dan sensor MPU6050." />
  <style>
/* ==========================================================================
   Sistem Monitoring Getaran Tanah Berbasis IoT (ESP32 & MPU6050)
   Desain UI Dark Telemetry — Bersih, Kontras Tinggi, Responsif
   ========================================================================== */

:root {
  --bg-page: #0d1117;
  --bg-panel: #161b22;
  --bg-panel-elevated: #1c222b;
  --bg-input: #0f141b;
  --border-subtle: rgba(240, 246, 252, 0.1);
  --border-strong: rgba(240, 246, 252, 0.18);

  --text-primary: #f0f6fc;
  --text-secondary: #9aa4b2;
  --text-muted: #6e7887;

  /* Status Banner Palettes */
  --state-offline-bg: linear-gradient(135deg, #8b98a8 0%, #6d7a8a 100%);
  --state-offline-text: #ffffff;

  --state-safe-bg: linear-gradient(135deg, #16804a 0%, #116239 100%);
  --state-safe-accent: #22c55e;

  --state-warn-bg: linear-gradient(135deg, #c27803 0%, #9a5d02 100%);
  --state-warn-accent: #f59e0b;

  --state-danger-bg: linear-gradient(135deg, #c81e1e 0%, #991b1b 100%);
  --state-danger-accent: #ef4444;

  --radius-lg: 16px;
  --radius-md: 12px;
  --radius-sm: 8px;

  --font-sans: "Inter", -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
  --font-mono: "JetBrains Mono", ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
}

*,
*::before,
*::after {
  box-sizing: border-box;
  margin: 0;
  padding: 0;
}

html,
body {
  background-color: var(--bg-page);
  color: var(--text-primary);
  font-family: var(--font-sans);
  line-height: 1.5;
  -webkit-font-smoothing: antialiased;
  min-height: 100vh;
}

.app-shell {
  max-width: 1040px;
  margin: 0 auto;
  padding: 20px 18px 40px;
  display: flex;
  flex-direction: column;
  gap: 16px;
}

/* ================= TOP UTILITY HEADER ================= */
.top-bar {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 12px 16px;
  background: var(--bg-panel);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-md);
}

.brand {
  display: flex;
  flex-direction: column;
  gap: 2px;
}

.brand-title {
  font-size: 0.95rem;
  font-weight: 700;
  color: var(--text-primary);
  letter-spacing: -0.01em;
}

.brand-sub {
  font-size: 0.78rem;
  color: var(--text-secondary);
}

.connection-bar {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 8px;
}

.input-group {
  display: flex;
  align-items: center;
  background: var(--bg-input);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-sm);
  padding: 2px 4px 2px 10px;
  transition: border-color 0.2s ease;
}

.input-group:focus-within {
  border-color: #388bfd;
}

.input-prefix {
  font-size: 0.78rem;
  color: var(--text-muted);
  font-family: var(--font-mono);
  user-select: none;
}

.ip-input {
  background: transparent;
  border: none;
  color: var(--text-primary);
  font-family: var(--font-mono);
  font-size: 0.82rem;
  width: 142px;
  padding: 6px 6px;
  outline: none;
}

.btn {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  padding: 7px 12px;
  border-radius: var(--radius-sm);
  border: 1px solid var(--border-subtle);
  background: var(--bg-panel-elevated);
  color: var(--text-primary);
  font-family: var(--font-sans);
  font-size: 0.8rem;
  font-weight: 600;
  cursor: pointer;
  transition: background-color 0.16s ease, border-color 0.16s ease, transform 0.1s ease;
  white-space: nowrap;
}

.btn:hover {
  background: #252d39;
  border-color: var(--border-strong);
}

.btn:active {
  transform: translateY(1px);
}

.btn-primary {
  background: #1f6feb;
  border-color: #388bfd;
  color: #ffffff;
}

.btn-primary:hover {
  background: #2b7bf0;
}

.btn-toggle.active {
  background: #1a4d2e;
  border-color: #22c55e;
  color: #dcfce7;
}

.btn-sound.active {
  background: #3b2608;
  border-color: #f59e0b;
  color: #fef3c7;
}

.btn-sm {
  padding: 5px 10px;
  font-size: 0.75rem;
}

/* ================= HERO STATUS BANNER ================= */
.status-banner {
  position: relative;
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 16px;
  padding: 26px 28px;
  border-radius: var(--radius-lg);
  background: var(--state-offline-bg);
  color: var(--state-offline-text);
  box-shadow: 0 10px 30px rgba(0, 0, 0, 0.28);
  transition: background 0.3s ease, box-shadow 0.3s ease;
  overflow: hidden;
}

.status-banner[data-state="AMAN"] {
  background: var(--state-safe-bg);
}

.status-banner[data-state="WASPADA"] {
  background: var(--state-warn-bg);
}

.status-banner[data-state="BAHAYA"] {
  background: var(--state-danger-bg);
  box-shadow: 0 12px 36px rgba(220, 38, 38, 0.35);
  animation: dangerPulse 1.1s ease-in-out infinite;
}

@keyframes dangerPulse {
  0%, 100% {
    filter: brightness(1);
  }
  50% {
    filter: brightness(1.12);
  }
}

.status-left {
  display: flex;
  flex-direction: column;
  gap: 6px;
  min-width: 240px;
  flex: 1;
}

.status-title {
  font-size: clamp(1.85rem, 4vw, 2.75rem);
  font-weight: 800;
  letter-spacing: -0.02em;
  line-height: 1.08;
  text-transform: uppercase;
}

.status-desc {
  font-size: 0.94rem;
  color: rgba(255, 255, 255, 0.9);
  font-weight: 400;
}

.status-right {
  text-align: right;
  display: flex;
  flex-direction: column;
  align-items: flex-end;
  gap: 2px;
}

.rms-value-wrap {
  display: flex;
  align-items: baseline;
  gap: 6px;
}

.rms-value {
  font-family: var(--font-mono);
  font-size: clamp(2rem, 4vw, 2.75rem);
  font-weight: 800;
  letter-spacing: -0.02em;
  line-height: 1.05;
  font-variant-numeric: tabular-nums;
}

.rms-unit {
  font-size: 1.05rem;
  font-weight: 600;
  opacity: 0.9;
}

.rms-caption {
  font-size: 0.85rem;
  color: rgba(255, 255, 255, 0.88);
}

/* ================= SIMULATION QUICK BAR ================= */
.sim-bar {
  display: none;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 10px 16px;
  background: #142233;
  border: 1px solid rgba(56, 139, 253, 0.35);
  border-radius: var(--radius-md);
}

.sim-bar.visible {
  display: flex;
}

.sim-info {
  font-size: 0.82rem;
  color: #cfe4ff;
}

.sim-actions {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
}

.btn-sim-safe {
  border-color: rgba(34, 197, 94, 0.45);
  color: #86efac;
}

.btn-sim-warn {
  border-color: rgba(245, 158, 11, 0.45);
  color: #fde68a;
}

.btn-sim-danger {
  border-color: rgba(239, 68, 68, 0.5);
  color: #fca5a5;
}

/* ================= PANELS ================= */
.panel {
  background: var(--bg-panel);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-lg);
  padding: 20px 22px;
  display: flex;
  flex-direction: column;
  gap: 14px;
}

.panel-header {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.panel-title {
  font-size: 0.96rem;
  font-weight: 700;
  color: var(--text-primary);
}

.panel-meta {
  font-size: 0.78rem;
  color: var(--text-secondary);
  font-family: var(--font-mono);
}

/* ================= CHART ================= */
.chart-container {
  position: relative;
  width: 100%;
  height: 290px;
}

#vibrationChart {
  width: 100%;
  height: 100%;
  display: block;
}

.chart-legend {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding-top: 2px;
}

.legend-items {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 18px;
}

.legend-item {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  font-size: 0.82rem;
  color: var(--text-secondary);
  font-weight: 500;
}

.swatch {
  width: 12px;
  height: 12px;
  border-radius: 3px;
  display: inline-block;
}

.swatch-safe { background: #16a34a; }
.swatch-warn { background: #d97706; }
.swatch-danger { background: #dc2626; }

/* ================= SENSOR DATA GRID ================= */
.metrics-grid {
  display: grid;
  grid-template-columns: repeat(6, minmax(0, 1fr));
  gap: 12px;
}

.metric-card {
  background: var(--bg-panel-elevated);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-md);
  padding: 14px 14px;
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.metric-label {
  font-size: 0.76rem;
  color: var(--text-secondary);
  font-weight: 500;
}

.metric-value {
  font-family: var(--font-mono);
  font-size: 1.2rem;
  font-weight: 700;
  color: var(--text-primary);
  font-variant-numeric: tabular-nums;
}

.metric-unit {
  font-size: 0.85rem;
  font-weight: 500;
  color: var(--text-secondary);
  margin-left: 2px;
}

.sensor-footer {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding-top: 6px;
  border-top: 1px solid var(--border-subtle);
}

.conn-status {
  display: inline-flex;
  align-items: center;
  gap: 8px;
  font-size: 0.82rem;
  color: var(--text-secondary);
}

.status-dot {
  width: 9px;
  height: 9px;
  border-radius: 50%;
  background: #ef4444;
  flex-shrink: 0;
}

.status-dot.connected {
  background: #22c55e;
}

.status-dot.sim {
  background: #388bfd;
}

.sensor-actions {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
}

/* ================= TWO-COLUMN LOWER SECTION ================= */
.lower-grid {
  display: grid;
  grid-template-columns: 1fr 1.35fr;
  gap: 16px;
}

/* Threshold calibration form */
.config-form {
  display: flex;
  flex-direction: column;
  gap: 12px;
}

.field-row {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 10px;
}

.field {
  display: flex;
  flex-direction: column;
  gap: 5px;
}

.field label {
  font-size: 0.78rem;
  color: var(--text-secondary);
  font-weight: 600;
}

.field input {
  background: var(--bg-input);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-sm);
  padding: 8px 10px;
  color: var(--text-primary);
  font-family: var(--font-mono);
  font-size: 0.88rem;
  outline: none;
}

.field input:focus {
  border-color: #388bfd;
}

.config-feedback {
  font-size: 0.78rem;
  min-height: 1.1em;
  color: #86efac;
}

/* Alert log list */
.alert-list {
  list-style: none;
  display: flex;
  flex-direction: column;
  gap: 8px;
  max-height: 196px;
  overflow-y: auto;
  padding-right: 4px;
}

.alert-empty {
  font-size: 0.82rem;
  color: var(--text-muted);
  padding: 18px 12px;
  text-align: center;
  background: var(--bg-input);
  border-radius: var(--radius-sm);
  border: 1px dashed var(--border-subtle);
}

.alert-item {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 9px 12px;
  border-radius: var(--radius-sm);
  background: var(--bg-panel-elevated);
  border: 1px solid var(--border-subtle);
  font-size: 0.82rem;
}

.alert-item-left {
  display: flex;
  align-items: center;
  gap: 10px;
}

.badge {
  display: inline-block;
  padding: 2px 8px;
  border-radius: 4px;
  font-size: 0.72rem;
  font-weight: 700;
  letter-spacing: 0.03em;
}

.badge-warn {
  background: rgba(245, 158, 11, 0.18);
  color: #fbbf24;
}

.badge-danger {
  background: rgba(239, 68, 68, 0.2);
  color: #f87171;
}

.alert-time {
  font-family: var(--font-mono);
  font-size: 0.76rem;
  color: var(--text-secondary);
}

.alert-rms {
  font-family: var(--font-mono);
  font-weight: 700;
  color: var(--text-primary);
}

/* ================= DISCLAIMER FOOTER ================= */
.disclaimer {
  font-size: 0.76rem;
  color: var(--text-muted);
  text-align: center;
  padding: 4px 12px;
}

/* ================= RESPONSIVE ================= */
@media (max-width: 900px) {
  .metrics-grid {
    grid-template-columns: repeat(3, minmax(0, 1fr));
  }
  .lower-grid {
    grid-template-columns: 1fr;
  }
}

@media (max-width: 600px) {
  .app-shell {
    padding: 12px 12px 28px;
  }
  .status-banner {
    padding: 20px 18px;
  }
  .status-right {
    align-items: flex-start;
    text-align: left;
  }
  .metrics-grid {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }
  .chart-container {
    height: 230px;
  }
}

</style>
</head>
<body>
  <main class="app-shell">
    <!-- Bar Koneksi & Kontrol Cepat -->
    <header class="top-bar">
      <div class="brand">
        <span class="brand-title">Sistem Monitoring Getaran IoT</span>
        <span class="brand-sub">ESP32 + Sensor MPU6050 (I2C) &bull; Berbasis Website</span>
      </div>

      <div class="connection-bar">
        <div class="input-group" title="Masukkan alamat IP ESP32 pada jaringan Wi-Fi yang sama">
          <span class="input-prefix">http://</span>
          <input id="espHostInput" class="ip-input" type="text" placeholder="192.168.1.50" aria-label="Alamat IP ESP32" />
        </div>
        <button id="btnConnect" class="btn btn-primary" type="button">Hubungkan</button>
        <button id="btnSoundToggle" class="btn btn-sound active" type="button" aria-pressed="true">Suara: Klik untuk aktifkan</button>
      </div>
    </header>

    <!-- Banner Status Utama -->
    <section id="statusBanner" class="status-banner" data-state="OFFLINE" aria-live="polite">
      <div class="status-left">
        <h1 id="statusTitle" class="status-title">TIDAK TERHUBUNG</h1>
        <p id="statusDesc" class="status-desc">Pastikan perangkat dan ESP32 berada di jaringan WiFi yang sama.</p>
      </div>
      <div class="status-right">
        <div class="rms-value-wrap">
          <span id="rmsValue" class="rms-value">0.000</span>
          <span class="rms-unit">g</span>
        </div>
        <span class="rms-caption">level getaran (RMS)</span>
      </div>
    </section>

    <!-- Panel Grafik Real-Time (60 Data Terakhir) -->
    <section class="panel" aria-label="Grafik getaran real-time">
      <div class="panel-header">
        <h2 class="panel-title">Grafik getaran (60 data terakhir)</h2>
        <span id="sampleInfo" class="panel-meta">Interval 500 ms &bull; Resultan A: 0.000 g</span>
      </div>

      <div class="chart-container">
        <canvas id="vibrationChart" aria-label="Grafik garis level getaran dalam satuan g"></canvas>
      </div>

      <div class="chart-legend">
        <div class="legend-items">
          <span class="legend-item"><span class="swatch swatch-safe"></span>Aman</span>
          <span class="legend-item"><span class="swatch swatch-warn"></span>Waspada</span>
          <span class="legend-item"><span class="swatch swatch-danger"></span>Bahaya</span>
        </div>
        <span id="lastUpdateText" class="panel-meta">Belum ada data</span>
      </div>
    </section>

    <!-- Panel Detail Data Sensor -->
    <section class="panel" aria-label="Detail data sensor MPU6050">
      <div class="panel-header">
        <h2 class="panel-title">Data sensor</h2>
      </div>

      <div class="metrics-grid">
        <div class="metric-card">
          <span class="metric-label">Puncak (maks)</span>
          <span class="metric-value"><span id="valPeak">0.000</span><span class="metric-unit">g</span></span>
        </div>
        <div class="metric-card">
          <span class="metric-label">Percepatan X</span>
          <span class="metric-value"><span id="valAx">0.00</span><span class="metric-unit">g</span></span>
        </div>
        <div class="metric-card">
          <span class="metric-label">Percepatan Y</span>
          <span class="metric-value"><span id="valAy">0.00</span><span class="metric-unit">g</span></span>
        </div>
        <div class="metric-card">
          <span class="metric-label">Percepatan Z</span>
          <span class="metric-value"><span id="valAz">0.00</span><span class="metric-unit">g</span></span>
        </div>
        <div class="metric-card">
          <span class="metric-label">Batas waspada</span>
          <span class="metric-value"><span id="valWarn">-</span><span class="metric-unit">g</span></span>
        </div>
        <div class="metric-card">
          <span class="metric-label">Batas bahaya</span>
          <span class="metric-value"><span id="valDanger">-</span><span class="metric-unit">g</span></span>
        </div>
      </div>

      <div class="sensor-footer">
        <div class="conn-status">
          <span id="connDot" class="status-dot"></span>
          <span id="connText">Koneksi ke ESP32 terputus</span>
        </div>
        <div class="sensor-actions">
          <button id="btnResetPeak" class="btn btn-sm" type="button">Reset Puncak</button>
          <button id="btnCalibrate" class="btn btn-sm" type="button">Kalibrasi Nol ESP32</button>
        </div>
      </div>
    </section>

    <!-- Panel Kalibrasi Threshold & Riwayat Peringatan Website -->
    <section class="lower-grid">
      <article class="panel">
        <div class="panel-header">
          <h2 class="panel-title">Kalibrasi Batas Threshold</h2>
        </div>
        <form id="configForm" class="config-form">
          <div class="field-row">
            <div class="field">
              <label for="inputWarn">Batas Waspada (g)</label>
              <input id="inputWarn" type="number" step="0.01" min="0.01" max="2.00" value="0.05" required />
            </div>
            <div class="field">
              <label for="inputDanger">Batas Bahaya (g)</label>
              <input id="inputDanger" type="number" step="0.01" min="0.02" max="4.00" value="0.15" required />
            </div>
          </div>
          <button class="btn btn-primary" type="submit">Simpan Batas Threshold</button>
          <div id="configFeedback" class="config-feedback" aria-live="polite"></div>
        </form>
      </article>

      <article class="panel">
        <div class="panel-header">
          <div>
            <h2 class="panel-title">Riwayat Peringatan Getaran</h2>
            <span id="dbStatsBadge" class="panel-meta">Database: menunggu koneksi...</span>
          </div>
          <div class="sensor-actions">
            <button id="btnExportCsv" class="btn btn-sm" type="button">Export CSV</button>
            <button id="btnClearLog" class="btn btn-sm" type="button">Hapus Riwayat</button>
          </div>
        </div>
        <ul id="alertList" class="alert-list">
          <li class="alert-empty">Belum ada kejadian getaran melewati batas threshold.</li>
        </ul>
      </article>
    </section>

    <footer class="disclaimer">
      Prototipe pemantauan getaran lokal berbasis IoT (Kelompok Cemara &bull; D3 Teknik Informatika, Politeknik Negeri Indramayu). Alat ini tidak memprediksi gempa bumi dan tidak menggantikan informasi resmi BMKG.
    </footer>
  </main>

  <script>
(() => {
  "use strict";

  const MAX_POINTS = 60;
  const POLL_INTERVAL_MS = 500;
  const FETCH_TIMEOUT_MS = 1800;

  // State aplikasi
  const state = {
    connected: false,
    espBaseUrl: "",
    history: new Array(MAX_POINTS).fill(null),
    warnThreshold: 0.05,
    dangerThreshold: 0.15,
    peak: 0,
    lastStatus: "OFFLINE",
    lastAlertTs: 0,
    soundEnabled: true,
    pollTimer: null,
    alertLogs: [],
  };

  // Referensi elemen DOM
  const el = {
    espHostInput: document.getElementById("espHostInput"),
    btnConnect: document.getElementById("btnConnect"),
    btnSoundToggle: document.getElementById("btnSoundToggle"),
    statusBanner: document.getElementById("statusBanner"),
    statusTitle: document.getElementById("statusTitle"),
    statusDesc: document.getElementById("statusDesc"),
    rmsValue: document.getElementById("rmsValue"),
    sampleInfo: document.getElementById("sampleInfo"),
    lastUpdateText: document.getElementById("lastUpdateText"),
    canvas: document.getElementById("vibrationChart"),
    valPeak: document.getElementById("valPeak"),
    valAx: document.getElementById("valAx"),
    valAy: document.getElementById("valAy"),
    valAz: document.getElementById("valAz"),
    valWarn: document.getElementById("valWarn"),
    valDanger: document.getElementById("valDanger"),
    connDot: document.getElementById("connDot"),
    connText: document.getElementById("connText"),
    btnResetPeak: document.getElementById("btnResetPeak"),
    btnCalibrate: document.getElementById("btnCalibrate"),
    configForm: document.getElementById("configForm"),
    inputWarn: document.getElementById("inputWarn"),
    inputDanger: document.getElementById("inputDanger"),
    configFeedback: document.getElementById("configFeedback"),
    alertList: document.getElementById("alertList"),
    dbStatsBadge: document.getElementById("dbStatsBadge"),
    btnExportCsv: document.getElementById("btnExportCsv"),
    btnClearLog: document.getElementById("btnClearLog"),
  };

  // AudioContext untuk alarm peringatan browser (tanpa file audio eksternal)
  let audioCtx = null;
  function playAlertBeep(isDanger) {
    if (!state.soundEnabled) return;
    try {
      if (!audioCtx) {
        const AudioCtor = window.AudioContext || window.webkitAudioContext;
        if (!AudioCtor) return;
        audioCtx = new AudioCtor();
      }
      if (audioCtx.state === "suspended") {
        audioCtx.resume();
      }
      const now = audioCtx.currentTime;
      const pulses = isDanger ? 3 : 1;
      for (let i = 0; i < pulses; i++) {
        const osc = audioCtx.createOscillator();
        const gain = audioCtx.createGain();
        osc.type = isDanger ? "sawtooth" : "sine";
        osc.frequency.setValueAtTime(isDanger ? 880 : 620, now + i * 0.18);
        gain.gain.setValueAtTime(0.08, now + i * 0.18);
        gain.gain.exponentialRampToValueAtTime(0.001, now + i * 0.18 + 0.14);
        osc.connect(gain);
        gain.connect(audioCtx.destination);
        osc.start(now + i * 0.18);
        osc.stop(now + i * 0.18 + 0.15);
      }
    } catch (_) {
      // Abaikan jika browser memblokir autoplay audio
    }
  }

  /* ================= ALARM & NOTIFIKASI BAHAYA ================= */
  let audioUnlocked = false;
  let toastTimer = null;

  function playSiren() {
    if (!state.soundEnabled || !audioCtx || audioCtx.state !== "running") return;
    const now = audioCtx.currentTime;
    const osc = audioCtx.createOscillator();
    const gain = audioCtx.createGain();
    osc.type = "square";
    for (let i = 0; i < 4; i++) {
      osc.frequency.setValueAtTime(960, now + i * 0.5);
      osc.frequency.setValueAtTime(640, now + i * 0.5 + 0.25);
    }
    gain.gain.setValueAtTime(0.25, now);
    osc.connect(gain);
    gain.connect(audioCtx.destination);
    osc.start(now);
    osc.stop(now + 2);
  }

  function showDangerToast(message) {
    let box = document.getElementById("dangerToast");
    if (!box) {
      box = document.createElement("div");
      box.id = "dangerToast";
      box.setAttribute("role", "alert");
      box.style.cssText = "position:fixed;top:16px;right:16px;z-index:9999;max-width:min(360px,calc(100vw - 32px));padding:16px;border-radius:12px;background:#b91c1c;color:#fff;box-shadow:0 8px 30px rgba(0,0,0,.5);font-weight:600;";
      const text = document.createElement("div");
      const close = document.createElement("button");
      close.type = "button";
      close.textContent = "Tutup";
      close.style.cssText = "margin-top:10px;padding:6px 14px;border:0;border-radius:8px;background:#fff;color:#991b1b;font-weight:700;cursor:pointer;";
      close.addEventListener("click", () => { box.style.display = "none"; });
      box.append(text, close);
      document.body.appendChild(box);
    }
    box.firstChild.textContent = message;
    box.style.display = "block";
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => { box.style.display = "none"; }, 10000);
  }

  function alarmBahaya(rms) {
    const message = "BAHAYA! Getaran kuat " + rms.toFixed(3) + " g (" + new Date().toLocaleTimeString("id-ID") + ")";
    showDangerToast("⚠️ " + message);
    playSiren();
    if (navigator.vibrate) navigator.vibrate([300, 100, 300]);
    if ("Notification" in window && Notification.permission === "granted") {
      try {
        new Notification("Peringatan Getaran", { body: message, tag: "getaran-bahaya", renotify: true });
      } catch (_) {}
    }
  }

  // Browser baru mengizinkan suara & notifikasi setelah halaman diklik
  document.addEventListener("click", () => {
    if (audioUnlocked) return;
    audioUnlocked = true;
    const AudioCtor = window.AudioContext || window.webkitAudioContext;
    if (AudioCtor) {
      if (!audioCtx) audioCtx = new AudioCtor();
      audioCtx.resume();
    }
    if ("Notification" in window && Notification.permission === "default") {
      Notification.requestPermission();
    }
    const btn = document.getElementById("btnSoundToggle");
    btn.textContent = state.soundEnabled ? "Suara: Aktif" : "Suara: Mati";
  });

  function detectDefaultHost() {
    const saved = localStorage.getItem("esp32_host");
    if (window.location.protocol.startsWith("http") && window.location.host) {
      // Halaman disajikan langsung oleh ESP32 atau server lokal Python
      el.espHostInput.value = window.location.host;
      state.espBaseUrl = "";
      return;
    }
    if (saved) {
      el.espHostInput.value = saved;
      state.espBaseUrl = normalizeBaseUrl(saved);
    } else {
      el.espHostInput.value = "192.168.1.50";
      state.espBaseUrl = "http://192.168.1.50";
    }
  }

  function normalizeBaseUrl(raw) {
    const trimmed = (raw || "").trim().replace(/\/+$/, "");
    if (!trimmed) return "";
    if (/^https?:\/\//i.test(trimmed)) return trimmed;
    return "http://" + trimmed;
  }

  function classifyStatus(rms, warn, danger) {
    if (rms >= danger) return "BAHAYA";
    if (rms >= warn) return "WASPADA";
    return "AMAN";
  }

  function updateBanner(status, rms) {
    el.statusBanner.setAttribute("data-state", status);
    el.rmsValue.textContent = rms.toFixed(3);

    if (status === "OFFLINE") {
      el.statusTitle.textContent = "TIDAK TERHUBUNG";
      el.statusDesc.textContent = "Pastikan perangkat dan ESP32 berada di jaringan WiFi yang sama.";
    } else if (status === "AMAN") {
      el.statusTitle.textContent = "AMAN";
      el.statusDesc.textContent = "Kondisi normal — tidak terdeteksi getaran signifikan di sekitar sensor.";
    } else if (status === "WASPADA") {
      el.statusTitle.textContent = "WASPADA";
      el.statusDesc.textContent = "Getaran sedang terdeteksi melewati batas waspada. Tetap pantau kondisi sekitar.";
    } else if (status === "BAHAYA") {
      el.statusTitle.textContent = "BAHAYA";
      el.statusDesc.textContent = "PERINGATAN! Getaran kuat terdeteksi melewati batas bahaya. Segera lakukan tindakan keselamatan.";
    }
  }

  function setDisconnectedUI() {
    state.connected = false;
    state.lastStatus = "OFFLINE";
    updateBanner("OFFLINE", 0);
    el.valPeak.textContent = "0.000";
    el.valAx.textContent = "0.00";
    el.valAy.textContent = "0.00";
    el.valAz.textContent = "0.00";
    el.valWarn.textContent = "-";
    el.valDanger.textContent = "-";
    el.connDot.className = "status-dot";
    el.connText.textContent = "Koneksi ke ESP32 terputus";
    drawChart();
  }

  function pushAlertLog(status, rms) {
    const now = Date.now();
    // Cooldown 3 detik agar log peringatan di website tidak spam
    if (status === state.lastStatus && now - state.lastAlertTs < 3000) return;
    if (status !== "WASPADA" && status !== "BAHAYA") return;

    state.lastAlertTs = now;
    const timeStr = new Date().toLocaleTimeString("id-ID", {
      hour: "2-digit",
      minute: "2-digit",
      second: "2-digit",
    });

    state.alertLogs.unshift({ status, rms, timeStr });
    if (state.alertLogs.length > 25) state.alertLogs.pop();
    renderAlertLogs();
    if (status === "BAHAYA") alarmBahaya(rms);
      else playAlertBeep(false);
  }

  function renderAlertLogs() {
    if (state.alertLogs.length === 0) {
      el.alertList.innerHTML = '<li class="alert-empty">Belum ada kejadian getaran melewati batas threshold.</li>';
      return;
    }
    el.alertList.innerHTML = state.alertLogs
      .map((item) => {
        const cls = item.status === "BAHAYA" ? "badge-danger" : "badge-warn";
        return (
          '<li class="alert-item">' +
          '<div class="alert-item-left">' +
          '<span class="badge ' + cls + '">' + item.status + "</span>" +
          '<span class="alert-time">' + item.timeStr + "</span>" +
          "</div>" +
          '<span class="alert-rms">' + item.rms.toFixed(3) + " g</span>" +
          "</li>"
        );
      })
      .join("");
  }

  function applySensorReading(data) {
    const rms = Math.max(0, Number(data.rms) || 0);
    const ax = Number(data.ax) || 0;
    const ay = Number(data.ay) || 0;
    const az = Number(data.az) || 0;
    const resultant = Number(data.resultant) || Math.sqrt(ax * ax + ay * ay + az * az);

    if (typeof data.warnThreshold === "number" && data.warnThreshold > 0) {
      state.warnThreshold = data.warnThreshold;
    }
    if (typeof data.dangerThreshold === "number" && data.dangerThreshold > 0) {
      state.dangerThreshold = data.dangerThreshold;
    }

    const peak = typeof data.peak === "number" ? data.peak : Math.max(state.peak, rms);
    state.peak = peak;

    state.history.push(rms);
    if (state.history.length > MAX_POINTS) state.history.shift();

    const status = data.status || classifyStatus(rms, state.warnThreshold, state.dangerThreshold);
    updateBanner(status, rms);
    pushAlertLog(status, rms);
    state.lastStatus = status;

    el.valPeak.textContent = peak.toFixed(3);
    el.valAx.textContent = ax.toFixed(2);
    el.valAy.textContent = ay.toFixed(2);
    el.valAz.textContent = az.toFixed(2);
    el.valWarn.textContent = state.warnThreshold.toFixed(2);
    el.valDanger.textContent = state.dangerThreshold.toFixed(2);

    el.sampleInfo.textContent =
      "Interval " + POLL_INTERVAL_MS + " ms • Resultan A: " + resultant.toFixed(3) + " g";
    el.lastUpdateText.textContent =
      "Pembaruan: " + new Date().toLocaleTimeString("id-ID");

    el.connDot.className = "status-dot connected";
    const hostInfo = data.ip ? " (" + data.ip + ")" : "";
    const rssiInfo = typeof data.rssi === "number" ? " • RSSI " + data.rssi + " dBm" : "";
    el.connText.textContent = "Terhubung ke ESP32" + hostInfo + rssiInfo;

    if (data.db && el.dbStatsBadge) {
      el.dbStatsBadge.textContent =
        "Database SQLite • " +
        data.db.totalReadings +
        " rekaman • " +
        data.db.totalAlerts +
        " peringatan";
    }

    drawChart();
  }

  /* ================= CANVAS GRAFIK 60 DATA REAL-TIME ================= */
  function drawChart() {
    const canvas = el.canvas;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const rect = canvas.getBoundingClientRect();
    const width = Math.max(280, Math.floor(rect.width));
    const height = Math.max(180, Math.floor(rect.height));

    if (canvas.width !== width * dpr || canvas.height !== height * dpr) {
      canvas.width = width * dpr;
      canvas.height = height * dpr;
    }

    const ctx = canvas.getContext("2d");
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, width, height);

    const pad = { top: 14, right: 14, bottom: 28, left: 48 };
    const plotW = width - pad.left - pad.right;
    const plotH = height - pad.top - pad.bottom;

    // Skala Y dinamis (minimum 0.24 g sesuai rancangan dashboard laporan)
    const validVals = state.history.filter((v) => v !== null);
    const maxData = validVals.length ? Math.max(...validVals) : 0;
    const yMax = Math.max(0.24, Math.ceil(Math.max(maxData, state.dangerThreshold * 1.35) / 0.06) * 0.06);

    const yToPx = (val) => pad.top + plotH - (Math.min(Math.max(val, 0), yMax) / yMax) * plotH;
    const xToPx = (idx) => pad.left + (idx / (MAX_POINTS - 1)) * plotW;

    const yZero = yToPx(0);
    const yWarn = yToPx(state.warnThreshold);
    const yDanger = yToPx(state.dangerThreshold);
    const yTop = yToPx(yMax);

    // 3 Zona Warna Latar (Hijau = Aman, Kuning = Waspada, Merah = Bahaya)
    ctx.fillStyle = "rgba(22, 163, 74, 0.22)";
    ctx.fillRect(pad.left, yWarn, plotW, yZero - yWarn);

    ctx.fillStyle = "rgba(217, 119, 6, 0.20)";
    ctx.fillRect(pad.left, yDanger, plotW, yWarn - yDanger);

    ctx.fillStyle = "rgba(220, 38, 38, 0.22)";
    ctx.fillRect(pad.left, yTop, plotW, yDanger - yTop);

    // Garis grid horizontal halus + label sumbu Y
    ctx.font = "11px " + getComputedStyle(document.body).fontFamily;
    ctx.fillStyle = "#9aa4b2";
    ctx.textAlign = "right";
    ctx.textBaseline = "middle";

    const ticks = 4;
    for (let i = 0; i <= ticks; i++) {
      const val = (yMax / ticks) * i;
      const py = yToPx(val);
      ctx.strokeStyle = "rgba(240, 246, 252, 0.07)";
      ctx.lineWidth = 1;
      ctx.setLineDash([]);
      ctx.beginPath();
      ctx.moveTo(pad.left, py);
      ctx.lineTo(pad.left + plotW, py);
      ctx.stroke();
      ctx.fillText(val.toFixed(2), pad.left - 8, py);
    }

    // Label satuan "g" di sudut kiri atas sumbu Y
    ctx.textAlign = "left";
    ctx.fillStyle = "#8b949e";
    ctx.fillText("g", 6, pad.top + 4);

    // Garis putus-putus batas Waspada (kuning) & Bahaya (merah)
    ctx.save();
    ctx.setLineDash([6, 5]);
    ctx.lineWidth = 1.6;

    ctx.strokeStyle = "#eab308";
    ctx.beginPath();
    ctx.moveTo(pad.left, yWarn);
    ctx.lineTo(pad.left + plotW, yWarn);
    ctx.stroke();

    ctx.strokeStyle = "#ef4444";
    ctx.beginPath();
    ctx.moveTo(pad.left, yDanger);
    ctx.lineTo(pad.left + plotW, yDanger);
    ctx.stroke();
    ctx.restore();

    // Label sumbu X
    ctx.fillStyle = "#8b949e";
    ctx.textBaseline = "top";
    ctx.textAlign = "left";
    ctx.fillText("~30 detik lalu", pad.left, pad.top + plotH + 9);
    ctx.textAlign = "right";
    ctx.fillText("sekarang", pad.left + plotW, pad.top + plotH + 9);

    // Plot kurva data real-time
    if (validVals.length > 0) {
      // Area gradien lembut di bawah garis
      ctx.beginPath();
      let started = false;
      let firstX = pad.left;
      let lastX = pad.left;
      for (let i = 0; i < MAX_POINTS; i++) {
        const v = state.history[i];
        if (v === null) continue;
        const px = xToPx(i);
        const py = yToPx(v);
        if (!started) {
          ctx.moveTo(px, py);
          firstX = px;
          started = true;
        } else {
          ctx.lineTo(px, py);
        }
        lastX = px;
      }
      if (started) {
        ctx.save();
        ctx.lineTo(lastX, yZero);
        ctx.lineTo(firstX, yZero);
        ctx.closePath();
        const grad = ctx.createLinearGradient(0, pad.top, 0, yZero);
        grad.addColorStop(0, "rgba(240, 246, 252, 0.25)");
        grad.addColorStop(1, "rgba(240, 246, 252, 0.02)");
        ctx.fillStyle = grad;
        ctx.fill();
        ctx.restore();

        // Garis utama
        ctx.beginPath();
        started = false;
        for (let i = 0; i < MAX_POINTS; i++) {
          const v = state.history[i];
          if (v === null) continue;
          const px = xToPx(i);
          const py = yToPx(v);
          if (!started) {
            ctx.moveTo(px, py);
            started = true;
          } else {
            ctx.lineTo(px, py);
          }
        }
        ctx.strokeStyle = "#f8fafc";
        ctx.lineWidth = 2.4;
        ctx.lineJoin = "round";
        ctx.lineCap = "round";
        ctx.stroke();

        // Titik aktif paling kanan
        const latestVal = state.history[MAX_POINTS - 1];
        if (latestVal !== null) {
          const dotColor =
            latestVal >= state.dangerThreshold
              ? "#ef4444"
              : latestVal >= state.warnThreshold
              ? "#f59e0b"
              : "#22c55e";
          ctx.beginPath();
          ctx.arc(xToPx(MAX_POINTS - 1), yToPx(latestVal), 4.8, 0, Math.PI * 2);
          ctx.fillStyle = dotColor;
          ctx.fill();
          ctx.lineWidth = 2;
          ctx.strokeStyle = "#ffffff";
          ctx.stroke();
        }
      }
    }
  }

  /* ================= KOMUNIKASI HTTP KE ESP32 ================= */
  async function fetchWithTimeout(url, options = {}) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), FETCH_TIMEOUT_MS);
    try {
      return await fetch(url, { ...options, signal: controller.signal, cache: "no-store" });
    } finally {
      clearTimeout(timer);
    }
  }

  async function pollEsp32() {
    try {
      const res = await fetchWithTimeout(state.espBaseUrl + "/api/data");
      if (!res.ok) throw new Error("HTTP " + res.status);
      const data = await res.json();
      if (!state.connected) {
        state.connected = true;
        el.inputWarn.value = (data.warnThreshold ?? state.warnThreshold).toFixed(2);
        el.inputDanger.value = (data.dangerThreshold ?? state.dangerThreshold).toFixed(2);
        loadInitialHistory();
        loadInitialAlerts();
      }
      applySensorReading(data);
    } catch (_) {
      setDisconnectedUI();
    }
  }

  async function loadInitialHistory() {
    try {
      const res = await fetchWithTimeout(state.espBaseUrl + "/api/history");
      if (!res.ok) return;
      const json = await res.json();
      if (Array.isArray(json.history) && json.history.length > 0) {
        const padded = new Array(Math.max(0, MAX_POINTS - json.history.length)).fill(null);
        state.history = padded.concat(json.history.slice(-MAX_POINTS));
        drawChart();
      }
    } catch (_) {
      // Abaikan jika endpoint history tidak tersedia
    }
  }

  async function loadInitialAlerts() {
    try {
      const res = await fetchWithTimeout(state.espBaseUrl + "/api/alerts");
      if (!res.ok) return;
      const json = await res.json();
      if (Array.isArray(json.alerts)) {
        state.alertLogs = json.alerts.map((row) => ({
          status: row.status,
          rms: Number(row.rms) || 0,
          timeStr: row.created_at || "",
        }));
        renderAlertLogs();
      }
    } catch (_) {
      // Abaikan jika berjalan standalone langsung dari ESP32 tanpa backend DB
    }
  }

  function startLiveMode() {
    if (state.pollTimer) {
      clearInterval(state.pollTimer);
      state.pollTimer = null;
    }
    pollEsp32();
    state.pollTimer = setInterval(pollEsp32, POLL_INTERVAL_MS);
  }

  function showFeedback(msg, isError = false) {
    el.configFeedback.style.color = isError ? "#fca5a5" : "#86efac";
    el.configFeedback.textContent = msg;
    setTimeout(() => {
      if (el.configFeedback.textContent === msg) el.configFeedback.textContent = "";
    }, 3500);
  }

  /* ================= EVENT LISTENERS ================= */
  el.btnConnect.addEventListener("click", () => {
    const raw = el.espHostInput.value.trim();
    if (!raw) {
      showFeedback("Masukkan alamat IP ESP32 terlebih dahulu.", true);
      return;
    }
    localStorage.setItem("esp32_host", raw);
    state.espBaseUrl = normalizeBaseUrl(raw);
    state.connected = false;
    state.history = new Array(MAX_POINTS).fill(null);
    startLiveMode();
  });

  el.btnSoundToggle.addEventListener("click", () => {
    // Klik pertama hanya membuka izin suara, tidak mematikannya
    state.soundEnabled = audioUnlocked ? !state.soundEnabled : true;
    el.btnSoundToggle.classList.toggle("active", state.soundEnabled);
    el.btnSoundToggle.setAttribute("aria-pressed", String(state.soundEnabled));
    el.btnSoundToggle.textContent = state.soundEnabled ? "Suara: Aktif" : "Suara: Mati";
    if (state.soundEnabled) playAlertBeep(false);
  });

  el.btnResetPeak.addEventListener("click", async () => {
    state.peak = 0;
    el.valPeak.textContent = "0.000";
    if (state.connected) {
      try {
        await fetchWithTimeout(state.espBaseUrl + "/api/reset-peak", { method: "POST" });
      } catch (_) {}
    }
  });

  el.btnCalibrate.addEventListener("click", async () => {
    if (!state.connected) {
      showFeedback("Hubungkan ke ESP32 terlebih dahulu untuk kalibrasi sensor.", true);
      return;
    }
    try {
      const res = await fetchWithTimeout(state.espBaseUrl + "/api/calibrate", { method: "POST" });
      if (!res.ok) throw new Error();
      showFeedback("Kalibrasi nol sensor MPU6050 pada ESP32 berhasil.");
    } catch (_) {
      showFeedback("Gagal mengirim perintah kalibrasi ke ESP32.", true);
    }
  });

  el.configForm.addEventListener("submit", async (e) => {
    e.preventDefault();
    const warn = parseFloat(el.inputWarn.value);
    const danger = parseFloat(el.inputDanger.value);

    if (isNaN(warn) || isNaN(danger) || warn <= 0 || danger <= warn) {
      showFeedback("Batas Bahaya harus lebih besar dari Batas Waspada.", true);
      return;
    }

    state.warnThreshold = warn;
    state.dangerThreshold = danger;
    el.valWarn.textContent = warn.toFixed(2);
    el.valDanger.textContent = danger.toFixed(2);
    drawChart();

    if (state.connected) {
      try {
        const url =
          state.espBaseUrl +
          "/api/config?warn=" +
          encodeURIComponent(warn.toFixed(3)) +
          "&danger=" +
          encodeURIComponent(danger.toFixed(3));
        const res = await fetchWithTimeout(url, { method: "POST" });
        if (!res.ok) throw new Error();
        showFeedback("Threshold berhasil disimpan ke ESP32.");
      } catch (_) {
        showFeedback("Threshold diterapkan di browser, tetapi gagal dikirim ke ESP32.", true);
      }
    } else {
      showFeedback("Batas threshold berhasil diperbarui.");
    }
  });

  if (el.btnExportCsv) {
    el.btnExportCsv.addEventListener("click", () => {
      window.open(state.espBaseUrl + "/api/export.csv", "_blank");
    });
  }

  el.btnClearLog.addEventListener("click", async () => {
    state.alertLogs = [];
    renderAlertLogs();
    if (state.connected) {
      try {
        await fetchWithTimeout(state.espBaseUrl + "/api/alerts/clear", { method: "POST" });
      } catch (_) {}
    }
  });

  window.addEventListener("resize", drawChart);

  // Inisialisasi awal
  detectDefaultHost();
  drawChart();
  startLiveMode();
})();

</script>
</body>
</html>

)rawliteral";