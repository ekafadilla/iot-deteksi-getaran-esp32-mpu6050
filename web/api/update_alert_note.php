<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

if (($_SERVER['REQUEST_METHOD'] ?? 'GET') !== 'POST') {
    send_json(405, ['ok' => false, 'error' => 'Method not allowed']);
}

$raw = file_get_contents('php://input');
$payload = json_decode($raw ?: '{}', true);
$id = isset($payload['id']) ? (int)$payload['id'] : (isset($_POST['id']) ? (int)$_POST['id'] : 0);
$note = isset($payload['note']) ? trim((string)$payload['note']) : (isset($_POST['note']) ? trim((string)$_POST['note']) : '');

if ($id <= 0) {
    send_json(400, ['ok' => false, 'error' => 'ID kejadian tidak valid']);
}

if (mb_strlen($note) > 250) {
    $note = mb_substr($note, 0, 250);
}

try {
    $pdo = get_pdo();
    $stmt = $pdo->prepare("UPDATE alert_events SET note = :note WHERE id = :id");
    $stmt->execute([':note' => $note, ':id' => $id]);
    send_json(200, ['ok' => true, 'id' => $id, 'note' => $note]);
} catch (Throwable $e) {
    send_json(500, ['ok' => false, 'error' => $e->getMessage()]);
}
