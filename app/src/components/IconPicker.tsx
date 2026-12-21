// Picture of a library entry for the pedal's PLAY screen: one of the
// built-in pictures (lib/builtinIcons.ts), which the firmware carries too, or
// none. The bank stores only its number.
import { ImageOff } from 'lucide-react';
import type { Preset } from '../lib/flash';
import { BUILTIN_ICONS, builtinUrl, iconById } from '../lib/builtinIcons';

interface Props {
  preset: Preset;
  onChange: (icon: string | undefined) => void;
}

export function IconPicker({ preset, onChange }: Props) {
  const current = iconById(preset.icon);
  return (
    <div className="param icon-field">
      <span className="label">Icona sul pedale (schermata PLAY)</span>
      <div className="icon-row">
        {current ? <img className="icon-preview" src={builtinUrl(current)} alt="" /> : <div className="icon-preview empty" />}
        <div className="icon-side">
          <span className="muted small">{current ? current.label : 'Nessuna icona: il pedale mostra solo il nome.'}</span>
          {current && (
            <div className="icon-buttons">
              <button className="btn btn-small" onClick={() => onChange(undefined)}>
                <ImageOff size={14} />
                Nessuna
              </button>
            </div>
          )}
        </div>
      </div>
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
