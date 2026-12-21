// The rules that give each library entry its picture on their own
// (lib/iconRules.ts): a tester, the fallback pictures, and the rule table,
// all editable, with export, import and a return to the defaults.
import { useMemo, useRef, useState } from 'react';
import { Download, Plus, RotateCcw, Trash2, Upload, X } from 'lucide-react';
import { BUILTIN_ICONS, builtinUrl, iconById } from '../lib/builtinIcons';
import type { GearFamily, IconFallback, IconRule, IconRuleSet, ToneType } from '../lib/iconRules';
import { FIELD_LABEL, GEAR_FAMILIES, TONE_TYPES, chooseIcon, defaultRuleSet, isDefaultRuleSet, normalizeRuleSet } from '../lib/iconRules';

const FAMILY_LABEL: Record<GearFamily | 'unknown', string> = {
  amp: 'Ampli',
  pedal: 'Pedale',
  preamp: 'Preamp / studio',
  cab: 'Cabinet (IR)',
  unknown: 'Tipo sconosciuto',
};
const TONE_LABEL: Record<ToneType | 'default', string> = {
  clean: 'clean',
  crunch: 'crunch',
  overdrive: 'overdrive',
  hi_gain: 'hi gain',
  fuzz: 'fuzz',
  default: 'non indicato',
};
const isIcon = (id: string) => !!iconById(id);
const list = (s: string) => s.split(',').map((k) => k.trim()).filter(Boolean);

interface Props {
  rules: IconRuleSet;
  onChange: (set: IconRuleSet) => void;
  onClose: () => void;
}

function IconSelect({ value, onChange, allowNone }: { value: string; onChange: (id: string) => void; allowNone?: boolean }) {
  const icon = iconById(value);
  return (
    <span className="rule-icon">
      {icon ? <img src={builtinUrl(icon)} alt="" /> : <span className="rule-icon-empty" />}
      <select className="input" value={value} onChange={(e) => onChange(e.target.value)}>
        {allowNone && <option value="">Nessuna</option>}
        {!icon && !allowNone && <option value={value}>{value || '?'}</option>}
        {BUILTIN_ICONS.map((i) => (
          <option key={i.id} value={i.id}>{i.label}</option>
        ))}
      </select>
    </span>
  );
}

