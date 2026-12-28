(() => {
  "use strict";

  const MAX_POINTS = 60;
  const POLL_INTERVAL_MS = 1500; // Fallback HTTP polling jika MQTT sedang tidak aktif
  const FETCH_TIMEOUT_MS = 2000;
  const DEVICE_OFFLINE_MS = 6500;

  const state = {
    connected: false,
    mqttConnected: false,
    mqttClient: null,
    mqttBroker: localStorage.getItem("mqtt_broker") || "wss://broker.emqx.io:8084/mqtt",
    mqttPrefix: localStorage.getItem("mqtt_prefix") || "cemara/getaran",
    lastMqttDataTs: 0,
    lastDataSource: "",
    history: new Array(MAX_POINTS).fill(null),
    warnThreshold: 0.05,
    dangerThreshold: 0.15,
    peak: 0,
    lastStatus: "OFFLINE",
    lastAlertTs: 0,
    soundEnabled: false,
    alertFilter: "ALL",
    alertLogs: [],
  };

  const el = {
    mqttBadge: document.getElementById("mqttBadge"),
    btnSoundToggle: document.getElementById("btnSoundToggle"),
    btnPrintReport: document.getElementById("btnPrintReport"),
    statusBanner: document.getElementById("statusBanner"),
    statusTitle: document.getElementById("statusTitle"),
    statusDesc: document.getElementById("statusDesc"),
    rmsValue: document.getElementById("rmsValue"),
    sampleInfo: document.getElementById("sampleInfo"),
    sourceBadge: document.getElementById("sourceBadge"),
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
    oledMsgForm: document.getElementById("oledMsgForm"),
    inputOledMsg: document.getElementById("inputOledMsg"),
    oledModeBadge: document.getElementById("oledModeBadge"),
    btnOledAuto: document.getElementById("btnOledAuto"),
    oledFeedback: document.getElementById("oledFeedback"),
    btnTestWarn: document.getElementById("btnTestWarn"),
    btnTestDanger: document.getElementById("btnTestDanger"),
    btnTestOff: document.getElementById("btnTestOff"),
    btnRebootEsp: document.getElementById("btnRebootEsp"),
    inputMqttBroker: document.getElementById("inputMqttBroker"),
    inputMqttPrefix: document.getElementById("inputMqttPrefix"),
    btnReconnectMqtt: document.getElementById("btnReconnectMqtt"),
    btnClearMqttLog: document.getElementById("btnClearMqttLog"),
    mqttConsole: document.getElementById("mqttConsole"),
    btnRefreshStats: document.getElementById("btnRefreshStats"),
    statTotalReadings: document.getElementById("statTotalReadings"),
    statAvgRms: document.getElementById("statAvgRms"),
    statMaxPeak: document.getElementById("statMaxPeak"),
    statWarnCount: document.getElementById("statWarnCount"),
    statDangerCount: document.getElementById("statDangerCount"),
    statLastDanger: document.getElementById("statLastDanger"),
    configForm: document.getElementById("configForm"),
    inputWarn: document.getElementById("inputWarn"),
    inputDanger: document.getElementById("inputDanger"),
    configFeedback: document.getElementById("configFeedback"),
    alertList: document.getElementById("alertList"),
    dbStatsBadge: document.getElementById("dbStatsBadge"),
    btnExportCsv: document.getElementById("btnExportCsv"),
    btnClearLog: document.getElementById("btnClearLog"),
  };

  function apiUrl(phpFile) {
    return "api/" + phpFile;
  }

  /* ================= AUDIO ALARM BROWSER ================= */
  let audioCtx = null;
  function playAlertBeep(isDanger) {
    if (!state.soundEnabled) return;
    try {
      if (!audioCtx) {
        const AudioCtor = window.AudioContext || window.webkitAudioContext;
        if (!AudioCtor) return;
        audioCtx = new AudioCtor();
      }
      if (audioCtx.state === "suspended") audioCtx.resume();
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
    } catch (_) {}
  }

  /* ================= MQTT CONSOLE LOG ================= */
  function appendMqttLog(text, type = "sys") {
    if (!el.mqttConsole) return;
    const div = document.createElement("div");
    div.className = "mqtt-log-line mqtt-log-" + type;
    const t = new Date().toLocaleTimeString("id-ID", { hour12: false });
    div.textContent = "[" + t + "] " + text;
    el.mqttConsole.prepend(div);
    while (el.mqttConsole.children.length > 35) {
      el.mqttConsole.removeChild(el.mqttConsole.lastChild);
    }
  }

  function setMqttBadge(mode, text) {
    if (!el.mqttBadge) return;
    el.mqttBadge.className = "mqtt-pill " + mode;
    el.mqttBadge.textContent = text;
  }

  function showFeedback(targetEl, msg, isError = false) {
    if (!targetEl) return;
    targetEl.style.color = isError ? "#fca5a5" : "#86efac";
    targetEl.textContent = msg;
    setTimeout(() => {
      if (targetEl.textContent === msg) targetEl.textContent = "";
    }, 3800);
  }

  /* ================= MQTT CLIENT (TWO-WAY REAL-TIME) ================= */
  function connectMqtt() {
    if (typeof window.mqtt === "undefined") {
      setMqttBadge("", "MQTT: Library offline");
      appendMqttLog("Library MQTT.js tidak termuat (cek koneksi internet). Menggunakan mode HTTP XAMPP.", "sys");
      return;
    }

    if (state.mqttClient) {
      try { state.mqttClient.end(true); } catch (_) {}
      state.mqttClient = null;
    }

    const brokerUrl = state.mqttBroker.trim();
    const prefix = state.mqttPrefix.trim().replace(/\/+$/, "");
    const clientId = "web_getaran_" + Math.random().toString(16).slice(2, 8);

    setMqttBadge("connecting", "MQTT: Menghubungkan...");
    appendMqttLog("Menghubungkan ke " + brokerUrl + " (prefix: " + prefix + ")...", "sys");

    try {
      const client = window.mqtt.connect(brokerUrl, {
        clientId,
        clean: true,
        connectTimeout: 8000,
        reconnectPeriod: 4000,
      });

      state.mqttClient = client;

      client.on("connect", () => {
        state.mqttConnected = true;
        setMqttBadge("online", "MQTT: Terhubung");
        const topicTelemetry = prefix + "/telemetry";
        const topicStatus = prefix + "/status";
        client.subscribe([topicTelemetry, topicStatus], (err) => {
          if (!err) {
            appendMqttLog("Subscribe ke " + topicTelemetry + " & " + topicStatus, "sys");
          }
        });
      });

      client.on("reconnect", () => {
        state.mqttConnected = false;
        setMqttBadge("connecting", "MQTT: Menyambung ulang...");
      });

      client.on("close", () => {
        state.mqttConnected = false;
        setMqttBadge("", "MQTT: Terputus");
      });

      client.on("error", (err) => {
        appendMqttLog("Error MQTT: " + (err?.message || "koneksi gagal"), "sys");
      });

      client.on("message", (topic, message) => {
        const str = message.toString();
        if (topic === prefix + "/status") {
          appendMqttLog("STATUS ESP32: " + str, "in");
          if (str === "OFFLINE") {
            setDisconnectedUI();
          }
          return;
        }
        if (topic === prefix + "/telemetry") {
          try {
            const data = JSON.parse(str);
            state.lastMqttDataTs = Date.now();
            state.lastDataSource = "MQTT Real-Time";
            applySensorReading(data, "MQTT");
            appendMqttLog("IN " + topic + " -> RMS:" + Number(data.rms || 0).toFixed(3) + "g [" + (data.status || "AMAN") + "]", "in");
          } catch (_) {}
        }
      });
    } catch (e) {
      setMqttBadge("", "MQTT: Gagal");
      appendMqttLog("Gagal inisialisasi MQTT: " + e.message, "sys");
    }
  }

  function publishMqttCommand(cmdObj) {
    if (!state.mqttClient || !state.mqttConnected) {
      return false;
    }
    const prefix = state.mqttPrefix.trim().replace(/\/+$/, "");
    const topicCmd = prefix + "/cmd";
    const payload = JSON.stringify(cmdObj);
    state.mqttClient.publish(topicCmd, payload);
    appendMqttLog("OUT " + topicCmd + " -> " + payload, "out");
    return true;
  }

  /* ================= UI UPDATE & BANNER ================= */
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
      el.statusDesc.textContent = "Menunggu data dari ESP32 melalui MQTT atau Server XAMPP...";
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
    if (el.sourceBadge) el.sourceBadge.textContent = "Sumber: terputus";
    drawChart();
  }

  function applySensorReading(data, via = "HTTP") {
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

    if (!state.connected) {
      state.connected = true;
      el.inputWarn.value = state.warnThreshold.toFixed(2);
      el.inputDanger.value = state.dangerThreshold.toFixed(2);
    }

    state.history.push(rms);
    if (state.history.length > MAX_POINTS) state.history.shift();

    const status = data.status || classifyStatus(rms, state.warnThreshold, state.dangerThreshold);
    updateBanner(status, rms);

    if ((status === "WASPADA" || status === "BAHAYA") && (status !== state.lastStatus || Date.now() - state.lastAlertTs > 3000)) {
      state.lastAlertTs = Date.now();
      playAlertBeep(status === "BAHAYA");
      setTimeout(() => {
        loadInitialAlerts();
        loadStats();
      }, 600);
    }
    state.lastStatus = status;

    el.valPeak.textContent = peak.toFixed(3);
    el.valAx.textContent = ax.toFixed(2);
    el.valAy.textContent = ay.toFixed(2);
    el.valAz.textContent = az.toFixed(2);
    el.valWarn.textContent = state.warnThreshold.toFixed(2);
    el.valDanger.textContent = state.dangerThreshold.toFixed(2);

    el.sampleInfo.textContent =
      "Interval 500 ms • Resultan A: " + resultant.toFixed(3) + " g";
    el.lastUpdateText.textContent =
      "Pembaruan: " + new Date().toLocaleTimeString("id-ID");

    if (el.sourceBadge) {
      el.sourceBadge.textContent = via === "MQTT" ? "Sumber: MQTT Real-Time" : "Sumber: PHP / MySQL";
    }

    if (el.oledModeBadge && typeof data.oledMessage === "string") {
      el.oledModeBadge.textContent = data.oledMessage ? "OLED Custom: " + data.oledMessage : "Mode: Otomatis";
    }

    el.connDot.className = "status-dot connected";
    const hostInfo = data.ip ? " (" + data.ip + ")" : "";
    const rssiInfo = typeof data.rssi === "number" ? " • RSSI " + data.rssi + " dBm" : "";
    el.connText.textContent = "Terhubung via " + via + hostInfo + rssiInfo;

    if (data.db && el.dbStatsBadge) {
      el.dbStatsBadge.textContent =
        "Database MySQL (" +
        (data.db.dbName || "getaran_iot") +
        ") • " +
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

    const validVals = state.history.filter((v) => v !== null);
    const maxData = validVals.length ? Math.max(...validVals) : 0;
    const yMax = Math.max(0.24, Math.ceil(Math.max(maxData, state.dangerThreshold * 1.35) / 0.06) * 0.06);

    const yToPx = (val) => pad.top + plotH - (Math.min(Math.max(val, 0), yMax) / yMax) * plotH;
    const xToPx = (idx) => pad.left + (idx / (MAX_POINTS - 1)) * plotW;

    const yZero = yToPx(0);
    const yWarn = yToPx(state.warnThreshold);
    const yDanger = yToPx(state.dangerThreshold);
    const yTop = yToPx(yMax);

    ctx.fillStyle = "rgba(22, 163, 74, 0.22)";
    ctx.fillRect(pad.left, yWarn, plotW, yZero - yWarn);
    ctx.fillStyle = "rgba(217, 119, 6, 0.20)";
    ctx.fillRect(pad.left, yDanger, plotW, yWarn - yDanger);
    ctx.fillStyle = "rgba(220, 38, 38, 0.22)";
    ctx.fillRect(pad.left, yTop, plotW, yDanger - yTop);

    ctx.font = "11px " + getComputedStyle(document.body).fontFamily;
    ctx.fillStyle = "#9aa4b2";
    ctx.textAlign = "right";
    ctx.textBaseline = "middle";

    for (let i = 0; i <= 4; i++) {
      const val = (yMax / 4) * i;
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

    ctx.textAlign = "left";
    ctx.fillStyle = "#8b949e";
    ctx.fillText("g", 6, pad.top + 4);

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

    ctx.fillStyle = "#8b949e";
    ctx.textBaseline = "top";
    ctx.textAlign = "left";
    ctx.fillText("~30 detik lalu", pad.left, pad.top + plotH + 9);
    ctx.textAlign = "right";
    ctx.fillText("sekarang", pad.left + plotW, pad.top + plotH + 9);

    if (validVals.length > 0) {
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

  /* ================= KOMUNIKASI HTTP KE PHP / MYSQL ================= */
  async function fetchWithTimeout(url, options = {}) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), FETCH_TIMEOUT_MS);
    try {
      return await fetch(url, { ...options, signal: controller.signal, cache: "no-store" });
    } finally {
      clearTimeout(timer);
    }
  }

  async function pollHttpFallback() {
    // Jika MQTT baru saja menerima data (< 3 detik), tidak perlu timpa dengan HTTP polling
    if (Date.now() - state.lastMqttDataTs < 3000) {
      return;
    }
    try {
      const res = await fetchWithTimeout(apiUrl("data.php"));
      if (!res.ok) throw new Error("HTTP " + res.status);
      const data = await res.json();
      applySensorReading(data, "HTTP");
    } catch (_) {
      if (Date.now() - state.lastMqttDataTs > DEVICE_OFFLINE_MS) {
        setDisconnectedUI();
      }
    }
  }

  async function loadInitialHistory() {
    try {
      const res = await fetchWithTimeout(apiUrl("history.php"));
      if (!res.ok) return;
      const json = await res.json();
      if (Array.isArray(json.history) && json.history.length > 0) {
        const padded = new Array(Math.max(0, MAX_POINTS - json.history.length)).fill(null);
        state.history = padded.concat(json.history.slice(-MAX_POINTS));
        drawChart();
      }
    } catch (_) {}
  }

  async function loadInitialAlerts() {
    try {
      const res = await fetchWithTimeout(apiUrl("alerts.php"));
      if (!res.ok) return;
      const json = await res.json();
      if (Array.isArray(json.alerts)) {
        state.alertLogs = json.alerts.map((row) => ({
          id: Number(row.id) || 0,
          status: row.status,
          rms: Number(row.rms) || 0,
          timeStr: row.created_at || "",
          note: row.note || "",
        }));
        renderAlertLogs();
      }
      if (json.db && el.dbStatsBadge) {
        el.dbStatsBadge.textContent =
          "Database MySQL (" +
          (json.db.dbName || "getaran_iot") +
          ") • " +
          json.db.totalReadings +
          " rekaman • " +
          json.db.totalAlerts +
          " peringatan";
      }
    } catch (_) {}
  }

  async function loadStats() {
    try {
      const res = await fetchWithTimeout(apiUrl("stats.php"));
      if (!res.ok) return;
      const s = await res.json();
      if (!s.ok) return;
      el.statTotalReadings.textContent = s.totalReadings;
      el.statAvgRms.textContent = Number(s.avgRms).toFixed(3);
      el.statMaxPeak.textContent = Number(s.maxPeak).toFixed(3);
      el.statWarnCount.textContent = s.warnCount;
      el.statDangerCount.textContent = s.dangerCount;
      el.statLastDanger.textContent = s.lastDangerAt ? s.lastDangerAt : "Belum ada";
    } catch (_) {}
  }

  function escapeHtml(str) {
    return String(str)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  function renderAlertLogs() {
    const filtered = state.alertLogs.filter((item) =>
      state.alertFilter === "ALL" ? true : item.status === state.alertFilter
    );

    if (filtered.length === 0) {
      el.alertList.innerHTML = '<li class="alert-empty">Belum ada kejadian sesuai filter ini.</li>';
      return;
    }

    el.alertList.innerHTML = filtered
      .map((item) => {
        const cls = item.status === "BAHAYA" ? "badge-danger" : "badge-warn";
        return (
          '<li class="alert-item-wrap">' +
          '<div class="alert-item-top">' +
          '<div class="alert-item-left">' +
          '<span class="badge ' + cls + '">' + escapeHtml(item.status) + "</span>" +
          '<span class="alert-time">' + escapeHtml(item.timeStr) + "</span>" +
          "</div>" +
          '<span class="alert-rms">' + item.rms.toFixed(3) + " g</span>" +
          "</div>" +
          '<div class="alert-note-row">' +
          "<span>" + escapeHtml(item.note || "Tanpa catatan") + "</span>" +
          (item.id
            ? '<button type="button" class="btn btn-sm btn-edit-note" data-id="' + item.id + '" data-note="' + escapeHtml(item.note) + '">Catatan</button>'
            : "") +
          "</div>" +
          "</li>"
        );
      })
      .join("");
  }

  /* ================= EVENT LISTENERS ================= */
  el.btnSoundToggle.addEventListener("click", () => {
    state.soundEnabled = !state.soundEnabled;
    el.btnSoundToggle.classList.toggle("active", state.soundEnabled);
    el.btnSoundToggle.setAttribute("aria-pressed", String(state.soundEnabled));
    el.btnSoundToggle.textContent = state.soundEnabled ? "Suara: Aktif" : "Suara: Mati";
    if (state.soundEnabled) playAlertBeep(false);
  });

  el.btnPrintReport.addEventListener("click", () => window.print());

  el.btnResetPeak.addEventListener("click", async () => {
    state.peak = 0;
    el.valPeak.textContent = "0.000";
    publishMqttCommand({ cmd: "reset_peak" });
    try {
      await fetchWithTimeout(apiUrl("reset_peak.php"), { method: "POST" });
    } catch (_) {}
  });

  el.btnCalibrate.addEventListener("click", async () => {
    const sentMqtt = publishMqttCommand({ cmd: "calibrate" });
    try {
      await fetchWithTimeout(apiUrl("calibrate.php"), { method: "POST" });
    } catch (_) {}
    showFeedback(
      el.configFeedback,
      sentMqtt
        ? "Perintah kalibrasi ADXL345 dikirim ke ESP32 via MQTT!"
        : "MQTT belum terhubung; baseline MySQL direset.",
      !sentMqtt
    );
  });

  // Kirim berita custom ke OLED via MQTT
  el.oledMsgForm.addEventListener("submit", (e) => {
    e.preventDefault();
    const msg = el.inputOledMsg.value.trim();
    if (!msg) {
      showFeedback(el.oledFeedback, "Tulis pesan berita terlebih dahulu.", true);
      return;
    }
    if (publishMqttCommand({ cmd: "oled_msg", text: msg })) {
      el.oledModeBadge.textContent = "OLED Custom: " + msg;
      showFeedback(el.oledFeedback, "Berita terkirim ke layar OLED via MQTT!");
    } else {
      showFeedback(el.oledFeedback, "MQTT belum terhubung ke broker.", true);
    }
  });

  el.btnOledAuto.addEventListener("click", () => {
    if (publishMqttCommand({ cmd: "oled_auto" })) {
      el.inputOledMsg.value = "";
      el.oledModeBadge.textContent = "Mode: Otomatis";
      showFeedback(el.oledFeedback, "Layar OLED dikembalikan ke mode otomatis.");
    } else {
      showFeedback(el.oledFeedback, "MQTT belum terhubung ke broker.", true);
    }
  });

  document.querySelectorAll("[data-preset]").forEach((btn) => {
    btn.addEventListener("click", () => {
      el.inputOledMsg.value = btn.getAttribute("data-preset") || "";
    });
  });

  // Kontrol & Simulasi Remote via MQTT
  el.btnTestWarn.addEventListener("click", () => {
    if (!publishMqttCommand({ cmd: "test_alarm", level: "WASPADA" })) {
      showFeedback(el.oledFeedback, "MQTT belum terhubung.", true);
    }
  });
  el.btnTestDanger.addEventListener("click", () => {
    if (!publishMqttCommand({ cmd: "test_alarm", level: "BAHAYA" })) {
      showFeedback(el.oledFeedback, "MQTT belum terhubung.", true);
    }
  });
  el.btnTestOff.addEventListener("click", () => {
    if (!publishMqttCommand({ cmd: "test_alarm", level: "OFF" })) {
      showFeedback(el.oledFeedback, "MQTT belum terhubung.", true);
    }
  });
  el.btnRebootEsp.addEventListener("click", () => {
    if (!confirm("Restart ESP32 jarak jauh melalui MQTT?")) return;
    publishMqttCommand({ cmd: "reboot" });
  });

  el.btnReconnectMqtt.addEventListener("click", () => {
    state.mqttBroker = el.inputMqttBroker.value.trim();
    state.mqttPrefix = el.inputMqttPrefix.value.trim();
    localStorage.setItem("mqtt_broker", state.mqttBroker);
    localStorage.setItem("mqtt_prefix", state.mqttPrefix);
    connectMqtt();
  });

  el.btnClearMqttLog.addEventListener("click", () => {
    el.mqttConsole.innerHTML = "";
  });

  el.btnRefreshStats.addEventListener("click", () => {
    loadStats();
    loadInitialAlerts();
  });

  // Filter riwayat peringatan
  document.querySelectorAll(".filter-tab").forEach((tab) => {
    tab.addEventListener("click", () => {
      document.querySelectorAll(".filter-tab").forEach((t) => t.classList.remove("active"));
      tab.classList.add("active");
      state.alertFilter = tab.getAttribute("data-filter") || "ALL";
      renderAlertLogs();
    });
  });

  // Edit catatan insiden ke MySQL
  el.alertList.addEventListener("click", async (e) => {
    const btn = e.target.closest(".btn-edit-note");
    if (!btn) return;
    const id = Number(btn.getAttribute("data-id"));
    const oldNote = btn.getAttribute("data-note") || "";
    const newNote = prompt("Masukkan catatan insiden untuk disimpan ke phpMyAdmin:", oldNote);
    if (newNote === null) return;
    try {
      const res = await fetchWithTimeout(apiUrl("update_alert_note.php"), {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ id, note: newNote }),
      });
      if (res.ok) {
        loadInitialAlerts();
      }
    } catch (_) {}
  });

  el.configForm.addEventListener("submit", async (e) => {
    e.preventDefault();
    const warn = parseFloat(el.inputWarn.value);
    const danger = parseFloat(el.inputDanger.value);

    if (isNaN(warn) || isNaN(danger) || warn <= 0 || danger <= warn) {
      showFeedback(el.configFeedback, "Batas Bahaya harus lebih besar dari Batas Waspada.", true);
      return;
    }

    state.warnThreshold = warn;
    state.dangerThreshold = danger;
    el.valWarn.textContent = warn.toFixed(2);
    el.valDanger.textContent = danger.toFixed(2);
    drawChart();

    publishMqttCommand({ cmd: "threshold", warn: Number(warn.toFixed(3)), danger: Number(danger.toFixed(3)) });

    try {
      const url =
        apiUrl("config.php") +
        "?warn=" +
        encodeURIComponent(warn.toFixed(3)) +
        "&danger=" +
        encodeURIComponent(danger.toFixed(3));
      const res = await fetchWithTimeout(url, { method: "POST" });
      if (!res.ok) throw new Error();
      showFeedback(el.configFeedback, "Threshold disimpan ke MySQL & dikirim ke ESP32 via MQTT!");
    } catch (_) {
      showFeedback(el.configFeedback, "Terkirim via MQTT, tetapi gagal simpan ke MySQL.", true);
    }
  });

  if (el.btnExportCsv) {
    el.btnExportCsv.addEventListener("click", () => {
      window.open(apiUrl("export_csv.php"), "_blank");
    });
  }

  el.btnClearLog.addEventListener("click", async () => {
    state.alertLogs = [];
    renderAlertLogs();
    try {
      await fetchWithTimeout(apiUrl("clear_alerts.php"), { method: "POST" });
      loadStats();
    } catch (_) {}
  });

  window.addEventListener("resize", drawChart);

  // Inisialisasi awal
  el.inputMqttBroker.value = state.mqttBroker;
  el.inputMqttPrefix.value = state.mqttPrefix;
  drawChart();
  loadInitialHistory();
  loadInitialAlerts();
  loadStats();
  connectMqtt();
  setInterval(pollHttpFallback, POLL_INTERVAL_MS);
  setInterval(loadStats, 8000);
})();
