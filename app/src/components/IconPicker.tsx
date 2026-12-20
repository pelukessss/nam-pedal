// Picture of a library entry for the pedal's PLAY screen (lib/icon.ts): by
// default the TONE3000 tone's picture, or one of the app's own (builtinIcons),
// or one from the computer, or none.
// The preview is the 96x96 picture the pedal will get.
import { useEffect, useState } from 'react';
import { ImageOff, ImagePlus, RotateCcw } from 'lucide-react';
import type { Preset } from '../lib/flash';
import { fileToIcon, iconPreview, iconSource } from '../lib/icon';
import { BUILTIN_ICONS, builtinById, builtinRef, builtinUrl, isBuiltin } from '../lib/builtinIcons';

interface Props {
  preset: Preset;
  onChange: (image: string | null | undefined) => void;
  onError: (message: string) => void;
}

export function IconPicker({ preset, onChange, onError }: Props) {
  const source = iconSource(preset);
  const [preview, setPreview] = useState<string | null>(null);
  const [failed, setFailed] = useState(false);

  useEffect(() => {
    let canceled = false;
    setFailed(false);
    iconPreview(preset)
      .then((url) => !canceled && setPreview(url))
      .catch(() => {
        if (canceled) return;
        setPreview(null);
        setFailed(true);
      });
    return () => {
      canceled = true;
    };
    // Only the picture's source matters, not the rest of the entry.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [source]);

  const pick = async (file: File) => {
    try {
      onChange(await fileToIcon(file));
    } catch (err) {
      onError(`${file.name}: ${(err as Error).message}`);
    }
  };

  const fromTone = !!preset.nam?.tone.images?.[0];
  const state =
    preset.image === null
      ? 'Nessuna immagine: il pedale mostra solo il nome.'
      : failed
        ? 'Immagine non leggibile: il pedale mostrerà solo il nome.'
        : typeof preset.image === 'string' && isBuiltin(preset.image)
          ? `Icona: ${builtinById(preset.image)?.label ?? 'non più disponibile'}.`
          : typeof preset.image === 'string'
          ? 'Immagine dal computer.'
          : source
            ? 'Immagine del tono TONE3000.'
            : 'Il tono non ha immagini: scegline una dal computer.';

  return (
    <div className="param icon-field">
      <span className="label">Immagine sul pedale (schermata PLAY, 96×96)</span>
      <div className="icon-row">
        {preview ? <img className="icon-preview" src={preview} alt="" /> : <div className="icon-preview empty" />}
        <div className="icon-side">
          <span className="muted small">{state}</span>
          <div className="icon-buttons">
            <label className="btn btn-small">
              <ImagePlus size={14} />
              Dal computer
              <input type="file" accept="image/*" hidden onChange={(e) => { const f = e.target.files?.[0]; if (f) pick(f); e.target.value = ''; }} />
            </label>
            {preset.image !== undefined && fromTone && (
              <button className="btn btn-small" onClick={() => onChange(undefined)}>
                <RotateCcw size={14} />
                Usa quella del tono
              </button>
            )}
            {preset.image !== null && (
              <button className="btn btn-small" onClick={() => onChange(null)}>
                <ImageOff size={14} />
                Nessuna
              </button>
            )}
          </div>
        </div>
      </div>
      <div className="icon-grid" role="radiogroup" aria-label="Icone dell'app">
        {BUILTIN_ICONS.map((icon) => {
          const ref = builtinRef(icon.id);
          return (
            <button
              key={icon.id}
              className={`icon-choice${preset.image === ref ? ' active' : ''}`}
              role="radio"
              aria-checked={preset.image === ref}
              title={icon.label}
              onClick={() => onChange(ref)}
            >
              <img src={builtinUrl(icon)} alt={icon.label} />
            </button>
          );
        })}
      </div>
    </div>
  );
}
