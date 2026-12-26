#!/usr/bin/env python3
"""
===============================================================================
SERVER MONITORING GETARAN TANAH IoT + DATABASE SQLITE3 (ESP32 & MPU6050)
===============================================================================
Backend REST API & Web Server berbasis Python 3 (tanpa dependensi eksternal)
dengan penyimpanan permanen SQLite3 (`database/getaran_iot.db`).

Alur Data:
  MPU6050 (I2C) -> ESP32 (Wi-Fi HTTP POST /api/ingest) -> Python Server
  -> SQLite3 Database (database/getaran_iot.db) -> Dashboard Website (Browser)

Endpoint API:
  GET  /                : Halaman utama Dashboard Monitoring
  GET  /database        : Halaman inspeksi tabel SQLite3 secara real-time
  POST /api/ingest      : Menerima data sensor JSON dari ESP32
  GET  /api/data        : Mengambil pembacaan sensor terbaru & statistik DB
  GET  /api/history     : Mengambil 60 data RMS terakhir untuk grafik
  GET  /api/alerts      : Mengambil riwayat peringatan (WASPADA / BAHAYA)
  POST /api/alerts/clear: Menghapus riwayat peringatan pada database
  POST /api/config      : Menyimpan batas threshold waspada & bahaya ke DB
  POST /api/reset-peak  : Mengatur ulang nilai puncak maksimum (peak)
  POST /api/calibrate   : Mengatur ulang baseline referensi gravitasi
  GET  /api/export.csv  : Mengekspor riwayat sensor dari SQLite ke file CSV

Cara menjalankan:
    python app_server.py
===============================================================================
"""

import collections
import csv
import io
import json
import math
import os
import socket
import sqlite3
import threading
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

PORT = 8080
HISTORY_SIZE = 60
ALERT_COOLDOWN_SEC = 3.0
ESP32_TIMEOUT_SEC = 6.0  # Status terputus jika ESP32 tidak mengirim > 6 detik

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.abspath(os.path.join(BASE_DIR, ".."))
WEB_DIR = os.path.join(PROJECT_DIR, "web")
DB_DIR = os.path.join(PROJECT_DIR, "database")
DB_PATH = os.path.join(DB_DIR, "getaran_iot.db")


def get_lan_ip() -> str:
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect(("8.8.8.8", 80))
            return s.getsockname()[0]
    except Exception:
        return "127.0.0.1"


def now_str() -> str:
    return datetime.now().strftime("%Y-%m-%d %H:%M:%S")


