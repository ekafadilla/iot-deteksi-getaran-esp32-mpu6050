<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

if (($_SERVER['REQUEST_METHOD'] ?? 'GET') !== 'POST') {
    send_json(405, ['ok' => false, 'error' => 'Method not allowed']);
}

$warn = isset($_GET['warn']) ? (float)$_GET['warn'] : (isset($_POST['warn']) ? (float)$_POST['warn'] : 0.0);
$danger = isset($_GET['danger']) ? (float)$_GET['danger'] : (isset($_POST['danger']) ? (float)$_POST['danger'] : 0.0);

if ($warn <= 0.005 || $danger <= $warn || $danger > 4.0) {
    send_json(400, ['ok' => false, 'error' => 'Parameter threshold tidak valid']);
}

try {
    $pdo = get_pdo();
    $stmt = $pdo->prepare("
        INSERT INTO system_config (config_key, config_value, updated_at)
        VALUES (:k, :v, NOW())
        ON DUPLICATE KEY UPDATE config_value = VALUES(config_value), updated_at = NOW()
    ");
    $stmt->execute([':k' => 'warn_threshold', ':v' => number_format($warn, 3, '.', '')]);
    $stmt->execute([':k' => 'danger_threshold', ':v' => number_format($danger, 3, '.', '')]);

    send_json(200, ['ok' => true, 'warnThreshold' => round($warn, 3), 'dangerThreshold' => round($danger, 3)]);
} catch (Throwable $e) {
    send_json(500, ['ok' => false, 'error' => $e->getMessage()]);
}
