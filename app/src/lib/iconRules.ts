// Picks a library entry's picture on its own, from what the captures say
// about themselves: the .nam metadata (name, gear_make, gear_model,
// gear_type, tone_type) and the TONE3000 tone (title, makes, tags,
// description, gear).
//
// 1. Gear family from the .nam gear_type, else from the tone's gear: amp,
//    pedal, preamp (rack and studio) or cab. Rules list the families they
//    apply to, so "Plexi Drive" on a pedal is not a plexi head. A capture
//    with no gear type at all is matched against every rule.
// 2. Rules: keywords looked up in model, make, name and tags; the matching
//    rule with the highest priority wins, then the field (model > make >
//    name > tags), then the order in the table. The description is only
//    read when nothing else matched, since it often names other gear.
// 3. No rule: the fallback picture for the family and the tone type.
//
// An entry with two captures (NAM -> NAM) takes a rule match over a
// fallback, then the amp over the preamp and the pedal, then block 1. A
// capture that says nothing of itself (no gear, no tone) comes last.
//
// Rules and fallbacks are the user's to edit (IconRulesDialog), kept in
// localStorage and in backups; the defaults are in iconRulesDefault.ts.
// The firmware is not involved: the bank still stores one picture number.

import type { NamBlock, Preset } from './flash';
import { DEFAULT_ICON_FALLBACK, DEFAULT_ICON_RULES } from './iconRulesDefault.ts';

export type GearFamily = 'amp' | 'pedal' | 'preamp' | 'cab';
export const GEAR_FAMILIES: GearFamily[] = ['amp', 'pedal', 'preamp', 'cab'];
export type ToneType = 'clean' | 'crunch' | 'overdrive' | 'hi_gain' | 'fuzz';
export const TONE_TYPES: ToneType[] = ['clean', 'crunch', 'overdrive', 'hi_gain', 'fuzz'];

export interface IconRule {
  id: string;
  /** Built-in picture id (builtinIcons.ts). */
  icon: string;
  /** Families the rule applies to; empty = all. */
  gear: GearFamily[];
  priority: number;
  keywords: string[];
  /** Any of these in the same capture rules the rule out. */
  exclude: string[];
  enabled: boolean;
}

/** Picture by family (plus `unknown`) and tone type (plus `default`); '' = none. */
export type IconFallback = Record<GearFamily | 'unknown', Record<ToneType | 'default', string>>;

export interface IconRuleSet {
  rules: IconRule[];
  fallback: IconFallback;
}

export const defaultRuleSet = (): IconRuleSet => ({
  rules: DEFAULT_ICON_RULES.map((r) => ({ ...r, gear: [...r.gear], keywords: [...r.keywords], exclude: [...r.exclude] })),
  fallback: JSON.parse(JSON.stringify(DEFAULT_ICON_FALLBACK)),
});

// --- Text matching -----------------------------------------------------------

/** Lower case, no accents, "+" as "plus", everything else but letters and digits a break. */
export function tokenize(text: string): string[] {
  return text
    .normalize('NFD')
    .replace(/[\u0300-\u036f]/g, '')
    .toLowerCase()
    .replace(/\+/g, ' plus ')
    .split(/[^a-z0-9]+/)
    .filter(Boolean);
}

interface Keyword {
  text: string; // as the user wrote it
  compact: string; // tokens joined
  prefix: boolean; // trailing *
}

function compileKeyword(text: string): Keyword | null {
  const prefix = text.trim().endsWith('*');
  const compact = tokenize(text.replace(/\*/g, ' ')).join('');
  return compact ? { text: text.trim(), compact, prefix } : null;
}

/**
 * The keyword equals a run of consecutive words, spaces and punctuation
 * aside: "jcm 800" finds "JCM800" and "jcm-800", "tubescreamer" finds
 * "Tube Screamer". With a trailing * the run may go on ("5150*": 5150III).
 */
function matches(tokens: string[], kw: Keyword): boolean {
  for (let i = 0; i < tokens.length; i++) {
    let acc = '';
    for (let j = i; j < tokens.length && j < i + 6; j++) {
      acc += tokens[j];
      if (acc === kw.compact) return true;
      if (acc.length >= kw.compact.length) {
        if (kw.prefix && acc.startsWith(kw.compact)) return true;
        break;
      }
      if (!kw.compact.startsWith(acc)) break;
    }
  }
  return false;
}

// --- What a capture says about itself ----------------------------------------