class DatabaseManager:
    """Mengelola koneksi dan query basis data SQLite3 secara thread-safe."""

    def __init__(self, db_path: str):
        os.makedirs(os.path.dirname(db_path), exist_ok=True)
        self.db_path = db_path
        self.lock = threading.Lock()
        self.conn = sqlite3.connect(db_path, check_same_thread=False)
        self.conn.row_factory = sqlite3.Row
        self._init_schema()

    def _init_schema(self):
        with self.lock:
            cur = self.conn.cursor()
            cur.executescript(
                """
                PRAGMA journal_mode=DELETE;
                PRAGMA synchronous=NORMAL;

                CREATE TABLE IF NOT EXISTS sensor_readings (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    created_at TEXT NOT NULL,
                    rms REAL NOT NULL,
                    peak REAL NOT NULL,
                    ax REAL NOT NULL,
                    ay REAL NOT NULL,
                    az REAL NOT NULL,
                    resultant REAL NOT NULL,
                    status TEXT NOT NULL,
                    source TEXT NOT NULL DEFAULT 'ESP32'
                );

                CREATE TABLE IF NOT EXISTS alert_events (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    created_at TEXT NOT NULL,
                    status TEXT NOT NULL,
                    rms REAL NOT NULL,
                    peak REAL NOT NULL,
                    warn_threshold REAL NOT NULL,
                    danger_threshold REAL NOT NULL,
                    note TEXT
                );

                CREATE TABLE IF NOT EXISTS system_config (
                    key TEXT PRIMARY KEY,
                    value TEXT NOT NULL,
                    updated_at TEXT NOT NULL
                );
                """
            )
            cur.execute(
                "INSERT OR IGNORE INTO system_config (key, value, updated_at) VALUES (?, ?, ?)",
                ("warn_threshold", "0.05", now_str()),
            )
            cur.execute(
                "INSERT OR IGNORE INTO system_config (key, value, updated_at) VALUES (?, ?, ?)",
                ("danger_threshold", "0.15", now_str()),
            )
            self.conn.commit()

    def load_thresholds(self) -> tuple[float, float]:
        with self.lock:
            rows = dict(self.conn.execute("SELECT key, value FROM system_config").fetchall())
            warn = float(rows.get("warn_threshold", "0.05"))
            danger = float(rows.get("danger_threshold", "0.15"))
            return warn, danger

    def save_thresholds(self, warn: float, danger: float):
        ts = now_str()
        with self.lock:
            cur = self.conn.cursor()
            cur.execute(
                "INSERT OR REPLACE INTO system_config (key, value, updated_at) VALUES (?, ?, ?)",
                ("warn_threshold", f"{warn:.3f}", ts),
            )
            cur.execute(
                "INSERT OR REPLACE INTO system_config (key, value, updated_at) VALUES (?, ?, ?)",
                ("danger_threshold", f"{danger:.3f}", ts),
            )
            self.conn.commit()

    def insert_reading(
        self,
        rms: float,
        peak: float,
        ax: float,
        ay: float,
        az: float,
        resultant: float,
        status: str,
        source: str = "ESP32",
    ):
        with self.lock:
            self.conn.execute(
                """
                INSERT INTO sensor_readings (created_at, rms, peak, ax, ay, az, resultant, status, source)
                VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (now_str(), rms, peak, ax, ay, az, resultant, status, source),
            )
            self.conn.execute(
                """
                DELETE FROM sensor_readings
                WHERE id NOT IN (SELECT id FROM sensor_readings ORDER BY id DESC LIMIT 5000)
                """
            )
            self.conn.commit()

    def insert_alert(
        self,
        status: str,
        rms: float,
        peak: float,
        warn_t: float,
        danger_t: float,
        note: str = "",
    ):
        with self.lock:
            self.conn.execute(
                """
                INSERT INTO alert_events (created_at, status, rms, peak, warn_threshold, danger_threshold, note)
                VALUES (?, ?, ?, ?, ?, ?, ?)
                """,
                (now_str(), status, rms, peak, warn_t, danger_t, note),
            )
            self.conn.commit()

    def get_recent_history(self, limit: int = HISTORY_SIZE) -> list[float]:
        with self.lock:
            rows = self.conn.execute(
                "SELECT rms FROM sensor_readings ORDER BY id DESC LIMIT ?", (limit,)
            ).fetchall()
            return [round(float(r["rms"]), 4) for r in reversed(rows)]

    def get_recent_alerts(self, limit: int = 30) -> list[dict]:
        with self.lock:
            rows = self.conn.execute(
                """
                SELECT id, created_at, status, rms, peak, warn_threshold, danger_threshold, note
                FROM alert_events
                ORDER BY id DESC
                LIMIT ?
                """,
                (limit,),
            ).fetchall()
            return [dict(r) for r in rows]

    def get_recent_readings(self, limit: int = 50) -> list[dict]:
        with self.lock:
            rows = self.conn.execute(
                """
                SELECT id, created_at, rms, peak, ax, ay, az, resultant, status, source
                FROM sensor_readings
                ORDER BY id DESC
                LIMIT ?
                """,
                (limit,),
            ).fetchall()
            return [dict(r) for r in rows]

    def get_all_config(self) -> list[dict]:
        with self.lock:
            rows = self.conn.execute(
                "SELECT key, value, updated_at FROM system_config ORDER BY key"
            ).fetchall()
            return [dict(r) for r in rows]

    def clear_alerts(self):
        with self.lock:
            self.conn.execute("DELETE FROM alert_events")
            self.conn.commit()

    def get_stats(self) -> dict:
        with self.lock:
            total_readings = self.conn.execute("SELECT COUNT(*) FROM sensor_readings").fetchone()[0]
            total_alerts = self.conn.execute("SELECT COUNT(*) FROM alert_events").fetchone()[0]
            return {
                "totalReadings": total_readings,
                "totalAlerts": total_alerts,
                "dbFile": os.path.basename(self.db_path),
            }

    def export_readings_csv(self, limit: int = 2000) -> str:
        with self.lock:
            rows = self.conn.execute(
                """
                SELECT id, created_at, rms, peak, ax, ay, az, resultant, status, source
                FROM sensor_readings
                ORDER BY id DESC
                LIMIT ?
                """,
                (limit,),
            ).fetchall()
        buf = io.StringIO()
        writer = csv.writer(buf)
        writer.writerow(["ID", "Waktu", "RMS (g)", "Peak (g)", "Ax (g)", "Ay (g)", "Az (g)", "Resultan A (g)", "Status", "Sumber"])
        for r in rows:
            writer.writerow([
                r["id"], r["created_at"], f"{r['rms']:.4f}", f"{r['peak']:.4f}",
                f"{r['ax']:.3f}", f"{r['ay']:.3f}", f"{r['az']:.3f}",
                f"{r['resultant']:.4f}", r["status"], r["source"],
            ])
        return buf.getvalue()

    def close(self):
        with self.lock:
            self.conn.close()


class SensorState:
    """Menyimpan state pembacaan terbaru dari ESP32 dan menyinkronkannya ke SQLite3."""

    def __init__(self, db: DatabaseManager):
        self.lock = threading.Lock()
        self.db = db
        self.start_time = time.time()

        warn_t, danger_t = self.db.load_thresholds()
        self.warn_threshold = warn_t
        self.danger_threshold = danger_t
        self.baseline_g = 1.000

        self.last_ingest_time = 0.0
        self.latest_rms = 0.0
        self.peak_rms = 0.0
        self.latest_ax = 0.0
        self.latest_ay = 0.0
        self.latest_az = 0.0
        self.latest_resultant = 0.0
        self.current_status = "AMAN"
        self.last_danger_time = 0.0
        self.last_alert_logged_status = "AMAN"
        self.last_alert_logged_time = 0.0
        self.rssi = 0
        self.device_ip = ""
        self.tick_counter = 0

        self.history = collections.deque(self.db.get_recent_history(HISTORY_SIZE), maxlen=HISTORY_SIZE)

    def ingest_from_esp32(self, payload: dict):
        """Menerima paket data JSON dari ESP32 via POST /api/ingest."""
        now = time.time()
        with self.lock:
            self.last_ingest_time = now
            self.latest_rms = round(max(0.0, float(payload.get("rms", 0.0))), 4)
            self.latest_ax = round(float(payload.get("ax", 0.0)), 3)
            self.latest_ay = round(float(payload.get("ay", 0.0)), 3)
            self.latest_az = round(float(payload.get("az", 1.0)), 3)
            self.latest_resultant = round(
                float(payload.get("resultant", math.sqrt(self.latest_ax**2 + self.latest_ay**2 + self.latest_az**2))),
                4,
            )
            if self.latest_rms > self.peak_rms:
                self.peak_rms = self.latest_rms
            if "rssi" in payload:
                self.rssi = int(payload["rssi"])
            if "ip" in payload and payload["ip"]:
                self.device_ip = str(payload["ip"])

            if self.latest_rms >= self.danger_threshold:
                self.last_danger_time = now
                status = "BAHAYA"
            elif self.current_status == "BAHAYA" and (now - self.last_danger_time) < ALERT_COOLDOWN_SEC:
                status = "BAHAYA"
            elif self.latest_rms >= self.warn_threshold:
                status = "WASPADA"
            else:
                status = "AMAN"

            self.current_status = status

            if status in ("WASPADA", "BAHAYA"):
                if status != self.last_alert_logged_status or (now - self.last_alert_logged_time) >= ALERT_COOLDOWN_SEC:
                    self.last_alert_logged_status = status
                    self.last_alert_logged_time = now
                    note = (
                        "Getaran kuat melewati batas bahaya"
                        if status == "BAHAYA"
                        else "Getaran terdeteksi melewati batas waspada"
                    )
                    self.db.insert_alert(
                        status=status,
                        rms=self.latest_rms,
                        peak=self.peak_rms,
                        warn_t=self.warn_threshold,
                        danger_t=self.danger_threshold,
                        note=note,
                    )
            else:
                self.last_alert_logged_status = "AMAN"

            self.tick_counter += 1
            if status != "AMAN" or (self.tick_counter % 4 == 0):
                self.db.insert_reading(
                    rms=self.latest_rms,
                    peak=self.peak_rms,
                    ax=self.latest_ax,
                    ay=self.latest_ay,
                    az=self.latest_az,
                    resultant=self.latest_resultant,
                    status=status,
                    source="ESP32",
                )

            self.history.append(self.latest_rms)

    def get_api_data(self) -> tuple[int, dict]:
        now = time.time()
        with self.lock:
            is_online = self.last_ingest_time > 0 and (now - self.last_ingest_time) <= ESP32_TIMEOUT_SEC
            if not is_online:
                return 503, {
                    "connected": False,
                    "error": "Menunggu data dari ESP32...",
                    "warnThreshold": self.warn_threshold,
                    "dangerThreshold": self.danger_threshold,
                    "db": self.db.get_stats(),
                }
            return 200, {
                "connected": True,
                "rms": self.latest_rms,
                "peak": self.peak_rms,
                "ax": self.latest_ax,
                "ay": self.latest_ay,
                "az": self.latest_az,
                "resultant": self.latest_resultant,
                "baseline": self.baseline_g,
                "warnThreshold": self.warn_threshold,
                "dangerThreshold": self.danger_threshold,
                "status": self.current_status,
                "sensorReady": True,
                "alertCooldown": (now - self.last_danger_time) < ALERT_COOLDOWN_SEC,
                "uptimeSec": int(now - self.start_time),
                "rssi": self.rssi,
                "ip": self.device_ip,
                "db": self.db.get_stats(),
            }

    def get_api_history(self) -> dict:
        with self.lock:
            return {"history": list(self.history)}

    def update_config(self, warn: float, danger: float) -> bool:
        if warn > 0.005 and danger > warn and danger <= 4.0:
            with self.lock:
                self.warn_threshold = round(warn, 3)
                self.danger_threshold = round(danger, 3)
            self.db.save_thresholds(self.warn_threshold, self.danger_threshold)
            return True
        return False

    def reset_peak(self):
        with self.lock:
            self.peak_rms = 0.0

    def calibrate(self):
        with self.lock:
            self.baseline_g = 1.000
            self.peak_rms = 0.0


DB_VIEWER_HTML = """<!DOCTYPE html>
<html lang="id">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Database SQLite — getaran_iot.db</title>
  <style>
    :root { --bg:#0d1117; --card:#161b22; --bd:rgba(240,246,252,.12); --tx:#f0f6fc; --sub:#9aa4b2; }
    * { box-sizing:border-box; margin:0; padding:0; }
    body { font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif; background:var(--bg); color:var(--tx); padding:20px 18px 40px; }
    .wrap { max-width:1120px; margin:0 auto; display:flex; flex-direction:column; gap:16px; }
    .bar { display:flex; flex-wrap:wrap; justify-content:space-between; align-items:center; gap:10px; background:var(--card); border:1px solid var(--bd); border-radius:12px; padding:14px 18px; }
    .bar h1 { font-size:1.08rem; }
    .bar p { font-size:.82rem; color:var(--sub); }
    .actions { display:flex; gap:8px; flex-wrap:wrap; }
    a.btn, button.btn { background:#1f6feb; color:#fff; text-decoration:none; border:none; border-radius:8px; padding:8px 12px; font-size:.82rem; font-weight:600; cursor:pointer; }
    a.btn.sec, button.btn.sec { background:#21262d; border:1px solid var(--bd); }
    .card { background:var(--card); border:1px solid var(--bd); border-radius:12px; padding:16px 18px; display:flex; flex-direction:column; gap:10px; overflow-x:auto; }
    .card h2 { font-size:.95rem; display:flex; justify-content:space-between; align-items:center; }
    .meta { font-size:.78rem; color:var(--sub); font-family:ui-monospace,Consolas,monospace; }
    table { width:100%; border-collapse:collapse; font-size:.82rem; font-family:ui-monospace,Consolas,monospace; }
    th, td { text-align:left; padding:8px 10px; border-bottom:1px solid var(--bd); white-space:nowrap; }
    th { color:var(--sub); font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif; font-size:.75rem; text-transform:uppercase; }
    .tag { padding:2px 7px; border-radius:4px; font-weight:700; font-size:.74rem; }
    .AMAN { background:rgba(34,197,94,.18); color:#86efac; }
    .WASPADA { background:rgba(245,158,11,.2); color:#fde68a; }
    .BAHAYA { background:rgba(239,68,68,.22); color:#fca5a5; }
  </style>
</head>
<body>
  <div class="wrap">
    <div class="bar">
      <div>
        <h1>Database SQLite: <code>database/getaran_iot.db</code></h1>
        <p id="summary">Memuat data dari SQLite...</p>
      </div>
      <div class="actions">
        <a class="btn sec" href="/">&larr; Dashboard</a>
        <a class="btn" href="/api/export.csv">Export CSV</a>
        <button class="btn sec" onclick="loadDb()">Refresh</button>
      </div>
    </div>

    <div class="card">
      <h2>Tabel: <code>alert_events</code> <span id="cntAlerts" class="meta">0 baris</span></h2>
      <table><thead><tr><th>ID</th><th>Waktu</th><th>Status</th><th>RMS (g)</th><th>Peak (g)</th><th>Batas Waspada</th><th>Batas Bahaya</th><th>Keterangan</th></tr></thead><tbody id="tbAlerts"></tbody></table>
    </div>

    <div class="card">
      <h2>Tabel: <code>sensor_readings</code> (50 terbaru) <span id="cntReadings" class="meta">0 baris</span></h2>
      <table><thead><tr><th>ID</th><th>Waktu</th><th>RMS (g)</th><th>Peak (g)</th><th>Ax</th><th>Ay</th><th>Az</th><th>Resultan A</th><th>Status</th><th>Sumber</th></tr></thead><tbody id="tbReadings"></tbody></table>
    </div>

    <div class="card">
      <h2>Tabel: <code>system_config</code> <span id="cntCfg" class="meta">0 baris</span></h2>
      <table><thead><tr><th>Key</th><th>Value</th><th>Updated At</th></tr></thead><tbody id="tbCfg"></tbody></table>
    </div>
  </div>
  <script>
    async function loadDb() {
      const r = await fetch('/api/db-view', { cache: 'no-store' });
      const d = await r.json();
      document.getElementById('summary').textContent =
        'Total rekaman sensor: ' + d.stats.totalReadings + ' • Total kejadian peringatan: ' + d.stats.totalAlerts + ' • Auto-refresh 2 detik';
      document.getElementById('cntAlerts').textContent = d.alerts.length + ' baris';
      document.getElementById('cntReadings').textContent = d.stats.totalReadings + ' total baris';
      document.getElementById('cntCfg').textContent = d.config.length + ' baris';

      document.getElementById('tbAlerts').innerHTML = d.alerts.length
        ? d.alerts.map(x => `<tr><td>${x.id}</td><td>${x.created_at}</td><td><span class="tag ${x.status}">${x.status}</span></td><td>${Number(x.rms).toFixed(4)}</td><td>${Number(x.peak).toFixed(4)}</td><td>${Number(x.warn_threshold).toFixed(2)}</td><td>${Number(x.danger_threshold).toFixed(2)}</td><td>${x.note||''}</td></tr>`).join('')
        : '<tr><td colspan="8" style="color:#6e7887;text-align:center;">Belum ada kejadian WASPADA/BAHAYA.</td></tr>';

      document.getElementById('tbReadings').innerHTML = d.readings.length
        ? d.readings.map(x => `<tr><td>${x.id}</td><td>${x.created_at}</td><td>${Number(x.rms).toFixed(4)}</td><td>${Number(x.peak).toFixed(4)}</td><td>${Number(x.ax).toFixed(3)}</td><td>${Number(x.ay).toFixed(3)}</td><td>${Number(x.az).toFixed(3)}</td><td>${Number(x.resultant).toFixed(4)}</td><td><span class="tag ${x.status}">${x.status}</span></td><td>${x.source}</td></tr>`).join('')
        : '<tr><td colspan="10" style="color:#6e7887;text-align:center;">Belum ada rekaman sensor.</td></tr>';

      document.getElementById('tbCfg').innerHTML = d.config.map(x => `<tr><td>${x.key}</td><td>${x.value}</td><td>${x.updated_at}</td></tr>`).join('');
    }
    loadDb();
    setInterval(loadDb, 2000);
  </script>
</body>
</html>
"""


def make_handler(state: SensorState, db: DatabaseManager):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, format, *args):
            pass

        def _send_cors(self):
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
            self.send_header("Access-Control-Allow-Headers", "Content-Type")

        def _send_json(self, code: int, payload: dict):
            body = json.dumps(payload).encode("utf-8")
            self.send_response(code)
            self._send_cors()
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _serve_web_file(self, filename: str, content_type: str):
            full_path = os.path.join(WEB_DIR, filename)
            if not os.path.isfile(full_path):
                self.send_error(404, f"File {filename} tidak ditemukan")
                return
            with open(full_path, "rb") as f:
                data = f.read()
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_OPTIONS(self):
            self.send_response(204)
            self._send_cors()
            self.end_headers()

        def do_GET(self):
            path = urlparse(self.path).path

            if path in ("/", "/index.html"):
                self._serve_web_file("index.html", "text/html; charset=utf-8")
            elif path == "/style.css":
                self._serve_web_file("style.css", "text/css; charset=utf-8")
            elif path == "/app.js":
                self._serve_web_file("app.js", "application/javascript; charset=utf-8")
            elif path == "/database":
                body = DB_VIEWER_HTML.encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif path == "/api/db-view":
                self._send_json(
                    200,
                    {
                        "stats": db.get_stats(),
                        "alerts": db.get_recent_alerts(50),
                        "readings": db.get_recent_readings(50),
                        "config": db.get_all_config(),
                    },
                )
            elif path == "/api/data":
                code, payload = state.get_api_data()
                self._send_json(code, payload)
            elif path == "/api/history":
                self._send_json(200, state.get_api_history())
            elif path == "/api/alerts":
                self._send_json(200, {"alerts": db.get_recent_alerts(30), "db": db.get_stats()})
            elif path == "/api/export.csv":
                csv_text = db.export_readings_csv(2000).encode("utf-8")
                self.send_response(200)
                self._send_cors()
                self.send_header("Content-Type", "text/csv; charset=utf-8")
                self.send_header("Content-Disposition", 'attachment; filename="riwayat_getaran_iot.csv"')
                self.send_header("Content-Length", str(len(csv_text)))
                self.end_headers()
                self.wfile.write(csv_text)
            else:
                self.send_error(404, "Endpoint tidak ditemukan")

        def do_POST(self):
            parsed = urlparse(self.path)
            path = parsed.path
            qs = parse_qs(parsed.query)

            if path == "/api/ingest":
                try:
                    length = int(self.headers.get("Content-Length", "0"))
                    raw = self.rfile.read(length).decode("utf-8") if length > 0 else "{}"
                    payload = json.loads(raw)
                    state.ingest_from_esp32(payload)
                    self._send_json(200, {"ok": True})
                except Exception as exc:
                    self._send_json(400, {"ok": False, "error": str(exc)})
            elif path == "/api/config":
                try:
                    warn = float(qs.get("warn", [""])[0])
                    danger = float(qs.get("danger", [""])[0])
                    if state.update_config(warn, danger):
                        print(f"[DB CONFIG] Threshold disimpan -> Waspada: {warn:.3f} g | Bahaya: {danger:.3f} g")
                        self._send_json(200, {"ok": True})
                        return
                except ValueError:
                    pass
                self._send_json(400, {"ok": False, "error": "Parameter threshold tidak valid"})
            elif path == "/api/reset-peak":
                state.reset_peak()
                self._send_json(200, {"ok": True})
            elif path == "/api/calibrate":
                state.calibrate()
                self._send_json(200, {"ok": True})
            elif path == "/api/alerts/clear":
                db.clear_alerts()
                self._send_json(200, {"ok": True})
            else:
                self.send_error(404, "Endpoint tidak ditemukan")

    return Handler


def main():
    lan_ip = get_lan_ip()
    db = DatabaseManager(DB_PATH)
    state = SensorState(db)
    server = ThreadingHTTPServer(("0.0.0.0", PORT), make_handler(state, db))

    print("=" * 68)
    print("  SERVER MONITORING GETARAN TANAH IoT + DATABASE SQLITE3")
    print("=" * 68)
    print(f"  Database SQLite          : {DB_PATH}")
    print(f"  Dashboard Utama          : http://localhost:{PORT}")
    print(f"  Dashboard (LAN/Wi-Fi)    : http://{lan_ip}:{PORT}")
    print(f"  Inspeksi Database        : http://localhost:{PORT}/database")
    print(f"  Endpoint Ingest ESP32    : http://{lan_ip}:{PORT}/api/ingest")
    print("=" * 68)
    print("  Menunggu data sensor dari ESP32... (Tekan Ctrl+C untuk berhenti)")

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        print("\nMenutup server dan database SQLite...")
        server.server_close()
        db.close()


if __name__ == "__main__":
    main()
