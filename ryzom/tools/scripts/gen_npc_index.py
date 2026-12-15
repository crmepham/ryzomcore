#!/usr/bin/env python3
"""
Classic+: generate client/data/gamedev/npc_index.bin

For the map search box: find NPCs by name ("Lydix Deps") or by job ("barman") on any map of a continent.

Reads, in the leveldesign directory:
  - primitives/primitives.cfg : the primitives the shard loads (CONTINENT / MAP / FILE); events, _unpublished_ and
        files not listed are skipped
  - the listed primitives     : npc_bot points (class npc_bot), with their own position (meters)
  - translation/translated/bot_names.txt : bot name key -> displayed name (as the IOS / string manager does)

The bot name of a primitive is "<name key>$<title key>$" (the title part is optional). The name key is translated
through bot_names.txt, the title key (e.g. fct_barman) is NOT translated here: the client shows it in its own language
with the title words it already has (CStringManagerClient::getTitleLocalizedName). A bot_names translation of the form
"$gn_xxx$" is a title key too (generic names, e.g. Forager), stored as the title (such bots are dropped, see below).

Kept: bots with a real name (and their title, if any); dropped: bots without a translation of the name key (objects and
internal tags such as "canopy_tree"), generic bots that only have a title word ("$gn_xxx$": bandits, foragers), entries closer than 4 m to another one with the same name and title.

File format (little endian), see CNpcIndex in the client (group_map.cpp):
  u32  magic 'NPI1'
  u8   nContinents ; nContinents * (u8 len, bytes)
  u16  nTitles ; nTitles * (u8 len, bytes)  title keys (lowercase, e.g. fct_barman)
  u32  nNpcs ; per npc: u8 continent, u16 title (0xffff = none), i32 x, i32 y (meters), u8 len + name (UTF-8)

Usage: python gen_npc_index.py [--leveldesign E:/ryzomcore_next/leveldesign] [--out file] [--report [text]]
"""
import argparse
import os
import re
import struct
import sys
import xml.etree.ElementTree as ET
from collections import defaultdict

SKIP_CONTINENTS = {'events'}
MERGE_DIST = 4.0   # meters
# CONTINENT of primitives.cfg -> continent name of ryzom.world (the one of the client's maps)
WORLD_NAME = {'matis': 'lesfalaises', 'zorai': 'lepaysmalade', 'nexus': 'lecarrefour'}


def read_cfg(path):
    """[(continent, filename)] of the FILE lines directly inside the CONTINENT blocks"""
    out = []
    cont = None
    seen = set()
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.split('//')[0].strip().rstrip(',').strip()
            m = re.match(r'^"(CONTINENT|FILE)\s+(.+?)"$', line)
            if not m:
                continue
            if m.group(1) == 'CONTINENT':
                cont = m.group(2).strip()
            elif cont is not None and (cont, m.group(2)) not in seen:
                seen.add((cont, m.group(2)))
                out.append((cont, m.group(2).strip()))
    return out


def read_table(path, ncol):
    """tab separated translation file: rows of ncol columns (first row = header)"""
    rows = []
    with open(path, encoding='utf-8-sig', errors='replace') as f:
        next(f, None)
        for line in f:
            c = line.rstrip('\r\n').split('\t')
            if len(c) >= ncol:
                rows.append(c)
    return rows


def props(node):
    d = {}
    for p in node.findall('PROPERTY'):
        nm = p.find('NAME')
        st = p.find('STRING')
        if nm is not None and st is not None:
            d[nm.text] = st.text or ''
    return d


def walk_bots(node, out):
    for ch in node.findall('CHILD'):
        if ch.get('TYPE') == 'CPrimPoint':
            pr = props(ch)
            if pr.get('class') == 'npc_bot':
                pt = ch.find('PT')
                if pt is not None:
                    out.append((pr.get('name', ''), pr.get('sheet_client', ''), float(pt.get('X')), float(pt.get('Y'))))
                continue
        walk_bots(ch, out)


def pstr(s):
    b = s.encode('utf-8')
    assert len(b) < 256, s
    return bytes([len(b)]) + b


