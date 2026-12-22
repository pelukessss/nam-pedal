// The pedal's 8 presets and global settings, as the firmware keeps them in
// flash (ui.h Preset / Globals), and the text lines the firmware reads and
// writes over USB serial (preset_io.h):
//
//   'P'  ->  T3K-PRESETS-BEGIN
//            version=1 presets=8 current=3 models=5 fw=0.18 namemax=24 maxmodels=64
//            global master=0 incal=0 bright=80 byp=0 ch=2 ccb=80 ccc=81 pc=1 out=1
//            preset n=1 k1=123 k2=456 color=0 m1=0 m2=3 ... name=<hex Latin-1>
//            T3K-PRESETS-END
//   '#BEGIN' / '#G ...' / '#P n=1 ...' / '#END'  ->  T3K-WRITE-OK | T3K-WRITE-ERR <reason>
//
// A preset names each channel's model by key (modelKey of the bank entry's two
// model ids) and by index: the firmware uses the key when the bank has it, so
// presets follow their models when the library is reordered.

export const NUM_PEDAL_PRESETS = 8;
/** Longest preset name, firmware 0.7 on (namemax in the dump header). */
export const NAME_MAX = 24;
/** Models the pedal's library holds, firmware 0.18 on (preset_io::kMaxModels, maxmodels in the dump header). */
export const MAX_MODELS = 64;
/** Models earlier firmware reads: its dump has no maxmodels, and it ignores the entries past these. */
export const MAX_MODELS_LEGACY = 16;
/** Longest name firmware 0.6 takes: its dump has no namemax, and it refuses longer ones. */
export const NAME_MAX_LEGACY = 16;

export const COLORS = [
  { name: 'Verde', css: '#2fd36b' },
  { name: 'Blu', css: '#4aa8ff' },
  { name: 'Ambra', css: '#f0b44a' },
  { name: 'Rosso', css: '#ff4d4d' },
  { name: 'Viola', css: '#b07cff' },
  { name: 'Turchese', css: '#3fd6c8' },
  { name: 'Bianco', css: '#eef3ee' },
] as const;

/** One numeric field, with the range the firmware accepts (preset_io.cpp). */
export interface Field<K extends string> {
  key: K;
  label: string;
  min: number;
  max: number;
  step?: number;
  unit?: string;
  /** Labels for a small set of values (on/off, choices). */
  options?: string[];
}

export const PRESET_FIELDS = [
  { key: 'gain', label: 'Gain', min: -20, max: 20, unit: 'dB' },
  { key: 'vol', label: 'Volume', min: -30, max: 6, unit: 'dB' },
  { key: 'lvl2', label: 'Livello CH 2', min: -12, max: 12, unit: 'dB' },
  { key: 'trim', label: 'Ingresso', min: -12, max: 12, unit: 'dB' },
  { key: 'eq', label: 'EQ', min: 0, max: 1, options: ['OFF', 'ON'] },
  { key: 'bass', label: 'Bassi', min: -12, max: 12, unit: 'dB' },
  { key: 'mid', label: 'Medi', min: -12, max: 12, unit: 'dB' },
  { key: 'treb', label: 'Alti', min: -12, max: 12, unit: 'dB' },
  { key: 'gate', label: 'Gate', min: 0, max: 1, options: ['OFF', 'ON'] },
  { key: 'thr', label: 'Soglia', min: -100, max: -20, step: 2, unit: 'dB' },
  { key: 'att', label: 'Attack', min: 1, max: 200, unit: 'ms' },
  { key: 'rel', label: 'Rilascio', min: 5, max: 500, step: 5, unit: 'ms' },
  { key: 'hys', label: 'Isteresi', min: 0, max: 20, unit: 'dB' },
  { key: 'src', label: 'Misura', min: 0, max: 1, options: ['Ingresso', 'Blocco'] },
] as const satisfies readonly Field<string>[];

