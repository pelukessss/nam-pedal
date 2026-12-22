// Model files: from TONE3000 or from the computer.
//
// A .nam or .wav picked from the computer becomes a block like a TONE3000 one:
// a made-up tone and model whose model_url is `local:<id>`, with the bytes kept
// in IndexedDB, so the library survives a reload and the bank can be rebuilt
// without picking the file again. The id goes into the bank like a TONE3000
// model id; local ids have the top bit set (TONE3000 ids are far below 2^31),
// so "Read from pedal" tells the two apart.
//
// Files downloaded from TONE3000 are kept too (Cache Storage), for when the app
// is used offline; online the download always comes first.

import { t3kClient } from '../client';
import type { Model, Tone } from '../types';

const DB = 'nam_pedal_files';
const STORE = 'files';
const LOCAL = 'local:';

export const LOCAL_ID_BIT = 0x80000000;
export const isLocalId = (id: number) => id >= LOCAL_ID_BIT;
export const isLocalUrl = (url: string) => url.startsWith(LOCAL);

interface StoredFile {
  id: number;
  name: string;
  bytes: ArrayBuffer;
}

function openDb(): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    const req = indexedDB.open(DB, 1);
    req.onupgradeneeded = () => req.result.createObjectStore(STORE, { keyPath: 'id' });
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
}

async function withStore<T>(mode: IDBTransactionMode, fn: (s: IDBObjectStore) => IDBRequest<T>): Promise<T> {
  const db = await openDb();
  try {
    return await new Promise<T>((resolve, reject) => {
      const req = fn(db.transaction(STORE, mode).objectStore(STORE));
      req.onsuccess = () => resolve(req.result);
      req.onerror = () => reject(req.error);
    });
  } finally {
    db.close();
  }
}

export const putLocalFile = (f: StoredFile) => withStore('readwrite', (s) => s.put(f)).then(() => undefined);
export const getLocalFile = (id: number) => withStore<StoredFile | undefined>('readonly', (s) => s.get(id));

/** Id of a file's contents: FNV-1a over the bytes, with the local bit set. */
export function localId(bytes: ArrayBuffer): number {
  let h = 2166136261;
  for (const b of new Uint8Array(bytes)) h = Math.imul(h ^ b, 16777619) >>> 0;
  return (LOCAL_ID_BIT | (h & 0x7fffffff)) >>> 0;
}

/** Tone and model standing for a local file, so it fits a chain block. */
export function localBlock(id: number, fileName: string, ir: boolean): { tone: Tone; models: Model[]; model: Model } {
  const model: Model = { id, model_url: `${LOCAL}${id}`, name: fileName.replace(/\.(nam|wav)$/i, ''), size: 'lite', tone_id: 0 };
  const tone: Tone = {
    id: 0,
    user: { id: '', username: 'file dal computer', avatar_url: null, url: '' },
    title: fileName,
    description: null,
    gear: ir ? 'ir' : 'amp',
    images: null,
    platform: ir ? 'ir' : 'nam',
    sizes: ['lite'],
    models_count: 1,
    downloads_count: 0,
    favorites_count: 0,
    url: '',
  };
  return { tone, models: [model], model };
}

/** Stores a picked file and returns its block. */
export async function addLocalFile(file: File) {
  // The browser may hold the only copy: ask it not to evict it when short of space.
  void navigator.storage?.persist?.().catch(() => {});
  const bytes = await file.arrayBuffer();
  const id = localId(bytes);
  await putLocalFile({ id, name: file.name, bytes });
  return localBlock(id, file.name, /\.wav$/i.test(file.name));
}

/** Bytes of a model file, from TONE3000 or from IndexedDB. */
export async function fetchModelFile(url: string): Promise<ArrayBuffer> {
  if (isLocalUrl(url)) {
    const f = await getLocalFile(Number(url.slice(LOCAL.length)));
    if (!f) throw new Error('File non più presente in questo browser: caricalo di nuovo dal computer.');
    return f.bytes;
  }
  let bytes: ArrayBuffer;
  try {
    const res = await t3kClient.fetchFile(url);
    // A refusal (tone deleted or made private) is an answer; a server error is like being offline.
    if (!res.ok && res.status < 500) throw new DownloadRefusedError(`Download non riuscito: ${res.status}`);
    if (!res.ok) throw new Error(`Download non riuscito: ${res.status}`);
    bytes = await res.arrayBuffer();
  } catch (err) {
    if (err instanceof DownloadRefusedError) throw err;
    const kept = await keptDownload(url);
    if (kept) return kept;
    if (!navigator.onLine) throw new Error('sei offline e questo file di TONE3000 non è ancora stato scaricato in questo browser.');
    throw err;
  }
  await keepDownload(url, bytes);
  return bytes;
}

class DownloadRefusedError extends Error {}

// Copies of TONE3000 files, by model_url. Not the service worker's cache, which
// is replaced at every version of the app.
const DOWNLOADS = 'nam-pedal-models';

async function keepDownload(url: string, bytes: ArrayBuffer): Promise<void> {
  try {
    await (await caches.open(DOWNLOADS)).put(url, new Response(bytes));
  } catch {
    // Storage full or disabled: the file just won't be there offline.
  }
}

async function keptDownload(url: string): Promise<ArrayBuffer | null> {
  try {
    const res = await (await caches.open(DOWNLOADS)).match(url);
    return res ? await res.arrayBuffer() : null;
  } catch {
    return null;
  }
}

/** Fetches a file for offline use unless there is a copy already. */
export async function keepForOffline(url: string): Promise<void> {
  if (isLocalUrl(url) || (await keptDownload(url))) return;
  await fetchModelFile(url);
}

/** Drops the copies of files that are no longer in the library. */
export async function pruneDownloads(urls: string[]): Promise<void> {
  try {
    const cache = await caches.open(DOWNLOADS);
    const used = new Set(urls);
    for (const req of await cache.keys()) if (!used.has(req.url)) await cache.delete(req);
  } catch {
    // Storage disabled: nothing to drop.
  }
}

// Backups carry local files as base64.
export const toBase64 = (bytes: ArrayBuffer) => {
  let s = '';
  const u = new Uint8Array(bytes);
  for (let i = 0; i < u.length; i += 0x8000) s += String.fromCharCode(...u.subarray(i, i + 0x8000));
  return btoa(s);
};
export const fromBase64 = (b64: string) => Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)).buffer;
