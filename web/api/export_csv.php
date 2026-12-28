<?php
declare(strict_types=1);

require_once __DIR__ . '/db.php';
handle_preflight();

try {
    $pdo = get_pdo();
    $stmt = $pdo->query("
        SELECT id, created_at, rms, peak, ax, ay, az, resultant, status, source
        FROM sensor_readings
        ORDER BY id DESC
        LIMIT 2000
    ");
    $rows = $stmt->fetchAll();

    send_cors_headers();
    header('Content-Type: text/csv; charset=utf-8');
    header('Content-Disposition: attachment; filename="riwayat_getaran_iot.csv"');

    $out = fopen('php://output', 'w');
    fputcsv($out, ['ID', 'Waktu', 'RMS (g)', 'Peak (g)', 'Ax (g)', 'Ay (g)', 'Az (g)', 'Resultan A (g)', 'Status', 'Sumber']);
    foreach ($rows as $r) {
        fputcsv($out, [
            $r['id'],
            $r['created_at'],
            number_format((float)$r['rms'], 4, '.', ''),
            number_format((float)$r['peak'], 4, '.', ''),
            number_format((float)$r['ax'], 3, '.', ''),
            number_format((float)$r['ay'], 3, '.', ''),
            number_format((float)$r['az'], 3, '.', ''),
            number_format((float)$r['resultant'], 4, '.', ''),
            $r['status'],
            $r['source'],
        ]);
    }
    fclose($out);
} catch (Throwable $e) {
    send_json(500, ['ok' => false, 'error' => $e->getMessage()]);
}
