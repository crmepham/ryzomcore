<?php

// Account Management Tool - Home / Dashboard Page

// run through index.php only: opened directly, a page stops here
if (!defined('NEL_ACCOUNT_TOOL'))
	exit;

$pageTitle = 'Home';
$uid = $_SESSION['account_uid'];

$domains = array();
$shards = array();
$permissions = array();
$userInfo = null;

try {
	$db = getNelDatabase();

	// Fetch user info
	$stmt = $db->prepare('SELECT UId, Login, Email, Privilege, GroupName, State FROM user WHERE UId = :uid');
	$stmt->execute(array(':uid' => $uid));
	$userInfo = $stmt->fetch();

	// Fetch all domains
	$stmt = $db->query('SELECT domain_id, domain_name, status, ring_db_name, web_host FROM domain ORDER BY domain_name');
	$domains = $stmt->fetchAll();

	// Fetch all shards
	$stmt = $db->query('SELECT ShardId, domain_id, Name, Online, State, NbPlayers, MOTD FROM shard ORDER BY Name');
	$shards = $stmt->fetchAll();

	// shard.Online in the nel database is kept by the old NeL login service only: a Ryzom shard
	// reports itself to its domain's ring database instead (shard.WSOnline, set by the welcome service)
	$ringOnline = array();
	foreach ($domains as $domain) {
		$ringDb = $domain['ring_db_name'];
		if (!preg_match('/^[A-Za-z0-9_]+$/', (string)$ringDb)) continue;
		try {
			foreach ($db->query('SELECT shard_id, WSOnline FROM `' . $ringDb . '`.shard') as $row) {
				$ringOnline[(int)$row['shard_id']] = (int)$row['WSOnline'];
			}
		} catch (PDOException $e) {
			// no ring database for this domain: keep the nel value
		}
	}
	foreach ($shards as &$shard) {
		if (isset($ringOnline[(int)$shard['ShardId']])) {
			$shard['Online'] = $ringOnline[(int)$shard['ShardId']];
		}
	}
	unset($shard);

	// Fetch user permissions
	$permissions = loadAccountPermissions($db, $uid);
} catch (PDOException $e) {
	$error = 'Could not load account information.';
}

