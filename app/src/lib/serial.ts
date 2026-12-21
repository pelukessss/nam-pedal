// Web Serial link to the running firmware's USB CDC port. One-byte commands:
//   'D'  reset into the Daisy bootloader (DFU) for flashing
//   'B'  print the bank directory, i.e. the model library (see readBankDirectory)
//   'P'  print the 8 presets and the global settings (see readPedalPresets)
// and '#' lines that write the presets (see writePedalPresets, presets.ts).

import type { PedalPresets } from './presets';
import { PRESETS_END, parsePresetDump, presetWriteLines } from './presets';

const sleep = (ms: number) => new Promise((r) => setTimeout(r, ms));

export const isWebSerialSupported = () => typeof navigator !== 'undefined' && 'serial' in navigator;

// The pedal firmware's CDC port is libDaisy's 0483:5740. A Seed still running
// its factory program is also an 0483 serial device (0483:4009, "Daisy Seed"),
// but nothing on it answers these commands.
export const PEDAL_PID = 0x5740;

export class NotPedalFirmwareError extends Error {
  constructor() {
    super(
      'Questa Seed non sta eseguendo il firmware del pedale, quindi non risponde. ' +
        'Tieni premuto BOOT, premi e rilascia RESET, rilascia BOOT, poi usa Collega e installa.',
    );
  }
}

async function openPedalPort(): Promise<SerialPort> {
  // Skip the browser prompt when the pedal's port was already allowed.
  const known = (await navigator.serial.getPorts()).filter((p) => {
    const info = p.getInfo();
    return info.usbVendorId === 0x0483 && info.usbProductId === PEDAL_PID;
  });
  const port = known.length === 1 ? known[0] : await navigator.serial.requestPort({ filters: [{ usbVendorId: 0x0483 }] });
  if (port.getInfo().usbProductId !== PEDAL_PID) throw new NotPedalFirmwareError();
  await port.open({ baudRate: 115200 });
  await port.setSignals({ dataTerminalReady: true }); // macOS CDC needs DTR
  await sleep(200);
  return port;
}

export async function triggerDfuOverSerial(): Promise<void> {
  const port = await openPedalPort();
  try {
    const writer = port.writable!.getWriter();
    await writer.write(new Uint8Array([0x44])); // 'D'
    writer.releaseLock();
    await sleep(500);
  } finally {
    await port.close().catch(() => undefined);
  }
}

// ─── Bank directory ──────────────────────────────────────────────────────────
//
// The firmware answers 'B' with, between fixed markers:
//   version=2 presets=4 current=2
//   preset=1 nam=1 nam_id=476289 block2=ir block2_id=1234 name=Plexi
//   ...
// or `error=...`. The name is the last field and runs to end of line.

export type Block2Kind = 'nam' | 'ir' | 'none';

export interface PedalPresetEntry {
  name: string;
  hasNam: boolean;
  namModelId: number; // 0 = unknown (older bank, or packed from local files)
  block2: Block2Kind;
  block2ModelId: number;
  iconNum: number; // picture for PLAY (builtinIcons.ts num), 0 = none or older firmware
}

export interface PedalBank {
  current: number; // 0-based index of the preset the rotary points at
  presets: PedalPresetEntry[];
}

const BEGIN = 'T3K-BANK-BEGIN';
const END = 'T3K-BANK-END';

