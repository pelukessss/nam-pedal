// App state in localStorage, so the next visit from the same browser starts
// where the last one left off: the model library, the pedal presets as last
// read or edited, and the preview input. The parsed .nam JSON is not stored
// (large, and fetched again on restore); local files are in IndexedDB
// (files.ts).

import type { NamBlock, Preset } from './flash';
import { iconById } from './builtinIcons';
import type { PedalPresets } from './presets';
import { MAX_MODELS, MAX_MODELS_LEGACY, NAME_MAX, NAME_MAX_LEGACY, NUM_PEDAL_PRESETS, defaultPedalPresets, defaultPreset } from './presets';

const KEY = 'nam_pedal_app_v2';

export interface Stored {
  models: Preset[];
  selected: number;
  pedal: PedalPresets;
  /** The library matches the pedal's bank (written or read since the last change). */
  libraryOnPedal: boolean;
  /** DI input the preview plays, by URL. */
  previewInput: string | null;
}

const stripNam = (b: NamBlock | null): NamBlock | null => (b ? { ...b, namJson: null } : null);
export const stripModel = (p: Preset): Preset => ({ ...p, nam: stripNam(p.nam), nam2: stripNam(p.nam2) });

export function saveState(state: Stored): void {
  try {
    localStorage.setItem(KEY, JSON.stringify({ ...state, models: state.models.map(stripModel) }));
  } catch {
    // Storage full or disabled: the session still works, it just isn't remembered.
  }
}

/** Brings stored or imported presets back to 8 complete entries. */
export function normalizePedal(raw: Partial<PedalPresets> | undefined): PedalPresets {
  const out = defaultPedalPresets();
  if (!raw || typeof raw !== 'object') return out;
  if (raw.globals && typeof raw.globals === 'object') out.globals = { ...out.globals, ...raw.globals };
  if (Array.isArray(raw.presets)) {
    for (let i = 0; i < NUM_PEDAL_PRESETS; i++) {
      const p = raw.presets[i];
      if (p && typeof p === 'object') out.presets[i] = { ...defaultPreset(i), ...p };
    }
  }
  out.current = Number.isInteger(raw.current) ? Math.min(Math.max(0, raw.current!), NUM_PEDAL_PRESETS - 1) : 0;
  out.firmware = typeof raw.firmware === 'string' ? raw.firmware : null;
  // Saved before namemax: read from the pedal means firmware 0.6 and its 16.
  out.nameMax = Number.isInteger(raw.nameMax)
    ? Math.min(NAME_MAX, Math.max(1, raw.nameMax!))
    : out.firmware ? NAME_MAX_LEGACY : NAME_MAX;
  // Saved before maxmodels: read from the pedal means firmware before 0.18.
  out.maxModels = Number.isInteger(raw.maxModels)
    ? Math.min(MAX_MODELS, Math.max(1, raw.maxModels!))
    : out.firmware ? MAX_MODELS_LEGACY : MAX_MODELS;
  return out;
}

/** Picture of a stored entry: a built-in id, or firmware 0.7's `image` ("builtin:<id>"; photos are dropped). */
function storedIcon(p: Preset & { image?: unknown }): string | undefined {
  const id = typeof p.icon === 'string' ? p.icon : typeof p.image === 'string' && p.image.startsWith('builtin:') ? p.image.slice(8) : undefined;
  return iconById(id)?.id;
}

export function normalizeModels(raw: unknown): Preset[] {
  if (!Array.isArray(raw)) return [];
  return raw
    .filter((p): p is Preset => !!p && typeof p === 'object')
    .slice(0, MAX_MODELS)
    .map((p) =>
      stripModel({
        nam: p.nam ?? null,
        nam2: p.nam2 ?? null,
        ir: p.ir ?? null,
        name: typeof p.name === 'string' ? p.name : '',
        icon: storedIcon(p),
        iconMode: p.iconMode === 'auto' || p.iconMode === 'manual' ? p.iconMode : undefined,
      }),
    );
}

export function loadState(): Stored | null {
  try {
    const raw = localStorage.getItem(KEY);
    if (!raw) return null;
    const stored = JSON.parse(raw) as Partial<Stored>;
    const models = normalizeModels(stored.models);
    const selected = Number.isInteger(stored.selected) ? Math.min(Math.max(0, stored.selected!), Math.max(0, models.length - 1)) : 0;
    return {
      models,
      selected,
      pedal: normalizePedal(stored.pedal),
      libraryOnPedal: stored.libraryOnPedal === true,
      previewInput: typeof stored.previewInput === 'string' ? stored.previewInput : null,
    };
  } catch {
    return null;
  }
}
