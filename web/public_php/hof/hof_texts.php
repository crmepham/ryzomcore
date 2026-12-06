<?php
// Texts of the Classic+ Episode 2 camp pages, per language (en fr de es ru).
// In the story, {nation} and {capital} are replaced by the page; in the guide
// {kamipriest} {kamititle} {karapriest} {karatitle} {fame} {offering}.
// Facts come from the Episode 2 sanctuary/temple phrases and the conversion
// missions of the urban_* primitives. The fame needed to declare is
// FameMinToDeclare: 180000 in entities_game_service_gameplay.cfg, i.e. 30 fame
// (kFameMultipler is 6000). The offering is 50000 dappers in the missions.

// priest bots (bot_names.txt) per nation
$HOF_PRIESTS = array(
	'fyros' => array('kami' => 'Dymus', 'karavan' => 'Xyla'),
	'matis' => array('kami' => 'Siero', 'karavan' => 'Viccia'),
	'tryker' => array('kami' => 'Effer', 'karavan' => 'Jidgen'),
	'zorai' => array('kami' => 'Chaoi', 'karavan' => 'Hiang'),
);
$HOF_FAME_MIN = 30;
$HOF_OFFERING = 50000;

$HOF_TEXT = array();

$HOF_TEXT['en'] = array(
	'faction' => array('kami' => 'Kami camp', 'karavan' => 'Karavan camp'),
	'priest_title' => array('kami' => 'Ma-Duk Bonze', 'karavan' => 'Priest of Jena'),
	'nation' => array('fyros' => 'Fyros', 'matis' => 'Matis', 'tryker' => 'Tryker', 'zorai' => 'Zorai'),
	'capital' => array('fyros' => 'Pyr', 'matis' => 'Yrkanis', 'tryker' => 'Fairhaven', 'zorai' => 'Zora'),
	'hof_title' => 'Hall of Fame',
	'stele_title' => 'Stele',
	'go_stele' => 'Read the Stele',
	'go_hof' => 'Hall of Fame',
	'roll_title' => 'Roll of honour',
	'rank_title' => 'Fame ranking (top 50)',
	'filter_all' => 'All nations',
	'filter_only' => 'Only %s',
	'col_name' => 'Name', 'col_nation' => 'Nation', 'col_declared' => 'Declared on',
	'col_fame' => 'Fame', 'col_max_at' => 'Reached maximum',
	'empty' => 'No records yet.',
	'updated' => 'Updated',
	'story_title' => 'The building of the camps',
	'story' => array(
		'Both the Kami and the Karavan decided to raise a place of worship near each capital of the homins: the sanctuaries of Ma-Duk for the Kamis, the temples of Jena for the Karavan. Near {capital}, the {nation} saw a camp of each side appear, with a building site beside it.',
		'The works were carried out in several stages. Every stage called for exceptional raw materials, found in different regions of the ancient lands, which could be reached by teleporters. The deposits were not inexhaustible and each camp knew the other was mining them too, so time was short.',
		'Everyone could help. Harvesters brought back the raw materials, crafters made the parts of the building, and fighters and mages protected them from the Kitins and from the followers of the rival camp. The most honorable deeds were to be rewarded once the building was finished, and the progress of the works and the value of each homin could be read on the Stele of Valor.',
		'On Classic+ this episode is concluded: both camps stand, the sanctuary of Ma-Duk and the temple of Jena side by side, and neither has won. The camps remain open to those who wish to declare their faith.',
	),
	'guide_title' => 'How to join a cult',
	'guide' => array(
		'To join a cult, speak to its priest at the camp: {kamipriest} ({kamititle}) for the Kami, {karapriest} ({karatitle}) for the Karavan. Choose the conversion ritual in the priest\'s menu.',
		'You need at least {fame} fame with the cult you want to join. You must also have no guild, or a guild of the same cult.',
		'The ritual is made of a few questions about the faith, a task given by the priest, and an offering of {offering} dappers to the cult. If you fail a question the ritual ends and you can start again.',
		'Once declared, you can use the teleporters and altars of your cult.',
		'To become neutral again, go back to the priest of your cult and choose the option to renounce your religion.',
	),
);

