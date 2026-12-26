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
    soundEnabled: false,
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
    playAlertBeep(status === "BAHAYA");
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
    state.soundEnabled = !state.soundEnabled;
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
