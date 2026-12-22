import { useState, useEffect, useRef } from 'react';
import { X } from 'lucide-react';
import { PUBLISHABLE_KEY, REDIRECT_URI } from './config';
import { startOAuthRedirect, consumeOAuthCallback, hasOAuthCallback } from './tone3000-client';
import { T3KRejectedError } from './tone3000-client';
import type { OAuthOptions } from './tone3000-client';
import { t3kClient } from './client';
import type { Model, EmbeddedUser } from './types';
import type { Preset, BlockKind, NamKind, Slot, Block } from './lib/flash';
import { analyzeNamFile, doubleCab, isPedalCompatible, emptyModel, entryKey, isNamFile, isIrFile, isNamKind, MAX_MODELS } from './lib/flash';
import { PEDAL_WEIGHT_COUNT } from './lib/namb';
import { readBankDirectory, readPedalPresets, writePedalPresets } from './lib/serial';
import { resolvePedalBank } from './lib/sync';
import { loadState, saveState, normalizeModels, normalizePedal, stripModel } from './lib/store';
import type { PedalPresets as PedalData } from './lib/presets';
import { defaultPedalPresets } from './lib/presets';
import { addLocalFile, fetchModelFile, fromBase64, getLocalFile, isLocalId, keepForOffline, pruneDownloads, putLocalFile, toBase64 } from './lib/files';
import { loadFirmwareManifest } from './lib/firmware';
import type { FirmwareManifest } from './lib/firmware';
import { useAppUpdate, useOnline } from './lib/pwa';
import { Header } from './components/Header';
import { Splash } from './components/Splash';
import { Chain } from './components/Chain';
import { BlockDetail } from './components/BlockDetail';
import { PresetPreview, previewKey, hasBlocks } from './components/PresetPreview';
import { Library } from './components/Library';
import { PedalPresets, resolveModel } from './components/PedalPresets';
import { FlashDialog } from './components/FlashDialog';
import { FirmwareDialog } from './components/FirmwareDialog';
import { Spinner } from './components/Spinner';
import { IconPicker } from './components/IconPicker';
import { IconRulesDialog } from './components/IconRulesDialog';
import { autoIcon, isAutoIcon, isDefaultRuleSet, loadRuleSet, normalizeRuleSet, saveRuleSet } from './lib/iconRules';
import type { IconRuleSet } from './lib/iconRules';
import { iconById } from './lib/builtinIcons';

// This load may be TONE3000 redirecting back from login or the tone browser.
// Consume it once at module load (StrictMode runs effects twice).
const returning = hasOAuthCallback();
const oauthResult = consumeOAuthCallback(PUBLISHABLE_KEY, REDIRECT_URI);

const KINDS = ['nam', 'nam2', 'ir'] as const;
const LOGIN_OPTIONS: OAuthOptions = { menubar: true };
// Slot 1 is an A2 capture. Slot 2 takes a second capture or a cab IR, so its
// picker is open to both formats and every gear but spaces (room/reverb IRs);
// IR tones pass through the architecture filter untouched.
const SELECT_OPTIONS: Record<Slot, OAuthOptions> = {
  1: { prompt: 'select_tone', format: 'nam', architecture: 2, menubar: true, preview: true },
  2: { prompt: 'select_tone', architecture: 2, gears: 'amp_amp-cab_pedal_outboard_cab_experimental', menubar: true, preview: true },
};

// The last session's library and presets come back from localStorage (without
// the parsed .nam, which is fetched again on entering).
const restored = loadState();
if (restored) {
  void pruneDownloads(restored.models.flatMap((p) => [p.nam, p.nam2, p.ir].flatMap((b) => (b ? [b.model.model_url] : []))));
}

const isIcon = (id: string) => !!iconById(id);

const presetLabel = (i: number, ch: number) => `P${String(i + 1).padStart(2, '0')} CH ${ch}`;

