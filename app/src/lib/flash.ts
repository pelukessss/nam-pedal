// Model library -> .namb conversion -> bank image -> DfuSe write to QSPI.
//
// In this pedal the TONE3000 bank holds the model library: each entry is a
// chain (NAM, NAM -> NAM or NAM -> IR) that the pedal's presets pick as CH 1
// or CH 2. The presets themselves live elsewhere in flash (see presets.ts).

import { convertNamToNamb, PEDAL_WEIGHT_COUNT } from './namb';
import { buildBank, decodeWavChannel0At48k, processIr, MODEL_BANK_ADDR, MODEL_BANK_MAX_SIZE } from './bank';
import type { BankPreset, CaptureText } from './bank';
import { CHAIN_AMP, CHAIN_AMP_CAB, CHAIN_IR, CHAIN_PEDAL, CHAIN_PREAMP, CHAIN_UNKNOWN, chainHasCab } from './bank';
import { DfuDevice } from './webdfu';
import type { FlashProgress } from './webdfu';
import type { Model, Tone } from '../types';
import { modelKey } from './presets';
import { iconById } from './builtinIcons';

// A chain block: a tone with its selectable models and the active one.
export interface Block {
  tone: Tone;
  models: Model[];
  model: Model;
}

// NAM block carries the parsed .nam once validated; null while checking.
export interface NamBlock extends Block {
  namJson: unknown | null;
}

// Preset chain: A2-Lite NAM on block 1; block 2 is a second A2-Lite NAM or a
// cab IR (mutually exclusive — setting one clears the other).
export interface Preset {
  nam: NamBlock | null;
  nam2: NamBlock | null;
  ir: Block | null;
  /** Name in the bank and on the pedal's Canali page; empty = block 1's model name. */
  name?: string;
  /** Picture for PLAY: id of one of the built-in pictures (builtinIcons.ts); absent = none. */
  icon?: string;
  /**
   * 'auto': the picture follows the icon rules (iconRules.ts); 'manual':
   * chosen by hand, kept as is (none included). Absent: auto until a picture
   * is set, so entries from before the rules keep theirs.
   */
  iconMode?: 'auto' | 'manual';
}
export type BlockKind = 'nam' | 'nam2' | 'ir';
export type NamKind = 'nam' | 'nam2';
export const isNamKind = (kind: BlockKind): kind is NamKind => kind !== 'ir';
/** Chain position: slot 1 holds `nam`; slot 2 holds `nam2` or `ir`. */
export type Slot = 1 | 2;
/** The block currently filling a slot, if any. */
export const slotKind = (p: Preset, slot: Slot): BlockKind | null =>
  slot === 1 ? (p.nam && 'nam') : p.nam2 ? 'nam2' : p.ir ? 'ir' : null;

// The firmware reads up to 16 bank entries (kMaxModels in t3k_pedal.cpp).
export const MAX_MODELS = 16;
export const emptyModel = (): Preset => ({ nam: null, nam2: null, ir: null, name: '' });

/** Name the bank stores for an entry (31 ASCII characters at most). */
export const entryName = (p: Preset) => (p.name?.trim() || p.nam?.model.name || '').slice(0, 31);
/** Identity of an entry, as the firmware computes it from the bank (preset_io::ModelKey). */
export const entryKey = (p: Preset) => modelKey(p.nam?.model.id ?? 0, (p.nam2 ?? p.ir)?.model.id ?? 0);
const namReady = (b: NamBlock | null) => b?.namJson != null;
export const isReady = (p: Preset) => namReady(p.nam) && (p.nam2 === null || namReady(p.nam2));

export const isNamFile = (m: Model) => m.model_url.toLowerCase().endsWith('.nam');
export const isIrFile = (m: Model) => m.model_url.toLowerCase().endsWith('.wav');

/** Parse and convert a .nam so incompatible models are rejected before staging. */
export function analyzeNamFile(text: string): { namJson: unknown; numWeights: number; architecture: string } {
  const namJson = JSON.parse(text);
  const { numWeights, architecture } = convertNamToNamb(namJson);
  return { namJson, numWeights, architecture };
}

export const isPedalCompatible = (numWeights: number) => numWeights === PEDAL_WEIGHT_COUNT;

/**
 * Make, model and author of one block for the pedal's "Capture" page: the
 * .nam metadata first (what the capture says about itself), then TONE3000's
 * tone (makes, title, uploader). An IR has only the tone.
 */
