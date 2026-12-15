#!/usr/bin/env python3
"""
Classic+: generate client/data/gamedev/mission_loot_zones.bin

For the mission journal: where to hunt the creatures that drop a mission item (raw material) at the
quality the mission asks for. The client shows the nearest spawn zones of those creatures on the map.

Reads, in the leveldesign directory:
  - game_elem/creature/**/*.creature  : creature sheets (Basics.XPLevel, Harvest.MPn.AssociatedItem)
  - primitives/<continent>/**/dynfauna_*.primitive    : dynamic fauna: the cell polygons (cell_zone) of a
        dynamic_region, with the creature groups of the region (fauna_dyn_comp / group_template_fauna / people)
  - primitives/<continent>/**/staticfauna_*.primitive : static fauna: group_fauna / group_fauna_ex, the zone is the
        one disc per place (rest / food / spawn points, radius at least 30 m)
  - primitives/<continent>/**/*.primitive listed in primitives.cfg and holding zones of class depositzone (forage
        deposits: deposit_*, but also the mission deposits of task_* / *_mission_layer) or ecotypezone (the ecosystem
        a deposit gets)
  - every primitive file (not in _unpublished_ / events / ...): the zones of class place (CPrimZone) that a mission script
        names (`add_compass_place : x`, `inside : x : r`, `outside : x`, `target_fauna : codes : x`, ...: any <STRING> of a
        primitive holding ':' is split into words, a place is kept when its name is one of them) or whose name starts with
        "mission_". This catches every place-taking step without listing the steps. A place gets the continent of the sibling
        dynfauna file of its folder, else its top folder (primeroots: region_<x> -> x)
  - game_element/sitem/raw_material/**/*.sitem : the raw materials a deposit can give (Mp.Family / Ecosystem / StatEnergy /
        MaxQuality) and DFN/game_elem/_item/item_mp_family.typ (family label -> number)

Quality rule (EGS): a quartered / auto-quartered raw material gets the XPLevel of the creature sheet as quality
(entities_game_service/player_manager/character.cpp harvestCorpseResult -> setDispQuality(form->getXPLevel()),
progression/progression_pve.cpp itemLevel = getXPLevel() checked by getMatchingMissionLootRequirements:
"itemLevel < itemRequirement.Quality" = too low). So a creature serves an item of quality Q when XPLevel >= Q.

Forage rule (EGS deposit.cpp CDeposit::build / selectRMsByFilters, harvest_source.cpp setRawMaterial): a deposit zone
gives the raw materials whose sheet is m????d* (forage materials) and whose Mp.Family is one of the numbers that end the
entries of its `mps` property (dung_resin_534 -> 534), whose Mp.StatEnergy is within deposit_statquality_min..max (class
defaults 0 and 0 when absent) and whose Mp.Ecosystem is Common, or the one of the ecotype zone that holds the barycentre
of the deposit (no ecotype zone = Common = everything); plus the sheets listed in exact_mp_item, without any filter. The
quality of a source is at most deposit_max_quality_250 (class default -1 = the MaxQuality of the material sheet). A zone is
usable when enabled (default true) and (can_prospect (default true) or auto_spawn_sources). The seasons / weather / day
and night flags (all true by default) only limit when the zone gives anything: kept as a 10 bit mask per zone.
item_parts / craft_civ (a second way to select materials) are not used by any deposit of the data: reported if one shows up.

File format (little endian), see CMissionLootZones in the client (group_map.cpp):
  u32  magic 'MLZ3' ('MLZ2' = the same without the last section, 'MLZ1' = MLZ2 without the deposits)
  u8   nContinents ; nContinents * (u8 len, bytes)
  u32  nZones ; per zone: u8 continent, u8 nPts, i32 x0, i32 y0 (meters), (nPts-1) * (i16 dx, i16 dy) from the previous point
  u16  nCreatures ; per creature: u8 len + sheet name (without .creature), u16 XPLevel, u32 nZones, nZones * varint(delta of the sorted zone ids)
  u16  nItems ; per item: u8 len + sheet name (with .sitem), u16 n, n * u16 creature id
  u16  nDepItems ; per forage material: u8 len + sheet name (with .sitem)
  u32  nDepRecords ; per record (sorted by zone): varint(zone id delta), u16 max quality, u16 mask,
         varint n, n * varint(delta of the sorted dep item ids)
       a record = the deposit zone `zone` (index in the zone table above) gives these materials up to the quality, mask:
       bit 0..3 spring summer autumn winter, 4..7 weather best good bad worst, 8 day (dawn, day, evening), 9 night;
       a bit set = the zone gives them then

Usage: python gen_mission_loot_zones.py [--leveldesign E:/ryzomcore_next/leveldesign] [--out file] [--report]
"""
import argparse
import math
import os
import re
import struct
import sys
import xml.etree.ElementTree as ET
from collections import defaultdict