export const GLOBAL_FIELDS = [
  { key: 'master', label: 'Volume master', min: -30, max: 6, unit: 'dB' },
  { key: 'incal', label: 'Ingresso (calibrazione)', min: -12, max: 12, unit: 'dB' },
  { key: 'bright', label: 'Luminosità', min: 10, max: 100, step: 10, unit: '%' },
  { key: 'byp', label: 'Bypass', min: 0, max: 1, options: ['Cornice', 'Tutto schermo'] },
  { key: 'ch', label: 'Canale MIDI', min: 1, max: 16 },
  { key: 'ccb', label: 'CC bypass', min: 0, max: 127 },
  { key: 'ccc', label: 'CC canale', min: 0, max: 127 },
  { key: 'pc', label: 'Program Change', min: 0, max: 1, options: ['No', 'Sì'] },
  { key: 'out', label: 'MIDI OUT', min: 0, max: 2, options: ['Spento', 'PC al cambio preset', 'THRU'] },
] as const satisfies readonly Field<string>[];

export type PresetFieldKey = (typeof PRESET_FIELDS)[number]['key'];
export type GlobalFieldKey = (typeof GLOBAL_FIELDS)[number]['key'];

export interface PedalPreset extends Record<PresetFieldKey, number> {
  name: string;
  color: number;
  /** Model of CH 1 and CH 2: key of the library entry (0 = by index only) and its index. */
  k1: number;
  k2: number;
  m1: number;
  m2: number;
}
export type PedalGlobals = Record<GlobalFieldKey, number>;

export interface PedalPresets {
  presets: PedalPreset[];
  globals: PedalGlobals;
  /** 0-based preset loaded on the pedal when read. */
  current: number;
  /** Firmware version from the last read; null when these presets never came from the pedal. */
  firmware: string | null;
  /** Longest name the pedal takes: NAME_MAX, or NAME_MAX_LEGACY when read from firmware 0.6. */
  nameMax: number;
  /** Models the pedal reads: MAX_MODELS, or MAX_MODELS_LEGACY when read from firmware before 0.18. */
  maxModels: number;
}

/** A new preset with the spec's initial values (ui.cpp Preset::Default). */
export function defaultPreset(i: number): PedalPreset {
  return {
    name: `Preset ${i + 1}`,
    color: i % COLORS.length,
    k1: 0, k2: 0, m1: 0, m2: 0,
    gain: 0, vol: 0, lvl2: 0, trim: 0,
    eq: 1, bass: 0, mid: 0, treb: 0,
    gate: 1, thr: -60, att: 10, rel: 120, hys: 12, src: 0,
  };
}

export const defaultGlobals = (): PedalGlobals => ({
  master: 0, incal: 0, bright: 80, byp: 0, ch: 1, ccb: 80, ccc: 81, pc: 1, out: 1,
});

export const defaultPedalPresets = (): PedalPresets => ({
  presets: Array.from({ length: NUM_PEDAL_PRESETS }, (_, i) => defaultPreset(i)),
  globals: defaultGlobals(),
  current: 0,
  firmware: null,
  nameMax: NAME_MAX,
  maxModels: MAX_MODELS,
});

/**
 * Identity of a bank entry from its block 1 and block 2 model ids: FNV-1a over
 * the two u32 little-endian, never 0 unless both ids are 0. Same as
 * preset_io::ModelKey in the firmware.
 */
export function modelKey(namId: number, block2Id: number): number {
  if (!namId && !block2Id) return 0;
  let h = 2166136261;
  for (const id of [namId >>> 0, block2Id >>> 0]) {
    for (let b = 0; b < 4; b++) {
      h ^= (id >>> (8 * b)) & 0xff;
      h = Math.imul(h, 16777619) >>> 0;
    }
  }
  return h || 1;
}

// ─── Names: the pedal's character set, Latin-1, hex on the wire ──────────────

/** Characters the pedal's name editor offers (ui.cpp kChars). */
const NAME_CHARS = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789àèéìòù-.'&/+#";

/** The name as the pedal can show it: its characters only, at most max (24, or 16 for firmware 0.6). */
export function cleanName(name: string, max: number = NAME_MAX): string {
  return [...name]
    .map((c) => (NAME_CHARS.includes(c) ? c : NAME_CHARS.includes(c.normalize('NFC')) ? c.normalize('NFC') : ' '))
    .join('')
    .slice(0, max);
}

