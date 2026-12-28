<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

try {
    $pdo = get_pdo();

    $readingStats = $pdo->query("
        SELECT
            COUNT(*) AS total_readings,
            COALESCE(AVG(rms), 0) AS avg_rms,
            COALESCE(MAX(peak), 0) AS max_peak,
            COALESCE(MAX(rms), 0) AS max_rms
        FROM sensor_readings
    ")->fetch();

    $alertCounts = $pdo->query("
        SELECT
            COUNT(*) AS total_alerts,
            SUM(CASE WHEN status = 'WASPADA' THEN 1 ELSE 0 END) AS warn_count,
            SUM(CASE WHEN status = 'BAHAYA' THEN 1 ELSE 0 END) AS danger_count,
            MAX(CASE WHEN status = 'BAHAYA' THEN created_at ELSE NULL END) AS last_danger_at
        FROM alert_events
    ")->fetch();

    send_json(200, [
        'ok' => true,
        'totalReadings' => (int)($readingStats['total_readings'] ?? 0),
        'avgRms' => round((float)($readingStats['avg_rms'] ?? 0), 4),
        'maxPeak' => round((float)($readingStats['max_peak'] ?? 0), 4),
        'maxRms' => round((float)($readingStats['max_rms'] ?? 0), 4),
        'totalAlerts' => (int)($alertCounts['total_alerts'] ?? 0),
        'warnCount' => (int)($alertCounts['warn_count'] ?? 0),
        'dangerCount' => (int)($alertCounts['danger_count'] ?? 0),
        'lastDangerAt' => $alertCounts['last_danger_at'] ?? null,
    ]);
} catch (Throwable $e) {
    send_json(500, ['ok' => false, 'error' => $e->getMessage()]);
}
