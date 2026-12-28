<?php
declare(strict_types=1);

/**
 * Konfigurasi koneksi MySQL (XAMPP / Laragon / phpMyAdmin)
 * Sesuaikan jika username/password MySQL Anda berbeda.
 */
const DB_HOST = '127.0.0.1';
const DB_PORT = '3306';
const DB_NAME = 'getaran_iot';
const DB_USER = 'root';
const DB_PASS = '';

const HISTORY_SIZE = 60;
const ALERT_COOLDOWN_SEC = 3;
const ESP32_TIMEOUT_SEC = 6;

date_default_timezone_set('Asia/Jakarta');

function send_cors_headers(): void {
    header('Access-Control-Allow-Origin: *');
    header('Access-Control-Allow-Methods: GET, POST, OPTIONS');
    header('Access-Control-Allow-Headers: Content-Type');
    header('Cache-Control: no-store, no-cache, must-revalidate');
}

function handle_preflight(): void {
    send_cors_headers();
    if (($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'OPTIONS') {
        http_response_code(204);
        exit;
    }
}

function send_json(int $statusCode, array $payload): void {
    send_cors_headers();
    header('Content-Type: application/json; charset=utf-8');
    http_response_code($statusCode);
    echo json_encode($payload, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

function get_pdo(): PDO {
    static $pdo = null;
    if ($pdo instanceof PDO) {
        return $pdo;
    }

    try {
        $dsn = sprintf('mysql:host=%s;port=%s;dbname=%s;charset=utf8mb4', DB_HOST, DB_PORT, DB_NAME);
        $pdo = new PDO($dsn, DB_USER, DB_PASS, [
            PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
            PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_ASSOC,
            PDO::ATTR_EMULATE_PREPARES => false,
        ]);
    } catch (PDOException $e) {
        // Jika database belum dibuat, coba buat otomatis lalu konek ulang
        if (strpos($e->getMessage(), 'Unknown database') !== false) {
            $rootDsn = sprintf('mysql:host=%s;port=%s;charset=utf8mb4', DB_HOST, DB_PORT);
            $tmp = new PDO($rootDsn, DB_USER, DB_PASS, [
                PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
            ]);
            $tmp->exec('CREATE DATABASE IF NOT EXISTS `' . DB_NAME . '` CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci');

            $dsn = sprintf('mysql:host=%s;port=%s;dbname=%s;charset=utf8mb4', DB_HOST, DB_PORT, DB_NAME);
            $pdo = new PDO($dsn, DB_USER, DB_PASS, [
                PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
                PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_ASSOC,
                PDO::ATTR_EMULATE_PREPARES => false,
            ]);
        } else {
            send_json(500, [
                'ok' => false,
                'error' => 'Gagal terhubung ke MySQL (pastikan MySQL di XAMPP aktif): ' . $e->getMessage(),
            ]);
        }
    }

    ensure_schema($pdo);
    return $pdo;
}

function ensure_schema(PDO $pdo): void {
    static $initialized = false;
    if ($initialized) {
        return;
    }

    $pdo->exec("
        CREATE TABLE IF NOT EXISTS sensor_readings (
            id INT UNSIGNED NOT NULL AUTO_INCREMENT,
            created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
            rms DOUBLE NOT NULL,
            peak DOUBLE NOT NULL,
            ax DOUBLE NOT NULL,
            ay DOUBLE NOT NULL,
            az DOUBLE NOT NULL,
            resultant DOUBLE NOT NULL,
            status VARCHAR(16) NOT NULL,
            source VARCHAR(32) NOT NULL DEFAULT 'ESP32',
            PRIMARY KEY (id),
            INDEX idx_created_at (created_at),
            INDEX idx_status (status)
        ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci
    ");

    $pdo->exec("
        CREATE TABLE IF NOT EXISTS alert_events (
            id INT UNSIGNED NOT NULL AUTO_INCREMENT,
            created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
            status VARCHAR(16) NOT NULL,
            rms DOUBLE NOT NULL,
            peak DOUBLE NOT NULL,
            warn_threshold DOUBLE NOT NULL,
            danger_threshold DOUBLE NOT NULL,
            note VARCHAR(255) DEFAULT NULL,
            PRIMARY KEY (id),
            INDEX idx_alert_created_at (created_at)
        ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci
    ");

    $pdo->exec("
        CREATE TABLE IF NOT EXISTS system_config (
            config_key VARCHAR(64) NOT NULL,
            config_value VARCHAR(128) NOT NULL,
            updated_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
            PRIMARY KEY (config_key)
        ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci
    ");

    $pdo->exec("
        CREATE TABLE IF NOT EXISTS device_state (
            id TINYINT UNSIGNED NOT NULL,
            last_ingest_at DATETIME DEFAULT NULL,
            rms DOUBLE NOT NULL DEFAULT 0,
            peak DOUBLE NOT NULL DEFAULT 0,
            ax DOUBLE NOT NULL DEFAULT 0,
            ay DOUBLE NOT NULL DEFAULT 0,
            az DOUBLE NOT NULL DEFAULT 1,
            resultant DOUBLE NOT NULL DEFAULT 1,
            baseline_g DOUBLE NOT NULL DEFAULT 1,
            status VARCHAR(16) NOT NULL DEFAULT 'AMAN',
            last_danger_at DATETIME DEFAULT NULL,
            last_alert_logged_status VARCHAR(16) NOT NULL DEFAULT 'AMAN',
            last_alert_logged_at DATETIME DEFAULT NULL,
            rssi INT NOT NULL DEFAULT 0,
            device_ip VARCHAR(45) NOT NULL DEFAULT '',
            tick_counter INT UNSIGNED NOT NULL DEFAULT 0,
            started_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
            PRIMARY KEY (id)
        ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci
    ");

    $pdo->exec("INSERT IGNORE INTO system_config (config_key, config_value) VALUES ('warn_threshold', '0.050'), ('danger_threshold', '0.150')");
    $pdo->exec("INSERT IGNORE INTO device_state (id) VALUES (1)");

    $initialized = true;
}

function load_thresholds(PDO $pdo): array {
    $stmt = $pdo->query("SELECT config_key, config_value FROM system_config");
    $rows = [];
    foreach ($stmt->fetchAll() as $row) {
        $rows[$row['config_key']] = $row['config_value'];
    }
    return [
        'warn' => isset($rows['warn_threshold']) ? (float)$rows['warn_threshold'] : 0.05,
        'danger' => isset($rows['danger_threshold']) ? (float)$rows['danger_threshold'] : 0.15,
    ];
}

function get_db_stats(PDO $pdo): array {
    $totalReadings = (int)$pdo->query("SELECT COUNT(*) FROM sensor_readings")->fetchColumn();
    $totalAlerts = (int)$pdo->query("SELECT COUNT(*) FROM alert_events")->fetchColumn();
    return [
        'totalReadings' => $totalReadings,
        'totalAlerts' => $totalAlerts,
        'dbName' => DB_NAME,
    ];
}
