// Build the bank from the model library -> DFU trigger -> WebUSB flash.
import { useEffect, useState } from 'react';
import { X } from 'lucide-react';
import type { Preset } from '../lib/flash';
import { buildBankImage, flashBank } from '../lib/flash';
import { triggerDfuOverSerial, isWebSerialSupported } from '../lib/serial';
import { isWebUsbSupported } from '../lib/webdfu';
import { fetchModelFile } from '../lib/files';
import { Spinner } from './Spinner';

type Phase =
  | { step: 'building' }
  | { step: 'ready'; bank: Uint8Array; triggering: boolean }
  | { step: 'flashing'; percent: number; phase: 'erase' | 'write' }
  | { step: 'done'; bytes: number }
  | { step: 'error'; message: string; bank: Uint8Array | null };

const isDismiss = (err: unknown) => (err as DOMException)?.name === 'NotFoundError';
const message = (err: unknown) => String((err as Error)?.message ?? err);

interface Props {
  presets: Preset[];
  /** Models the pedal reads, as of the last read (16 before firmware 0.18). */
  maxModels: number;
  onClose: () => void;
  /** The library is on the pedal now. */
  onDone: () => void;
}

export function FlashDialog({ presets, maxModels, onClose, onDone }: Props) {
  const [phase, setPhase] = useState<Phase>({ step: 'building' });

  useEffect(() => {
    let canceled = false;
    buildBankImage(presets, fetchModelFile)
      .then((bank) => !canceled && setPhase({ step: 'ready', bank, triggering: false }))
      .catch((err) => !canceled && setPhase({ step: 'error', message: message(err), bank: null }));
    return () => {
      canceled = true;
    };
  }, [presets]);

  const trigger = async (bank: Uint8Array) => {
    setPhase({ step: 'ready', bank, triggering: true });
    try {
      await triggerDfuOverSerial();
      await new Promise((r) => setTimeout(r, 4000)); // re-enumerate as DFU
      setPhase({ step: 'ready', bank, triggering: false });
    } catch (err) {
      if (isDismiss(err)) setPhase({ step: 'ready', bank, triggering: false });
      else setPhase({ step: 'error', message: `Riavvio in DFU non riuscito: ${message(err)}`, bank });
    }
  };

  const flash = async (bank: Uint8Array) => {
    setPhase({ step: 'flashing', percent: 0, phase: 'erase' });
    try {
      await flashBank(bank, (written, total, p) =>
        setPhase({ step: 'flashing', percent: Math.round((written / total) * 100), phase: p }),
      );
      setPhase({ step: 'done', bytes: bank.length });
      onDone();
    } catch (err) {
      if (isDismiss(err)) setPhase({ step: 'ready', bank, triggering: false });
      else setPhase({ step: 'error', message: message(err), bank });
    }
  };

  const busy = phase.step === 'flashing';

  return (
    <div className="backdrop" onClick={busy ? undefined : onClose}>
      <div className="dialog" onClick={(e) => e.stopPropagation()}>
        <span className="label">Scrivi la libreria sul pedale</span>
        {!busy && phase.step !== 'done' && (
          <button className="btn-icon plain dialog-close" onClick={onClose} aria-label="Chiudi">
            <X size={14} />
          </button>
        )}

        {phase.step === 'building' && (
          <div className="status-row">
            <Spinner />
            <span className="muted">Preparazione del banco</span>
          </div>
        )}

        {phase.step === 'ready' && (
          <>
            <p className="muted">
              {presets.length} modelli, {(phase.bank.length / 1024).toFixed(1)} KB. I preset del pedale restano
              dove sono e ritrovano i loro modelli anche se hai cambiato l'ordine.
              {!isWebUsbSupported() && ' Questo browser non supporta WebUSB: usa Chrome o Edge.'}
            </p>
            {presets.length > maxModels && (
              <p className="error-text">
                Il firmware letto dal pedale usa solo i primi {maxModels} modelli: gli altri {presets.length - maxModels} non
                si vedranno. Installa prima il firmware 0.18 o successivo.
              </p>
            )}
            <div className="step">
              <span className="step-num">1</span>
              <div className="step-body">
                <strong>Metti il pedale in modalità DFU</strong>
                <p>Il pedale riceve il comando via USB, mostra "Aggiornamento firmware" e si riavvia nel bootloader. In alternativa tieni premuto BOOT e premi RESET sulla Seed.</p>
                <button className="btn" disabled={!isWebSerialSupported() || phase.triggering} onClick={() => trigger(phase.bank)}>
                  {phase.triggering ? 'Attendo il pedale' : 'Riavvia in DFU'}
                </button>
              </div>
            </div>
            <div className="step">
              <span className="step-num">2</span>
              <div className="step-body">
                <strong>Collega e scrivi</strong>
                <p>Scegli il dispositivo "DFU in FS Mode" o "Daisy Bootloader" nella finestra del browser.</p>
                <button className="btn btn-primary" disabled={!isWebUsbSupported() || phase.triggering} onClick={() => flash(phase.bank)}>
                  Collega e scrivi
                </button>
              </div>
            </div>
          </>
        )}

        {phase.step === 'flashing' && (
          <div className="status">
            <span className="muted">
              {phase.phase === 'erase' ? 'Cancellazione' : 'Scrittura'} {phase.percent}%
            </span>
            <div className="progress">
              <div className="progress-bar" style={{ width: `${phase.percent}%` }} />
            </div>
            <span className="muted">Non scollegare il pedale.</span>
          </div>
        )}

        {phase.step === 'done' && (
          <div className="status">
            <p>
              Scritti {(phase.bytes / 1024).toFixed(1)} KB. Il pedale si riavvia sull'ultimo preset usato, con la
              nuova libreria.
            </p>
            <button className="btn btn-primary" onClick={onClose}>Fatto</button>
          </div>
        )}

        {phase.step === 'error' && (
          <div className="status">
            <p className="error-text">{phase.message}</p>
            <div className="status-row">
              {phase.bank && (
                <button className="btn" onClick={() => setPhase({ step: 'ready', bank: phase.bank!, triggering: false })}>
                  Riprova
                </button>
              )}
              <button className="btn" onClick={onClose}>Chiudi</button>
            </div>
          </div>
        )}
      </div>
    </div>
  );
}
