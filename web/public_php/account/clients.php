<?php

// Account Management Tool - Clients Page
// Client downloads for signed-in accounts. Each file is streamed from here:
// its path comes from a client_*_file setting only, never from the request,
// and the download area of the web server is not linked.

// run through index.php only: opened directly, a page stops here
if (!defined('NEL_ACCOUNT_TOOL'))
	exit;

$pageTitle = t('page.clients');

/**
 * The file path of the setting when it is usable as one (absolute, no way up
 * the tree, an extension matching $extPattern), else ''.
 */
function clientsInstallerPath($value, $extPattern)
{
	$value = trim((string)$value);
	if ($value === '' || strlen($value) > 255 || strpos($value, '..') !== false || strpos($value, "\0") !== false) {
		return '';
	}
	if (!preg_match('~^(/|[A-Za-z]:[\\/])~', $value)) {
		return '';
	}
	if (!preg_match($extPattern, $value)) {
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

// The downloads the page can offer, in display order. 'sizes': client_sizes.json
// next to the file describes this download (the Windows installer's full install).
$clientKinds = array(
	'windows' => array(
		'file' => 'client_windows_file', 'label' => 'client_windows_label', 'default' => 'Windows',
		'ext' => '/\.(zip|exe)$/i', 'intro' => 'clients.intro', 'updated' => 'clients.updated', 'note' => '', 'sizes' => true,
	),
	'linux' => array(
		'file' => 'client_linux_file', 'label' => 'client_linux_label', 'default' => 'Linux',
		'ext' => '/\.AppImage$/i', 'intro' => 'clients.intro_linux', 'updated' => 'clients.updated_app', 'note' => 'clients.linux_requirements', 'sizes' => false,
	),
	'macos' => array(
		'file' => 'client_macos_file', 'label' => 'client_macos_label', 'default' => 'macOS',
		'ext' => '/\.zip$/i', 'intro' => 'clients.intro_macos', 'updated' => 'clients.updated_app', 'note' => 'clients.macos_requirements', 'sizes' => false,
		'approval' => 'clients.macos_approval', 'approval_img' => 'img/macos_open_anyway.png', 'approval_alt' => 'clients.macos_approval_alt',
	),
);

$clients = array();
foreach ($clientKinds as $kind => $def) {
	$path = clientsInstallerPath(getSetting($def['file'], ''), $def['ext']);
	if ($path === '') {
		continue;
	}
	$label = trim((string)getSetting($def['label'], ''));
	if ($label === '' || strlen($label) > 255) {
		$label = $def['default'];
	}
	$readable = is_file($path) && is_readable($path);
	$size = $readable ? @filesize($path) : false;
	$mtime = $readable ? @filemtime($path) : false;
	if (!$readable || $size === false) {
		// the detail (with the path) is for the log, not the visitor
		error_log('Account tool clients page: client file is missing or unreadable: ' . $path);
		$error = t('clients.unavailable', array('name' => $label));
		continue;
	}
	$clients[$kind] = array(
		'name' => $label,
		'path' => $path,
		'size' => $size,
		'mtime' => $mtime,
		'intro' => $def['intro'],
		'updated' => $def['updated'],
		'note' => $def['note'],
		'approval' => isset($def['approval']) ? $def['approval'] : '',
		'approval_img' => isset($def['approval_img']) ? $def['approval_img'] : '',
		'approval_alt' => isset($def['approval_alt']) ? $def['approval_alt'] : '',
	) + ($def['sizes'] ? clientsInstallSizes($path) : array());
}

// Download: only for a signed-in session (index.php sends everyone else to
// the sign-in page before this file runs), only a configured file.
$downloadKind = isset($_GET['download']) ? (string)$_GET['download'] : '';
if ($downloadKind !== '' && $_SERVER['REQUEST_METHOD'] === 'GET' && isset($clients[$downloadKind])) {
	$file = $clients[$downloadKind]['path'];
	$fh = @fopen($file, 'rb');
	if ($fh === false) {
		error_log('Account tool clients page: cannot open client file: ' . $file);
		$error = t('clients.unavailable', array('name' => $clients[$downloadKind]['name']));
	} else {
		// let the session go: a long download must not block other requests
		session_write_close();
		@set_time_limit(0);
		while (ob_get_level()) {
			ob_end_clean();
		}
		$length = $clients[$downloadKind]['size'];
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
			<p><?php echo th($client['intro'], array('size' => clientsFormatSize($client['size']))); ?></p>
			<?php if ($client['approval'] !== ''): ?>
				<p><?php echo th($client['approval']); ?></p>
				<?php if ($client['approval_img'] !== ''): ?>
					<p><img src="<?php echo h($client['approval_img']); ?>" alt="<?php echo th($client['approval_alt']); ?>" style="width:484px; max-width:100%; height:auto; border-radius:8px;"></p>
				<?php endif; ?>
			<?php endif; ?>
			<?php if ($client['note'] !== ''): ?>
				<p><?php echo th($client['note']); ?></p>
			<?php endif; ?>
			<?php if (isset($client['install']) && isset($client['download'])): ?>
				<p><?php echo th('clients.sizes', array('download' => clientsFormatSize($client['download']), 'install' => clientsFormatSize($client['install']))); ?></p>
			<?php elseif (isset($client['install'])): ?>
				<p><?php echo th('clients.sizes_install', array('install' => clientsFormatSize($client['install']))); ?></p>
			<?php endif; ?>
			<?php if ($client['mtime']): ?>
				<p style="font-size:0.85rem; color:#8899a6; margin:0.75rem 0 1rem;"><?php echo th($client['updated'], array('date' => accountLangDate($client['mtime']))); ?></p>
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
