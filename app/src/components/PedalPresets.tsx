// The pedal's 8 presets and global settings: edit, read from and write to the
// pedal over USB, back up to a file, and the Program Change map for the Helix.
import { useState } from 'react';
import { ChevronDown, ChevronRight, FileDown, FileUp, Printer, Download, Upload } from 'lucide-react';
import type { Preset } from '../lib/flash';
import { entryKey, entryName } from '../lib/flash';
import type { Field, PedalGlobals, PedalPreset, PedalPresets as Data } from '../lib/presets';
import { COLORS, GLOBAL_FIELDS, NAME_MAX, PRESET_FIELDS, cleanName, programFor } from '../lib/presets';
import { isWebSerialSupported } from '../lib/serial';
import { Spinner } from './Spinner';

/** Library index a preset channel points at: by key when set, else by index; -1 when missing. */
export function resolveModel(key: number, index: number, models: Preset[]): number {
  if (key) {
    const i = models.findIndex((m) => entryKey(m) === key);
    if (i >= 0) return i;
    return -1;
  }
  return index < models.length ? index : -1;
}

const code = (i: number) => `P${String(i + 1).padStart(2, '0')}`;

function NumberInput<K extends string>({ field, value, onChange }: { field: Field<K>; value: number; onChange: (v: number) => void }) {
  if (field.options) {
    return (
      <select className="input" value={value} onChange={(e) => onChange(Number(e.target.value))}>
        {field.options.map((o, i) => (
          <option key={o} value={field.min + i}>{o}</option>
        ))}
      </select>
    );
  }
  return (
    <span className="input-unit">
      <input
        className="input"
        type="number"
        min={field.min}
        max={field.max}
        step={field.step ?? 1}
        value={value}
        onChange={(e) => {
          const v = Number(e.target.value);
          if (Number.isFinite(v)) onChange(Math.min(field.max, Math.max(field.min, v)));
        }}
      />
      {field.unit && <span className="muted">{field.unit}</span>}
    </span>
  );
}

interface ModelSelectProps {
  models: Preset[];
  index: number;
  onChange: (i: number) => void;
  label: string;
}

function ModelSelect({ models, index, onChange, label }: ModelSelectProps) {
  return (
    <select className={`input${index < 0 ? ' input-warn' : ''}`} value={index} onChange={(e) => onChange(Number(e.target.value))} aria-label={label}>
      {index < 0 && <option value={-1}>(non in libreria)</option>}
      {models.map((m, i) => (
        <option key={i} value={i}>
          {String(i + 1).padStart(2, '0')} {entryName(m) || 'Senza nome'}
        </option>
      ))}
    </select>
  );
}

interface Props {
  data: Data;
  models: Preset[];
  busy: 'read' | 'write' | null;
  libraryOnPedal: boolean;
  onChange: (data: Data) => void;
  onRead: () => void;
  onWrite: () => void;
  onExport: () => void;
  onImport: (file: File) => void;
}

