// Model pictures for the pedal's PLAY screen: 96x96 RGB565, shown beside the
// preset name (ui.cpp RenderPlay). Made in the browser: the picture is
// cropped to its centre square, scaled down on a canvas and packed into the
// bank (bank.ts, icon table) with the models.
//
// A library entry's `image` picks the source:
//   undefined  the first picture of block 1's TONE3000 tone (the default)
//   null       no picture
//   builtin:id one of the app's own pictures (builtinIcons.ts)
//   string     a picture from the computer, already scaled, as a PNG data URL

import type { Preset } from './flash';
import { builtinById, builtinUrl, isBuiltin } from './builtinIcons';

export const ICON_SIZE = 96; // must match Ui::kIconSize in ui.h

/** Where the entry's picture comes from, or null for none. */
export function iconSource(p: Preset): string | null {
  if (p.image === null) return null;
  if (p.image && isBuiltin(p.image)) {
    const icon = builtinById(p.image);
    return icon ? builtinUrl(icon) : null;
  }
  return p.image ?? p.nam?.tone.images?.[0] ?? null;
}

function loadImage(src: string): Promise<HTMLImageElement> {
  return new Promise((resolve, reject) => {
    const img = new Image();
    // TONE3000 serves its pictures with CORS headers (the app's COEP already
    // needs them), so the canvas stays readable.
    img.crossOrigin = 'anonymous';
    img.onload = () => resolve(img);
    img.onerror = () => reject(new Error('immagine non leggibile'));
    img.src = src;
  });
}

/** The picture cropped to its centre square and scaled to 96x96. */
async function drawIcon(src: string | Blob): Promise<HTMLCanvasElement> {
  const url = typeof src === 'string' ? src : URL.createObjectURL(src);
  try {
    const img = await loadImage(url);
    const side = Math.min(img.naturalWidth, img.naturalHeight);
    if (!side) throw new Error('immagine vuota');
    const canvas = document.createElement('canvas');
    canvas.width = canvas.height = ICON_SIZE;
    const ctx = canvas.getContext('2d')!;
    ctx.imageSmoothingEnabled = true;
    ctx.imageSmoothingQuality = 'high';
    ctx.drawImage(img, (img.naturalWidth - side) / 2, (img.naturalHeight - side) / 2, side, side, 0, 0, ICON_SIZE, ICON_SIZE);
    return canvas;
  } finally {
    if (typeof src !== 'string') URL.revokeObjectURL(url);
  }
}

/** A picture from the computer, ready to store with the entry. */
export const fileToIcon = async (file: Blob): Promise<string> => (await drawIcon(file)).toDataURL('image/png');

/** 96x96 PNG data URL of the entry's picture as the pedal will show it, or null. */
export async function iconPreview(p: Preset): Promise<string | null> {
  const src = iconSource(p);
  return src ? (await drawIcon(src)).toDataURL('image/png') : null;
}

/** The entry's picture as the bank stores it: RGB565, u16 little-endian, rows top down. */
export async function iconRgb565(p: Preset): Promise<Uint8Array | null> {
  const src = iconSource(p);
  if (!src) return null;
  const canvas = await drawIcon(src);
  const rgba = canvas.getContext('2d')!.getImageData(0, 0, ICON_SIZE, ICON_SIZE).data;
  const out = new Uint8Array(ICON_SIZE * ICON_SIZE * 2);
  const view = new DataView(out.buffer);
  for (let i = 0; i < ICON_SIZE * ICON_SIZE; i++) {
    // Transparent pixels over black, like the screen behind them.
    const a = rgba[i * 4 + 3] / 255;
    const r = rgba[i * 4] * a, g = rgba[i * 4 + 1] * a, b = rgba[i * 4 + 2] * a;
    view.setUint16(i * 2, ((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3), true);
  }
  return out;
}