# comp of a dynamic region -> flag of the cell zones that enables it
DYN_COMPS = ('fauna_herbivore', 'fauna_carnivore', 'kitin', 'flora', 'degen')
SIMPLIFY_TOLERANCE = 6.0   # meters
MAX_STATIC_RADIUS = 400.0


# ---------------------------------------------------------------------------------------------------------
# georges forms (.creature), parents flattened: own values win, then the first parent that has the value
# ---------------------------------------------------------------------------------------------------------
class Sheets:
    def __init__(self, roots):
        self.index = {}
        for root in roots:
            for d, _, files in os.walk(root):
                for f in files:
                    self.index.setdefault(f.lower(), os.path.join(d, f))
        self.cache = {}

    def flat(self, name):
        name = name.lower()
        if name in self.cache:
            return self.cache[name]
        self.cache[name] = {}  # cycle guard
        path = self.index.get(name)
        values = {}
        if path:
            try:
                root = ET.parse(path).getroot()
            except ET.ParseError:
                root = None
            if root is not None:
                for p in root.findall('PARENT'):
                    pf = p.get('Filename')
                    if pf:
                        for k, v in self.flat(pf).items():
                            values.setdefault(k, v)   # first parent wins
                own = {}
                for st in root.findall('STRUCT'):
                    self._walk(st, '', own)
                values.update(own)                    # the sheet itself wins
        self.cache[name] = values
        return values

    def _walk(self, node, prefix, out):
        idx = 0
        for ch in node:
            if ch.tag == 'ATOM':
                n = ch.get('Name')
                if n is None:
                    n = str(idx)
                out[prefix + n] = ch.get('Value')
            elif ch.tag in ('STRUCT', 'ARRAY'):
                n = ch.get('Name')
                if n is None:
                    n = str(idx)
                self._walk(ch, prefix + n + '.', out)
            idx += 1


# ---------------------------------------------------------------------------------------------------------
# geometry
# ---------------------------------------------------------------------------------------------------------
def convex_hull(pts):
    pts = sorted(set(pts))
    if len(pts) <= 2:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo = []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    up = []
    for p in reversed(pts):
        while len(up) >= 2 and cross(up[-2], up[-1], p) <= 0:
            up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]


def simplify_ring(pts, tol):
    """Douglas-Peucker on a closed ring."""
    if len(pts) <= 4:
        return pts

    def dist(p, a, b):
        dx, dy = b[0] - a[0], b[1] - a[1]
        l2 = dx * dx + dy * dy
        if l2 == 0:
            return math.hypot(p[0] - a[0], p[1] - a[1])
        t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2))
        return math.hypot(p[0] - (a[0] + t * dx), p[1] - (a[1] + t * dy))

    def dp(seq):
        if len(seq) < 3:
            return seq
        dmax, imax = 0.0, 0
        for i in range(1, len(seq) - 1):
            d = dist(seq[i], seq[0], seq[-1])
            if d > dmax:
                dmax, imax = d, i
        if dmax > tol:
            return dp(seq[:imax + 1])[:-1] + dp(seq[imax:])
        return [seq[0], seq[-1]]
    # split the ring at the two farthest vertices so that the start is never dropped
    n = len(pts)
    a = 0
    b = max(range(n), key=lambda i: math.hypot(pts[i][0] - pts[a][0], pts[i][1] - pts[a][1]))
    if b == a:
        return pts
    if a > b:
        a, b = b, a
    first = dp(pts[a:b + 1])
    second = dp(pts[b:] + pts[:a + 1])
    ring = first[:-1] + second[:-1]
    return ring if len(ring) >= 3 else pts