export type Field = 'model' | 'make' | 'name' | 'tags' | 'description';
export const FIELD_LABEL: Record<Field, string> = {
  model: 'modello (gear_model)',
  make: 'marca',
  name: 'nome',
  tags: 'tag di TONE3000',
  description: 'descrizione',
};
/** Earlier fields win ties; the description is read only when nothing else matched. */
const FIELDS: Field[] = ['model', 'make', 'name', 'tags', 'description'];

export interface CaptureInfo {
  family: GearFamily | null;
  toneType: ToneType | null;
  text: Record<Field, string>;
}

interface NamMetadata {
  name?: unknown;
  gear_make?: unknown;
  gear_model?: unknown;
  gear_type?: unknown;
  tone_type?: unknown;
}

const str = (v: unknown) => (typeof v === 'string' ? v : '');

const NAM_GEAR: Record<string, GearFamily> = {
  amp: 'amp',
  pedal_amp: 'amp',
  amp_cab: 'amp',
  amp_pedal_cab: 'amp',
  pedal: 'pedal',
  preamp: 'preamp',
  studio: 'preamp',
};
const T3K_GEAR: Record<string, GearFamily> = { amp: 'amp', 'full-rig': 'amp', pedal: 'pedal', outboard: 'preamp', ir: 'cab' };

/** What one chain block says about its gear. */
export function captureInfo(block: Pick<NamBlock, 'tone' | 'model'> & { namJson?: unknown }): CaptureInfo {
  const json = block.namJson as { metadata?: NamMetadata } | null | undefined;
  const meta: NamMetadata = json && typeof json === 'object' && json.metadata && typeof json.metadata === 'object' ? json.metadata : {};
  const tone = block.tone as typeof block.tone & { makes?: { name?: unknown }[]; tags?: { name?: unknown }[] };
  // Files from the computer get a made-up tone (files.ts): its gear is a guess.
  const local = !tone.id;
  const family = NAM_GEAR[str(meta.gear_type)] ?? (local ? null : T3K_GEAR[tone.gear] ?? null);
  const toneType = (TONE_TYPES as string[]).includes(str(meta.tone_type)) ? (str(meta.tone_type) as ToneType) : null;
  const names = (list: unknown) => (Array.isArray(list) ? list.map((x) => str(x?.name)).join(' · ') : '');
  return {
    family,
    toneType,
    text: {
      model: str(meta.gear_model),
      make: [str(meta.gear_make), names(tone.makes)].filter(Boolean).join(' · '),
      name: [str(meta.name), block.model.name, tone.title].filter(Boolean).join(' · '),
      tags: names(tone.tags),
      description: str(tone.description),
    },
  };
}

// --- Choosing ----------------------------------------------------------------

export interface IconChoice {
  icon: string;
  /** Chain block the picture comes from. */
  block: 1 | 2;
  family: GearFamily | null;
  toneType: ToneType | null;
  /** The rule that matched, with the keyword and where it was found; absent = fallback. */
  rule?: IconRule;
  keyword?: string;
  field?: Field;
}

interface Compiled {
  rule: IconRule;
  order: number;
  keywords: Keyword[];
  exclude: Keyword[];
}

const compiledCache = new WeakMap<IconRule[], Compiled[]>();
function compile(rules: IconRule[]): Compiled[] {
  let c = compiledCache.get(rules);
  if (!c) {
    c = rules.map((rule, order) => ({
      rule,
      order,
      keywords: rule.keywords.map(compileKeyword).filter((k): k is Keyword => !!k),
      exclude: rule.exclude.map(compileKeyword).filter((k): k is Keyword => !!k),
    }));
    compiledCache.set(rules, c);
  }
  return c;
}

/** Best rule for one capture, or the fallback. */
export function chooseIcon(info: CaptureInfo, set: IconRuleSet, isIcon: (id: string) => boolean): Omit<IconChoice, 'block'> | null {
  const tokens = Object.fromEntries(FIELDS.map((f) => [f, tokenize(info.text[f])])) as Record<Field, string[]>;
  const all = FIELDS.flatMap((f) => (f === 'description' ? [] : tokens[f]));
  const rules = compile(set.rules).filter(
    (c) =>
      c.rule.enabled &&
      isIcon(c.rule.icon) &&
      (info.family === null || c.rule.gear.length === 0 || c.rule.gear.includes(info.family)) &&
      !c.exclude.some((k) => matches(all, k) || matches(tokens.description, k)),
  );

  for (const pass of [FIELDS.slice(0, 4), ['description'] as Field[]]) {
    let best: { c: Compiled; field: number; kw: Keyword } | null = null;
    for (const c of rules) {
      for (let f = 0; f < pass.length; f++) {
        const kw = c.keywords.find((k) => matches(tokens[pass[f]], k));
        if (!kw) continue;
        if (
          !best ||
          c.rule.priority > best.c.rule.priority ||
          (c.rule.priority === best.c.rule.priority && (f < best.field || (f === best.field && c.order < best.c.order)))
        ) {
          best = { c, field: f, kw };
        }
        break;
      }
    }
    if (best) {
      return { icon: best.c.rule.icon, family: info.family, toneType: info.toneType, rule: best.c.rule, keyword: best.kw.text, field: pass[best.field] };
    }
  }

  const row = set.fallback[info.family ?? 'unknown'];
  const icon = row?.[info.toneType ?? 'default'] || row?.default || '';
  return icon && isIcon(icon) ? { icon, family: info.family, toneType: info.toneType } : null;
}

