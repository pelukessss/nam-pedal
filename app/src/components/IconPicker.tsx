// Picture of a library entry for the pedal's PLAY screen: one of the
// built-in pictures (lib/builtinIcons.ts), which the firmware carries too, or
// none (the pedal then shows the standard amp's face). The bank stores only its number, which also picks the full-screen
// amp face PLAY shows (in colour with the effect on, in greys in bypass). By default the icon rules
// (lib/iconRules.ts) pick it from the captures; choosing one here keeps it.
import { ImageOff, ListChecks, Wand2 } from 'lucide-react';
import type { Preset } from '../lib/flash';
import { BUILTIN_ICONS, builtinUrl, faceUrl, iconById } from '../lib/builtinIcons';
import type { IconChoice } from '../lib/iconRules';
import { FIELD_LABEL, isAutoIcon } from '../lib/iconRules';

interface Props {
  preset: Preset;
  /** What the rules would pick for this entry now. */
  choice: IconChoice | null;
  /** A picture chosen by hand (none included). */
  onChange: (icon: string | undefined) => void;
  /** Back to the rules' choice. */
  onAuto: () => void;
  onRules: () => void;
}

const FAMILY: Record<string, string> = { amp: 'ampli', pedal: 'pedale', preamp: 'preamp', cab: 'cabinet' };

function explain(c: IconChoice | null, twoBlocks: boolean): string {
  if (!c) return 'Le regole non trovano un\'icona: i dati della cattura non indicano il tipo di gear.';
  const where = twoBlocks ? ` del blocco ${c.block}` : '';
  if (c.rule) return `Regola: «${c.keyword}» nel campo ${FIELD_LABEL[c.field!]}${where} (priorità ${c.rule.priority}).`;
  const fam = c.family ? FAMILY[c.family] : 'tipo sconosciuto';
  return `Nessuna regola${where}: icona di ripiego per ${fam}${c.toneType ? `, tono ${c.toneType.replace('_', ' ')}` : ''}.`;
}

export function IconPicker({ preset, choice, onChange, onAuto, onRules }: Props) {
  const current = iconById(preset.icon);
  const face = current ?? iconById('standard');
  const auto = isAutoIcon(preset);
  const suggested = iconById(choice?.icon);
  return (
    <div className="param icon-field">
      <span className="label">Icona e faccia sul pedale (schermata PLAY)</span>
      <div className="icon-row">
        {current ? <img className="icon-preview" src={builtinUrl(current)} alt="" /> : <div className="icon-preview empty" />}
        <div className="icon-side">
          <span className="muted small">
            {current ? current.label : 'Nessuna icona: il pedale mostra la faccia standard.'}
            {auto ? ' · automatica' : ' · scelta a mano'}
          </span>
          {auto && preset.nam && <span className="muted small">{explain(choice, !!preset.nam2)}</span>}
          {!auto && suggested && suggested.id !== current?.id && (
            <span className="muted small">Le regole sceglierebbero: {suggested.label}.</span>
          )}
          <div className="icon-buttons">
            {!auto && (
              <button className="btn btn-small" onClick={onAuto}>
                <Wand2 size={14} />
                Automatica
              </button>
            )}
            {(current || auto) && (
              <button className="btn btn-small" onClick={() => onChange(undefined)}>
                <ImageOff size={14} />
                Nessuna
              </button>
            )}
            <button className="btn btn-small" onClick={onRules}>
              <ListChecks size={14} />
              Regole
            </button>
          </div>
        </div>
      </div>
      {face && (
        <figure className="face-preview">
          <img src={faceUrl(face)} alt={`Faccia ${face.label}`} width={320} height={240} />
          <figcaption className="muted small">
            Faccia a schermo intero: le tre manopole sono E1, E2, E3 (GAIN, VOL, PRE; con E2 tenuto BASS, MID,
            TRE). In bypass il pedale la mostra in grigi.
          </figcaption>
        </figure>
      )}
      <div className="icon-grid" role="radiogroup" aria-label="Icone">
        {BUILTIN_ICONS.map((icon) => (
          <button
            key={icon.id}
            className={`icon-choice${current?.id === icon.id ? ' active' : ''}`}
            role="radio"
            aria-checked={current?.id === icon.id}
            title={icon.label}
            onClick={() => onChange(icon.id)}
          >
            <img src={builtinUrl(icon)} alt={icon.label} />
          </button>
        ))}
      </div>
    </div>
  );
}
