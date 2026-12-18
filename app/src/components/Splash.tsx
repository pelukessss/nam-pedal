import { Tone3000Logo } from './Brand';

interface Props {
  signedIn: boolean;
  busy: boolean;
  onContinue: () => void;
  /** Enter without a TONE3000 account: files from the computer only. */
  onLocal: () => void;
}

export function Splash({ signedIn, busy, onContinue, onLocal }: Props) {
  const cta = busy ? 'In attesa di TONE3000' : signedIn ? 'Apri la libreria' : 'Accedi con TONE3000';
  return (
    <section className="splash">
      <div className="splash-brand">
        <span className="splash-pedal">PEDALE NAM</span>
      </div>
      <p className="splash-copy">
        Carica nel pedale la libreria di modelli NAM A2-Lite e IR di cassa, da TONE3000 o dal computer, e
        organizza gli 8 preset con i loro canali CH 1 e CH 2, via USB.
      </p>
      <button className="btn btn-primary" disabled={busy} onClick={onContinue}>
        {cta}
      </button>
      {!signedIn && (
        <button className="btn" disabled={busy} onClick={onLocal}>
          Continua senza account (solo file dal computer)
        </button>
      )}
      <span className="splash-powered">
        Modelli da <Tone3000Logo className="splash-logo-small" />
      </span>
    </section>
  );
}