def circle_pts(x, y, r, n=8):
    return [(x + r * math.cos(2 * math.pi * i / n), y + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


# ---------------------------------------------------------------------------------------------------------
# primitives
# ---------------------------------------------------------------------------------------------------------
def props(node):
    d = {}
    for p in node.findall('PROPERTY'):
        nm = p.find('NAME')
        st = p.find('STRING')
        if nm is not None and st is not None:
            d[nm.text] = st.text or ''
    return d


def points(node):
    return [(float(p.get('X')), float(p.get('Y'))) for p in node.findall('PT')]


def people_codes(node, out):
    """creature codes of a group template / population: its own people children"""
    for ch in node.findall('CHILD'):
        pr = props(ch)
        if pr.get('class') == 'people':
            c = pr.get('creature_code', '').strip().lower()
            if c:
                out.add(c)
        else:
            people_codes(ch, out)


class Zones:
    def __init__(self):
        self.zones = []          # (continent, ring)
        self.key = {}
        self.creature_zones = defaultdict(set)

    def add(self, continent, ring, codes):
        if not codes:
            return
        ring = [(round(x), round(y)) for x, y in ring]
        k = (continent, tuple(ring))
        z = self.key.get(k)
        if z is None:
            z = len(self.zones)
            self.key[k] = z
            self.zones.append((continent, ring))
        for c in codes:
            self.creature_zones[c].add(z)


def continent_of_file(path, declared):
    """prime roots files are named dynfauna_<continent>_<region>; the declared continent is 'prime_root'"""
    base = os.path.basename(path).lower()
    if declared == 'prime_root':
        parts = base.split('_')
        if len(parts) > 2 and parts[1] in ('terre', 'bagne', 'sources', 'nexus', 'route'):
            return 'route_gouffre' if parts[1] == 'route' else parts[1]
    return declared


def read_dynamic(path, zones, stats):
    root = ET.parse(path).getroot().find('ROOT_PRIMITIVE')
    for system in root.iter('CHILD'):
        sp = props(system)
        if sp.get('class') != 'dynamic_system':
            continue
        continent = continent_of_file(path, sp.get('continent_name', '').lower())
        for region in system.findall('CHILD'):
            if props(region).get('class') != 'dynamic_region':
                continue
            comps = defaultdict(set)   # comp name -> creature codes
            cells = []
            for sub in region.findall('CHILD'):
                sc = props(sub).get('class')
                if sc == 'group_descriptions':
                    for comp in sub.findall('CHILD'):
                        cp = props(comp)
                        if cp.get('class') != 'fauna_dyn_comp':
                            continue
                        for tpl in comp.findall('CHILD'):
                            tp = props(tpl)
                            if tp.get('class') != 'group_template_fauna':
                                continue
                            codes = set()
                            people_codes(tpl, codes)
                            if not codes and tp.get('creature_code') and tp.get('count', '0') != '0':
                                codes.add(tp['creature_code'].strip().lower())
                            comps[cp.get('name', '')] |= codes
                elif sc == 'cell_zones':
                    for cz in sub.findall('CHILD'):
                        for cell in cz.findall('CHILD'):
                            cp = props(cell)
                            if cp.get('class') == 'cell':
                                cells.append((cp, points(cell)))
            for cp, ring in cells:
                if len(ring) < 3:
                    continue
                codes = set()
                for comp in DYN_COMPS:
                    if cp.get(comp, 'false') == 'true':
                        codes |= comps.get(comp, set())
                zones.add(continent, simplify_ring(ring, SIMPLIFY_TOLERANCE), codes)
                stats['dyn_cells'] += 1


def read_static(path, continent, zones, stats):
    root = ET.parse(path).getroot().find('ROOT_PRIMITIVE')
    for grp in root.iter('CHILD'):
        gp = props(grp)
        if gp.get('class') not in ('group_fauna', 'group_fauna_ex'):
            continue
        codes = set()
        places = []
        for ch in grp.findall('CHILD'):
            cp = props(ch)
            if cp.get('class') == 'population':
                people_codes(ch, codes)
            elif ch.get('TYPE') == 'CPrimPoint':
                p = points(ch)
                if p:
                    try:
                        r = min(float(cp.get('radius', '30') or 30), MAX_STATIC_RADIUS)
                    except ValueError:
                        r = 30.0
                    r = max(r, 30.0)
                    places.append(circle_pts(p[0][0], p[0][1], r, 10))
        if not places or not codes:
            continue
        # one disc per place (the client draws the union of the chosen zones), never a hull of far-apart places
        for ring in places:
            zones.add(continent, ring, codes)
        stats['static_groups'] += 1


# ---------------------------------------------------------------------------------------------------------
# mission places
# ---------------------------------------------------------------------------------------------------------
PLACE_SIMPLIFY_TOLERANCE = 2.0   # meters
STRING_RE = re.compile(rb'<STRING>([^<]*:[^<]*)</STRING>')


def script_words(path, words):
    """the words of every <STRING> with a ':' (mission steps: `inside : place : 1200`), lower case"""
    with open(path, 'rb') as f:
        data = f.read()
    for m in STRING_RE.finditer(data):
        for w in re.split(r'[\s:;,]+', m.group(1).decode('ascii', 'replace')):
            if w:
                words.add(w.lower())


def read_places(path, continent, out):
    """class place zones: (continent, name, ring)"""
    root = ET.parse(path).getroot().find('ROOT_PRIMITIVE')
    for node in root.iter('CHILD'):
        if node.get('TYPE') != 'CPrimZone':
            continue
        pr = props(node)
        if pr.get('class') != 'place':
            continue
        pts = points(node)
        if len(pts) >= 3 and pr.get('name'):
            out.append((continent, pr['name'], pts))


# ---------------------------------------------------------------------------------------------------------
# forage deposits
# ---------------------------------------------------------------------------------------------------------
ECOSYSTEMS = {'common': 'common', 'desert': 'desert', 'forest': 'forest', 'lacustre': 'lacustre', 'jungle': 'jungle',
              'goo': 'goo', 'primeroots': 'primaryroot', 'primaryroot': 'primaryroot'}
SEASON_NAMES = ('spring', 'summer', 'autumn', 'winter')
ALL_BITS = 0x3ff
DEPOSIT_SIMPLIFY_TOLERANCE = 5.0   # meters


def aprops(node):
    """all the properties of a primitive: name -> list of strings (string_array) or one string"""
    d = {}
    for p in node.findall('PROPERTY'):
        nm = p.find('NAME')
        if nm is not None:
            d[nm.text] = [(s.text or '') for s in p.findall('STRING')]
    return d


def aget(d, key, default):
    v = d.get(key)
    return v[0] if v else default


def point_in_ring(x, y, ring):
    inside = False
    n = len(ring)
    for i in range(n):
        a, b = ring[i], ring[(i + 1) % n]
        if (a[1] > y) != (b[1] > y) and x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]:
            inside = not inside
    return inside


def load_families(ld):
    """item_mp_family.typ: label -> number"""
    root = ET.parse(os.path.join(ld, 'DFN', 'game_elem', '_item', 'item_mp_family.typ')).getroot()
    return {d.get('Label'): int(d.get('Value')) for d in root.findall('DEFINITION')}


def load_forage_items(ld):
    """every raw material sheet (m*.sitem with an mp node): name -> dict(family, eco, energy, maxq); the forage ones are m????d*"""
    sheets = Sheets([os.path.join(ld, 'game_element', 'sitem', 'raw_material')])
    fam = load_families(ld)
    items = {}
    for name in sorted(sheets.index):
        if not name.endswith('.sitem') or len(name) < 7 or name[0] != 'm':
            continue
        fl = sheets.flat(name)
        if not any(k.startswith('mp.') for k in fl):
            continue
        label = fl.get('mp.Family', 'Undefined')
        items[name] = {
            'family': fam.get(label, 0),
            'family_label': label,
            'eco': ECOSYSTEMS.get(fl.get('mp.Ecosystem', 'Common').lower(), 'unknown'),
            'energy': int(float(fl.get('mp.StatEnergy', '0') or 0)),
            'maxq': int(float(fl.get('mp.MaxQuality', '0') or 0)),
        }
    return items, sheets


def filter_mask(flags):
    """EGS: all flags set, or none set, = no filter"""
    ok = [f == 'true' for f in flags]
    return ok if (any(ok) and not all(ok)) else [True] * len(ok)


class DepositZone:
    def __init__(self, continent, name, ring, pr):
        self.continent = continent
        self.name = name
        self.ring = ring
        self.pr = pr
        self.eco = 'common'
        self.items = {}      # sheet name -> max quality
        self.mask = ALL_BITS


def primitive_cfg_files(prim):
    """file names the shard loads: the uncommented "FILE x.primitive" lines of primitives.cfg"""
    names = set()
    with open(os.path.join(prim, 'primitives.cfg'), encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.strip()
            if line.startswith('//'):
                continue
            m = re.search(r'"FILE\s+([^"]+\.primitive)"', line)
            if m:
                names.add(m.group(1).strip().lower())
    return names


def has_deposits(path):
    """deposit and ecotype zones are not only in deposit_*.primitive: the mission files (task_*, *_mission_layer, ...) hold
    the mission deposits (exact_mp_item of the forage mission items)"""
    with open(path, 'rb') as f:
        data = f.read()
    return b'<STRING>depositzone</STRING>' in data or b'<STRING>ecotypezone</STRING>' in data


def read_deposits(path, continent, out, ecotypes, stats):
    root = ET.parse(path).getroot().find('ROOT_PRIMITIVE')
    for node in root.iter('CHILD'):
        pr = aprops(node)
        cls = aget(pr, 'class', '')
        pts = points(node)
        if cls == 'ecotypezone':
            if len(pts) >= 3:
                ecotypes.append((pts, aget(pr, 'ecotype', '').lower()))
        elif cls == 'depositzone':
            stats['dep_zones'] += 1
            if len(pts) < 3:
                stats['dep_degenerate'] += 1
                continue
            out.append(DepositZone(continent, aget(pr, 'name', ''), pts, pr))


def select_deposit_items(z, items, ecotypes, stats):
    pr = z.pr
    bx = sum(p[0] for p in z.ring) / len(z.ring)
    by = sum(p[1] for p in z.ring) / len(z.ring)
    z.eco = 'common'
    for ring, eco in ecotypes:
        if point_in_ring(bx, by, ring):
            z.eco = ECOSYSTEMS.get(eco, 'unknown')
            break
    else:
        stats['dep_no_ecotype'] += 1
    # usable by a player: the prospection needs enabled + can_prospect, an auto spawned source needs enabled only
    enabled = aget(pr, 'enabled', 'true') == 'true'
    if not enabled:
        stats['dep_disabled'] += 1
        return
    if aget(pr, 'can_prospect', 'true') != 'true' and aget(pr, 'auto_spawn_sources', 'false') != 'true':
        stats['dep_unusable'] += 1
        return
    if pr.get('item_parts'):
        stats['dep_item_parts'] += 1
    emin = int(float(aget(pr, 'deposit_statquality_min', '0') or 0))
    emax = int(float(aget(pr, 'deposit_statquality_max', '0') or 0))
    dmax = int(float(aget(pr, 'deposit_max_quality_250', '-1') or -1))
    families = set()
    for e in pr.get('mps', []):
        if e and '_' in e:
            tail = e[e.rfind('_') + 1:]
            try:
                families.add(int(tail))
            except ValueError:
                stats['dep_bad_family'] += 1
    exact = set()
    for e in pr.get('exact_mp_item', []):
        e = e.strip().lower()
        if e:
            exact.add(e if '.sitem' in e else e + '.sitem')
    for name, it in items.items():
        if name in exact:
            pass
        else:
            if name[5] != 'd':
                continue
            if z.eco != 'common' and it['eco'] != 'common' and it['eco'] != z.eco:
                continue
            if it['energy'] < emin or it['energy'] > emax:
                continue
            if it['family'] not in families:
                continue
        z.items[name] = dmax if dmax != -1 else it['maxq']
    for e in exact:
        if e not in items:
            stats['dep_exact_unknown'] += 1   # no such raw material sheet: the EGS skips it too
        elif e[5] != 'd':
            stats['dep_exact_other'] += 1     # a creature material given by a deposit: kept
    seasons = filter_mask([aget(pr, 'while_season_' + s, 'true') for s in ('spring', 'summer', 'automn', 'winter')])
    weather = filter_mask([aget(pr, 'while_weather_' + s, 'true') for s in ('0_best', '1_good', '2_bad', '3_worst')])
    tod = filter_mask([aget(pr, 'while_its_day', 'true'), aget(pr, 'while_its_night', 'true')])
    z.mask = 0
    for i, b in enumerate(seasons + weather + tod):
        if b:
            z.mask |= 1 << i
    if z.mask != ALL_BITS:
        stats['dep_restricted'] += 1


def describe_mask(mask):
    out = []
    if mask & 0xf != 0xf:
        out.append('/'.join(SEASON_NAMES[i] for i in range(4) if mask >> i & 1))
    if mask >> 4 & 0xf != 0xf:
        out.append('weather ' + ''.join('0123'[i] for i in range(4) if mask >> (4 + i) & 1))
    if mask >> 8 & 3 != 3:
        out.append('day only' if mask >> 8 & 1 else 'night only')
    return '; '.join(out) or 'always'


# ---------------------------------------------------------------------------------------------------------
def varint(n):
    out = bytearray()
    while True:
        b = n & 0x7f
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def pstr(s):
    b = s.encode('ascii')
    assert len(b) < 256
    return bytes([len(b)]) + b


def main():
    ap = argparse.ArgumentParser()
    here = os.path.dirname(os.path.abspath(__file__))
    ap.add_argument('--leveldesign', default='E:/ryzomcore_next/leveldesign')
    ap.add_argument('--out', default=os.path.normpath(os.path.join(here, '../../client/data/gamedev/mission_loot_zones.bin')))
    ap.add_argument('--report', action='store_true')
    ap.add_argument('--where', nargs='*', default=[], help='sheets (m0248dxacb01 ...): print the deposit zones that give them')
    a = ap.parse_args()
    ld = a.leveldesign

    sheets = Sheets([os.path.join(ld, 'game_elem', 'creature')])
    prim = os.path.join(ld, 'primitives')
    zones = Zones()
    stats = defaultdict(int)
    skip_dirs = {'_unpublished_', 'events', 'storyline', 'r2', 'test', 'indoors'}
    cfg_files = primitive_cfg_files(prim)
    deposits = []     # DepositZone
    ecotypes = []     # (ring, ecotype name)
    places = []       # (continent, name, ring) of every class place zone
    words = set()     # words of the mission steps
    for top in sorted(os.listdir(prim)):
        tp = os.path.join(prim, top)
        if not os.path.isdir(tp) or top.lower() in skip_dirs or top.startswith('_'):
            continue
        # static fauna files name no continent: the one of the dynamic file of the same directory, else the folder
        for d, _, files in os.walk(tp):
            dyn = [f for f in files if f.lower().startswith('dynfauna') and f.endswith('.primitive')]
            sta = [f for f in files if f.lower().startswith('staticfauna') and f.endswith('.primitive')]
            dep = [f for f in files if f.lower() in cfg_files and has_deposits(os.path.join(d, f))]
            plc = []
            for f in files:
                if f.lower().endswith('.primitive'):
                    with open(os.path.join(d, f), 'rb') as fh:
                        raw = fh.read()
                    if b'<STRING>place</STRING>' in raw:
                        plc.append(f)
                    if f.lower() in cfg_files:
                        script_words(os.path.join(d, f), words)
            cont = None
            for f in dyn:
                read_dynamic(os.path.join(d, f), zones, stats)
                if cont is None:
                    r = ET.parse(os.path.join(d, f)).getroot().find('ROOT_PRIMITIVE')
                    for s in r.iter('CHILD'):
                        sp = props(s)
                        if sp.get('class') == 'dynamic_system':
                            cont = continent_of_file(os.path.join(d, f), sp.get('continent_name', '').lower())
                            break
            for f in sta:
                c = cont
                if c is None:
                    # nland: fyros/nland, matis/nland, tryker/nland, zorai/nland -> the first folder, newbieland alone
                    c = top.lower()
                    if c == 'newbieland':
                        c = 'newbieland'
                read_static(os.path.join(d, f), c, zones, stats)
            for f in sorted(dep):
                c = cont
                if c is None:
                    c = continent_of_file(os.path.join(d, f), 'prime_root') if top.lower() == 'primeroots' else top.lower()
                read_deposits(os.path.join(d, f), c, deposits, ecotypes, stats)
            for f in sorted(plc):
                c = cont
                if c is None:
                    c = top.lower()
                    if c == 'primeroots':
                        m = re.match(r'region_(.+)\.primitive$', f.lower())
                        c = m.group(1) if m else 'prime_root'
                read_places(os.path.join(d, f), c, places)
        # newbieland files are directly in the folder (handled by os.walk above)

    # creatures
    creatures = []
    cid = {}
    items = defaultdict(set)
    unknown = set()
    for code in sorted(zones.creature_zones):
        fl = sheets.flat(code + '.creature')
        if not fl:
            unknown.add(code)
            continue
        try:
            level = int(float(fl.get('Basics.XPLevel', '0')))
        except ValueError:
            level = 0
        mps = []
        for i in range(1, 11):
            it = fl.get('Harvest.MP%d.AssociatedItem' % i, '').strip().lower()
            if not it or 'ixx' in it or 'cxx' in it:   # invasion items are never asked by missions
                continue
            mps.append(it)
        if not mps or level <= 0:
            continue
        cid[code] = len(creatures)
        creatures.append((code, level))
        for it in mps:
            items[it].add(cid[code])

    # forage deposits: the zones go into the same zone table, a record says what a zone gives
    forage_items, _ = load_forage_items(ld)
    records = {}      # (zone id, max quality, mask) -> set of item names
    dep_by_item = defaultdict(set)
    for z in deposits:
        select_deposit_items(z, forage_items, ecotypes, stats)
        if not z.items:
            stats['dep_empty'] += 1
            continue
        tol = DEPOSIT_SIMPLIFY_TOLERANCE
        ring = simplify_ring([(round(x), round(y)) for x, y in z.ring], tol)
        while len(ring) > 255:
            tol *= 1.5
            ring = simplify_ring(ring, tol)
        key = (z.continent, tuple((round(x), round(y)) for x, y in ring))
        zid = zones.key.get(key)
        if zid is None:
            zid = len(zones.zones)
            zones.key[key] = zid
            zones.zones.append((z.continent, [(round(x), round(y)) for x, y in ring]))
        z.zid = zid
        for name, maxq in z.items.items():
            records.setdefault((zid, maxq, z.mask), set()).add(name)
            dep_by_item[name].add(zid)
        stats['dep_zones_used'] += 1
    dep_names = sorted(dep_by_item)
    dep_idx = {n: i for i, n in enumerate(dep_names)}

    # mission places: the polygon goes into the zone table, the record keeps the server centre (bounding box, millimetres)
    place_records = []   # (name, zone id, cx, cy)
    seen_places = set()
    for c, name, pts in places:
        if name.lower() not in words and not name.lower().startswith('mission_'):
            continue
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        cx = int((min(xs) + max(xs)) * 1000.0 / 2.0)   # as zone_manager.cpp: sint32((minX + maxX) * 1000 / 2)
        cy = int((min(ys) + max(ys)) * 1000.0 / 2.0)
        if (c, name, cx, cy) in seen_places:
            continue
        seen_places.add((c, name, cx, cy))
        tol = PLACE_SIMPLIFY_TOLERANCE
        ring = simplify_ring([(round(x), round(y)) for x, y in pts], tol)
        while len(ring) > 255:
            tol *= 1.5
            ring = simplify_ring(ring, tol)
        if len(ring) < 3:
            continue
        key = (c, tuple(ring))
        zid = zones.key.get(key)
        if zid is None:
            zid = len(zones.zones)
            zones.key[key] = zid
            zones.zones.append((c, list(ring)))
        place_records.append((name, zid, cx, cy))
    place_records.sort()

    conts = sorted({c for c, _ in zones.zones})
    cidx = {c: i for i, c in enumerate(conts)}
    out = bytearray()
    out += b'MLZ3'
    out += bytes([len(conts)])
    for c in conts:
        out += pstr(c)
    out += struct.pack('<I', len(zones.zones))
    for c, ring in zones.zones:
        n = min(len(ring), 255)
        out += bytes([cidx[c], n])
        out += struct.pack('<ii', ring[0][0], ring[0][1])
        px, py = ring[0]
        for x, y in ring[1:n]:
            dx, dy = x - px, y - py
            assert -32768 <= dx < 32768 and -32768 <= dy < 32768, (c, ring)
            out += struct.pack('<hh', dx, dy)
            px, py = x, y
    out += struct.pack('<H', len(creatures))
    for code, level in creatures:
        zs = sorted(zones.creature_zones[code])
        out += pstr(code) + struct.pack('<HI', level, len(zs))
        prev = 0
        for z in zs:
            out += varint(z - prev)
            prev = z
    out += struct.pack('<H', len(items))
    for it in sorted(items):
        ids = sorted(items[it])
        out += pstr(it) + struct.pack('<H', len(ids))
        for i in ids:
            out += struct.pack('<H', i)
    out += struct.pack('<H', len(dep_names))
    for n in dep_names:
        out += pstr(n)
    out += struct.pack('<I', len(records))
    prev = 0
    for (zid, maxq, mask), names in sorted(records.items()):
        out += varint(zid - prev) + struct.pack('<HH', min(maxq, 65535), mask)
        prev = zid
        ids = sorted(dep_idx[n] for n in names)
        out += varint(len(ids))
        pi = 0
        for i in ids:
            out += varint(i - pi)
            pi = i
    out += struct.pack('<I', len(place_records))
    for name, zid, cx, cy in place_records:
        out += pstr(name.encode('ascii', 'replace').decode('ascii')[:255]) + struct.pack('<Iii', zid, cx, cy)
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, 'wb') as f:
        f.write(out)
    print('wrote %s: %d bytes; %d continents, %d zones (%d dyn cells, %d static groups), %d creatures, %d items'
          % (a.out, len(out), len(conts), len(zones.zones), stats['dyn_cells'], stats['static_groups'], len(creatures), len(items)))
    print('deposits: %d zones read, %d usable (%d disabled, %d not prospectable, %d without a material), %d records, %d forage materials; '
          '%d restricted by season/weather/time; %d without ecotype zone; item_parts used by %d; bad family entries %d; exact_mp_item of non forage sheets %d, unknown %d'
          % (stats['dep_zones'], stats['dep_zones_used'], stats['dep_disabled'], stats['dep_unusable'], stats['dep_empty'], len(records), len(dep_names),
             stats['dep_restricted'], stats['dep_no_ecotype'], stats['dep_item_parts'], stats['dep_bad_family'], stats['dep_exact_other'], stats['dep_exact_unknown']))
    print('mission places: %d records (%d class place zones read)' % (len(place_records), len(places)))
    forage_report(forage_items, dep_by_item, deposits, a.where)
    mission_forage_report(prim, cfg_files, skip_dirs, deposits)
    if unknown:
        print('creature codes without a sheet (%d): %s' % (len(unknown), ' '.join(sorted(unknown)[:40])))
    if a.report:
        dump(zones, creatures, items, conts)


def mission_forage_report(prim, cfg_files, skip_dirs, deposits):
    """the items of the forage steps of the missions (`forage : sheet quantity quality; ...`): is there a deposit zone
    that gives each of them at that quality?"""
    steps = defaultdict(set)    # (sheet, quality) -> mission files
    pat = re.compile(rb'<STRING>\s*forage\s*:\s*([^<]*)</STRING>')
    for d, dirs, files in os.walk(prim):
        rel = os.path.relpath(d, prim).replace(os.sep, '/').split('/')
        if rel[0].lower() in skip_dirs or rel[0].startswith('_'):
            continue
        for f in files:
            if f.lower() not in cfg_files:
                continue
            with open(os.path.join(d, f), 'rb') as fh:
                data = fh.read()
            for m in pat.finditer(data):
                for part in m.group(1).decode('ascii', 'replace').split(';'):
                    t = part.split()
                    if len(t) >= 3 and t[0].lower().startswith('m'):
                        try:
                            steps[(t[0].lower() + ('' if '.sitem' in t[0].lower() else '.sitem'), int(t[2]))].add(f)
                        except ValueError:
                            pass
    best = defaultdict(int)   # sheet -> best max quality of any zone
    for z in deposits:
        for n, q in z.items.items():
            best[n] = max(best[n], q)
    missing = sorted((n, q) for (n, q) in steps if best.get(n, -1) < q)
    print('forage steps of the missions: %d (item, quality) pairs; without any deposit zone at that quality: %d%s'
          % (len(steps), len(missing), (': ' + ', '.join('%s q%d' % (n[:-6], q) for n, q in missing[:60])) if missing else ''))


def forage_report(forage_items, dep_by_item, deposits, where):
    """families of forage materials that no usable deposit gives, and the --where listing"""
    fam_items = defaultdict(list)
    for n, it in forage_items.items():
        if n[5] == 'd':
            fam_items[(it['family'], it['family_label'])].append(n)
    dead = []
    for (f, label), names in sorted(fam_items.items()):
        given = [n for n in names if n in dep_by_item]
        if not given:
            dead.append('%d %s (%d items)' % (f, label, len(names)))
    print('forage families (%d) with no usable deposit at all: %s' % (len(dead), '; '.join(dead) or 'none'))
    for w in where:
        w = w.lower() if w.endswith('.sitem') else w.lower() + '.sitem'
        it = forage_items.get(w)
        print('== %s: family %s, ecosystem %s, energy %s, sheet max quality %s' % (w, it and it['family_label'], it and it['eco'], it and it['energy'], it and it['maxq']))
        for z in deposits:
            if w in z.items:
                xs = [p[0] for p in z.ring]
                ys = [p[1] for p in z.ring]
                print('   %-14s %-60s eco %-11s maxq %3d  %s  x %d..%d y %d..%d'
                      % (z.continent, z.name, z.eco, z.items[w], describe_mask(z.mask), min(xs), max(xs), min(ys), max(ys)))


def dump(zones, creatures, items, conts):
    # for tests: python gen_mission_loot_zones.py --report
    for it in sorted(items):
        if it.startswith('m0331ccid') and it.endswith('01.sitem'):
            print(it, sorted(creatures[i][0] + ':' + str(creatures[i][1]) for i in items[it]))


if __name__ == '__main__':
    main()