export default function App() {
  const [user, setUser] = useState<EmbeddedUser | null>(null);
  // Coming back from the tone browser (already signed in): skip the splash.
  const [entered, setEntered] = useState(() => returning && t3kClient.isConnected());
  // The model library (bank entries); called presets in the original app's code.
  const [presets, setPresets] = useState<Preset[]>(() => restored?.models ?? []);
  const [selected, setSelected] = useState(restored?.selected ?? 0);
  const [pedal, setPedal] = useState<PedalData>(() => restored?.pedal ?? defaultPedalPresets());
  const [libraryOnPedal, setLibraryOnPedal] = useState(restored?.libraryOnPedal ?? false);
  const [presetBusy, setPresetBusy] = useState<'read' | 'write' | null>(null);
  const [previewInput, setPreviewInput] = useState<string | null>(restored?.previewInput ?? null);
  const [block, setBlock] = useState<BlockKind>('nam');
  const [loading, setLoading] = useState(false);
  // Number of .nam downloads in flight (restore and sync check several at once).
  const [checkCount, setCheckCount] = useState(0);
  const checking = checkCount > 0;
  // Waiting on TONE3000: navigating away, or exchanging the code on return.
  const [browsing, setBrowsing] = useState(returning);
  const [syncing, setSyncing] = useState(false);
  const [flashOpen, setFlashOpen] = useState(false);
  // The prebuilt firmware this build ships (public/firmware/), if any.
  const [firmware, setFirmware] = useState<FirmwareManifest | null>(null);
  const [firmwareOpen, setFirmwareOpen] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  // Rules that pick each entry's picture from its captures (lib/iconRules.ts).
  const [iconRules, setIconRules] = useState<IconRuleSet>(loadRuleSet);
  const [rulesOpen, setRulesOpen] = useState(false);
  const online = useOnline();
  const update = useAppUpdate();

  // Any change to the library means the pedal no longer has it.
  const changeLibrary = (fn: (prev: Preset[]) => Preset[]) => {
    setPresets(fn);
    setLibraryOnPedal(false);
  };
  const updatePreset = (i: number, fn: (p: Preset) => Preset) =>
    changeLibrary((prev) => prev.map((p, j) => (j === i ? fn(p) : p)));

  // Remember the session for next time.
  useEffect(
    () => saveState({ models: presets, selected, pedal, libraryOnPedal, previewInput }),
    [presets, selected, pedal, libraryOnPedal, previewInput],
  );

  useEffect(() => saveRuleSet(iconRules), [iconRules]);

  // Entries that follow the rules get their picture again whenever a capture,
  // its .nam metadata or the rules change. A changed picture is a change to
  // the library: the pedal shows it only after the next write.
  useEffect(() => {
    let changed = false;
    const next = presets.map((p) => {
      if (!isAutoIcon(p)) return p;
      const icon = autoIcon(p, iconRules, isIcon)?.icon;
      if (icon === p.icon && p.iconMode === 'auto') return p;
      if (icon !== p.icon) changed = true;
      return { ...p, icon, iconMode: 'auto' as const };
    });
    if (next.some((p, i) => p !== presets[i])) {
      setPresets(next);
      if (changed) setLibraryOnPedal(false);
    }
  }, [presets, iconRules]);

  // Download and validate a .nam; store the parsed JSON on the block or report why not.
  const checkNam = async (i: number, kind: NamKind, model: Model) => {
    setCheckCount((c) => c + 1);
    setError(null);
    try {
      const text = new TextDecoder().decode(await fetchModelFile(model.model_url));
      const { namJson, numWeights, architecture } = analyzeNamFile(text);
      if (!isPedalCompatible(numWeights)) {
        throw new Error(`modello ${architecture} con ${numWeights} pesi. Il pedale usa solo modelli A2-Lite (${PEDAL_WEIGHT_COUNT} pesi).`);
      }
      // Parsing a file doesn't change the library: setPresets, not updatePreset.
      setPresets((prev) =>
        prev.map((p, j) => (j === i && p[kind]?.model.id === model.id ? { ...p, [kind]: { ...p[kind]!, namJson } } : p)),
      );
    } catch (err) {
      setError(`${model.name}: ${(err as Error).message}`);
    } finally {
      setCheckCount((c) => c - 1);
    }
  };

  // Re-validate every NAM block that has no parsed .nam yet (restored or synced).
  const checkPending = (list: Preset[]) => {
    list.forEach((p, i) => {
      for (const kind of ['nam', 'nam2'] as const) {
        const b = p[kind];
        if (b && b.namJson == null) checkNam(i, kind, b.model);
      }
    });
  };

  // Read the library (bank directory) and the presets off the plugged-in pedal.
  const syncFromPedal = async () => {
    setError(null);
    setNotice(null);
    setSyncing(true);
    try {
      const bank = await readBankDirectory();
      const { presets: resolved, selected: current, warnings } = await resolvePedalBank(bank, t3kClient, presets);
      // Firmware before 0.8 reports no pictures: keep the ones chosen here
      // for the same chains.
      // The choice between automatic and by hand stays with the chain too.
      const local = new Map(presets.map((p) => [entryKey(p), p]));
      const synced = resolved.map((p) => {
        const mine = local.get(entryKey(p));
        return mine ? { ...p, icon: p.icon || mine.icon, iconMode: mine.iconMode } : p;
      });
      setPresets(synced);
      setSelected(current);
      setBlock('nam');
      setLibraryOnPedal(true);
      checkPending(synced);
      try {
        setPedal(await readPedalPresets());
      } catch (err) {
        warnings.push(`Preset non letti: ${(err as Error).message}`);
      }
      setNotice(warnings.length ? `Letto dal pedale. ${warnings.join(' ')}` : 'Libreria e preset letti dal pedale.');
    } catch (err) {
      if ((err as DOMException)?.name !== 'NotFoundError') setError(`Lettura non riuscita: ${(err as Error).message}`);
    } finally {
      setSyncing(false);
    }
  };

  const readPresets = async () => {
    setError(null);
    setPresetBusy('read');
    try {
      setPedal(await readPedalPresets());
      setNotice('Preset letti dal pedale.');
    } catch (err) {
      if ((err as DOMException)?.name !== 'NotFoundError') setError(`Lettura dei preset non riuscita: ${(err as Error).message}`);
    } finally {
      setPresetBusy(null);
    }
  };

  const writePresets = async () => {
    if (
      pedal.firmware === null &&
      !window.confirm('Questi preset non sono stati letti dal pedale: scriverli sostituisce tutti gli 8 preset del pedale. Continuare?')
    ) {
      return;
    }
    setError(null);
    setPresetBusy('write');
    try {
      // Indexes from the library as it is on the pedal; the keys let the
      // firmware find the models again after a reorder.
      const data: PedalData = {
        ...pedal,
        presets: pedal.presets.map((p) => ({
          ...p,
          m1: resolveModel(p.k1, p.m1, presets),
          m2: resolveModel(p.k2, p.m2, presets),
          k1: entryKey(presets[resolveModel(p.k1, p.m1, presets)]),
          k2: entryKey(presets[resolveModel(p.k2, p.m2, presets)]),
        })),
      };
      await writePedalPresets(data);
      setPedal({ ...data, firmware: data.firmware ?? '' });
      setNotice('Preset scritti sul pedale.');
    } catch (err) {
      if ((err as DOMException)?.name !== 'NotFoundError') setError(`Scrittura dei preset non riuscita: ${(err as Error).message}`);
    } finally {
      setPresetBusy(null);
    }
  };

  // Backup: library, presets and settings, with the files picked from the computer.
  const exportBackup = async () => {
    const ids = new Set<number>();
    for (const p of presets) for (const b of [p.nam, p.nam2, p.ir]) if (b && isLocalId(b.model.id)) ids.add(b.model.id);
    const files = [];
    for (const id of ids) {
      const f = await getLocalFile(id);
      if (f) files.push({ id, name: f.name, data: toBase64(f.bytes) });
    }
    const backup = { app: 'nam-pedal', version: 1, date: new Date().toISOString(), models: presets.map(stripModel), pedal, files,
      iconRules: isDefaultRuleSet(iconRules) ? undefined : iconRules };
    const url = URL.createObjectURL(new Blob([JSON.stringify(backup, null, 1)], { type: 'application/json' }));
    const a = document.createElement('a');
    a.href = url;
    a.download = `nam-pedal-backup-${new Date().toISOString().slice(0, 10)}.json`;
    a.click();
    URL.revokeObjectURL(url);
  };

  const importBackup = async (file: File) => {
    setError(null);
    try {
      const backup = JSON.parse(await file.text());
      if (backup?.app !== 'nam-pedal') throw new Error('non è un backup di questa app.');
      for (const f of Array.isArray(backup.files) ? backup.files : []) {
        if (Number.isInteger(f?.id) && typeof f?.data === 'string') await putLocalFile({ id: f.id, name: String(f.name ?? ''), bytes: fromBase64(f.data) });
      }
      const models = normalizeModels(backup.models);
      setPresets(models);
      setSelected(0);
      setPedal(normalizePedal(backup.pedal));
      if (backup.iconRules) setIconRules(normalizeRuleSet(backup.iconRules));
      setLibraryOnPedal(false);
      checkPending(models);
      setNotice('Backup caricato. Scrivi la libreria e poi i preset per portarli sul pedale.');
    } catch (err) {
      setError(`Backup non valido: ${(err as Error).message}`);
    }
  };

  // Library edits.
  const addModel = () => {
    if (presets.length >= MAX_MODELS) return;
    changeLibrary((prev) => [...prev, emptyModel()]);
    setSelected(presets.length);
    setBlock('nam');
  };
  const moveModel = (i: number, dir: -1 | 1) => {
    const j = i + dir;
    if (j < 0 || j >= presets.length) return;
    changeLibrary((prev) => prev.map((p, k) => (k === i ? prev[j] : k === j ? prev[i] : p)));
    if (selected === i) setSelected(j);
    else if (selected === j) setSelected(i);
  };
  const removeModel = (i: number) => {
    changeLibrary((prev) => prev.filter((_, k) => k !== i));
    setSelected((s) => Math.max(0, s > i ? s - 1 : Math.min(s, presets.length - 2)));
  };

  // A tone or file landing in a chain slot; a model already in the library is flagged.
  const placeBlock = (i: number, blk: Block, kind: BlockKind) => {
    updatePreset(i, (p) =>
      isNamKind(kind)
        ? { ...p, ir: kind === 'nam2' ? null : p.ir, [kind]: { ...blk, namJson: null } }
        : { ...p, nam2: null, ir: blk },
    );
    setBlock(kind);
  };

  const addFile = async (slot: Slot, file: File) => {
    setError(null);
    const i = selected;
    try {
      const isIr = /\.wav$/i.test(file.name);
      if (isIr && slot === 1) throw new Error('il blocco 1 accetta solo un file .nam.');
      if (!isIr && !/\.nam$/i.test(file.name)) throw new Error('servono file .nam o .wav.');
      const blk = await addLocalFile(file);
      const kind: BlockKind = isIr ? 'ir' : slot === 1 ? 'nam' : 'nam2';
      placeBlock(i, blk, kind);
      if (isNamKind(kind)) await checkNam(i, kind, blk.model);
    } catch (err) {
      setError(`${file.name}: ${(err as Error).message}`);
    }
  };

  const setModel = (model: Model) => {
    const i = selected;
    if (isNamKind(block)) {
      updatePreset(i, (p) => (p[block] ? { ...p, [block]: { ...p[block]!, model, namJson: null } } : p));
      checkNam(i, block, model);
    } else {
      updatePreset(i, (p) => (p.ir ? { ...p, ir: { ...p.ir, model } } : p));
    }
  };

  // Restore a stored session, now or when the network comes back. Only a
  // refusal ends it: offline the user stays signed in.
  useEffect(() => {
    if (!online || user || !t3kClient.isConnected()) return;
    t3kClient.getUser().then(setUser).catch((err) => {
      if (err instanceof T3KRejectedError) t3kClient.clearTokens();
    });
  }, [online]);

  // A new version of the app is in: switch before the library is opened. Later
  // it takes a click (banner below), since switching reloads the page.
  useEffect(() => {
    if (update.ready && !entered && !browsing) update.apply();
  }, [update.ready, entered, browsing]);

  useEffect(() => {
    loadFirmwareManifest().then(setFirmware);
  }, []);

  // Once in, fetch the .nam files for the presets restored from localStorage.
  useEffect(() => {
    if (entered) checkPending(presets);
  }, [entered]);

  // Back online: fetch those that were missing.
  const wasOffline = useRef(false);
  useEffect(() => {
    if (online && wasOffline.current && entered) checkPending(presets);
    wasOffline.current = !online;
  }, [online]);

  const irsTried = useRef(new Set<string>());
  // Cab IRs are otherwise downloaded only when the bank is built: get them now,
  // so the library can be written offline too.
  useEffect(() => {
    if (!entered || !online || !t3kClient.isConnected()) return;
    for (const p of presets) {
      const url = p.ir?.model.model_url;
      if (!url || irsTried.current.has(url)) continue;
      irsTried.current.add(url); // once per visit: this runs at every edit
      keepForOffline(url).catch(() => {});
    }
  }, [entered, online, presets]);

  // Finish a login or tone selection that redirected back to this page.
  useEffect(() => {
    let live = true;
    oauthResult.then(async (result) => {
      if (!live || !result) return;
      setBrowsing(false);
      if (!result.ok) {
        if (result.error !== 'canceled') setError('Accesso non riuscito. Riprova.');
        return;
      }
      t3kClient.setTokens(result.tokens);
      setEntered(true);
      t3kClient.getUser().then(setUser).catch(() => {});
      const target = result.returnData as { preset: number; slot: Slot } | undefined;
      if (result.canceled || !result.toneId || !target) return;

      const { preset: i, slot } = target;
      setSelected(i);
      setLoading(true);
      try {
        const [tone, list] = await Promise.all([
          t3kClient.getTone(result.toneId),
          t3kClient.listModels(result.toneId),
        ]);
        // Slot 2 accepts either format; the tone's files decide which block it becomes.
        const nams = list.data.filter(isNamFile);
        const irs = slot === 2 ? list.data.filter(isIrFile) : [];
        const kind: BlockKind = nams.length ? (slot === 1 ? 'nam' : 'nam2') : 'ir';
        const models = kind === 'ir' ? irs : nams;
        if (models.length === 0) throw new Error(slot === 1 ? 'Questo tono non ha modelli A2.' : 'Questo tono non ha modelli A2 né file IR.');
        if (i >= presets.length) throw new Error('Il modello scelto non è più nella libreria.');
        const blk = { tone, models, model: models[0] };
        // Slot 2 holds one block: a new NAM replaces any IR, and vice versa.
        placeBlock(i, blk, kind);
        if (isNamKind(kind)) {
          setLoading(false);
          await checkNam(i, kind, models[0]);
        }
      } catch (err) {
        setError((err as Error).message || 'Non è stato possibile caricare il tono. Riprova.');
      } finally {
        setLoading(false);
      }
    });
    return () => {
      live = false;
    };
  }, []);

  // Back from TONE3000 via the back button (page restored from bfcache): not waiting anymore.
  useEffect(() => {
    const onShow = (e: PageTransitionEvent) => e.persisted && setBrowsing(false);
    window.addEventListener('pageshow', onShow);
    return () => window.removeEventListener('pageshow', onShow);
  }, []);

  const open = (options: OAuthOptions, returnData?: { preset: number; slot: Slot }) => {
    if (!navigator.onLine) {
      setError('Sei offline: TONE3000 si apre solo con la rete. I file .nam e .wav dal computer funzionano anche adesso.');
      return;
    }
    setError(null);
    setBrowsing(true);
    startOAuthRedirect(PUBLISHABLE_KEY, REDIRECT_URI, options, returnData);
  };
  const signedIn = !!user || t3kClient.isConnected();
  const enter = () => (signedIn ? setEntered(true) : open(LOGIN_OPTIONS));
  const select = (slot: Slot) => open(SELECT_OPTIONS[slot], { preset: selected, slot });
  const remove = (kind: BlockKind) => updatePreset(selected, (p) => ({ ...p, [kind]: null }));

  const preset: Preset = presets[selected] ?? emptyModel();
  const hasModel = selected < presets.length;
  // Show the chosen block, else fall back to whatever is assigned (block 1 first).
  const detailKind: BlockKind = (preset[block] ? block : KINDS.find((k) => preset[k])) ?? 'nam';
  const detail = preset[detailKind];

  // Which presets use each library entry.
  const usedBy = presets.map(() => [] as string[]);
  pedal.presets.forEach((p, i) => {
    const a = resolveModel(p.k1, p.m1, presets);
    const b = resolveModel(p.k2, p.m2, presets);
    if (a >= 0) usedBy[a].push(presetLabel(i, 1));
    if (b >= 0) usedBy[b].push(presetLabel(i, 2));
  });
  const duplicate = hasModel && entryKey(preset) !== 0 && presets.some((p, j) => j !== selected && entryKey(p) === entryKey(preset));

  return (
    <>
      <Header user={user} online={online} />

      {update.ready && entered && (
        <div className="banner banner-top">
          <span>
            {update.blocked
              ? "Per aggiornare chiudi le altre finestre di quest'app e riprova."
              : 'È pronta una nuova versione dell\'app. Si attiva da sola alla prossima apertura.'}
          </span>
          <button className="btn btn-small" disabled={syncing || presetBusy !== null || loading} onClick={update.apply}>
            Aggiorna ora
          </button>
        </div>
      )}

      {error && (
        <div className="banner banner-error banner-top">
          <span>{error}</span>
          <button className="btn-icon plain" onClick={() => setError(null)} aria-label="Chiudi">
            <X size={14} />
          </button>
        </div>
      )}
      {notice && (
        <div className="banner banner-top">
          <span>{notice}</span>
          <button className="btn-icon plain" onClick={() => setNotice(null)} aria-label="Chiudi">
            <X size={14} />
          </button>
        </div>
      )}

      {!entered && <Splash signedIn={signedIn} busy={browsing} onContinue={enter} onLocal={() => setEntered(true)} />}

      {entered && (
        <main className="main">
          <section className="card">
            {hasModel ? (
              <>
                <div className="section-title">
                  <span className="label">Modello {selected + 1}</span>
                  {(loading || browsing) && <Spinner />}
                </div>
                <label className="param name-field">
                  <span className="label">Nome sul pedale (pagina Canali)</span>
                  <input
                    className="input"
                    value={preset.name ?? ''}
                    maxLength={31}
                    placeholder={preset.nam?.model.name ?? 'Nome del modello'}
                    onChange={(e) => updatePreset(selected, (p) => ({ ...p, name: e.target.value.replace(/[^\x20-\x7e]/g, '') }))}
                  />
                </label>
                <IconPicker
                  preset={preset}
                  choice={autoIcon(preset, iconRules, isIcon)}
                  onChange={(icon) => updatePreset(selected, (p) => ({ ...p, icon, iconMode: 'manual' }))}
                  onAuto={() => updatePreset(selected, (p) => ({ ...p, iconMode: 'auto' }))}
                  onRules={() => setRulesOpen(true)}
                />
                <Chain
                  preset={preset}
                  active={detailKind}
                  checking={checking}
                  onOpen={setBlock}
                  onSwap={select}
                  onRemove={remove}
                />
                <div className="file-row">
                  <span className="muted small">Dal computer:</span>
                  <label className="btn btn-small">
                    Blocco 1 (.nam)
                    <input type="file" accept=".nam" hidden onChange={(e) => { const f = e.target.files?.[0]; if (f) addFile(1, f); e.target.value = ''; }} />
                  </label>
                  <label className="btn btn-small">
                    Blocco 2 (.nam o .wav)
                    <input type="file" accept=".nam,.wav" hidden onChange={(e) => { const f = e.target.files?.[0]; if (f) addFile(2, f); e.target.value = ''; }} />
                  </label>
                </div>
                {duplicate && <p className="warn small">Questa catena è già nella libreria: i preset troverebbero solo la prima.</p>}
                {doubleCab(preset) && (
                  <p className="warn small">
                    Doppia cassa: il blocco 1 è una capture ampli + cassa e il blocco 2 aggiunge un'altra cassa. Togli l'IR o usa una capture del solo ampli.
                  </p>
                )}
                {hasBlocks(preset) && (
                  <PresetPreview
                    key={previewKey(preset, selected)}
                    index={selected}
                    preset={preset}
                    checking={checking}
                    input={previewInput}
                    onInput={setPreviewInput}
                  />
                )}
                {detail && <BlockDetail kind={detailKind} block={detail} checking={checking} onModel={setModel} />}
              </>
            ) : (
              <div className="empty">
                <span className="label">Libreria vuota</span>
                <p className="muted">
                  Aggiungi un modello: una cattura NAM A2-Lite, da sola o seguita da una seconda cattura o da un IR di cassa.
                  Oppure leggi la libreria dal pedale collegato.
                </p>
                <button className="btn btn-primary" onClick={addModel}>Aggiungi modello</button>
              </div>
            )}
          </section>
          <Library
            models={presets}
            selected={selected}
            usedBy={usedBy}
            onPedal={libraryOnPedal}
            reading={syncing}
            firmwareVersion={firmware?.version ?? null}
            onSelect={(i) => {
              setSelected(i);
              setBlock('nam');
            }}
            onAdd={addModel}
            onMove={moveModel}
            onRemove={removeModel}
            onFlash={() => setFlashOpen(true)}
            onRead={syncFromPedal}
            onFirmware={() => setFirmwareOpen(true)}
          />
          <PedalPresets
            data={pedal}
            models={presets}
            busy={presetBusy}
            libraryOnPedal={libraryOnPedal}
            onChange={setPedal}
            onRead={readPresets}
            onWrite={writePresets}
            onExport={exportBackup}
            onImport={importBackup}
          />
        </main>
      )}

      {flashOpen && <FlashDialog presets={presets} maxModels={pedal.maxModels} onClose={() => setFlashOpen(false)} onDone={() => setLibraryOnPedal(true)} />}
      {rulesOpen && <IconRulesDialog rules={iconRules} onChange={setIconRules} onClose={() => setRulesOpen(false)} />}
      {firmwareOpen && firmware && <FirmwareDialog manifest={firmware} onClose={() => setFirmwareOpen(false)} />}
    </>
  );
}