export function IconRulesDialog({ rules, onChange, onClose }: Props) {
  const [filter, setFilter] = useState('');
  const [test, setTest] = useState('');
  const [testFamily, setTestFamily] = useState<GearFamily | ''>('');
  const [message, setMessage] = useState<string | null>(null);
  // Bumped when the whole table is replaced, so the keyword boxes show the new text.
  const [gen, setGen] = useState(0);
  const fileRef = useRef<HTMLInputElement>(null);

  const setRule = (id: string, fn: (r: IconRule) => IconRule) => onChange({ ...rules, rules: rules.rules.map((r) => (r.id === id ? fn(r) : r)) });
  const setFallback = (fam: keyof IconFallback, t: ToneType | 'default', icon: string) =>
    onChange({ ...rules, fallback: { ...rules.fallback, [fam]: { ...rules.fallback[fam], [t]: icon } } });

  const addRule = () => {
    const id = `u${Date.now().toString(36)}`;
    onChange({ ...rules, rules: [{ id, icon: 'brit-plexi', gear: ['amp', 'preamp'], priority: 120, keywords: [], exclude: [], enabled: true }, ...rules.rules] });
    setFilter('');
  };

  const shown = useMemo(() => {
    const q = filter.trim().toLowerCase();
    if (!q) return rules.rules;
    return rules.rules.filter(
      (r) => r.keywords.some((k) => k.toLowerCase().includes(q)) || (iconById(r.icon)?.label.toLowerCase().includes(q) ?? false),
    );
  }, [rules.rules, filter]);

  const result = useMemo(() => {
    if (!test.trim()) return null;
    return chooseIcon(
      { family: testFamily || null, toneType: null, text: { model: '', make: '', name: test, tags: '', description: '' } },
      rules,
      isIcon,
    );
  }, [test, testFamily, rules]);

  const exportRules = () => {
    const url = URL.createObjectURL(new Blob([JSON.stringify({ app: 'nam-pedal-icon-rules', version: 1, ...rules }, null, 1)], { type: 'application/json' }));
    const a = document.createElement('a');
    a.href = url;
    a.download = 'nam-pedal-regole-icone.json';
    a.click();
    URL.revokeObjectURL(url);
  };

  const importRules = async (file: File) => {
    try {
      const raw = JSON.parse(await file.text());
      const src = raw?.iconRules ?? raw; // a whole app backup works too
      if (!Array.isArray(src?.rules)) throw new Error('nel file non ci sono regole.');
      onChange(normalizeRuleSet(src));
      setGen((g) => g + 1);
      setMessage(`Importate ${src.rules.length} regole.`);
    } catch (err) {
      setMessage(`File non valido: ${(err as Error).message}`);
    }
  };

  const reset = () => {
    if (window.confirm('Tornare alle regole predefinite? Le modifiche fatte qui si perdono (esportale prima, se vuoi tenerle).')) {
      onChange(defaultRuleSet());
      setGen((g) => g + 1);
      setMessage('Regole predefinite ripristinate.');
    }
  };

  return (
    <div className="backdrop" onClick={onClose}>
      <div className="dialog dialog-wide" onClick={(e) => e.stopPropagation()}>
        <span className="label">Regole per le icone automatiche</span>
        <button className="btn-icon plain dialog-close" onClick={onClose} aria-label="Chiudi">
          <X size={14} />
        </button>
        <p className="muted small">
          Ogni modello riceve l'icona da solo, leggendo i dati della cattura: tipo di gear, marca, modello, nome e tag di
          TONE3000 (la descrizione solo se il resto non dice nulla). Vince la regola con la priorità più alta tra quelle che
          valgono per quel tipo di gear; se nessuna scatta, si usa l'icona di ripiego. Le parole chiave ignorano maiuscole,
          spazi e trattini ("jcm 800" trova "JCM-800"); un * finale trova anche le parole più lunghe ("5150*" trova
          "5150III"). Un'icona scelta a mano non viene toccata. Le modifiche valgono subito per tutta la libreria.
        </p>

        <div className="rules-test">
          <span className="label">Prova</span>
          <div className="rules-test-row">
            <input className="input" placeholder="Es. Marshall JCM800 2203 boosted" value={test} onChange={(e) => setTest(e.target.value)} />
            <select className="input" value={testFamily} onChange={(e) => setTestFamily(e.target.value as GearFamily | '')}>
              <option value="">Tipo sconosciuto</option>
              {GEAR_FAMILIES.map((f) => (
                <option key={f} value={f}>{FAMILY_LABEL[f]}</option>
              ))}
            </select>
          </div>
          {result !== null && (
            <div className="rules-test-result">
              {iconById(result?.icon ?? '') ? <img className="lib-icon" src={builtinUrl(iconById(result!.icon)!)} alt="" /> : <span className="lib-icon empty" />}
              <span className="muted small">
                {!result
                  ? 'Nessuna icona.'
                  : result.rule
                    ? `${iconById(result.icon)?.label}: parola «${result.keyword}» (priorità ${result.rule.priority}).`
                    : `${iconById(result.icon)?.label}: nessuna regola, icona di ripiego.`}
              </span>
            </div>
          )}
        </div>

        <details className="rules-details">
          <summary className="label">Icone di ripiego (nessuna regola scattata)</summary>
          <div className="rules-table-wrap">
            <table className="rules-fallback">
              <thead>
                <tr>
                  <th>Tipo di gear / tono</th>
                  {[...TONE_TYPES, 'default' as const].map((t) => (
                    <th key={t}>{TONE_LABEL[t]}</th>
                  ))}
                </tr>
              </thead>
              <tbody>
                {(Object.keys(rules.fallback) as (keyof IconFallback)[]).map((fam) => (
                  <tr key={fam}>
                    <td>{FAMILY_LABEL[fam]}</td>
                    {[...TONE_TYPES, 'default' as const].map((t) => (
                      <td key={t}>
                        <IconSelect value={rules.fallback[fam][t]} allowNone onChange={(id) => setFallback(fam, t, id)} />
                      </td>
                    ))}
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
          <p className="muted small">Il tono è il campo tone_type del file .nam; "non indicato" vale quando manca.</p>
        </details>

        <div className="rules-toolbar">
          <input className="input" placeholder="Cerca parola chiave o icona" value={filter} onChange={(e) => setFilter(e.target.value)} />
          <button className="btn btn-small" onClick={addRule}>
            <Plus size={14} />
            Nuova regola
          </button>
        </div>
        <span className="muted small">
          {rules.rules.length} regole, {rules.rules.reduce((n, r) => n + r.keywords.length, 0)} parole chiave
          {isDefaultRuleSet(rules) ? ' (predefinite)' : ' (modificate)'}. Campi in cui si cerca: {Object.values(FIELD_LABEL).join(', ')}.
        </span>

        <ol className="rules-list">
          {shown.map((r) => (
            <li key={`${r.id}-${gen}`} className={`rule${r.enabled ? '' : ' off'}`}>
              <div className="rule-head">
                <label className="rule-check" title="Regola attiva">
                  <input type="checkbox" checked={r.enabled} onChange={(e) => setRule(r.id, (x) => ({ ...x, enabled: e.target.checked }))} />
                </label>
                <IconSelect value={r.icon} onChange={(icon) => setRule(r.id, (x) => ({ ...x, icon }))} />
                <span className="rule-gear" title="Tipi di gear a cui vale la regola (nessuno = tutti)">
                  {GEAR_FAMILIES.map((f) => (
                    <button
                      key={f}
                      className={`chip${r.gear.includes(f) ? ' active' : ''}`}
                      onClick={() => setRule(r.id, (x) => ({ ...x, gear: x.gear.includes(f) ? x.gear.filter((g) => g !== f) : [...x.gear, f] }))}
                    >
                      {FAMILY_LABEL[f].split(' ')[0]}
                    </button>
                  ))}
                </span>
                <label className="input-unit" title="Priorità: vince la più alta">
                  <span className="muted small">priorità</span>
                  <input
                    className="input"
                    type="number"
                    value={r.priority}
                    onChange={(e) => setRule(r.id, (x) => ({ ...x, priority: Number(e.target.value) || 0 }))}
                  />
                </label>
                <button
                  className="btn-icon plain"
                  aria-label="Elimina regola"
                  onClick={() => onChange({ ...rules, rules: rules.rules.filter((x) => x.id !== r.id) })}
                >
                  <Trash2 size={14} />
                </button>
              </div>
              <textarea
                className="input rule-words"
                rows={2}
                placeholder="Parole chiave, separate da virgole"
                defaultValue={r.keywords.join(', ')}
                onBlur={(e) => setRule(r.id, (x) => ({ ...x, keywords: list(e.target.value) }))}
              />
              <input
                className="input rule-exclude"
                placeholder="Esclusioni: se c'è una di queste parole la regola non vale"
                defaultValue={r.exclude.join(', ')}
                onBlur={(e) => setRule(r.id, (x) => ({ ...x, exclude: list(e.target.value) }))}
              />
            </li>
          ))}
          {shown.length === 0 && <li className="muted small">Nessuna regola trovata.</li>}
        </ol>

        {message && <p className="muted small">{message}</p>}
        <div className="button-row">
          <button className="btn btn-small" onClick={exportRules}>
            <Download size={14} />
            Esporta
          </button>
          <button className="btn btn-small" onClick={() => fileRef.current?.click()}>
            <Upload size={14} />
            Importa
          </button>
          <input
            ref={fileRef}
            type="file"
            accept=".json,application/json"
            hidden
            onChange={(e) => {
              const f = e.target.files?.[0];
              if (f) importRules(f);
              e.target.value = '';
            }}
          />
          <button className="btn btn-small" disabled={isDefaultRuleSet(rules)} onClick={reset}>
            <RotateCcw size={14} />
            Ripristina predefinite
          </button>
        </div>
      </div>
    </div>
  );
}