export function parseBankDirectory(text: string): PedalBank {
  const start = text.indexOf(BEGIN);
  const end = text.indexOf(END, start + BEGIN.length);
  if (start < 0 || end < 0) throw new Error('Nessun elenco dei modelli nella risposta del pedale.');
  const lines = text
    .slice(start + BEGIN.length, end)
    .split(/\r?\n/)
    .map((l) => l.trim())
    .filter(Boolean);

  let current = 0;
  const presets: PedalPresetEntry[] = [];
  for (const line of lines) {
    if (line.startsWith('error=')) {
      if (line === 'error=no bank') return { current: 0, presets: [] };
      throw new Error(`Il pedale segnala: ${line.slice(6)}`);
    }
    const nameAt = line.indexOf(' name=');
    const head = nameAt >= 0 ? line.slice(0, nameAt) : line;
    const fields = new Map<string, string>();
    for (const kv of head.split(/\s+/)) {
      const eq = kv.indexOf('=');
      if (eq > 0) fields.set(kv.slice(0, eq), kv.slice(eq + 1));
    }
    if (fields.has('presets')) {
      current = Math.max(0, (parseInt(fields.get('current') ?? '1', 10) || 1) - 1);
      continue;
    }
    if (!fields.has('preset')) continue;
    const block2 = fields.get('block2');
    presets.push({
      name: nameAt >= 0 ? line.slice(nameAt + 6) : '',
      hasNam: fields.get('nam') === '1',
      namModelId: parseInt(fields.get('nam_id') ?? '0', 10) || 0,
      block2: block2 === 'nam' || block2 === 'ir' ? block2 : 'none',
      block2ModelId: parseInt(fields.get('block2_id') ?? '0', 10) || 0,
      iconNum: parseInt(fields.get('icon') ?? '0', 10) || 0,
    });
  }
  return { current, presets };
}

// Send bytes to the pedal and collect its reply until one of the markers
// arrives or the time runs out (older firmware without the command, or not
// the pedal).
async function exchange(send: Uint8Array, until: string[], timeoutMs: number): Promise<string> {
  const port = await openPedalPort();
  const decoder = new TextDecoder();
  let text = '';
  const done = () => until.some((m) => text.includes(m));
  try {
    const writer = port.writable!.getWriter();
    await writer.write(send);
    writer.releaseLock();

    const reader = port.readable!.getReader();
    const deadline = Date.now() + timeoutMs;
    try {
      while (!done()) {
        const remaining = deadline - Date.now();
        if (remaining <= 0) break;
        const timer = new Promise<'timeout'>((r) => setTimeout(() => r('timeout'), remaining));
        const result = await Promise.race([reader.read(), timer]);
        if (result === 'timeout') {
          await reader.cancel().catch(() => undefined);
          break;
        }
        if (result.done) break;
        text += decoder.decode(result.value, { stream: true });
      }
    } finally {
      reader.releaseLock();
    }
  } finally {
    await port.close().catch(() => undefined);
  }
  if (!done()) throw new Error('Il pedale non ha risposto. Serve il firmware 0.6 o successivo.');
  return text;
}

// Ask the plugged-in pedal for its bank directory (the model library).
export async function readBankDirectory(timeoutMs = 3000): Promise<PedalBank> {
  return parseBankDirectory(await exchange(new Uint8Array([0x42]), [END], timeoutMs)); // 'B'
}

// ─── Presets ─────────────────────────────────────────────────────────────────

export async function readPedalPresets(timeoutMs = 3000): Promise<PedalPresets> {
  return parsePresetDump(await exchange(new Uint8Array([0x50]), [PRESETS_END], timeoutMs)); // 'P'
}

/**
 * Writes all presets and global settings. The pedal applies them at #END as
 * if saved from the pedal (any unsaved edit on the pedal is dropped).
 */
export async function writePedalPresets(data: PedalPresets, timeoutMs = 5000): Promise<void> {
  // Bytes 0x80-0xFF never appear: names travel as hex.
  const bytes = new TextEncoder().encode(presetWriteLines(data).map((l) => `${l}\n`).join(''));
  const reply = await exchange(bytes, ['T3K-WRITE-OK', 'T3K-WRITE-ERR'], timeoutMs);
  const err = /T3K-WRITE-ERR ?([^\r\n]*)/.exec(reply);
  if (err) throw new Error(`Il pedale ha rifiutato i preset: ${err[1] || 'errore sconosciuto'}`);
}
