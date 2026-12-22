// "Read from pedal": turn the bank directory read over serial into the model
// library, resolving each TONE3000 model id back to its tone and sibling models
// (Get Model -> Get Tone -> List Models), and each local file id to the file
// kept in this browser. Blocks that can't be resolved (id 0 from an older bank
// or a command-line pack, a tone made private or deleted, a local file this
// browser doesn't have) are left empty and reported in `warnings`. When TONE3000
// can't answer (offline), models already in this browser's library are used.

import type { Block, NamBlock, Preset } from './flash';
import { MAX_MODELS, emptyModel, isNamFile, isIrFile } from './flash';
import { iconByNum } from './builtinIcons';
import { getLocalFile, isLocalId, localBlock } from './files';
import type { PedalBank } from './serial';
import type { Model, Tone, PaginatedResponse } from '../types';

export interface SyncClient {
  getModel(id: number): Promise<Model>;
  getTone(id: number): Promise<Tone>;
  listModels(toneId: number): Promise<PaginatedResponse<Model>>;
}

export interface SyncResult {
  presets: Preset[]; // the library; NAM blocks have namJson = null, the caller validates them
  selected: number;
  warnings: string[];
}

/** Blocks of the library in this browser, by model id. */
function knownBlocks(library: Preset[]): Map<number, Block> {
  const known = new Map<number, Block>();
  for (const p of library) for (const b of [p.nam, p.nam2, p.ir]) if (b) known.set(b.model.id, b);
  return known;
}

async function resolveBlock(client: SyncClient, modelId: number, want: 'nam' | 'ir', known: Map<number, Block>): Promise<Block> {
  if (isLocalId(modelId)) {
    const file = await getLocalFile(modelId);
    if (!file) throw new Error('file dal computer non presente in questo browser');
    return localBlock(modelId, file.name, want === 'ir');
  }
  const mine = known.get(modelId);
  if (mine && !navigator.onLine) return mine;
  try {
    return await resolveOnline(client, modelId, want);
  } catch (err) {
    if (mine) return mine;
    throw navigator.onLine ? err : new Error('sei offline e il modello non è nella libreria di questo browser');
  }
}

async function resolveOnline(client: SyncClient, modelId: number, want: 'nam' | 'ir'): Promise<Block> {
  const model = await client.getModel(modelId);
  const [tone, list] = await Promise.all([client.getTone(model.tone_id), client.listModels(model.tone_id)]);
  const models = list.data.filter(want === 'nam' ? isNamFile : isIrFile);
  // The pedal's model is the active one; make sure it's in the list even if the
  // architecture filter dropped it.
  if (!models.some((m) => m.id === model.id)) models.unshift(model);
  return { tone, models, model };
}

export async function resolvePedalBank(bank: PedalBank, client: SyncClient, library: Preset[]): Promise<SyncResult> {
  const known = knownBlocks(library);
  const presets: Preset[] = [];
  const warnings: string[] = [];

  for (let i = 0; i < Math.min(bank.presets.length, MAX_MODELS); i++) {
    const entry = bank.presets[i];
    const icon = iconByNum(entry.iconNum)?.id;
    presets.push({ ...emptyModel(), name: entry.name, icon });
    if (!entry.hasNam) continue;
    const warn = (what: string, why: string) => warnings.push(`Modello ${i + 1} (${entry.name || 'senza nome'}): ${what} ${why}`);

    let nam: NamBlock | null = null;
    if (!entry.namModelId) warn('blocco 1', 'non è collegato a un modello TONE3000 o a un file.');
    else {
      try {
        nam = { ...(await resolveBlock(client, entry.namModelId, 'nam', known)), namJson: null };
      } catch (err) {
        warn('blocco 1', `non si è potuto caricare (${(err as Error).message}).`);
      }
    }

    let nam2: NamBlock | null = null;
    let ir: Block | null = null;
    if (entry.block2 !== 'none') {
      if (!entry.block2ModelId) warn('blocco 2', 'non è collegato a un modello TONE3000 o a un file.');
      else {
        try {
          const block = await resolveBlock(client, entry.block2ModelId, entry.block2, known);
          if (entry.block2 === 'nam') nam2 = { ...block, namJson: null };
          else ir = block;
        } catch (err) {
          warn('blocco 2', `non si è potuto caricare (${(err as Error).message}).`);
        }
      }
    }

    // Block 2 without block 1 is not a valid chain.
    if (nam) presets[i] = { nam, nam2, ir, name: entry.name, icon };
  }

  return { presets, selected: Math.min(bank.current, Math.max(0, presets.length - 1)), warnings };
}