const nameToHex = (name: string, max: number) =>
  [...cleanName(name, max).trimEnd()].map((c) => c.charCodeAt(0).toString(16).padStart(2, '0')).join('');

const hexToName = (hex: string) => {
  let s = '';
  for (let i = 0; i + 1 < hex.length; i += 2) s += String.fromCharCode(parseInt(hex.slice(i, i + 2), 16));
  return s;
};

// ─── Wire format ─────────────────────────────────────────────────────────────

export const PRESETS_BEGIN = 'T3K-PRESETS-BEGIN';
export const PRESETS_END = 'T3K-PRESETS-END';

const fieldsOf = (line: string) => {
  const map = new Map<string, string>();
  for (const kv of line.trim().split(/\s+/)) {
    const eq = kv.indexOf('=');
    if (eq > 0) map.set(kv.slice(0, eq), kv.slice(eq + 1));
  }
  return map;
};
const num = (map: Map<string, string>, key: string, fallback: number) => {
  const v = parseInt(map.get(key) ?? '', 10);
  return Number.isFinite(v) ? v : fallback;
};

export function parsePresetDump(text: string): PedalPresets {
  const start = text.indexOf(PRESETS_BEGIN);
  const end = text.indexOf(PRESETS_END, start + PRESETS_BEGIN.length);
  if (start < 0 || end < 0) throw new Error('Nessun elenco di preset nella risposta del pedale.');
  const out = defaultPedalPresets();
  for (const line of text.slice(start + PRESETS_BEGIN.length, end).split(/\r?\n/)) {
    const f = fieldsOf(line);
    if (line.startsWith('version=')) {
      out.current = Math.max(0, num(f, 'current', 1) - 1);
      out.firmware = f.get('fw') ?? null;
      out.nameMax = Math.min(NAME_MAX, Math.max(1, num(f, 'namemax', NAME_MAX_LEGACY)));
      out.maxModels = Math.min(MAX_MODELS, Math.max(1, num(f, 'maxmodels', MAX_MODELS_LEGACY)));
    } else if (line.startsWith('global ')) {
      for (const { key } of GLOBAL_FIELDS) out.globals[key] = num(f, key, out.globals[key]);
    } else if (line.startsWith('preset ')) {
      const i = num(f, 'n', 0) - 1;
      if (i < 0 || i >= NUM_PEDAL_PRESETS) continue;
      const p = out.presets[i];
      for (const key of ['color', 'k1', 'k2', 'm1', 'm2'] as const) p[key] = num(f, key, p[key]);
      for (const { key } of PRESET_FIELDS) p[key] = num(f, key, p[key]);
      p.name = hexToName(f.get('name') ?? '');
    }
  }
  return out;
}

const clamp = (v: number, f: Field<string>) => Math.min(f.max, Math.max(f.min, Math.round(v)));

/** The '#' lines that write all presets and globals; the firmware applies them at #END. */
export function presetWriteLines(data: PedalPresets): string[] {
  const g = GLOBAL_FIELDS.map((f) => `${f.key}=${clamp(data.globals[f.key], f)}`).join(' ');
  const lines = ['#BEGIN', `#G ${g}`];
  data.presets.forEach((p, i) => {
    const fields = PRESET_FIELDS.map((f) => `${f.key}=${clamp(p[f.key], f)}`).join(' ');
    // k after m: an index sent alone drops the old key on the pedal.
    lines.push(
      `#P n=${i + 1} color=${Math.min(COLORS.length - 1, Math.max(0, p.color))} m1=${p.m1} m2=${p.m2} ` +
        `k1=${p.k1 >>> 0} k2=${p.k2 >>> 0} ${fields} name=${nameToHex(p.name, data.nameMax)}`,
    );
  });
  lines.push('#END');
  return lines;
}

// ─── MIDI map for the Helix ──────────────────────────────────────────────────

/**
 * Program Change that selects a preset and channel. The proposal of 17/12/2026
 * in the project document: PC 0-63 = preset n + 1 on CH 1, PC 64-127 = preset
 * n - 63 on CH 2. Firmware 0.6 still takes only PC 0-7 (CH 1).
 */
export const programFor = (preset: number, channel: 0 | 1) => preset + (channel ? 64 : 0);
