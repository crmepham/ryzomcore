# -*- coding: utf-8 -*-
"""Armour dyeing: the single source of the 32 colour palette (index, key, recipe, tier, target colour, names).
Every generator (sheets, texts, icons, C++ table, Lua table, HLS values) reads this file, so they cannot drift."""

BASIC, MIXED, RARE = 'basic', 'mixed', 'rare'

# index, key, recipe (indices of the basic pigments), tier, target sRGB of dyed cloth in full light, names en fr de es ru
PALETTE = [
    (0,  'red',        (0,),      BASIC, '#9E2B22', 'Red', 'Rouge', 'Rot', 'Rojo', 'Красный'),
    (1,  'beige',      (1,),      BASIC, '#B79A68', 'Beige', 'Beige', 'Beige', 'Beige', 'Бежевый'),
    (2,  'green',      (2,),      BASIC, '#4E8A34', 'Green', 'Vert', 'Grün', 'Verde', 'Зелёный'),
    (3,  'turquoise',  (3,),      BASIC, '#2F9C94', 'Turquoise', 'Turquoise', 'Türkis', 'Turquesa', 'Бирюзовый'),
    (4,  'blue',       (4,),      BASIC, '#2F56A6', 'Blue', 'Bleu', 'Blau', 'Azul', 'Синий'),
    (5,  'violet',     (5,),      BASIC, '#70389A', 'Violet', 'Violet', 'Violett', 'Violeta', 'Фиолетовый'),
    (6,  'white',      (6,),      BASIC, '#D8D6CE', 'White', 'Blanc', 'Weiß', 'Blanco', 'Белый'),
    (7,  'black',      (7,),      BASIC, '#2A2A2C', 'Black', 'Noir', 'Schwarz', 'Negro', 'Чёрный'),
    (8,  'rose',       (0, 6),    MIXED, '#D08A90', 'Rose', 'Rose', 'Rosé', 'Rosa', 'Розовый'),
    (9,  'maroon',     (0, 7),    MIXED, '#5A1C22', 'Maroon', 'Bordeaux', 'Weinrot', 'Granate', 'Бордовый'),
    (10, 'terracotta', (0, 1),    MIXED, '#B5603A', 'Terracotta', 'Terre cuite', 'Terrakotta', 'Terracota', 'Терракотовый'),
    (11, 'magenta',    (0, 5),    MIXED, '#A82C74', 'Magenta', 'Magenta', 'Magenta', 'Magenta', 'Пурпурный'),
    (12, 'ivory',      (1, 6),    MIXED, '#DDCFA8', 'Ivory', 'Ivoire', 'Elfenbein', 'Marfil', 'Слоновая кость'),
    (13, 'umber',      (1, 7),    MIXED, '#5B4530', 'Umber', "Terre d'ombre", 'Umbra', 'Sombra', 'Умбра'),
    (14, 'olive',      (1, 2),    MIXED, '#7F7E36', 'Olive', 'Olive', 'Oliv', 'Oliva', 'Оливковый'),
    (15, 'forest',     (2, 7),    MIXED, '#23482A', 'Forest', 'Forêt', 'Waldgrün', 'Bosque', 'Лесной'),
    (16, 'mint',       (2, 6),    MIXED, '#9CC79A', 'Mint', 'Menthe', 'Minze', 'Menta', 'Мятный'),
    (17, 'ice',        (3, 6),    MIXED, '#A9D3D4', 'Ice', 'Glace', 'Eisblau', 'Hielo', 'Ледяной'),
    (18, 'teal',       (3, 7),    MIXED, '#1D5458', 'Teal', 'Sarcelle', 'Petrol', 'Verde azulado', 'Сине-зелёный'),
    (19, 'sky',        (4, 6),    MIXED, '#7FA8D8', 'Sky', 'Ciel', 'Himmelblau', 'Celeste', 'Небесный'),
    (20, 'navy',       (4, 7),    MIXED, '#1E2C52', 'Navy', 'Bleu marine', 'Marineblau', 'Azul marino', 'Тёмно-синий'),
    (21, 'lilac',      (5, 6),    MIXED, '#B497CE', 'Lilac', 'Lilas', 'Flieder', 'Lila', 'Сиреневый'),
    (22, 'plum',       (5, 7),    MIXED, '#432248', 'Plum', 'Prune', 'Pflaume', 'Ciruela', 'Сливовый'),
    (23, 'ash',        (6, 7),    MIXED, '#85858A', 'Ash', 'Cendre', 'Aschgrau', 'Ceniza', 'Пепельный'),
    (24, 'saffron',    (0, 1, 6), RARE,  '#D9A021', 'Saffron', 'Safran', 'Safran', 'Azafrán', 'Шафрановый'),
    (25, 'copper',     (0, 1, 7), RARE,  '#8F4F2A', 'Copper', 'Cuivre', 'Kupfer', 'Cobre', 'Медный'),
    (26, 'jade',       (2, 4, 6), RARE,  '#58B08A', 'Jade', 'Jade', 'Jade', 'Jade', 'Нефритовый'),
    (27, 'moss',       (1, 2, 7), RARE,  '#4C5528', 'Moss', 'Mousse', 'Moosgrün', 'Musgo', 'Моховой'),
    (28, 'cobalt',     (4, 5, 6), RARE,  '#3F4FD0', 'Cobalt', 'Cobalt', 'Kobalt', 'Cobalto', 'Кобальтовый'),
    (29, 'indigo',     (4, 5, 7), RARE,  '#312A6E', 'Indigo', 'Indigo', 'Indigo', 'Índigo', 'Индиго'),
    (30, 'orchid',     (0, 5, 6), RARE,  '#C66FC0', 'Orchid', 'Orchidée', 'Orchidee', 'Orquídea', 'Орхидея'),
    (31, 'slate',      (4, 6, 7), RARE,  '#56687E', 'Slate', 'Ardoise', 'Schiefer', 'Pizarra', 'Сланцевый'),
]