export function captureText(block: Block | NamBlock | null): CaptureText | null {
  if (!block) return null;
  const s = (v: unknown) => (typeof v === 'string' ? v.trim() : '');
  const json = 'namJson' in block ? (block.namJson as { metadata?: Record<string, unknown> } | null) : null;
  const meta = json && typeof json === 'object' && json.metadata && typeof json.metadata === 'object' ? json.metadata : {};
  const tone = block.tone as Tone & { makes?: { name?: unknown }[] };
  const makes = Array.isArray(tone.makes) ? tone.makes.map((m) => s(m?.name)).filter(Boolean) : [];
  return {
    make: s(meta.gear_make) || makes[0] || '',
    model: s(meta.gear_model) || s(tone.title) || s(block.model?.name),
    author: s(meta.modeled_by) || s(tone.user?.username),
    type: chainType(block),
  };
}

// .nam gear_type (written by the trainer) and TONE3000's gear, as CHAIN_*.
const NAM_CHAIN: Record<string, number> = {
  amp: CHAIN_AMP,
  pedal_amp: CHAIN_AMP,
  amp_cab: CHAIN_AMP_CAB,
  amp_pedal_cab: CHAIN_AMP_CAB,
  pedal: CHAIN_PEDAL,
  preamp: CHAIN_PREAMP,
  studio: CHAIN_PREAMP,
};
const T3K_CHAIN: Record<string, number> = {
  amp: CHAIN_AMP,
  'full-rig': CHAIN_AMP_CAB,
  pedal: CHAIN_PEDAL,
  outboard: CHAIN_PREAMP,
  ir: CHAIN_IR,
};

/**
 * What a block captures, CHAIN_*: the .nam's gear_type first, then the
 * TONE3000 tone's gear (a file from the computer has a made-up tone: its gear
 * says nothing, except that a .wav is an IR).
 */
export function chainType(block: Block | NamBlock | null): number {
  if (!block) return CHAIN_UNKNOWN;
  if (!('namJson' in block)) return CHAIN_IR;
  const json = block.namJson as { metadata?: { gear_type?: unknown } } | null;
  const g = json && typeof json === 'object' ? json.metadata?.gear_type : undefined;
  if (typeof g === 'string' && g in NAM_CHAIN) return NAM_CHAIN[g];
  return block.tone.id ? T3K_CHAIN[block.tone.gear] ?? CHAIN_UNKNOWN : CHAIN_UNKNOWN;
}

/** The chain has two cabs: an amp+cab capture followed by a cab IR or another amp+cab. */
export function doubleCab(p: Preset): boolean {
  const types = [chainType(p.nam), chainType(p.nam2 ?? p.ir)];
  return types.filter(chainHasCab).length >= 2;
}

export async function buildBankImage(
  presets: Preset[],
  fetchFile: (modelUrl: string) => Promise<ArrayBuffer>,
): Promise<Uint8Array> {
  if (presets.length === 0) throw new Error('La libreria è vuota.');
  if (presets.length > MAX_MODELS) throw new Error(`Al massimo ${MAX_MODELS} modelli.`);
  const notReady = presets.findIndex((p) => !isReady(p));
  if (notReady >= 0) throw new Error(`Il modello ${notReady + 1} non è pronto: manca il blocco 1 o il file è ancora in verifica.`);

  const entries: BankPreset[] = [];
  for (const p of presets) {
    const namb = convertNamToNamb(p.nam!.namJson).data;
    const namb2 = p.nam2 ? convertNamToNamb(p.nam2.namJson).data : null;
    const ir = p.ir ? processIr(await decodeWavChannel0At48k(await fetchFile(p.ir.model.model_url)), 48000) : null;
    entries.push({
      name: entryName(p),
      namb,
      namb2,
      ir,
      namModelId: p.nam!.model.id,
      block2ModelId: (p.nam2 ?? p.ir)?.model.id ?? 0,
      iconNum: iconById(p.icon)?.num ?? 0,
      info: [captureText(p.nam), captureText(p.nam2 ?? p.ir)],
    });
  }

  const bank = buildBank(entries);
  if (bank.length > MODEL_BANK_MAX_SIZE) {
    throw new Error(`Il banco occupa ${(bank.length / 1024).toFixed(0)} KB, il massimo è ${MODEL_BANK_MAX_SIZE / 1024} KB.`);
  }
  return bank;
}

/** Caller puts the pedal in DFU mode first. */
export async function flashBank(bank: Uint8Array, progress?: FlashProgress): Promise<void> {
  const dfu = await DfuDevice.request();
  try {
    await dfu.flash(MODEL_BANK_ADDR, bank, progress);
    await dfu.leave();
  } catch (err) {
    await dfu.close();
    throw err;
  }
}