$HOF_TEXT['fr'] = array(
	'faction' => array('kami' => 'Camp Kami', 'karavan' => 'Camp Karavan'),
	'priest_title' => array('kami' => 'Bonze de Ma-Duk', 'karavan' => 'Prêtre de Jena'),
	'nation' => array('fyros' => 'Fyros', 'matis' => 'Matis', 'tryker' => 'Tryker', 'zorai' => 'Zoraï'),
	'capital' => array('fyros' => 'Pyr', 'matis' => 'Yrkanis', 'tryker' => 'Fairhaven', 'zorai' => 'Zora'),
	'hof_title' => 'Temple de la Renommée',
	'stele_title' => 'Stèle',
	'go_stele' => 'Lire la stèle',
	'go_hof' => 'Temple de la Renommée',
	'roll_title' => 'Tableau d\'honneur',
	'rank_title' => 'Classement de renommée (top 50)',
	'filter_all' => 'Toutes les nations',
	'filter_only' => 'Seulement %s',
	'col_name' => 'Nom', 'col_nation' => 'Nation', 'col_declared' => 'Déclaré le',
	'col_fame' => 'Renommée', 'col_max_at' => 'Maximum atteint',
	'empty' => 'Aucun enregistrement pour le moment.',
	'updated' => 'Mis à jour',
	'story_title' => 'La construction des camps',
	'story' => array(
		'Les Kamis comme la Karavan ont décidé d\'élever un lieu de culte près de chaque capitale des homins : les sanctuaires de Ma-Duk pour les Kamis, les temples de Jena pour la Karavan. Près de {capital}, les {nation} ont vu apparaître un camp de chaque côté, avec un chantier à côté.',
		'Les travaux se faisaient en plusieurs étapes. Chaque étape demandait des matières premières exceptionnelles, trouvées dans différentes régions des terres anciennes, accessibles par téléporteurs. Les gisements n\'étaient pas inépuisables et chaque camp savait que l\'autre les exploitait aussi : le temps pressait.',
		'Chacun pouvait aider. Les récolteurs rapportaient les matières premières, les artisans fabriquaient les pièces de l\'édifice, et les guerriers et les mages les protégeaient des Kitins et des fidèles du camp rival. Les actes les plus honorables devaient être récompensés une fois l\'édifice terminé, et l\'avancement des travaux comme la valeur de chacun pouvaient se lire sur la Stèle de la Valeur.',
		'Sur Classic+, cet épisode est terminé : les deux camps tiennent debout, le sanctuaire de Ma-Duk et le temple de Jena côte à côte, et aucun n\'a gagné. Les camps restent ouverts à ceux qui veulent déclarer leur foi.',
	),
	'guide_title' => 'Comment rejoindre un culte',
	'guide' => array(
		'Pour rejoindre un culte, parlez à son prêtre au camp : {kamipriest} ({kamititle}) pour les Kamis, {karapriest} ({karatitle}) pour la Karavan. Choisissez le rituel de conversion dans le menu du prêtre.',
		'Il faut au moins {fame} de renommée auprès du culte que vous voulez rejoindre. Vous ne devez avoir aucune guilde, ou une guilde du même culte.',
		'Le rituel se compose de quelques questions sur la foi, d\'une tâche confiée par le prêtre et d\'une offrande de {offering} dappers au culte. Si vous ratez une question, le rituel s\'arrête et vous pouvez recommencer.',
		'Une fois déclaré, vous pouvez utiliser les téléporteurs et les autels de votre culte.',
		'Pour redevenir neutre, retournez voir le prêtre de votre culte et choisissez l\'option pour renier votre religion.',
	),
);