# the other recipes of the mixed colours, so that every pair and triple of basic pigments gives a colour (basic and rare
# colours only have the recipe above). r red, e beige, g green, t turquoise, b blue, v violet, w white, k black
LETTERS = 'regtbvwk'
EXTRA = {
    'rose':       'ev evw rev rwk',
    'maroon':     'rgv reb rvk',
    'terracotta': 'rg reg ret',
    'magenta':    'rb rbv rtv',
    'ivory':      'rgw ewk',
    'umber':      'rt rgk rtk rgb egv',
    'olive':      'rgt egt egb',
    'forest':     'gtk gvk gwk etk',
    'mint':       'et gt egw gtw',
    'ice':        'etw etb twk',
    'teal':       'gb gbk gtb gtv tbk',
    'sky':        'tb tbw tvw',
    'navy':       'tv bv tvk gbv tbv',
    'lilac':      'rbw ebv etv',
    'plum':       'rbk rtb evk vwk',
    'ash':        'eb gv ebw ebk gvw rtw',
}


def recipes(index):
    """All recipes of a colour, the one of the palette first, as sorted tuples of basic colours."""
    extra = EXTRA.get(PALETTE[index][1], '').split()
    return [PALETTE[index][2]] + [tuple(sorted(LETTERS.index(c) for c in s)) for s in extra]


# recipe -> colour: each of the 92 combinations of 1 to 3 different basic pigments has exactly one
RECIPES = {}
for _p in PALETTE:
    for _r in recipes(_p[0]):
        assert _r not in RECIPES, ('recipe given twice', _p[1], _r)
        RECIPES[_r] = _p[0]
assert len(RECIPES) == 92, len(RECIPES)

# grade index -> quality class of the raw material (RM_FABER_STAT energy): lowest material decides
GRADES = ['basic', 'fine', 'choice', 'excellent', 'supreme']
RARE_MIN_GRADE = 3          # the pigments of a rare mix must be Excellent or better
RARE_MAX_LOW = 1            # but this many of them may be lower: green, turquoise and violet materials only exist as Basic and Fine
MATERIALS_PER_PIGMENT = 10

FEES = dict(grind=100, mix=0, basic=(500, 10), advanced=(2000, 40))  # base, + per quality level
BASIC_SECONDS = 10
VAT_SECONDS = 3600          # server variable DyeVatSeconds; 120 on the dev shard


def mix(pigments):
    """Colour index of a set of 1 to 3 different basic pigments."""
    return RECIPES[tuple(sorted(pigments))]


if __name__ == '__main__':
    assert [p[0] for p in PALETTE] == list(range(32))
    assert len({p[1] for p in PALETTE}) == 32
    assert len({p[2] for p in PALETTE}) == 32 and all(p[2] == tuple(sorted(p[2])) for p in PALETTE)
    for lang in range(5, 10):
        assert len({p[lang] for p in PALETTE}) == 32, lang
    assert mix((6, 0)) == 8 and mix((3, 4)) == 19
    print('palette ok')
