<?php

// Account Management Tool - Support Tickets Page
// The tickets of the in-game Customer Support window (ticket_system/index.php
// writes them, one JSON line each, to <web root>/tickets/tickets.jsonl), newest
// first, for every signed-in account. Staff (isAdmin) also see the IP address,
// the client information and the categories that name or accuse other players.

// run through index.php only: opened directly, a page stops here
if (!defined('NEL_ACCOUNT_TOOL'))
	exit;

$pageTitle = t('page.tickets');

// the categories of the support window, in its order
$ticketCategories = array('suggestion', 'question', 'name', 'technical', 'world', 'quest', 'bug', 'exploit', 'harassment');
// reports about other players, or how to exploit the game: staff only
$ticketStaffCategories = array('name', 'exploit', 'harassment');
$ticketStaff = isAdmin() && !isImpersonating();

/**
 * The newest tickets of the file, newest first (at most $max), or false when
 * the file cannot be read. A missing file is no tickets.
 */
function ticketsRead($max)
{
	$dir = getenv('CLASSICPLUS_TICKETS_DIR');
	if (!$dir)
		$dir = dirname(dirname(__DIR__)) . '/tickets';
	$file = $dir . '/tickets.jsonl';
	if (!@is_file($file))
		return array();
	$size = @filesize($file);
	$fh = @fopen($file, 'rb');
	if ($fh === false || $size === false)
		return false;
	// the end of the file is enough: tickets are appended
	$chunk = 4 * 1024 * 1024;
	if ($size > $chunk)
		fseek($fh, $size - $chunk);
	$data = stream_get_contents($fh);
	fclose($fh);
	if ($data === false)
		return false;
	$lines = explode("\n", $data);
	if ($size > $chunk)
		array_shift($lines); // a cut line
	$tickets = array();
	for ($i = count($lines) - 1; $i >= 0 && count($tickets) < $max; --$i) {
		$line = trim($lines[$i]);
		if ($line === '')
			continue;
		$ticket = json_decode($line, true);
		if (is_array($ticket))
			$tickets[] = $ticket;
	}
	return $tickets;
}

/** A value the client sent with the ticket ('' when missing), quotes trimmed. */
function ticketInfo($ticket, $key)
{
	if (!isset($ticket['info']) || !is_array($ticket['info']) || !isset($ticket['info'][$key]) || !is_string($ticket['info'][$key]))
		return '';
	return trim($ticket['info'][$key], " '");
}

$filter = isset($_GET['cat']) && is_string($_GET['cat']) && in_array($_GET['cat'], $ticketCategories, true) ? $_GET['cat'] : '';
if ($filter !== '' && !$ticketStaff && in_array($filter, $ticketStaffCategories, true))
	$filter = '';

$tickets = ticketsRead(1000);
if ($tickets === false) {
	error_log('Account tool tickets page: cannot read the tickets file');
	$error = t('tickets.unavailable');
	$tickets = array();
}
$shown = array();
foreach ($tickets as $ticket) {
	$cat = isset($ticket['category']) && is_string($ticket['category']) ? $ticket['category'] : '';
	if (!$ticketStaff && (in_array($cat, $ticketStaffCategories, true) || !in_array($cat, $ticketCategories, true)))
		continue;
	if ($filter !== '' && $cat !== $filter)
		continue;
	$shown[] = $ticket;
	if (count($shown) >= 200)
		break;
}

ob_start();
?>
<div class="container">
	<?php if ($error): ?>
		<div class="alert alert-error"><?php echo h($error); ?></div>
	<?php endif; ?>

	<div class="card">
		<h2><?php echo th('page.tickets'); ?></h2>
		<p style="margin-bottom:0.75rem;"><?php echo th('tickets.intro'); ?></p>
		<p class="ticket-filter" style="display:flex; flex-wrap:wrap; gap:0.4rem 1rem;">
			<a href="index.php?page=tickets"<?php echo $filter === '' ? ' style="font-weight:bold; color:#ecf0f1;"' : ''; ?>><?php echo th('tickets.all'); ?></a>
			<?php foreach ($ticketCategories as $cat):
				if (!$ticketStaff && in_array($cat, $ticketStaffCategories, true)) continue; ?>
				<a href="index.php?page=tickets&amp;cat=<?php echo h($cat); ?>"<?php echo $filter === $cat ? ' style="font-weight:bold; color:#ecf0f1;"' : ''; ?>><?php echo th('tickets.cat.' . $cat); ?></a>
			<?php endforeach; ?>
		</p>
		<?php if ($ticketStaff): ?>
			<p style="color:#8899a6; font-size:0.85rem; margin-top:0.5rem;"><?php echo th('tickets.staff_note'); ?></p>
		<?php endif; ?>
	</div>

	<?php if (empty($shown) && !$error): ?>
		<div class="card"><p><?php echo th('tickets.none'); ?></p></div>
	<?php endif; ?>

	<?php foreach ($shown as $ticket):
		$cat = isset($ticket['category']) && is_string($ticket['category']) ? $ticket['category'] : '';
		$name = ticketInfo($ticket, 'Player_Name');
		$pos = preg_split('/\s+/', ticketInfo($ticket, 'UserPosition'));
		$problem = isset($ticket['problem']) && is_string($ticket['problem']) ? $ticket['problem'] : '';
		$time = isset($ticket['time']) && is_string($ticket['time']) ? $ticket['time'] : ''; ?>
		<div class="card ticket">
			<p style="font-size:0.85rem; color:#8899a6; margin-bottom:0.5rem;">
				<strong style="color:#ecf0f1;"><?php echo in_array($cat, $ticketCategories, true) ? th('tickets.cat.' . $cat) : h($cat); ?></strong>
				&middot; <?php echo h($time); ?>
				<?php if ($name !== ''): ?>&middot; <?php echo th('tickets.from', array('name' => $name)); ?><?php endif; ?>
				<?php if (count($pos) >= 2 && is_numeric($pos[0]) && is_numeric($pos[1])): ?>&middot; <?php echo h(round((float)$pos[0]) . ', ' . round((float)$pos[1])); ?><?php endif; ?>
				<?php if ($ticketStaff && in_array($cat, $ticketStaffCategories, true)): ?>&middot; <em><?php echo th('tickets.staff_only'); ?></em><?php endif; ?>
			</p>
			<p style="white-space:pre-wrap; overflow-wrap:anywhere;"><?php echo h($problem); ?></p>
			<?php if ($ticketStaff): ?>
				<details style="margin-top:0.5rem; font-size:0.85rem; color:#8899a6;">
					<summary style="cursor:pointer;"><?php echo th('tickets.details'); ?></summary>
					<p>IP: <?php echo h(isset($ticket['ip']) && is_string($ticket['ip']) ? $ticket['ip'] : ''); ?></p>
					<?php if (isset($ticket['info']) && is_array($ticket['info'])):
						foreach ($ticket['info'] as $k => $v): if (!is_string($v)) continue; ?>
						<div><?php echo h(str_replace('_', ' ', (string)$k)); ?>: <?php echo h(trim($v)); ?></div>
					<?php endforeach; endif; ?>
				</details>
			<?php endif; ?>
		</div>
	<?php endforeach; ?>
</div>
<?php
$content = ob_get_clean();

/* end of file */