export function PedalPresets({ data, models, busy, libraryOnPedal, onChange, onRead, onWrite, onExport, onImport }: Props) {
  const [open, setOpen] = useState<number | null>(null);
  const [globalsOpen, setGlobalsOpen] = useState(false);
  const canSerial = isWebSerialSupported();

  const setPreset = (i: number, patch: Partial<PedalPreset>) =>
    onChange({ ...data, presets: data.presets.map((p, j) => (j === i ? { ...p, ...patch } : p)) });
  const setGlobal = (key: keyof PedalGlobals, v: number) => onChange({ ...data, globals: { ...data.globals, [key]: v } });
  const setChannel = (i: number, ch: 1 | 2, idx: number) =>
    setPreset(i, ch === 1 ? { m1: idx, k1: entryKey(models[idx]) } : { m2: idx, k2: entryKey(models[idx]) });

  const missing = data.presets.some((p) => resolveModel(p.k1, p.m1, models) < 0 || resolveModel(p.k2, p.m2, models) < 0);
  const ch = data.globals.ch;

  return (
    <section className="card wide">
      <div className="section-title">
        <span className="label">Preset del pedale</span>
        {busy && <Spinner />}
      </div>

      <div className="table-wrap">
        <table className="ptable">
          <thead>
            <tr>
              <th />
              <th>Preset</th>
              <th>Nome</th>
              <th>CH 1</th>
              <th>CH 2</th>
              <th>Gain</th>
              <th>Volume</th>
            </tr>
          </thead>
          <tbody>
            {data.presets.map((p, i) => {
              const m1 = resolveModel(p.k1, p.m1, models);
              const m2 = resolveModel(p.k2, p.m2, models);
              const expanded = open === i;
              return [
                <tr key={i} className={i === data.current ? 'current' : ''}>
                  <td>
                    <button className="btn-icon plain" onClick={() => setOpen(expanded ? null : i)} aria-label="Altri parametri">
                      {expanded ? <ChevronDown size={14} /> : <ChevronRight size={14} />}
                    </button>
                  </td>
                  <td>
                    <span className="pcode" style={{ color: COLORS[p.color]?.css }}>{code(i)}</span>
                  </td>
                  <td>
                    <span className="name-cell">
                      <select
                        className="input color-select"
                        value={p.color}
                        onChange={(e) => setPreset(i, { color: Number(e.target.value) })}
                        aria-label="Colore"
                        style={{ color: COLORS[p.color]?.css }}
                      >
                        {COLORS.map((c, ci) => (
                          <option key={c.name} value={ci} style={{ color: c.css }}>● {c.name}</option>
                        ))}
                      </select>
                      <input
                        className="input"
                        value={p.name}
                        maxLength={data.nameMax}
                        onChange={(e) => setPreset(i, { name: cleanName(e.target.value, data.nameMax) })}
                        aria-label="Nome"
                        title={
                          data.nameMax < NAME_MAX
                            ? `Massimo ${data.nameMax} caratteri: il firmware ${data.firmware} non ne accetta di più (dal firmware 0.7 sono ${NAME_MAX})`
                            : `Massimo ${data.nameMax} caratteri`
                        }
                      />
                    </span>
                  </td>
                  <td><ModelSelect models={models} index={m1} onChange={(v) => setChannel(i, 1, v)} label="Modello CH 1" /></td>
                  <td><ModelSelect models={models} index={m2} onChange={(v) => setChannel(i, 2, v)} label="Modello CH 2" /></td>
                  <td><NumberInput field={PRESET_FIELDS[0]} value={p.gain} onChange={(v) => setPreset(i, { gain: v })} /></td>
                  <td><NumberInput field={PRESET_FIELDS[1]} value={p.vol} onChange={(v) => setPreset(i, { vol: v })} /></td>
                </tr>,
                expanded && (
                  <tr key={`${i}-more`} className="more">
                    <td />
                    <td colSpan={6}>
                      <div className="param-grid">
                        {PRESET_FIELDS.slice(2).map((f) => (
                          <label key={f.key} className="param">
                            <span className="label">{f.label}</span>
                            <NumberInput field={f} value={p[f.key]} onChange={(v) => setPreset(i, { [f.key]: v })} />
                          </label>
                        ))}
                      </div>
                    </td>
                  </tr>
                ),
              ];
            })}
          </tbody>
        </table>
      </div>
      <p className="muted small">
        Il preset in evidenza è quello caricato sul pedale alla lettura. Le modifiche qui restano nell'app finché non le scrivi sul pedale;
        scriverle sostituisce gli 8 preset e scarta le modifiche non salvate sul pedale.
      </p>
      {missing && <p className="warn small">Alcuni canali usano un modello che non è nella libreria: sceglilo di nuovo.</p>}
      {!libraryOnPedal && <p className="warn small">La libreria nell'app è diversa da quella sul pedale: scrivi prima la libreria.</p>}

      <button className="disclosure" onClick={() => setGlobalsOpen(!globalsOpen)}>
        {globalsOpen ? <ChevronDown size={14} /> : <ChevronRight size={14} />}
        <span className="label">Impostazioni globali</span>
      </button>
      {globalsOpen && (
        <div className="param-grid">
          {GLOBAL_FIELDS.map((f) => (
            <label key={f.key} className="param">
              <span className="label">{f.label}</span>
              <NumberInput field={f} value={data.globals[f.key]} onChange={(v) => setGlobal(f.key, v)} />
            </label>
          ))}
        </div>
      )}

      <div className="button-row">
        <button className="btn" disabled={!canSerial || !!busy} onClick={onRead}>
          <Download size={14} /> Leggi preset
        </button>
        <button className="btn btn-primary" disabled={!canSerial || !!busy || missing || !libraryOnPedal} onClick={onWrite}>
          <Upload size={14} /> Scrivi preset sul pedale
        </button>
        <button className="btn" onClick={onExport}>
          <FileDown size={14} /> Esporta backup
        </button>
        <label className="btn">
          <FileUp size={14} /> Importa backup
          <input
            type="file"
            accept=".json,application/json"
            hidden
            onChange={(e) => {
              const f = e.target.files?.[0];
              if (f) onImport(f);
              e.target.value = '';
            }}
          />
        </label>
      </div>

      <div className="section-title midi-title">
        <span className="label">Mappa MIDI per la Helix (canale {ch})</span>
        <button className="btn-icon plain" onClick={() => window.print()} aria-label="Stampa" title="Stampa">
          <Printer size={14} />
        </button>
      </div>
      <div className="table-wrap">
        <table className="ptable midi">
          <thead>
            <tr>
              <th>Preset</th>
              <th>Nome</th>
              <th>PC per CH 1</th>
              <th>PC per CH 2</th>
            </tr>
          </thead>
          <tbody>
            {data.presets.map((p, i) => (
              <tr key={i}>
                <td>{code(i)}</td>
                <td>{p.name}</td>
                <td>{programFor(i, 0)}</td>
                <td>{programFor(i, 1)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
      <p className="muted small">
        Program Change sul canale {ch} della Helix (Command Center, Bank/Prog). CC{data.globals.ccc} sceglie CH 1/CH 2 senza cambiare
        preset, CC{data.globals.ccb} il bypass. La colonna CH 2 segue la mappa proposta il 17/12/2026 (PC 64-127): il firmware 0.6
        accetta ancora solo PC 0-7.
      </p>
    </section>
  );
}
