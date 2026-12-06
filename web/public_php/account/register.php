<?php

// Account Management Tool - Registration Page

// run through index.php only: opened directly, a page stops here
if (!defined('NEL_ACCOUNT_TOOL'))
	exit;

$pageTitle = t('page.register');

// Sites that hand out accounts by other means can close this page from the
// dev settings; the login service has the same idea in $ALLOW_UNKNOWN.
// Default closed: an open public registration form on a freshly installed
// shard is rarely what operators want.
$registrationOpen = getSetting('registration_open', '0') !== '0';

// A valid invite link (page=register&invite=TOKEN, carried through the form)
// opens the form even when registration is closed. The account it makes is the
// same as any other registration: nothing is taken from the inviter.
$inviteToken = '';
$invite = null;
$requestedInvite = isset($_POST['invite']) ? $_POST['invite'] : (isset($_GET['invite']) ? $_GET['invite'] : '');
if ($requestedInvite !== '') {
	try {
		$invite = inviteFind(getNelDatabase(), $requestedInvite);
	} catch (PDOException $e) {
		$invite = null;
	}
	if ($invite) {
		$inviteToken = $requestedInvite;
	} else {
		$error = t('register.invite_invalid');
	}
}
$formOpen = $registrationOpen || $invite;

if (!$formOpen) {
	if ($error === '') {
		$error = t('register.closed');
	}
} elseif ($_SERVER['REQUEST_METHOD'] === 'POST' && isset($_POST['register_submit'])) {
	if (!csrfValidate()) {
		$error = t('common.csrf');
	} elseif (accountActionThrottled('register')) {
		$error = t('register.throttled');
	} else {
		$login = isset($_POST['login']) ? trim($_POST['login']) : '';
		$email = isset($_POST['email']) ? trim($_POST['email']) : '';
		$password = isset($_POST['password']) ? $_POST['password'] : '';
		$confirm = isset($_POST['confirm']) ? $_POST['confirm'] : '';

	// Validate inputs
	$error = accountMessage(accountNewFieldsError($login, $email, $password, $confirm));
	if ($error === '') {
		// Count this attempt before the uniqueness probes so enumeration
		// still burns the rate limit.
		accountActionRecordFailure('register');
		try {
			$db = getNelDatabase();

			// Default privileges for self-registration: known codes
			// only, and never staff ranks (those come from admin).
			$lowRisk = array_values(array_diff(knownPrivilegeCodes(), highRiskPrivilegeCodes()));
			$defaultPriv = sanitizePrivilegeString(
				getSetting('default_privileges', ''),
				$lowRisk
			);

			// Default permissions based on domain access setting
			$accessSetting = getSetting('default_access_domains', 'ds_open');

			// Registrations from one address are also limited in the
			// database, which a new session does not reset
			// (tools/login_throttle.php); every attempt counts.
			list($throttleId, $throttled) = registerThrottleBegin($db);
			if ($throttled) {
				loginThrottleForget($db, $throttleId);
				$created = array('error' => t('register.throttled'), 'uid' => 0);
			} else {
				// Refuses a taken username or email, else creates the user in
				// the nel user table with its permissions
				// An invite is taken first, by one conditional update, so one
				// link can never make two accounts; it is given back when the
				// account is refused.
				if ($invite && !inviteClaim($db, $invite['id'])) {
					$created = array('error' => t('register.invite_invalid'), 'uid' => 0);
					$invite = null;
					$inviteToken = '';
					$formOpen = $registrationOpen;
				} else {
					$created = accountCreate($db, $login, $email, $password, $confirm,
						$defaultPriv, explode(',', $accessSetting));
					if ($invite) {
						if ($created['error'] !== '') {
							inviteRelease($db, $invite['id']);
						} else {
							inviteFinish($db, $invite['id'], $created['uid']);
						}
					}
				}
			}
			if ($created['error'] !== '') {
				$error = accountMessage($created['error']);
			} else {
				$uid = $created['uid'];

				// Log the user in immediately, from the row as it was stored,
				// like any other sign in
				accountActionClearFailures('register');
				$stmt = $db->prepare('SELECT UId, Login, Email, Privilege, Password FROM user WHERE UId = :uid');
				$stmt->execute(array(':uid' => (int)$uid));
				$user = $stmt->fetch();
				if (!$user) {
					redirect('login');
				}
				accountSignIn($user);
				// a new player goes straight to the game download, with the steps
				// to start playing (shown once, by the Clients page)
				$_SESSION['account_welcome'] = 1;
				redirect('clients');
			}
		} catch (PDOException $e) {
			if ($invite) {
				try { inviteRelease(getNelDatabase(), $invite['id']); } catch (PDOException $e2) { }
			}
			$error = t('register.failed');
		}
	}
	}
}

ob_start();
?>
<div class="auth-container">
	<div class="auth-card">
		<h1><?php echo th('page.register'); ?></h1>
		<p class="subtitle"><?php echo th('login.subtitle', array('site' => accountSiteName())); ?></p>
		<?php if ($error): ?>
			<div class="alert alert-error"><?php echo h($error); ?></div>
		<?php endif; ?>
		<?php if ($formOpen): ?>
		<?php if ($invite): ?>
			<p class="subtitle"><?php echo thh('register.invited_by', array('user' => '<strong>' . h($invite['inviter_login']) . '</strong>')); ?></p>
		<?php endif; ?>
		<form method="post" action="index.php?page=register">
			<?php echo csrfField(); ?>
			<?php if ($inviteToken !== ''): ?><input type="hidden" name="invite" value="<?php echo h($inviteToken); ?>"><?php endif; ?>
			<div class="form-group">
				<label for="login"><?php echo th('common.username'); ?></label>
				<input type="text" id="login" name="login" required autofocus
					value="<?php echo isset($_POST['login']) ? h($_POST['login']) : ''; ?>">
			</div>
			<div class="form-group">
				<label for="email"><?php echo th('common.email'); ?></label>
				<input type="email" id="email" name="email" required
					value="<?php echo isset($_POST['email']) ? h($_POST['email']) : ''; ?>">
			</div>
			<div class="form-group">
				<label for="password"><?php echo th('common.password'); ?></label>
				<input type="password" id="password" name="password" required>
			</div>
			<div class="form-group">
				<label for="confirm"><?php echo th('register.confirm'); ?></label>
				<input type="password" id="confirm" name="confirm" required>
			</div>
			<div class="form-group">
				<button type="submit" name="register_submit" class="btn btn-primary"><?php echo th('register.submit'); ?></button>
			</div>
		</form>
		<?php endif; ?>
		<div class="auth-links">
			<?php echo th('register.have_account'); ?> <a href="index.php?page=login"><?php echo th('register.sign_in'); ?></a>
		</div>
	</div>
</div>
<?php
$content = ob_get_clean();

/* end of file */