// Invite links: create one, withdraw one of your own. POST + token only, and
// not while an admin views the account as its owner.
$invites = array();
$inviteLimit = 0;
$inviteUsed = 0;
$newInviteLink = '';
if (isset($_SESSION['invite_new_link'])) {
	$newInviteLink = (string)$_SESSION['invite_new_link'];
	unset($_SESSION['invite_new_link']);
}
try {
	$db = getNelDatabase();
	if ($_SERVER['REQUEST_METHOD'] === 'POST' && (isset($_POST['create_invite']) || isset($_POST['withdraw_invite']))) {
		if (isImpersonating()) {
			$error = 'Invites cannot be changed while viewing as another user.';
		} elseif (!csrfValidate()) {
			$error = 'Invalid form submission. Please try again.';
		} elseif (isset($_POST['create_invite'])) {
			list($token, $inviteError) = inviteCreate($db, $uid);
			if ($inviteError !== '') {
				$error = $inviteError;
			} else {
				// shown once: only the hash is stored
				$_SESSION['invite_new_link'] = inviteLink($token);
				redirect('home');
			}
		} else {
			$success = inviteWithdraw($db, isset($_POST['invite_id']) ? (int)$_POST['invite_id'] : 0, $uid)
				? 'Invite withdrawn.' : '';
			if ($success === '') {
				$error = 'That invite cannot be withdrawn.';
			}
		}
	}
	$inviteLimit = inviteLimitFor($db, $uid);
	$inviteUsed = inviteSlotsUsed($db, $uid);
	$stmt = $db->prepare('SELECT i.id, i.created_at, i.expires_at, i.used_by_uid, i.used_at, i.withdrawn_at, u.Login AS used_login
		FROM invite i LEFT JOIN user u ON u.UId = i.used_by_uid WHERE i.inviter_uid = :uid ORDER BY i.id DESC LIMIT 50');
	$stmt->execute(array(':uid' => (int)$uid));
	$invites = $stmt->fetchAll();
} catch (PDOException $e) {
	$error = 'Could not load invites.';
}

// Index shards by domain
$shardsByDomain = array();
foreach ($shards as $shard) {
	$did = $shard['domain_id'];
	if (!isset($shardsByDomain[$did])) {
		$shardsByDomain[$did] = array();
	}
	$shardsByDomain[$did][] = $shard;
}

// Index permissions by domain. On a shard, the account has what its row for
// all shards holds together with what its row for that shard holds
// (tools/shard_access.php): the access shown for the domain is that of the row
// for all shards, the access shown for a shard is the two together.
$permsByDomain = array();
foreach ($permissions as $perm) {
	$permsByDomain[$perm['DomainId']][] = $perm;
}

ob_start();
?>
<div class="container">
	<?php if ($error): ?>
		<div class="alert alert-error"><?php echo h($error); ?></div>
	<?php endif; ?>
	<?php if ($success): ?>
		<div class="alert alert-success"><?php echo h($success); ?></div>
	<?php endif; ?>

	<?php if ($userInfo): ?>
	<div class="card">
		<h2>Account Overview</h2>
		<div class="grid grid-3">
			<div>
				<div class="stat-label">Username</div>
				<div class="stat-value" style="font-size:1.1rem;"><?php echo h($userInfo['Login']); ?></div>
			</div>
			<div>
				<div class="stat-label">Email</div>
				<div style="color:#ecf0f1;"><?php echo h($userInfo['Email']); ?></div>
			</div>
			<div>
				<div class="stat-label">Status</div>
				<div>
					<?php if ($userInfo['State'] === 'Online'): ?>
						<span class="badge badge-green">Online</span>
					<?php else: ?>
						<span class="badge badge-gray">Offline</span>
					<?php endif; ?>
					<?php if ($userInfo['Privilege']):
						$privCodes = parsePrivileges($userInfo['Privilege']);
						foreach ($privCodes as $pc): ?>
							<span class="badge badge-blue" title="<?php echo h(privilegeLabel($pc)); ?>"><?php echo h($pc); ?></span>
						<?php endforeach;
					endif; ?>
				</div>
			</div>
		</div>
	</div>
	<?php endif; ?>

	<?php if ($userInfo): ?>
	<div class="card">
		<h2>Invite a Friend</h2>
		<p style="margin-bottom:0.75rem;">Invites left: <strong style="color:#ecf0f1;"><?php echo max(0, $inviteLimit - $inviteUsed); ?></strong> of <?php echo (int)$inviteLimit; ?></p>
		<p style="color:#8899a6; font-size:0.85rem; margin-bottom:0.75rem;">
			Send the link to a friend and they can create their own account. A link works once and stays valid for <?php echo (int)inviteDaysSetting(); ?> days;
			a link that is used or still open takes one of your invites, one that expires or that you withdraw gives it back.
		</p>
		<?php if ($newInviteLink !== ''): ?>
			<div class="form-group">
				<label for="invite_link">Your new invite link (shown only now, copy it)</label>
				<input type="text" id="invite_link" readonly value="<?php echo h($newInviteLink); ?>" onclick="this.select();" style="user-select:all;">
			</div>
		<?php endif; ?>
		<?php if ($inviteLimit - $inviteUsed > 0): ?>
		<form method="post" action="index.php?page=home" style="margin-bottom:1rem;">
			<?php echo csrfField(); ?>
			<button type="submit" name="create_invite" value="1" class="btn btn-secondary">Create invite link</button>
		</form>
		<?php endif; ?>
		<?php if (!empty($invites)): ?>
		<table>
			<thead><tr><th>Created</th><th>Expires</th><th>Status</th><th></th></tr></thead>
			<tbody>
			<?php foreach ($invites as $inv):
				$st = inviteStatus($inv); ?>
				<tr>
					<td><?php echo h(gmdate('Y-m-d H:i', (int)$inv['created_at'])); ?> UTC</td>
					<td><?php echo h(gmdate('Y-m-d H:i', (int)$inv['expires_at'])); ?> UTC</td>
					<td><?php
						if ($st === 'used') {
							echo 'used by ' . h($inv['used_login'] !== null ? $inv['used_login'] : '(signing up)');
						} else {
							echo h($st);
						}
					?></td>
					<td>
						<?php if ($st === 'pending'): ?>
						<form method="post" action="index.php?page=home" style="display:inline;">
							<?php echo csrfField(); ?>
							<input type="hidden" name="invite_id" value="<?php echo (int)$inv['id']; ?>">
							<button type="submit" name="withdraw_invite" value="1" class="btn btn-danger btn-sm">Withdraw</button>
						</form>
						<?php endif; ?>
					</td>
				</tr>
			<?php endforeach; ?>
			</tbody>
		</table>
		<?php endif; ?>
	</div>
	<?php endif; ?>

	<div class="card">
		<h2>Your Permissions</h2>
		<?php if (empty($permissions)): ?>
			<div class="empty-state"><p>You have no domain or shard permissions.</p></div>
		<?php else: ?>
			<table>
				<thead>
					<tr>
						<th>Domain</th>
						<th>Shard</th>
						<th>Access Privilege</th>
					</tr>
				</thead>
				<tbody>
					<?php foreach ($permissions as $perm): ?>
					<tr>
						<td style="color:#ecf0f1;"><?php echo h($perm['domain_name'] ?: '#' . $perm['DomainId']); ?></td>
						<td>
							<?php if ($perm['ShardId'] > 0): ?>
								<?php
								$shardName = null;
								foreach ($shards as $s) {
									if ((int)$s['ShardId'] === (int)$perm['ShardId']) { $shardName = $s['Name']; break; }
								}
								?>
								<span style="color:#ecf0f1;"><?php echo h($shardName ?: '#' . $perm['ShardId']); ?></span>
							<?php elseif (nel_permission_is_all_shards($perm['ShardId'])): ?>
								<span class="badge badge-gray">All Shards</span>
							<?php else: ?>
								<span class="badge badge-red">unknown shard id <?php echo (int)$perm['ShardId']; ?></span>
							<?php endif; ?>
						</td>
						<?php if ($perm['ShardId'] > 0 || nel_permission_is_all_shards($perm['ShardId'])): ?>
						<td><span class="badge badge-green"><?php echo h($perm['AccessPrivilege']); ?></span></td>
						<?php else: ?>
						<td><span class="badge badge-gray"><?php echo h($perm['AccessPrivilege']); ?></span> <span style="color:#8899a6; font-size:0.85rem;">(gives no access)</span></td>
						<?php endif; ?>
					</tr>
					<?php endforeach; ?>
				</tbody>
			</table>
		<?php endif; ?>
	</div>

	<div class="card">
		<h2>Domains &amp; Shards</h2>
		<?php if (empty($domains)): ?>
			<div class="empty-state"><p>No domains configured.</p></div>
		<?php else: ?>
			<?php foreach ($domains as $domain): ?>
				<?php
				$did = $domain['domain_id'];
				$domainPerms = isset($permsByDomain[$did]) ? $permsByDomain[$did] : array();
				$allShardsAccess = implode(',', nel_account_all_shards_access($domainPerms));
				$hasShardRows = false;
				foreach ($domainPerms as $perm) {
					if ($perm['ShardId'] > 0) { $hasShardRows = true; break; }
				}
				$domainShards = isset($shardsByDomain[$did]) ? $shardsByDomain[$did] : array();
				$statusBadge = 'badge-gray';
				$statusLabel = h($domain['status']);
				if ($domain['status'] === 'ds_open') { $statusBadge = 'badge-green'; $statusLabel = 'Open'; }
				elseif ($domain['status'] === 'ds_dev') { $statusBadge = 'badge-yellow'; $statusLabel = 'Development'; }
				elseif ($domain['status'] === 'ds_restricted') { $statusBadge = 'badge-blue'; $statusLabel = 'Restricted'; }
				elseif ($domain['status'] === 'ds_close') { $statusBadge = 'badge-red'; $statusLabel = 'Closed'; }
				?>
				<div style="margin-bottom: 1rem;">
					<div style="display:flex; align-items:center; gap:0.5rem; margin-bottom:0.5rem;">
						<strong style="color:#ecf0f1;"><?php echo h($domain['domain_name']); ?></strong>
						<span class="badge <?php echo $statusBadge; ?>"><?php echo $statusLabel; ?></span>
						<?php if ($allShardsAccess !== ''): ?>
							<span class="badge badge-green">Access: <?php echo h($allShardsAccess); ?></span>
						<?php elseif ($hasShardRows): ?>
							<span class="badge badge-gray">Access: by shard</span>
						<?php else: ?>
							<span class="badge badge-red">No Access</span>
						<?php endif; ?>
					</div>
					<?php if (!empty($domainShards)): ?>
					<table>
						<thead>
							<tr>
								<th>Shard</th>
								<th>Status</th>
								<th>Players</th>
								<th>Your Access</th>
								<th>Message</th>
							</tr>
						</thead>
						<tbody>
							<?php foreach ($domainShards as $shard): ?>
							<tr>
								<td><?php echo h($shard['Name']); ?></td>
								<td>
									<?php if ($shard['Online']): ?>
										<span class="badge badge-green">Online</span>
									<?php else: ?>
										<span class="badge badge-red">Offline</span>
									<?php endif; ?>
								</td>
								<td><?php echo (int)$shard['NbPlayers']; ?></td>
								<td><?php
									$shardAccess = implode(',', nel_account_shard_access($domainPerms, $shard['ShardId']));
									echo $shardAccess !== '' ? h($shardAccess) : '&mdash;';
								?></td>
								<td style="color:#8899a6; font-size:0.85rem;"><?php echo $shard['MOTD'] ? h($shard['MOTD']) : '&mdash;'; ?></td>
							</tr>
							<?php endforeach; ?>
						</tbody>
					</table>
					<?php else: ?>
						<p style="color:#8899a6; font-size:0.85rem;">No shards in this domain.</p>
					<?php endif; ?>
				</div>
			<?php endforeach; ?>
		<?php endif; ?>
	</div>
</div>
<?php
$content = ob_get_clean();

/* end of file */
