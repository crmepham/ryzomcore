-- Player invite links (account tool: home.php, register.php, admin.php).
-- Only the sha256 of the token is stored: the link can be shown once, at
-- creation. A slot of the inviter is taken by an invite that is used or still
-- pending (unexpired and not withdrawn). used_by_uid is 0 while a registration
-- through the link is being completed, then the new account.
CREATE TABLE IF NOT EXISTS `invite` (
  `id` INT UNSIGNED NOT NULL AUTO_INCREMENT,
  `token_hash` CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `inviter_uid` INT NOT NULL,
  `created_at` INT UNSIGNED NOT NULL,
  `expires_at` INT UNSIGNED NOT NULL,
  `used_by_uid` INT NULL DEFAULT NULL,
  `used_at` INT UNSIGNED NULL DEFAULT NULL,
  `withdrawn_at` INT UNSIGNED NULL DEFAULT NULL,
  PRIMARY KEY (`id`),
  UNIQUE KEY `token_hash` (`token_hash`),
  KEY `inviter_uid` (`inviter_uid`)
) ENGINE=InnoDB DEFAULT CHARSET=ascii;

-- Invites that staff granted an account on top of the global limit
CREATE TABLE IF NOT EXISTS `invite_extra` (
  `uid` INT NOT NULL,
  `extra` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`uid`)
) ENGINE=InnoDB DEFAULT CHARSET=ascii;
