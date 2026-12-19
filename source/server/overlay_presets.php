<?php
require_once __DIR__ . '/../config.php';
require_once __DIR__ . '/v1/_core.php';

header('Content-Type: application/json; charset=UTF-8');
header('Access-Control-Allow-Origin: *');
header('Access-Control-Allow-Methods: GET, POST, OPTIONS');
header('Access-Control-Allow-Headers: Authorization, Content-Type, X-API-Key');
header('X-Content-Type-Options: nosniff');

if (($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'OPTIONS') {
    http_response_code(204);
    exit;
}

function ov_response($data, $code = 200) {
    http_response_code($code);
    header('Content-Type: application/json; charset=UTF-8');
    echo json_encode($data, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}
function ov_fail($message, $code = 400) { ov_response(['success' => false, 'error' => $message], $code); }
function ov_color($v, $fallback) {
    $v = strtoupper(trim((string)$v));
    return preg_match('/^#[0-9A-F]{6}$/', $v) ? $v : $fallback;
}

$store = '/srv/htc/shared/gif_overlay_presets';
$action = strtolower((string)($_GET['action'] ?? $_POST['action'] ?? 'list'));

try {
    if ($action === 'list') {
        $q = trim((string)($_GET['q'] ?? ''));
        if (mb_strlen($q, 'UTF-8') > 80) $q = mb_substr($q, 0, 80, 'UTF-8');
        if ($q !== '') {
            $like = '%' . $q . '%';
            $st = $pdo->prepare("SELECT id, username AS author, name, description, bar_color, border_color, bar_scale, gif_scale, downloads, created_at FROM gif_overlay_presets WHERE is_public = 1 AND (name LIKE ? OR description LIKE ? OR username LIKE ?) ORDER BY created_at DESC, id DESC LIMIT 100");
            $st->execute([$like, $like, $like]);
        } else {
            $st = $pdo->query("SELECT id, username AS author, name, description, bar_color, border_color, bar_scale, gif_scale, downloads, created_at FROM gif_overlay_presets WHERE is_public = 1 ORDER BY created_at DESC, id DESC LIMIT 100");
        }
        $rows = $st->fetchAll(PDO::FETCH_ASSOC);
        foreach ($rows as &$r) {
            $r['id'] = (int)$r['id'];
            $r['downloads'] = (int)$r['downloads'];
            $r['bar_scale'] = (float)$r['bar_scale'];
            $r['gif_scale'] = (float)$r['gif_scale'];
        }
        unset($r);
        ov_response(['success' => true, 'presets' => $rows]);
    }

    if ($action === 'download') {
        $id = filter_var($_GET['id'] ?? null, FILTER_VALIDATE_INT, ['options' => ['min_range' => 1]]);
        if (!$id) ov_fail('Не указан корректный ID пресета', 400);
        $st = $pdo->prepare("SELECT file_name FROM gif_overlay_presets WHERE id = ? AND is_public = 1 LIMIT 1");
        $st->execute([(int)$id]);
        $file = $st->fetchColumn();
        if (!$file || !preg_match('/^[0-9]+_[a-f0-9]{32}\.gif$/', (string)$file)) ov_fail('Пресет не найден', 404);
        $path = $store . '/' . $file;
        if (!is_file($path) || !is_readable($path)) ov_fail('Файл пресета недоступен', 404);
        $pdo->prepare("UPDATE gif_overlay_presets SET downloads = downloads + 1 WHERE id = ?")->execute([(int)$id]);
        header_remove('Content-Type');
        header('Content-Type: image/gif');
        header('Content-Disposition: attachment; filename="gif-preset-' . (int)$id . '.gif"');
        header('Content-Length: ' . filesize($path));
        readfile($path);
        exit;
    }

    if ($action === 'publish') {
        if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') ov_fail('Используйте POST', 405);
        $auth = api_require_auth('presets.write');
        $uid = (int)$auth['user_id'];
        $st = $pdo->prepare("SELECT username FROM users WHERE id = ? AND is_blocked = 0 LIMIT 1");
        $st->execute([$uid]);
        $username = $st->fetchColumn();
        if (!$username) ov_fail('Аккаунт не найден или заблокирован', 403);

        $name = trim((string)($_POST['name'] ?? ''));
        $description = trim((string)($_POST['description'] ?? ''));
        if (mb_strlen($name, 'UTF-8') < 2 || mb_strlen($name, 'UTF-8') > 80) ov_fail('Название должно содержать от 2 до 80 символов');
        if (mb_strlen($description, 'UTF-8') > 500) ov_fail('Описание не должно превышать 500 символов');
        if (preg_match('/[\x00-\x08\x0B\x0C\x0E-\x1F]/', $name . $description)) ov_fail('В тексте обнаружены недопустимые символы');
        $barColor = ov_color($_POST['bar_color'] ?? '', '#17191F');
        $borderColor = ov_color($_POST['border_color'] ?? '', '#F1F3F7');
        $barScale = (float)($_POST['bar_scale'] ?? 1);
        $gifScale = (float)($_POST['gif_scale'] ?? 1);
        if (!is_finite($barScale) || $barScale < 0.1 || $barScale > 10) $barScale = 1;
        if (!is_finite($gifScale) || $gifScale < 0.1 || $gifScale > 10) $gifScale = 1;
        $barScale = round($barScale, 2);
        $gifScale = round($gifScale, 2);

        if (!isset($_FILES['gif']) || !is_array($_FILES['gif'])) ov_fail('Не прикреплена GIF-анимация');
        $f = $_FILES['gif'];
        if (($f['error'] ?? UPLOAD_ERR_NO_FILE) !== UPLOAD_ERR_OK || !is_uploaded_file($f['tmp_name'])) ov_fail('Не удалось принять файл');
        $size = (int)$f['size'];
        if ($size < 43 || $size > 8 * 1024 * 1024) ov_fail('Размер GIF должен быть не больше 8 МБ');
        $fp = fopen($f['tmp_name'], 'rb');
        $magic = $fp ? fread($fp, 6) : '';
        if ($fp) fclose($fp);
        if (!in_array($magic, ['GIF87a', 'GIF89a'], true)) ov_fail('Можно публиковать только корректные GIF-файлы');
        $info = @getimagesize($f['tmp_name']);
        if (!$info || ($info[2] ?? 0) !== IMAGETYPE_GIF) ov_fail('GIF не прошёл проверку изображения');
        $w = (int)$info[0]; $h = (int)$info[1];
        if ($w < 1 || $h < 1 || $w > 2048 || $h > 2048 || $w * $h > 4194304) ov_fail('Размер кадра GIF превышает лимит 2048 × 2048');

        $st = $pdo->prepare("SELECT COUNT(*) FROM gif_overlay_presets WHERE user_id = ?");
        $st->execute([$uid]);
        if ((int)$st->fetchColumn() >= 50) ov_fail('Лимит публикаций для аккаунта — 50 GIF-пресетов', 429);
        if (!is_dir($store) && !@mkdir($store, 0750, true) && !is_dir($store)) ov_fail('Хранилище библиотеки недоступно', 500);

        $fileName = $uid . '_' . bin2hex(random_bytes(16)) . '.gif';
        $dest = $store . '/' . $fileName;
        if (!move_uploaded_file($f['tmp_name'], $dest)) ov_fail('Не удалось сохранить файл', 500);
        @chmod($dest, 0640);
        $sha = hash_file('sha256', $dest);
        try {
            $st = $pdo->prepare("INSERT INTO gif_overlay_presets (user_id, username, name, description, file_name, file_size, sha256, bar_color, border_color, bar_scale, gif_scale, is_public) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 1)");
            $st->execute([$uid, (string)$username, $name, $description, $fileName, $size, $sha, $barColor, $borderColor, $barScale, $gifScale]);
            $id = (int)$pdo->lastInsertId();
        } catch (Throwable $e) {
            @unlink($dest);
            throw $e;
        }
        ov_response(['success' => true, 'id' => $id, 'message' => 'Пресет опубликован и доступен в общей библиотеке']);
    }

    ov_fail('Неизвестное действие', 404);
} catch (Throwable $e) {
    error_log('gif_overlay_presets: ' . $e->getMessage());
    ov_fail('Внутренняя ошибка библиотеки пресетов', 500);
}
?>
