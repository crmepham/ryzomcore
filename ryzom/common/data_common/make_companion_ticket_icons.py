#!/usr/bin/env python3
"""Update companion_ticket_icons.txt from the designer's ticket_map.json.

    make_companion_ticket_icons.py ticket_map.json [companion_ticket_icons.txt]

ticket_map.json: { "<wild creature sheet>.creature": "ticket_<race>_<look>" }  (".tga" is added when missing)

The line number of an entry is the index sent to the client, so existing lines keep their place: entries already in the
file only get their icon updated, new ones are appended (sorted), nothing is ever removed.
"""
import json
import os
import sys

MAX_ENTRIES = 1023


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    map_path = sys.argv[1]
    out_path = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "companion_ticket_icons.txt")

    with open(map_path, encoding="utf-8") as f:
        mapping = json.load(f)
    wanted = {}
    for sheet, icon in mapping.items():
        icon = icon.lower()
        if not icon.endswith(".tga"):
            icon += ".tga"
        wanted[sheet.lower()] = icon

    header, entries = [], []  # entries: [sheet, icon], in file order
    if os.path.exists(out_path):
        with open(out_path, encoding="utf-8") as f:
            for line in f:
                text = line.split("#")[0].split()
                if len(text) >= 2:
                    entries.append([text[0], text[1]])
                elif line.strip().startswith("#") and not entries:
                    header.append(line.rstrip("\n"))
    known = {e[0]: e for e in entries}
    for sheet, icon in wanted.items():
        if sheet in known:
            known[sheet][1] = icon
    for sheet in sorted(wanted):
        if sheet not in known:
            entries.append([sheet, wanted[sheet]])
    if len(entries) > MAX_ENTRIES:
        print("too many entries (%d, max %d)" % (len(entries), MAX_ENTRIES))
        return 1

    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        for line in header:
            f.write(line + "\n")
        for sheet, icon in entries:
            f.write("%s %s\n" % (sheet, icon))
    print("%d entries written to %s" % (len(entries), out_path))
    return 0


if __name__ == "__main__":
    sys.exit(main())