$HOF_TEXT['de'] = array(
	'faction' => array('kami' => 'Kami-Lager', 'karavan' => 'Karavan-Lager'),
	'priest_title' => array('kami' => 'Ma-Duk-Bonze', 'karavan' => 'Priester Jenas'),
	'nation' => array('fyros' => 'Fyros', 'matis' => 'Matis', 'tryker' => 'Tryker', 'zorai' => 'Zorai'),
	'capital' => array('fyros' => 'Pyr', 'matis' => 'Yrkanis', 'tryker' => 'Fairhaven', 'zorai' => 'Zora'),
	'hof_title' => 'Ruhmeshalle',
	'stele_title' => 'Stele',
	'go_stele' => 'Die Stele lesen',
	'go_hof' => 'Ruhmeshalle',
	'roll_title' => 'Ehrentafel',
	'rank_title' => 'Ruhmrangliste (Top 50)',
	'filter_all' => 'Alle Nationen',
	'filter_only' => 'Nur %s',
	'col_name' => 'Name', 'col_nation' => 'Nation', 'col_declared' => 'Bekenntnis am',
	'col_fame' => 'Ruhm', 'col_max_at' => 'Maximum erreicht',
	'empty' => 'Noch keine Einträge.',
	'updated' => 'Aktualisiert',
	'story_title' => 'Der Bau der Lager',
	'story' => array(
		'Sowohl die Kami als auch die Karavan beschlossen, bei jeder Hauptstadt der Homins einen Kultort zu errichten: die Heiligtümer von Ma-Duk für die Kami, die Tempel der Jena für die Karavan. Bei {capital} sahen die {nation}, wie auf jeder Seite ein Lager entstand, mit einer Baustelle daneben.',
		'Die Arbeiten verliefen in mehreren Etappen. Jede Etappe verlangte außergewöhnliche Rohstoffe aus verschiedenen Regionen der Uralten Lande, die über Teleporter erreichbar waren. Die Vorkommen waren nicht unerschöpflich, und jedes Lager wusste, dass das andere sie ebenfalls abbaute. Die Zeit war knapp.',
		'Jeder konnte helfen. Sammler brachten die Rohstoffe, Handwerker fertigten die Bauteile, und Kämpfer und Magier schützten sie vor den Kitins und den Anhängern des gegnerischen Lagers. Die ehrenvollsten Taten sollten nach der Fertigstellung belohnt werden, und der Baufortschritt sowie der Wert jedes Homins waren auf der Stele der Tapferkeit zu lesen.',
		'Auf Classic+ ist diese Episode abgeschlossen: Beide Lager stehen, das Heiligtum von Ma-Duk und der Tempel der Jena Seite an Seite, und keines hat gewonnen. Die Lager stehen allen offen, die ihren Glauben bekennen möchten.',
	),
	'guide_title' => 'So tritt man einem Kult bei',
	'guide' => array(
		'Um einem Kult beizutreten, sprich im Lager mit seinem Priester: {kamipriest} ({kamititle}) bei den Kami, {karapriest} ({karatitle}) bei der Karavan. Wähle im Menü des Priesters das Bekehrungsritual.',
		'Du brauchst mindestens {fame} Ruhm beim gewünschten Kult. Außerdem darfst du in keiner Gilde sein oder nur in einer Gilde desselben Kults.',
		'Das Ritual besteht aus einigen Fragen zum Glauben, einer Aufgabe des Priesters und einer Spende von {offering} Dappern an den Kult. Bei einer falschen Antwort endet das Ritual, und du kannst neu beginnen.',
		'Nach dem Bekenntnis kannst du die Teleporter und Altäre deines Kults benutzen.',
		'Um wieder neutral zu werden, geh zum Priester deines Kults zurück und wähle die Option, deinem Glauben abzuschwören.',
	),
);

$HOF_TEXT['es'] = array(
	'faction' => array('kami' => 'Campamento Kami', 'karavan' => 'Campamento Karavan'),
	'priest_title' => array('kami' => 'Bonzo de Ma-Duk', 'karavan' => 'Sacerdote de Jena'),
	'nation' => array('fyros' => 'Fyros', 'matis' => 'Matis', 'tryker' => 'Tryker', 'zorai' => 'Zorai'),
	'capital' => array('fyros' => 'Pyr', 'matis' => 'Yrkanis', 'tryker' => 'Fairhaven', 'zorai' => 'Zora'),
	'hof_title' => 'Salón de la Fama',
	'stele_title' => 'Estela',
	'go_stele' => 'Leer la estela',
	'go_hof' => 'Salón de la Fama',
	'roll_title' => 'Cuadro de honor',
	'rank_title' => 'Clasificación de fama (top 50)',
	'filter_all' => 'Todas las naciones',
	'filter_only' => 'Solo %s',
	'col_name' => 'Nombre', 'col_nation' => 'Nación', 'col_declared' => 'Declarado el',
	'col_fame' => 'Fama', 'col_max_at' => 'Máximo alcanzado',
	'empty' => 'Todavía no hay registros.',
	'updated' => 'Actualizado',
	'story_title' => 'La construcción de los campamentos',
	'story' => array(
		'Tanto los Kami como la Karavan decidieron levantar un lugar de culto cerca de cada capital de los homins: los santuarios de Ma-Duk para los Kami y los templos de Jena para la Karavan. Cerca de {capital}, los {nation} vieron aparecer un campamento de cada bando, con una obra al lado.',
		'Las obras se hacían en varias etapas. Cada etapa exigía materias primas excepcionales, halladas en distintas regiones de las tierras antiguas, a las que se llegaba mediante teletransportadores. Los yacimientos no eran inagotables y cada campamento sabía que el otro también los explotaba: el tiempo apremiaba.',
		'Todos podían ayudar. Los recolectores traían las materias primas, los artesanos fabricaban las piezas del edificio, y los guerreros y magos las protegían de los Kitins y de los fieles del campamento rival. Los actos más honorables serían recompensados al terminar el edificio, y el avance de las obras y el valor de cada homin se podían leer en la Estela del Valor.',
		'En Classic+ este episodio está concluido: los dos campamentos siguen en pie, el santuario de Ma-Duk y el templo de Jena uno junto al otro, y ninguno ha ganado. Los campamentos siguen abiertos a quienes quieran declarar su fe.',
	),
	'guide_title' => 'Cómo unirse a un culto',
	'guide' => array(
		'Para unirte a un culto, habla con su sacerdote en el campamento: {kamipriest} ({kamititle}) para los Kami, {karapriest} ({karatitle}) para la Karavan. Elige el ritual de conversión en el menú del sacerdote.',
		'Necesitas al menos {fame} de fama con el culto al que quieres unirte. Además, no debes tener gremio, o tu gremio debe ser del mismo culto.',
		'El ritual consiste en algunas preguntas sobre la fe, una tarea que te da el sacerdote y una ofrenda de {offering} dappers al culto. Si fallas una pregunta, el ritual termina y puedes empezar de nuevo.',
		'Una vez declarado, puedes usar los teletransportadores y altares de tu culto.',
		'Para volver a ser neutral, regresa con el sacerdote de tu culto y elige la opción de renegar de tu religión.',
	),
);

