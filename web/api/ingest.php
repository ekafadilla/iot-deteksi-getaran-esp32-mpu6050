<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

if (($_SERVER['REQUEST_METHOD'] ?? 'GET') !== 'POST') {
    send_json(405, ['ok' => false, 'error' => 'Method not allowed']);
}

$raw = file_get_contents('php://input');
$payload = json_decode($raw ?: '{}', true);
if (!is_array($payload)) {
    send_json(400, ['ok' => false, 'error' => 'Payload JSON tidak valid']);
}

try {
    $pdo = get_pdo();
    $thresholds = load_thresholds($pdo);
    $warnT = $thresholds['warn'];
    $dangerT = $thresholds['danger'];

    $state = $pdo->query("SELECT * FROM device_state WHERE id = 1")->fetch();
    if (!$state) {
        $pdo->exec("INSERT IGNORE INTO device_state (id) VALUES (1)");
        $state = $pdo->query("SELECT * FROM device_state WHERE id = 1")->fetch();
    }

    $nowTs = time();
    $nowStr = date('Y-m-d H:i:s', $nowTs);

    $rms = round(max(0.0, (float)($payload['rms'] ?? 0.0)), 4);
    $ax = round((float)($payload['ax'] ?? 0.0), 3);
    $ay = round((float)($payload['ay'] ?? 0.0), 3);
    $az = round((float)($payload['az'] ?? 1.0), 3);
    $resultant = round(
        isset($payload['resultant'])
            ? (float)$payload['resultant']
            : sqrt($ax * $ax + $ay * $ay + $az * $az),
        4
    );

    $peak = max((float)$state['peak'], $rms);
    $rssi = isset($payload['rssi']) ? (int)$payload['rssi'] : (int)$state['rssi'];
    $deviceIp = (!empty($payload['ip'])) ? (string)$payload['ip'] : (string)$state['device_ip'];

    $lastDangerTs = !empty($state['last_danger_at']) ? strtotime((string)$state['last_danger_at']) : 0;
    $lastDangerAt = $state['last_danger_at'];

    if ($rms >= $dangerT) {
        $status = 'BAHAYA';
        $lastDangerAt = $nowStr;
        $lastDangerTs = $nowTs;
    } elseif ($state['status'] === 'BAHAYA' && ($nowTs - $lastDangerTs) < ALERT_COOLDOWN_SEC) {
        $status = 'BAHAYA';
    } elseif ($rms >= $warnT) {
        $status = 'WASPADA';
    } else {
        $status = 'AMAN';
    }

    $lastAlertStatus = (string)$state['last_alert_logged_status'];
    $lastAlertAt = $state['last_alert_logged_at'];
    $lastAlertTs = !empty($lastAlertAt) ? strtotime((string)$lastAlertAt) : 0;

    if ($status === 'WASPADA' || $status === 'BAHAYA') {
        if ($status !== $lastAlertStatus || ($nowTs - $lastAlertTs) >= ALERT_COOLDOWN_SEC) {
            $lastAlertStatus = $status;
            $lastAlertAt = $nowStr;
            $note = ($status === 'BAHAYA')
                ? 'Getaran kuat melewati batas bahaya'
                : 'Getaran terdeteksi melewati batas waspada';

            $alertStmt = $pdo->prepare("
                INSERT INTO alert_events (created_at, status, rms, peak, warn_threshold, danger_threshold, note)
                VALUES (:created_at, :status, :rms, :peak, :warn_t, :danger_t, :note)
            ");
            $alertStmt->execute([
                ':created_at' => $nowStr,
                ':status' => $status,
                ':rms' => $rms,
                ':peak' => $peak,
                ':warn_t' => $warnT,
                ':danger_t' => $dangerT,
                ':note' => $note,
            ]);
        }
    } else {
        $lastAlertStatus = 'AMAN';
    }

    $tickCounter = ((int)$state['tick_counter']) + 1;

    // Simpan ke sensor_readings setiap tick jika WASPADA/BAHAYA, atau tiap 4 tick (~2 detik) saat AMAN
    if ($status !== 'AMAN' || ($tickCounter % 4 === 0)) {
        $readStmt = $pdo->prepare("
            INSERT INTO sensor_readings (created_at, rms, peak, ax, ay, az, resultant, status, source)
            VALUES (:created_at, :rms, :peak, :ax, :ay, :az, :resultant, :status, 'ESP32')
        ");
        $readStmt->execute([
            ':created_at' => $nowStr,
            ':rms' => $rms,
            ':peak' => $peak,
            ':ax' => $ax,
            ':ay' => $ay,
            ':az' => $az,
            ':resultant' => $resultant,
            ':status' => $status,
        ]);

        // Jaga kapasitas tabel maksimal 5000 baris terbaru agar ringan di phpMyAdmin
        if ($tickCounter % 40 === 0) {
            $pdo->exec("
                DELETE FROM sensor_readings
                WHERE id NOT IN (
                    SELECT id FROM (
                        SELECT id FROM sensor_readings ORDER BY id DESC LIMIT 5000
                    ) AS latest_rows
                )
            ");
        }
    }

    $updStmt = $pdo->prepare("
        UPDATE device_state
        SET last_ingest_at = :last_ingest_at,
            rms = :rms,
            peak = :peak,
            ax = :ax,
            ay = :ay,
            az = :az,
            resultant = :resultant,
            status = :status,
            last_danger_at = :last_danger_at,
            last_alert_logged_status = :last_alert_logged_status,
            last_alert_logged_at = :last_alert_logged_at,
            rssi = :rssi,
            device_ip = :device_ip,
            tick_counter = :tick_counter
        WHERE id = 1
    ");
    $updStmt->execute([
        ':last_ingest_at' => $nowStr,
        ':rms' => $rms,
        ':peak' => $peak,
        ':ax' => $ax,
        ':ay' => $ay,
        ':az' => $az,
        ':resultant' => $resultant,
        ':status' => $status,
        ':last_danger_at' => $lastDangerAt,
        ':last_alert_logged_status' => $lastAlertStatus,
        ':last_alert_logged_at' => $lastAlertAt,
        ':rssi' => $rssi,
        ':device_ip' => $deviceIp,
        ':tick_counter' => $tickCounter,
    ]);

    // Kembalikan threshold aktif agar ESP32/OLED bisa ikut tersinkronisasi
    send_json(200, [
        'ok' => true,
        'status' => $status,
        'warnThreshold' => $warnT,
        'dangerThreshold' => $dangerT,
    ]);
} catch (Throwable $e) {
    send_json(500, ['ok' => false, 'error' => $e->getMessage()]);
}
