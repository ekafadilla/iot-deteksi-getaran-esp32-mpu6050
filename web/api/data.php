<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

try {
    $pdo = get_pdo();
    $thresholds = load_thresholds($pdo);
    $stats = get_db_stats($pdo);
    $state = $pdo->query("SELECT * FROM device_state WHERE id = 1")->fetch();

    $nowTs = time();
    $lastIngestTs = (!empty($state['last_ingest_at'])) ? strtotime((string)$state['last_ingest_at']) : 0;
    $isOnline = ($lastIngestTs > 0) && (($nowTs - $lastIngestTs) <= ESP32_TIMEOUT_SEC);

    if (!$isOnline) {
        send_json(503, [
            'connected' => false,
            'error' => 'Menunggu data dari ESP32...',
            'warnThreshold' => $thresholds['warn'],
            'dangerThreshold' => $thresholds['danger'],
            'db' => $stats,
        ]);
    }

    $lastDangerTs = (!empty($state['last_danger_at'])) ? strtotime((string)$state['last_danger_at']) : 0;
    $startedTs = (!empty($state['started_at'])) ? strtotime((string)$state['started_at']) : $nowTs;

    send_json(200, [
        'connected' => true,
        'rms' => round((float)$state['rms'], 4),
        'peak' => round((float)$state['peak'], 4),
        'ax' => round((float)$state['ax'], 3),
        'ay' => round((float)$state['ay'], 3),
        'az' => round((float)$state['az'], 3),
        'resultant' => round((float)$state['resultant'], 4),
        'baseline' => round((float)$state['baseline_g'], 4),
        'warnThreshold' => $thresholds['warn'],
        'dangerThreshold' => $thresholds['danger'],
        'status' => (string)$state['status'],
        'sensorReady' => true,
        'alertCooldown' => ($lastDangerTs > 0) && (($nowTs - $lastDangerTs) < ALERT_COOLDOWN_SEC),
        'uptimeSec' => max(0, $nowTs - $startedTs),
        'rssi' => (int)$state['rssi'],
        'ip' => (string)$state['device_ip'],
        'db' => $stats,
    ]);
} catch (Throwable $e) {
    send_json(500, ['connected' => false, 'error' => $e->getMessage()]);
}
