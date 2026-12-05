<?php
// Classic+ Episode 2 camps: "Hall of Fame" board (roll of honour and fame ranking)
require_once dirname(__FILE__).'/hof_lib.php';

$req = hof_request();
$T = $HOF_TEXT[$req['lang']];
$race = $req['race'];
$faction = $req['faction'];
$allNations = (hof_param('all') !== '0');
$me = hof_lower($req['login']);

$db = hof_load();
$chars = $db['characters'];
$FL = $T['faction'][$faction];

function civ_label($T, $civ)
{
	return isset($T['nation'][$civ]) ? $T['nation'][$civ] : "\xE2\x80\x94";
}
function is_me($me, $name)
{
	return $me !== '' && hof_lower($name) === $me;
}

// roll of honour
$roll = array();
foreach ($chars as $c)
	if ($c['cult'] === $faction && ($allNations || $c['civ'] === $race))
		$roll[] = $c;
usort($roll, 'cmp_roll');
function cmp_roll($a, $b)
{
	$ka = $a['declared_at'] > 0; $kb = $b['declared_at'] > 0;
	if ($ka !== $kb)
		return $ka ? -1 : 1;
	if ($a['declared_at'] !== $b['declared_at'])
		return ($a['declared_at'] > $b['declared_at']) ? -1 : 1;
	return strcmp(hof_lower($a['name']), hof_lower($b['name']));
}

// fame ranking
$rank = array();
foreach ($chars as $c)
	if ($c['fame'][$faction] > 0)
		$rank[] = $c;
$GLOBALS['hof_faction'] = $faction;
usort($rank, 'cmp_rank');
function cmp_rank($a, $b)
{
	$f = $GLOBALS['hof_faction'];
	if ($a['fame'][$f] !== $b['fame'][$f])
		return ($a['fame'][$f] > $b['fame'][$f]) ? -1 : 1;
	return strcmp(hof_lower($a['name']), hof_lower($b['name']));
}
$rank = array_slice($rank, 0, 50);

echo hof_page_start($T['hof_title']);
echo "<h1><font color=\"#E8C060\">".h($T['hof_title'])." - ".h($FL)."</font></h1>\n";
echo "<p><font color=\"#DDDDCC\">".h(civ_label($T, $race))."</font> | <a href=\"episode2_steles.php?".hof_query($req)."\">".h($T['go_stele'])."</a></p>\n";

// roll of honour
echo "<h2><font color=\"#E8C060\">".h($T['roll_title'])."</font></h2>\n";
if ($allNations)
	echo "<p><font color=\"#DDDDCC\">".h($T['filter_all'])."</font> - <a href=\"episode2_hof_chantier.php?".hof_query($req, array('all' => '0'))."\">".h(sprintf($T['filter_only'], civ_label($T, $race)))."</a></p>\n";
else
	echo "<p><font color=\"#DDDDCC\">".h(sprintf($T['filter_only'], civ_label($T, $race)))."</font> - <a href=\"episode2_hof_chantier.php?".hof_query($req)."\">".h($T['filter_all'])."</a></p>\n";
if (!count($roll))
	echo "<p><font color=\"#DDDDCC\">".h($T['empty'])."</font></p>\n";
else
{
	echo "<table width=\"100%\" cellpadding=\"3\" bgcolor=\"#1C2A1C\">\n";
	echo "<tr bgcolor=\"#2E4A2E\"><th align=\"left\"><font color=\"#E8C060\">".h($T['col_name'])."</font></th><th align=\"left\"><font color=\"#E8C060\">".h($T['col_nation'])."</font></th><th align=\"left\"><font color=\"#E8C060\">".h($T['col_declared'])."</font></th></tr>\n";
	foreach ($roll as $c)
	{
		$bg = is_me($me, $c['name']) ? '#5A5A20' : (($c['civ'] === $race) ? '#2A3C2A' : '#1C2A1C');
		echo "<tr bgcolor=\"$bg\"><td><font color=\"#FFFFFF\">".h($c['name'])."</font></td><td><font color=\"#DDDDCC\">".h(civ_label($T, $c['civ']))."</font></td><td><font color=\"#DDDDCC\">".h(hof_date($c['declared_at']))."</font></td></tr>\n";
	}
	echo "</table>\n";
}

// fame ranking
echo "<h2><font color=\"#E8C060\">".h($T['rank_title'])."</font></h2>\n";
if (!count($rank))
	echo "<p><font color=\"#DDDDCC\">".h($T['empty'])."</font></p>\n";
else
{
	echo "<table width=\"100%\" cellpadding=\"3\" bgcolor=\"#1C2A1C\">\n";
	echo "<tr bgcolor=\"#2E4A2E\"><th align=\"left\"><font color=\"#E8C060\">#</font></th><th align=\"left\"><font color=\"#E8C060\">".h($T['col_name'])."</font></th><th align=\"left\"><font color=\"#E8C060\">".h($T['col_nation'])."</font></th><th align=\"left\"><font color=\"#E8C060\">".h($T['col_fame'])."</font></th><th align=\"left\"><font color=\"#E8C060\">".h($T['col_max_at'])."</font></th></tr>\n";
	$i = 0;
	foreach ($rank as $c)
	{
		$i++;
		$bg = is_me($me, $c['name']) ? '#5A5A20' : '#1C2A1C';
		$fame = $c['fame'][$faction];
		$max = $c['max'][$faction];
		$fameTxt = ($max > 0) ? $fame.' / '.$max : (string)$fame;
		echo "<tr bgcolor=\"$bg\"><td><font color=\"#DDDDCC\">$i</font></td><td><font color=\"#FFFFFF\">".h($c['name'])."</font></td><td><font color=\"#DDDDCC\">".h(civ_label($T, $c['civ']))."</font></td><td><font color=\"#DDDDCC\">".h($fameTxt)."</font></td><td><font color=\"#DDDDCC\">".h(hof_date($c['max_at'][$faction]))."</font></td></tr>\n";
	}
	echo "</table>\n";
}

echo "<p><font color=\"#AAAA99\">".h($T['updated']).' '.h(hof_date($db['updated']))."</font></p>\n";
echo hof_page_end();
