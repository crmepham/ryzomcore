#!/usr/bin/env python3
"""Classic+ armour dyeing: build armour_masks.bin, the file the client makes the dye colours U9..U32 from.

The client does not get 24 more baked variants of every armour texture: it recolours the installed beige variant
(_U2) at load time, with the user mask of the texture. This packs those masks, the statistics of each texture that
panoply_maker computes while baking, and the colour settings, into one file.

Sources (versioned, nothing is read from the pipeline):
  --database  the graphics database (holds stuff/<race>/agents/_textures/actors and .../actors/mask)
  --cfg       wt_dye_ld/workspace/common/characters_maps_hr: panoply_common.cfg (U1..U8) and panoply_dyes.cfg (U9..)
  --out       armour_masks.bin, to install next to characters.hlsbank (or anywhere in the client's search path)

File (little endian): "ADYE", u32 version, u32 nbColors, nbColors x 5 f32 (hue, lightness, saturation, luminosity,
contrast), u32 nbTextures, nbTextures x { u8 nameSize, name, u16 width, u16 height, f32 meanHue, u8 meanGrey,
u32 size, size bytes: zlib of the 8 bit mask, rows from the top }.
"""
import argparse
import glob
import os
import re
import struct
import sys
import zlib

import numpy as np
from PIL import Image

RACES = ['fyros', 'matis', 'tryker', 'zorai', 'generique']
PARAMS = ['hues', 'lightness', 'saturations', 'luminosities', 'constrasts']


def cfg_array(text, name):
    m = re.search(r'^\s*%s\s*=\s*\{(.*?)\}' % name, text, re.M | re.S)
    if not m:
        sys.exit('missing %s' % name)
    return [v.strip().strip('"') for v in m.group(1).split(',') if v.strip()]


def read_colors(cfg_dir):
    colors = []
    for name, prefix in (('panoply_common.cfg', 'user'), ('panoply_dyes.cfg', 'dye')):
        with open(os.path.join(cfg_dir, name), encoding='utf-8') as f:
            text = re.sub(r'//.*', '', f.read())
        ids = cfg_array(text, prefix + '_color_id')
        values = [[float(v) for v in cfg_array(text, prefix + '_' + p)] for p in PARAMS]
        for i, color_id in enumerate(ids):
            assert color_id == 'U%d' % (len(colors) + 1), color_id
            colors.append(tuple(v[i] for v in values))
    assert len(colors) == 32, len(colors)
    return colors


def texture_stats(source, mask):
    """Mean hue and mean grey of the masked pixels, as CColorModifier::evalBitmapStats has them."""
    rgb = source.astype(np.float64) / 255.0
    weight = mask.astype(np.float64) / 255.0
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    top, bottom = rgb.max(-1), rgb.min(-1)
    delta = top - bottom
    safe = np.where(delta == 0, 1, delta)
    hue = np.where(top == r, (g - b) / safe, np.where(top == g, 2 + (b - r) / safe, 4 + (r - g) / safe)) * 60.0
    hue %= 360.0
    chroma = weight * (delta > 0)
    angle = np.radians(hue)
    mean_hue = np.degrees(np.arctan2((chroma * np.sin(angle)).sum(), (chroma * np.cos(angle)).sum())) % 360.0
    grey = source[..., 0] * 0.299 + source[..., 1] * 0.587 + source[..., 2] * 0.114
    total = weight.sum()
    return float(mean_hue), int((grey * weight).sum() / total) if total else 0


def find_source(actors, name):
    for ext in ('.png', '.tga'):
        path = os.path.join(actors, name + ext)
        if os.path.exists(path):
            return path
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--database', required=True)
    parser.add_argument('--cfg', required=True)
    parser.add_argument('--out', required=True)
    args = parser.parse_args()

    colors = read_colors(args.cfg)
    textures = {}
    for race in RACES:
        actors = os.path.join(args.database, 'stuff', race, 'agents', '_textures', 'actors')
        for mask_path in sorted(glob.glob(os.path.join(actors, 'mask', '*_user.*'))):
            name = os.path.splitext(os.path.basename(mask_path))[0][:-len('_user')].lower()
            source_path = find_source(actors, name)
            if not source_path:
                print('no texture for mask', mask_path)
                continue
            source = Image.open(source_path).convert('RGB')
            mask = Image.open(mask_path).convert('L')
            if mask.size != source.size:
                print('size differs, skipped:', mask_path, mask.size, source.size)
                continue
            mask = np.asarray(mask)
            hue, grey = texture_stats(np.asarray(source), mask)
            textures[name] = (mask.shape[1], mask.shape[0], hue, grey, zlib.compress(mask.tobytes(), 9))

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, 'wb') as f:
        f.write(struct.pack('<4sII', b'ADYE', 1, len(colors)))
        for color in colors:
            f.write(struct.pack('<5f', *color))
        f.write(struct.pack('<I', len(textures)))
        for name, (width, height, hue, grey, data) in sorted(textures.items()):
            encoded = name.encode('ascii')
            f.write(struct.pack('<B', len(encoded)) + encoded)
            f.write(struct.pack('<HHfBI', width, height, hue, grey, len(data)))
            f.write(data)
    print('wrote %s: %d textures, %d bytes' % (args.out, len(textures), os.path.getsize(args.out)))


if __name__ == '__main__':
    main()
