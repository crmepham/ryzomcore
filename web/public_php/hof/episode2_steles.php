<?php
// Classic+ Episode 2 camps: "Stele" (story of the episode and how to join a cult)
require_once dirname(__FILE__).'/hof_lib.php';

$req = hof_request();
$T = $HOF_TEXT[$req['lang']];
$race = $req['race'];
$faction = $req['faction'];

$nation = $T['nation'][$race];
$vars = array(
	'{nation}' => $nation,
	'{capital}' => $T['capital'][$race],
	'{kamipriest}' => $HOF_PRIESTS[$race]['kami'],
	'{kamititle}' => $T['priest_title']['kami'],
	'{karapriest}' => $HOF_PRIESTS[$race]['karavan'],
	'{karatitle}' => $T['priest_title']['karavan'],
	'{fame}' => $HOF_FAME_MIN,
	'{offering}' => number_format($HOF_OFFERING, 0, '.', ' '),
);

echo hof_page_start($T['stele_title']);
echo "<h1><font color=\"#E8C060\">".h($T['stele_title'])." - ".h($T['faction'][$faction])."</font></h1>\n";
echo "<p><font color=\"#DDDDCC\">".h($nation)."</font> | <a href=\"episode2_hof_chantier.php?".hof_query($req)."\">".h($T['go_hof'])."</a></p>\n";

echo "<h2><font color=\"#E8C060\">".h($T['story_title'])."</font></h2>\n";
foreach ($T['story'] as $p)
	echo "<p><font color=\"#FFFFFF\">".h(strtr($p, $vars))."</font></p>\n";

echo "<h2><font color=\"#E8C060\">".h($T['guide_title'])."</font></h2>\n";
foreach ($T['guide'] as $p)
	echo "<p><font color=\"#FFFFFF\">".h(strtr($p, $vars))."</font></p>\n";

echo hof_page_end();
