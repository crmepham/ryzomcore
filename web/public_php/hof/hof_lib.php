<?php
// Shared helpers of the Classic+ Episode 2 camp pages (hall of fame and stele).
// Everything coming from the query string is untrusted: it is whitelisted here.

ini_set('display_errors', '0');

$HOF_RACES = array('fyros', 'matis', 'tryker', 'zorai');
$HOF_FACTIONS = array('kami', 'karavan');
$HOF_LANGS = array('en', 'fr', 'de', 'es', 'ru');

require_once dirname(__FILE__).'/hof_texts.php';

// shard configuration ($USERS_DIR), included at top level like the webig pages do
if (!getenv('CLASSICPLUS_CULTS_JSON') && is_file(dirname(dirname(__FILE__)).'/config.php'))
	require_once dirname(dirname(__FILE__)).'/config.php';

function hof_param($name)
{
	return (isset($_GET[$name]) && is_string($_GET[$name])) ? $_GET[$name] : '';
}

function hof_pick($value, $allowed, $default)
{
	$value = strtolower(trim($value));
	return in_array($value, $allowed, true) ? $value : $default;
}

// race, faction, lang, viewer name
function hof_request()
{
	global $HOF_RACES, $HOF_FACTIONS, $HOF_LANGS;
	$login = hof_param('user_login');
	if (function_exists('mb_substr'))
		$login = mb_substr($login, 0, 40, 'UTF-8');
	else
		$login = substr($login, 0, 40);
	return array(
		'race' => hof_pick(hof_param('race'), $HOF_RACES, 'fyros'),
		'faction' => hof_pick(hof_param('faction'), $HOF_FACTIONS, 'kami'),
		'lang' => hof_pick(hof_param('lang'), $HOF_LANGS, 'en'),
		'login' => $login,
	);
}

function h($s)
{
	return htmlspecialchars((string)$s, ENT_QUOTES, 'UTF-8');
}

function hof_lower($s)
{
	return function_exists('mb_strtolower') ? mb_strtolower($s, 'UTF-8') : strtolower($s);
}

// Query string keeping the request parameters (and the viewer name)
function hof_query($req, $extra = array())
{
	$p = array('race' => $req['race'], 'faction' => $req['faction'], 'lang' => $req['lang']);
	if ($req['login'] !== '')
		$p['user_login'] = $req['login'];
	foreach ($extra as $k => $v)
		$p[$k] = $v;
	return h(http_build_query($p));
}

function hof_date($t)
{
	return ($t > 0) ? gmdate('Y-m-d H:i', $t).' UTC' : "\xE2\x80\x94";
}

// Path of the JSON file written by the shard; null if it cannot be located
function hof_json_path()
{
	$env = getenv('CLASSICPLUS_CULTS_JSON'); // testing only
	if (is_string($env) && $env !== '')
		return $env;
	global $USERS_DIR;
	if (!isset($USERS_DIR) || !is_string($USERS_DIR) || $USERS_DIR === '')
		return null;
	return $USERS_DIR.'/hof/cults.json';
}

function hof_num($v)
{
	return (is_int($v) || is_float($v)) ? (int)$v : 0;
}

// Account ids (UId) whose account has any privilege (GM, SG, DEV...): their characters are not listed.
// The shard drops a staff character only when it comes online, so offline staff are filtered here.
// Returns null when the database cannot be read (then nobody is filtered).
function hof_staff_uids()
{
	global $cfg;
	if (!isset($cfg['db']['shard']) || !is_array($cfg['db']['shard']))
		return null;
	$d = $cfg['db']['shard'];
	try
	{
		$port = isset($d['port']) ? $d['port'] : 3306;
		$pdo = new PDO('mysql:host='.$d['host'].';port='.$port.';dbname='.$d['name'].';charset=utf8mb4', $d['user'], $d['pass'],
			array(PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION));
		$out = array();
		foreach ($pdo->query('SELECT UId, Privilege FROM user') as $row)
		{
			if (trim((string)$row['Privilege'], ": \t") !== '')
				$out[(int)$row['UId']] = true;
		}
		return $out;
	}
	catch (Exception $e)
	{
		error_log('hof: cannot read the account privileges: '.$e->getMessage());
		return null;
	}
}

// Account id of a character from its entity id "(0x00000000f0:00:00:90)": the id without its 4 slot bits
function hof_eid_uid($eid)
{
	if (!is_string($eid) || !preg_match('/^\(0x([0-9a-fA-F]+):/', $eid, $m))
		return -1;
	return (int)(hexdec($m[1]) >> 4);
}

// Returns array('updated' => int, 'characters' => list), empty when missing or bad
function hof_load()
{
	$out = array('updated' => 0, 'characters' => array());
	$path = hof_json_path();
	if ($path === null || !is_file($path))
		return $out;
	$raw = @file_get_contents($path);
	if (!is_string($raw) || $raw === '')
		return $out;
	$data = json_decode($raw, true);
	if (!is_array($data) || !isset($data['characters']) || !is_array($data['characters']))
		return $out;
	$out['updated'] = hof_num(isset($data['updated']) ? $data['updated'] : 0);
	$staff = hof_staff_uids();
	foreach ($data['characters'] as $c)
	{
		if (!is_array($c) || !isset($c['name']) || !is_string($c['name']) || $c['name'] === '')
			continue;
		if ($staff !== null && isset($c['eid']) && isset($staff[hof_eid_uid($c['eid'])]))
			continue;
		$row = array(
			'name' => $c['name'],
			'civ' => (isset($c['civ']) && is_string($c['civ'])) ? strtolower($c['civ']) : '',
			'cult' => (isset($c['cult']) && is_string($c['cult'])) ? strtolower($c['cult']) : '',
			'declared_at' => hof_num(isset($c['declared_at']) ? $c['declared_at'] : 0),
			'fame' => array(), 'max' => array(), 'max_at' => array(),
		);
		foreach (array('fame', 'max', 'max_at') as $k)
			foreach (array('kami', 'karavan') as $f)
				$row[$k][$f] = (isset($c[$k]) && is_array($c[$k]) && isset($c[$k][$f])) ? hof_num($c[$k][$f]) : 0;
		$out['characters'][] = $row;
	}
	return $out;
}

function hof_page_start($title)
{
	if (!headers_sent())
		header('Content-Type: text/html; charset=utf-8');
	return "<html><head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\"><title>".h($title)."</title></head>\n<body bgcolor=\"#101A10\" text=\"#FFFFFF\" link=\"#E8C060\">\n";
}

function hof_page_end()
{
	return "</body></html>\n";
}
