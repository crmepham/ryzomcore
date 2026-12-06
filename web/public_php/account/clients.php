<?php

// Account Management Tool - Clients Page
// Client downloads for signed-in accounts. The file is streamed from here:
// the path comes from the client_windows_file setting only, never from the
// request, and the download area of the web server is not linked.

// run through index.php only: opened directly, a page stops here
if (!defined('NEL_ACCOUNT_TOOL'))
	exit;

$pageTitle = t('page.clients');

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
	$units = array('bytes', 'kb', 'mb', 'gb');
	$i = 0;
	$size = (float)$bytes;
	while ($size >= 1024 && $i < count($units) - 1) {
		$size /= 1024;
		++$i;
	}
	return ($i === 0 ? (string)(int)$size : number_format($size, 1, t('num.decimal'), t('num.thousands'))) . ' ' . t('size.' . $units[$i]);
}

/**
 * The sizes of a full install, from client_sizes.json next to the installer
 * (written by the installer publishing script): 'download' (bytes fetched by
 * a fresh install) and 'install' (disk space taken), each only when known.
 */
function clientsInstallSizes($installerPath)
{
	$sizes = array();
	$file = dirname($installerPath) . '/client_sizes.json';
	if (!is_file($file) || !is_readable($file) || @filesize($file) > 4096) {
		return $sizes;
	}
	$data = json_decode((string)@file_get_contents($file), true);
	if (!is_array($data)) {
		return $sizes;
	}
	if (isset($data['download_bytes']) && is_numeric($data['download_bytes']) && $data['download_bytes'] > 0) {
		$sizes['download'] = (float)$data['download_bytes'];
	}
	if (isset($data['install_bytes']) && is_numeric($data['install_bytes']) && $data['install_bytes'] > 0) {
		$sizes['install'] = (float)$data['install_bytes'];
	}
	return $sizes;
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
		$error = t('clients.unavailable');
	} else {
		$clients['windows'] = array(
			'name' => $windowsLabel,
			'path' => $windowsPath,
			'size' => $size,
			'mtime' => $mtime,
		) + clientsInstallSizes($windowsPath);
	}
}

// Download: only for a signed-in session (index.php sends everyone else to
// the sign-in page before this file runs), only the configured file.
if (isset($_GET['download']) && $_GET['download'] === 'windows' && $_SERVER['REQUEST_METHOD'] === 'GET' && isset($clients['windows'])) {
	$file = $clients['windows']['path'];
	$fh = @fopen($file, 'rb');
	if ($fh === false) {
		error_log('Account tool clients page: cannot open installer file: ' . $file);
		$error = t('clients.unavailable');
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

// Set by the registration of a new account: the steps to start playing, shown once
$welcome = !empty($_SESSION['account_welcome']);
unset($_SESSION['account_welcome']);

ob_start();
?>
<div class="container">
	<?php if ($error): ?>
		<div class="alert alert-error"><?php echo h($error); ?></div>
	<?php endif; ?>

	<?php if ($welcome): ?>
		<div class="card client-welcome">
			<h2><?php echo th('clients.welcome_title', array('site' => accountSiteName())); ?></h2>
			<p><?php echo th('clients.welcome_intro'); ?></p>
			<ol style="margin:0.5rem 0 0 1.25rem; line-height:1.7;">
				<li><?php echo th('clients.welcome_step1'); ?></li>
				<li><?php echo th('clients.welcome_step2'); ?></li>
				<li><?php echo th('clients.welcome_step3'); ?></li>
			</ol>
		</div>
	<?php endif; ?>

	<?php foreach ($clients as $key => $client): ?>
		<div class="card client-card client-<?php echo h($key); ?>">
			<h2><?php echo h($client['name']); ?></h2>
			<p><?php echo th('clients.intro', array('size' => clientsFormatSize($client['size']))); ?></p>
			<?php if (isset($client['install']) && isset($client['download'])): ?>
				<p><?php echo th('clients.sizes', array('download' => clientsFormatSize($client['download']), 'install' => clientsFormatSize($client['install']))); ?></p>
			<?php elseif (isset($client['install'])): ?>
				<p><?php echo th('clients.sizes_install', array('install' => clientsFormatSize($client['install']))); ?></p>
			<?php endif; ?>
			<?php if ($client['mtime']): ?>
				<p style="font-size:0.85rem; color:#8899a6; margin:0.75rem 0 1rem;"><?php echo th('clients.updated', array('date' => accountLangDate($client['mtime']))); ?></p>
			<?php endif; ?>
			<a class="btn btn-primary" style="width:auto;" href="index.php?page=clients&amp;download=<?php echo h($key); ?>"><?php echo th('clients.download'); ?></a>
		</div>
	<?php endforeach; ?>

	<?php if (empty($clients) && !$error): ?>
		<div class="card">
			<p><?php echo th('clients.none'); ?></p>
		</div>
	<?php endif; ?>
</div>
<?php
$content = ob_get_clean();

/* end of file */
