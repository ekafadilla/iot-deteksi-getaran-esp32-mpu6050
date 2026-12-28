<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

if (($_SERVER['REQUEST_METHOD'] ?? 'GET') !== 'POST') {
    send_json(405, ['ok' => false, 'error' => 'Method not allowed']);
}

try {
    $pdo = get_pdo();
    $pdo->exec("UPDATE device_state SET baseline_g = 1.000, peak = 0 WHERE id = 1");
    send_json(200, ['ok' => true]);
} catch (Throwable $e) {
    send_json(500, ['ok' => false, 'error' => $e->getMessage()]);
}