def main():
    ap = argparse.ArgumentParser()
    here = os.path.dirname(os.path.abspath(__file__))
    ap.add_argument('--leveldesign', default='E:/ryzomcore_next/leveldesign')
    ap.add_argument('--out', default=os.path.normpath(os.path.join(here, '../../client/data/gamedev/npc_index.bin')))
    ap.add_argument('--report', nargs='?', const='', default=None, metavar='FILTER',
                    help='list the entries (whose name or title contains FILTER, if given)')
    a = ap.parse_args()
    ld = a.leveldesign
    prim = os.path.join(ld, 'primitives')

    # bot names
    names = {}
    for c in read_table(os.path.join(ld, 'translation', 'translated', 'bot_names.txt'), 3):
        names.setdefault(c[1].strip().lower(), c[2].strip())
    titles_en = {}
    for c in read_table(os.path.join(ld, 'translation', 'translated', 'title_words_en.txt'), 3):
        titles_en[c[1].strip().lower()] = c[2].strip()

    # primitive files by name (the published ones)
    index = {}
    for d, dirs, files in os.walk(prim):
        dirs[:] = sorted(x for x in dirs if x.lower() != '_unpublished_')
        for f in sorted(files):
            if f.endswith('.primitive'):
                index.setdefault(f.lower(), os.path.join(d, f))

    stats = defaultdict(int)
    raw = []   # (continent, name, titlekey, x, y, file)
    done = set()
    missing = []
    for cont, fn in read_cfg(os.path.join(prim, 'primitives.cfg')):
        if cont.lower() in SKIP_CONTINENTS or fn.lower() in done:
            continue
        done.add(fn.lower())
        path = index.get(fn.lower())
        if path is None:
            missing.append(fn)
            continue
        try:
            root = ET.parse(path).getroot().find('ROOT_PRIMITIVE')
        except ET.ParseError:
            continue
        bots = []
        walk_bots(root, bots)
        for bname, sheet, x, y in bots:
            stats['bots'] += 1
            m = re.match(r'^([^$]*)(?:\$([^$]*)\$)?$', bname.strip())
            if not m:
                stats['odd_name'] += 1
                continue
            key, title = m.group(1).strip(), (m.group(2) or '').strip().lower()
            name = ''
            if key:
                tr = names.get(key.lower())
                if tr is None:
                    stats['no_translation'] += 1
                    continue
                m2 = re.match(r'^\$([^$]*)\$$', tr)
                if m2:                      # "$gn_xxx$": a generic name, a title word
                    if not title:
                        title = m2.group(1).strip().lower()
                    name = ''
                else:
                    name = tr
            if not name:                    # generic bots with a title word only (bandits, foragers ...): too many, no person
                stats['title_only'] += 1
                continue
            if title and title not in titles_en:
                stats['unknown_title'] += 1
                title = ''
            raw.append((WORLD_NAME.get(cont.lower(), cont.lower()), name, title, int(round(x)), int(round(y)), fn))

    # unique, merged: same continent / name / title within MERGE_DIST
    raw.sort(key=lambda r: (r[0], r[1].lower(), r[2], r[3], r[4]))
    kept = []
    for r in raw:
        dup = False
        for k in reversed(kept):
            if (k[0], k[1], k[2]) != (r[0], r[1], r[2]):
                break
            if abs(k[3] - r[3]) <= MERGE_DIST and abs(k[4] - r[4]) <= MERGE_DIST:
                dup = True
                break
        if dup:
            stats['merged'] += 1
        else:
            kept.append(r)

    conts = sorted({r[0] for r in kept})
    cidx = {c: i for i, c in enumerate(conts)}
    tkeys = sorted({r[2] for r in kept if r[2]})
    tidx = {t: i for i, t in enumerate(tkeys)}
    out = bytearray()
    out += b'NPI1'
    out += bytes([len(conts)])
    for c in conts:
        out += pstr(c)
    out += struct.pack('<H', len(tkeys))
    for t in tkeys:
        out += pstr(t)
    out += struct.pack('<I', len(kept))
    for c, name, title, x, y, _ in kept:
        out += struct.pack('<BHii', cidx[c], tidx[title] if title else 0xffff, x, y)
        out += pstr(name)
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, 'wb') as f:
        f.write(out)
    print('wrote %s: %d bytes; %d npcs (of %d bots; %s), %d continents, %d titles'
          % (a.out, len(out), len(kept), stats['bots'], ', '.join('%s %d' % (k, v) for k, v in sorted(stats.items()) if k != 'bots'),
             len(conts), len(tkeys)))
    for c in conts:
        print('  %-16s %d' % (c, sum(1 for r in kept if r[0] == c)))
    if missing:
        print('primitives listed but not found (%d): %s' % (len(missing), ' '.join(missing[:20])))
    if a.report is not None:
        f = a.report.lower()
        for c, name, title, x, y, fn in kept:
            disp = (name + ' ' + titles_en.get(title, '')).strip()
            if f in disp.lower() or f in title:
                print('%-14s %-40s %-18s %7d %7d  %s' % (c, name, title, x, y, fn))


if __name__ == '__main__':
    main()