$HOF_TEXT['ru'] = array(
	'faction' => array('kami' => 'Лагерь Ками', 'karavan' => 'Лагерь Каравана'),
	'priest_title' => array('kami' => 'Бонза Ма-Дука', 'karavan' => 'Жрец Джены'),
	'nation' => array('fyros' => 'Фирос', 'matis' => 'Матис', 'tryker' => 'Трикер', 'zorai' => 'Зорай'),
	'capital' => array('fyros' => 'Пир', 'matis' => 'Иркан', 'tryker' => 'Фэйрхейвен', 'zorai' => 'Зора'),
	'hof_title' => 'Зал славы',
	'stele_title' => 'Стела',
	'go_stele' => 'Читать стелу',
	'go_hof' => 'Зал славы',
	'roll_title' => 'Почётный список',
	'rank_title' => 'Рейтинг славы (топ 50)',
	'filter_all' => 'Все нации',
	'filter_only' => 'Только %s',
	'col_name' => 'Имя', 'col_nation' => 'Нация', 'col_declared' => 'Присягнул(а)',
	'col_fame' => 'Слава', 'col_max_at' => 'Максимум достигнут',
	'empty' => 'Записей пока нет.',
	'updated' => 'Обновлено',
	'story_title' => 'Строительство лагерей',
	'story' => array(
		'И Ками, и Караван решили возвести место поклонения возле каждой столицы хоминов: святилища Ма-Дука для Ками и храмы Джены для Каравана. Возле {capital} народ ({nation}) увидел, как с каждой стороны вырос лагерь, а рядом с ним строительная площадка.',
		'Работы шли в несколько этапов. Для каждого этапа требовалось особое сырьё из разных областей древних земель, куда можно было попасть через телепорты. Месторождения были не бесконечны, и каждый лагерь знал, что другой тоже добывает там сырьё, поэтому времени было мало.',
		'Помочь мог каждый. Сборщики приносили сырьё, мастера изготавливали части здания, а бойцы и маги защищали их от китинов и от последователей соперничающего лагеря. Самые достойные поступки должны были получить награду после завершения строительства, а ход работ и ценность каждого хомина можно было прочесть на Стеле доблести.',
		'На Classic+ этот эпизод завершён: оба лагеря стоят, святилище Ма-Дука и храм Джены рядом, и никто не победил. Лагеря открыты для тех, кто хочет объявить о своей вере.',
	),
	'guide_title' => 'Как вступить в культ',
	'guide' => array(
		'Чтобы вступить в культ, поговорите с его жрецом в лагере: {kamipriest} ({kamititle}) у Ками, {karapriest} ({karatitle}) у Каравана. Выберите ритуал обращения в меню жреца.',
		'Нужно не менее {fame} славы у выбранного культа. Кроме того, вы не должны состоять в гильдии, либо ваша гильдия должна принадлежать тому же культу.',
		'Ритуал состоит из нескольких вопросов о вере, задания от жреца и пожертвования культу в {offering} даппер. Если ответить неверно, ритуал прервётся, и его можно начать заново.',
		'После присяги вы можете пользоваться телепортами и алтарями своего культа.',
		'Чтобы снова стать нейтральным, вернитесь к жрецу своего культа и выберите пункт об отречении от веры.',
	),
);
