<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

try {
    $pdo = get_pdo();
    $limit = HISTORY_SIZE;
    $stmt = $pdo->prepare("SELECT rms FROM sensor_readings ORDER BY id DESC LIMIT :lim");
    $stmt->bindValue(':lim', $limit, PDO::PARAM_INT);
    $stmt->execute();
    $rows = array_reverse($stmt->fetchAll());

    $history = array_map(static fn(array $r): float => round((float)$r['rms'], 4), $rows);
    send_json(200, ['history' => $history]);
} catch (Throwable $e) {
    send_json(500, ['history' => [], 'error' => $e->getMessage()]);
}
