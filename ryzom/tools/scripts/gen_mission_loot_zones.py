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

Quality rule (EGS): a quartered / auto-quartered raw material gets the XPLevel of the creature sheet as quality
(entities_game_service/player_manager/character.cpp harvestCorpseResult -> setDispQuality(form->getXPLevel()),
progression/progression_pve.cpp itemLevel = getXPLevel() checked by getMatchingMissionLootRequirements:
"itemLevel < itemRequirement.Quality" = too low). So a creature serves an item of quality Q when XPLevel >= Q.

File format (little endian), see CMissionLootZones in the client (group_map.cpp):
  u32  magic 'MLZ1'
  u8   nContinents ; nContinents * (u8 len, bytes)
  u32  nZones ; per zone: u8 continent, u8 nPts, i32 x0, i32 y0 (meters), (nPts-1) * (i16 dx, i16 dy) from the previous point
  u16  nCreatures ; per creature: u8 len + sheet name (without .creature), u16 XPLevel, u32 nZones, nZones * varint(delta of the sorted zone ids)
  u16  nItems ; per item: u8 len + sheet name (with .sitem), u16 n, n * u16 creature id

Usage: python gen_mission_loot_zones.py [--leveldesign E:/ryzomcore_next/leveldesign] [--out file] [--report]
"""
import argparse
import math
import os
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
    a = ap.parse_args()
    ld = a.leveldesign

    sheets = Sheets([os.path.join(ld, 'game_elem', 'creature')])
    prim = os.path.join(ld, 'primitives')
    zones = Zones()
    stats = defaultdict(int)
    skip_dirs = {'_unpublished_', 'events', 'storyline', 'r2', 'test', 'indoors'}
    for top in sorted(os.listdir(prim)):
        tp = os.path.join(prim, top)
        if not os.path.isdir(tp) or top.lower() in skip_dirs or top.startswith('_'):
            continue
        # static fauna files name no continent: the one of the dynamic file of the same directory, else the folder
        for d, _, files in os.walk(tp):
            dyn = [f for f in files if f.lower().startswith('dynfauna') and f.endswith('.primitive')]
            sta = [f for f in files if f.lower().startswith('staticfauna') and f.endswith('.primitive')]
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

    conts = sorted({c for c, _ in zones.zones})
    cidx = {c: i for i, c in enumerate(conts)}
    out = bytearray()
    out += b'MLZ1'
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
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, 'wb') as f:
        f.write(out)
    print('wrote %s: %d bytes; %d continents, %d zones (%d dyn cells, %d static groups), %d creatures, %d items'
          % (a.out, len(out), len(conts), len(zones.zones), stats['dyn_cells'], stats['static_groups'], len(creatures), len(items)))
    if unknown:
        print('creature codes without a sheet (%d): %s' % (len(unknown), ' '.join(sorted(unknown)[:40])))
    if a.report:
        dump(zones, creatures, items, conts)


def dump(zones, creatures, items, conts):
    # for tests: python gen_mission_loot_zones.py --report
    for it in sorted(items):
        if it.startswith('m0331ccid') and it.endswith('01.sitem'):
            print(it, sorted(creatures[i][0] + ':' + str(creatures[i][1]) for i in items[it]))


if __name__ == '__main__':
    main()
