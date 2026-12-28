<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

try {
    $pdo = get_pdo();
    $stmt = $pdo->query("
        SELECT id, created_at, status, rms, peak, warn_threshold, danger_threshold, note
        FROM alert_events
        ORDER BY id DESC
        LIMIT 30
    ");
    $alerts = $stmt->fetchAll();

    send_json(200, [
        'alerts' => $alerts,
        'db' => get_db_stats($pdo),
    ]);
} catch (Throwable $e) {
    send_json(500, ['alerts' => [], 'error' => $e->getMessage()]);
}
