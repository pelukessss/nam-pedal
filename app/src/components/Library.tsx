// Model library: the bank entries the pedal's presets pick as CH 1 and CH 2,
// up to MAX_MODELS, with the buttons that write it to the pedal or read it back.
import { ArrowDown, ArrowUp, Cpu, Download, Plus, Trash2, Zap } from 'lucide-react';
import type { Preset } from '../lib/flash';
import { MAX_MODELS, entryName, isReady } from '../lib/flash';
import { isWebSerialSupported } from '../lib/serial';
import { Spinner } from './Spinner';
import { builtinUrl, iconById } from '../lib/builtinIcons';

const chainLabel = (p: Preset) => (p.nam2 ? 'NAM → NAM' : p.ir ? 'NAM → IR' : p.nam ? 'NAM' : 'vuoto');

interface Props {
  models: Preset[];
  selected: number;
  /** Preset labels (P01 CH 1, ...) that use each model. */
  usedBy: string[][];
  /** False when the library was changed after the last write or read. */
  onPedal: boolean;
  reading: boolean;
  firmwareVersion: string | null;
  onSelect: (i: number) => void;
  onAdd: () => void;
  onMove: (i: number, dir: -1 | 1) => void;
  onRemove: (i: number) => void;
  onFlash: () => void;
  onRead: () => void;
  onFirmware: () => void;
}

export function Library(props: Props) {
  const { models, selected, usedBy, onPedal, reading, firmwareVersion } = props;
  const canSerial = isWebSerialSupported();
  const ready = models.length > 0 && models.every(isReady);

  return (
    <aside className="card">
      <div className="section-title">
        <span className="label">Libreria</span>
        <span className="label">{models.length}/{MAX_MODELS}</span>
      </div>
      <ol className="lib">
        {models.map((m, i) => (
          <li key={i} className={`lib-row${i === selected ? ' active' : ''}`}>
            <button className="lib-main" onClick={() => props.onSelect(i)}>
              <span className="lib-num">{String(i + 1).padStart(2, '0')}</span>
              {iconById(m.icon) ? <img className="lib-icon" src={builtinUrl(iconById(m.icon)!)} alt="" /> : <span className="lib-icon empty" />}
              <span className="lib-text">
                <span className="lib-name">{entryName(m) || 'Senza nome'}</span>
                <span className="lib-sub">
                  {chainLabel(m)}
                  {usedBy[i]?.length ? ` · ${usedBy[i].join(', ')}` : ''}
                </span>
              </span>
            </button>
            <span className="lib-tools">
              <button className="btn-icon plain" disabled={i === 0} onClick={() => props.onMove(i, -1)} aria-label="Sposta su">
                <ArrowUp size={14} />
              </button>
              <button className="btn-icon plain" disabled={i === models.length - 1} onClick={() => props.onMove(i, 1)} aria-label="Sposta giù">
                <ArrowDown size={14} />
              </button>
              <button
                className="btn-icon plain"
                onClick={() => props.onRemove(i)}
                aria-label="Togli dalla libreria"
                title={usedBy[i]?.length ? `Usato da ${usedBy[i].join(', ')}` : 'Togli dalla libreria'}
              >
                <Trash2 size={14} />
              </button>
            </span>
          </li>
        ))}
      </ol>
      <button className="btn btn-block" disabled={models.length >= MAX_MODELS} onClick={props.onAdd}>
        <Plus size={14} />
        Aggiungi modello
      </button>
      <p className={`lib-state${onPedal ? '' : ' warn'}`}>
        {onPedal ? 'La libreria è quella sul pedale.' : 'Modificata: scrivila sul pedale prima di scrivere i preset.'}
      </p>
      <button className="btn btn-primary btn-block" disabled={!ready || reading} onClick={props.onFlash}>
        <Zap size={14} />
        Scrivi libreria sul pedale
      </button>
      <button
        className="btn btn-block"
        disabled={!canSerial || reading}
        onClick={props.onRead}
        title={canSerial ? 'Legge libreria e preset dal pedale collegato' : 'Questo browser non supporta Web Serial: usa Chrome o Edge.'}
      >
        {reading ? <Spinner /> : <Download size={14} />}
        {reading ? 'Lettura dal pedale' : 'Leggi dal pedale'}
      </button>
      {firmwareVersion && (
        <button className="btn btn-block" disabled={reading} onClick={props.onFirmware} title="Installa o aggiorna il firmware del pedale">
          <Cpu size={14} />
          Installa firmware {firmwareVersion}
        </button>
      )}
    </aside>
  );
}
