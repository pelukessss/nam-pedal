#!/usr/bin/env python3
"""
make_icons.py — model pictures for the PLAY screen, from the app's drawings.

The app draws each picture as SVG (app/src/lib/builtinIcons.ts). This script
renders them at 96x96 in Chromium, the same way the app's preview does,
reduces each to 256 colours and writes model_icons.cpp: per picture an RGB565
palette and one byte per pixel, about 9.7 KB each in the firmware. The bank
names a picture by its number (BuiltinIcon.num); the firmware decodes the
ones the library uses into SDRAM at boot.

Needs Node 22 or later (TypeScript type stripping), Playwright with its
Chromium, and Pillow:

  python3 tools/make_icons.py            # writes model_icons.cpp
  python3 tools/make_icons.py --png DIR  # also saves the 96x96 renders
"""

import argparse
import base64
import io
import json
import os
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'app', 'src', 'lib', 'builtinIcons.ts')
OUT = os.path.join(ROOT, 'model_icons.cpp')
SIZE = 96  # Ui::kIconSize

RENDER = r'''
import { createRequire } from 'node:module';
import { pathToFileURL } from 'node:url';
const require = createRequire(import.meta.url);
const { chromium } = require('playwright');
const { BUILTIN_ICONS, builtinUrl } = await import(pathToFileURL(process.argv[2]).href);
const size = Number(process.argv[3]);
const browser = await chromium.launch();
const page = await browser.newPage();
const out = [];
for (const icon of BUILTIN_ICONS) {
  const png = await page.evaluate(async ({ url, size }) => {
    const img = new Image();
    img.src = url;
    await img.decode();
    const c = document.createElement('canvas');
    c.width = c.height = size;
    const ctx = c.getContext('2d');
    ctx.imageSmoothingEnabled = true;
    ctx.imageSmoothingQuality = 'high';
    ctx.drawImage(img, 0, 0, size, size);
    return c.toDataURL('image/png');
  }, { url: builtinUrl(icon), size });
  out.push({ num: icon.num, id: icon.id, label: icon.label, png: png.split(',')[1] });
}
await browser.close();
console.log(JSON.stringify(out));
'''


def render():
    with tempfile.TemporaryDirectory() as tmp:
        script = os.path.join(tmp, 'render.mjs')
        with open(script, 'w') as f:
            f.write(RENDER)
        # NODE_PATH lets the script find a global Playwright.
        env = dict(os.environ)
        try:
            root = subprocess.run(['npm', 'root', '-g'], capture_output=True, text=True).stdout.strip()
            env['NODE_PATH'] = os.pathsep.join(filter(None, [env.get('NODE_PATH'), root]))
        except OSError:
            pass
        res = subprocess.run(['node', '--experimental-strip-types', '--no-warnings', script, SRC, str(SIZE)],
                             capture_output=True, text=True, env=env, cwd=tmp)
        if res.returncode != 0:
            sys.exit(f'error: rendering failed:\n{res.stderr}')
        return json.loads(res.stdout)


def to565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def c_bytes(data, per_line=24):
    return ',\n'.join('    ' + ', '.join(f'{v}' for v in data[i:i + per_line])
                      for i in range(0, len(data), per_line))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--png', metavar='DIR', help='also save the renders as PNG')
    args = ap.parse_args()

    icons = render()
    nums = [i['num'] for i in icons]
    if len(set(nums)) != len(nums) or min(nums) < 1 or max(nums) > 255:
        sys.exit('error: picture numbers must be unique, 1..255')

    parts, table = [], []
    for icon in icons:
        im = Image.open(io.BytesIO(base64.b64decode(icon['png']))).convert('RGB')
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            im.save(os.path.join(args.png, f"{icon['num']:02d}_{icon['id']}.png"))
        # The screen is RGB565: reduce to it first, then to 256 colours.
        px = [(r & 0xF8, g & 0xFC, b & 0xF8) for r, g, b in im.get_flattened_data()]
        im.putdata(px)
        q = im.quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        pal = (q.getpalette() + [0] * 768)[:768]
        n = len(set(q.get_flattened_data()))
        palette = [to565(pal[3 * k], pal[3 * k + 1], pal[3 * k + 2]) for k in range(256)]
        name = icon['id'].replace('-', '_')
        parts.append(f"// {icon['num']}: {icon['label']} ({n} colours)\n"
                     f'static const uint16_t {name}_pal[256] = {{\n{c_bytes(palette, 12)}}};\n'
                     f'static const uint8_t {name}_px[{SIZE * SIZE}] = {{\n{c_bytes(list(q.get_flattened_data()))}}};\n')
        table.append(f"    {{{icon['num']}, {name}_pal, {name}_px}},")

    with open(OUT, 'w') as f:
        f.write('// Model pictures for the PLAY screen, 96x96, 256 colours each.\n'
                '// Made by tools/make_icons.py from app/src/lib/builtinIcons.ts: do not edit.\n\n'
                '#include "model_icons.h"\n\nnamespace t3k_pedal {\n\n')
        f.write('\n'.join(parts))
        f.write(f'\nconst ModelIcon kModelIcons[] = {{\n' + '\n'.join(table) + '\n};\n'
                'const int kNumModelIcons = sizeof(kModelIcons) / sizeof(kModelIcons[0]);\n\n'
                '} // namespace t3k_pedal\n')
    print(f'wrote {len(icons)} pictures to {os.path.relpath(OUT, ROOT)}')


if __name__ == '__main__':
    main()
