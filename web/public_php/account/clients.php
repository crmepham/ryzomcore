<?php

// Account Management Tool - Clients Page
// Client downloads for signed-in accounts. The file is streamed from here:
// the path comes from the client_windows_file setting only, never from the
// request, and the download area of the web server is not linked.

// run through index.php only: opened directly, a page stops here
if (!defined('NEL_ACCOUNT_TOOL'))
	exit;

$pageTitle = 'Clients';

/**
 * The installer path of the setting when it is usable as one, else ''.
 */
function clientsInstallerPath($value)
{
	$value = trim((string)$value);
	if ($value === '' || strlen($value) > 255 || strpos($value, '..') !== false || strpos($value, "\0") !== false) {
		return '';
	}
	if (!preg_match('~^(/|[A-Za-z]:[\\/])~', $value)) {
		return '';
	}
	if (!preg_match('/\.(zip|exe)$/i', $value)) {
		return '';
	}
	return $value;
}

/**
 * Human readable file size.
 */
function clientsFormatSize($bytes)
{
	$units = array('bytes', 'KB', 'MB', 'GB');
	$i = 0;
	$size = (float)$bytes;
	while ($size >= 1024 && $i < count($units) - 1) {
		$size /= 1024;
		++$i;
	}
	return ($i === 0 ? (string)(int)$size : number_format($size, 1)) . ' ' . $units[$i];
}

$clients = array();
$windowsPath = clientsInstallerPath(getSetting('client_windows_file', ''));
$windowsLabel = trim((string)getSetting('client_windows_label', ''));
if ($windowsLabel === '' || strlen($windowsLabel) > 255) {
	$windowsLabel = 'Windows';
}

if ($windowsPath !== '') {
	$readable = is_file($windowsPath) && is_readable($windowsPath);
	$size = $readable ? @filesize($windowsPath) : false;
	$mtime = $readable ? @filemtime($windowsPath) : false;
	if (!$readable || $size === false) {
		// the detail (with the path) is for the log, not the visitor
		error_log('Account tool clients page: installer file is missing or unreadable: ' . $windowsPath);
		$error = 'The Windows client is not available right now. Please try again later.';
	} else {
		$clients['windows'] = array(
			'name' => $windowsLabel,
			'path' => $windowsPath,
			'size' => $size,
			'mtime' => $mtime,
		);
	}
}

// Download: only for a signed-in session (index.php sends everyone else to
// the sign-in page before this file runs), only the configured file.
if (isset($_GET['download']) && $_GET['download'] === 'windows' && $_SERVER['REQUEST_METHOD'] === 'GET' && isset($clients['windows'])) {
	$file = $clients['windows']['path'];
	$fh = @fopen($file, 'rb');
	if ($fh === false) {
		error_log('Account tool clients page: cannot open installer file: ' . $file);
		$error = 'The Windows client is not available right now. Please try again later.';
	} else {
		// let the session go: a long download must not block other requests
		session_write_close();
		@set_time_limit(0);
		while (ob_get_level()) {
			ob_end_clean();
		}
		$length = $clients['windows']['size'];
		$ext = strtolower(pathinfo($file, PATHINFO_EXTENSION));
		$name = str_replace(array('"', "\r", "\n", chr(92)), '', basename($file));
		header('Content-Type: ' . ($ext === 'zip' ? 'application/zip' : 'application/octet-stream'));
		header('Content-Disposition: attachment; filename="' . $name . '"');
		header('Content-Length: ' . $length);
		header('X-Content-Type-Options: nosniff');
		header('Cache-Control: private, no-cache');
		while (!feof($fh) && !connection_aborted()) {
			$chunk = fread($fh, 262144);
			if ($chunk === false || $chunk === '') {
				break;
			}
			echo $chunk;
			flush();
		}
		fclose($fh);
		exit;
	}
}

ob_start();
?>
<div class="container">
	<?php if ($error): ?>
		<div class="alert alert-error"><?php echo h($error); ?></div>
	<?php endif; ?>

	<?php foreach ($clients as $key => $client): ?>
		<div class="card client-card client-<?php echo h($key); ?>">
			<h2><?php echo h($client['name']); ?></h2>
			<p>
				Size: <?php echo h(clientsFormatSize($client['size'])); ?>
				<?php if ($client['mtime']): ?>
					&middot; Updated: <?php echo h(date('j F Y', $client['mtime'])); ?>
				<?php endif; ?>
			</p>
			<p style="font-size:0.85rem; color:#8899a6; margin:0.75rem 0 1rem;">
				Run the installer after downloading it. It downloads the game data for you.
			</p>
			<a class="btn btn-primary" style="width:auto;" href="index.php?page=clients&amp;download=<?php echo h($key); ?>">Download</a>
		</div>
	<?php endforeach; ?>

	<?php if (empty($clients) && !$error): ?>
		<div class="card">
			<p>No client downloads are available yet.</p>
		</div>
	<?php endif; ?>
</div>
<?php
$content = ob_get_clean();

/* end of file */