const KIND_RANK: Record<string, number> = { preamp: 1, 'cab-412': 2, overdrive: 3, distortion: 3, fuzz: 3, boost: 3 };
const rank = (c: Omit<IconChoice, 'block'>) => (c.rule ? 0 : c.family || c.toneType ? 10 : 20) + (KIND_RANK[c.icon] ?? 0);

/** Picture for a library entry from its NAM blocks, or null when nothing fits. */
export function autoIcon(p: Preset, set: IconRuleSet, isIcon: (id: string) => boolean): IconChoice | null {
  const choices: IconChoice[] = [];
  ([[p.nam, 1], [p.nam2, 2]] as const).forEach(([b, block]) => {
    if (!b) return;
    const c = chooseIcon(captureInfo(b), set, isIcon);
    if (c) choices.push({ ...c, block });
  });
  choices.sort((a, b) => rank(a) - rank(b) || a.block - b.block);
  return choices[0] ?? null;
}

/** The entry follows the rules: set so, or never given a picture by hand. */
export const isAutoIcon = (p: Preset) => p.iconMode === 'auto' || (p.iconMode === undefined && !p.icon);

// --- Storage -----------------------------------------------------------------

const KEY = 'nam_pedal_icon_rules_v1';

const strings = (v: unknown) => (Array.isArray(v) ? v.filter((s): s is string => typeof s === 'string') : []);

/** Rules and fallbacks from storage or a backup, made safe; anything missing comes from the defaults. */
export function normalizeRuleSet(raw: unknown): IconRuleSet {
  const def = defaultRuleSet();
  if (!raw || typeof raw !== 'object') return def;
  const r = raw as Partial<IconRuleSet>;
  const rules = Array.isArray(r.rules)
    ? r.rules
        .filter((x): x is IconRule => !!x && typeof x === 'object')
        .map((x, i) => ({
          id: typeof x.id === 'string' && x.id ? x.id : `u${i}`,
          icon: typeof x.icon === 'string' ? x.icon : '',
          gear: strings(x.gear).filter((g): g is GearFamily => (GEAR_FAMILIES as string[]).includes(g)),
          priority: Number.isFinite(x.priority) ? Number(x.priority) : 50,
          keywords: strings(x.keywords),
          exclude: strings(x.exclude),
          enabled: x.enabled !== false,
        }))
    : def.rules;
  const fallback = def.fallback;
  if (r.fallback && typeof r.fallback === 'object') {
    for (const fam of Object.keys(fallback) as (keyof IconFallback)[]) {
      const row = (r.fallback as Partial<IconFallback>)[fam];
      if (!row || typeof row !== 'object') continue;
      for (const t of Object.keys(fallback[fam]) as (ToneType | 'default')[]) {
        if (typeof row[t] === 'string') fallback[fam][t] = row[t];
      }
    }
  }
  return { rules, fallback };
}

export function loadRuleSet(): IconRuleSet {
  try {
    const raw = localStorage.getItem(KEY);
    return raw ? normalizeRuleSet(JSON.parse(raw)) : defaultRuleSet();
  } catch {
    return defaultRuleSet();
  }
}

/** Stores the set; the defaults are stored as nothing, so later app versions bring their new rules. */
export function saveRuleSet(set: IconRuleSet): void {
  try {
    if (isDefaultRuleSet(set)) localStorage.removeItem(KEY);
    else localStorage.setItem(KEY, JSON.stringify(set));
  } catch {
    // Storage full or disabled: the rules last for this session.
  }
}

export const isDefaultRuleSet = (set: IconRuleSet) => JSON.stringify(set) === JSON.stringify(defaultRuleSet());
