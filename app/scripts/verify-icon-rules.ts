// Checks the default icon rules on real-world capture names.
// Usage: node scripts/verify-icon-rules.ts
import { autoIcon, defaultRuleSet, chooseIcon, captureInfo } from '../src/lib/iconRules.ts';
import { DEFAULT_ICON_RULES } from '../src/lib/iconRulesDefault.ts';
import { iconById } from '../src/lib/builtinIcons.ts';
import type { Preset } from '../src/lib/flash.ts';

const isIcon = (id: string) => !!iconById(id);
const set = defaultRuleSet();

// Every rule names a real picture and has keywords.
let bad = 0;
for (const r of DEFAULT_ICON_RULES) {
  if (!isIcon(r.icon) || r.keywords.length === 0) {
    console.log(`BAD RULE ${r.id}: ${r.icon}`);
    bad++;
  }
}

interface Case {
  title: string;
  gear?: string; // TONE3000 gear
  meta?: Record<string, string>;
  tags?: string[];
  makes?: string[];
  description?: string;
  expect: string;
}

const C = (expect: string, title: string, gear = 'amp', meta: Record<string, string> = {}, extra: Partial<Case> = {}): Case => ({ title, gear, meta, expect, ...extra });

const cases: Case[] = [
  // Amps by name
  C('brit-plexi', 'Marshall 1959 Super Lead Plexi'),
  C('brit-plexi', '1968 Marshall Plexi 50W'),
  C('brit-plexi', 'JTM45 cranked'),
  C('brit-plexi', 'Marshall JMP 2204 1977'),  // JMP and 2204: the higher priority (100 both) -> field/order; accept plexi
  C('brit-black', 'Hiwatt DR103 Custom 100'),
  C('brit-black', 'Laney Supergroup LA100BL'),
  C('brit-black', 'Sound City 50 Plus'),
  C('brit-80s', 'Friedman Smallbox 50'),
  C('brit-80s', 'Marshall JCM800 2203'),
  C('brit-plexi', 'Marshall SV20H Studio Vintage'),
  C('brit-orange', 'Orange OR120 1975'),
  C('brit-orange', 'Orange Tiny Terror'),
  C('brit-orange', 'Orange AD30HTC clean'),
  C('brit-80s', 'Marshall JCM800 2203'),
  C('brit-80s', 'JCM 800 2204 boosted'),
  C('brit-80s', 'jcm-900 dual reverb'),
  C('brit-80s', 'Marshall JVM410H OD1 Orange'),
  C('brit-80s', 'Silver Jubilee 2555'),
  C('brit-80s', 'Friedman BE-100 BE channel'),
  C('brit-80s', 'Friedman Dirty Shirley'),
  C('brit-80s', 'Marshall DSL40CR'),
  C('brit-80s', 'Some Marshall head'),
  C('us-blackface', 'Fender Twin Reverb 1965'),
  C('us-blackface', '65 Deluxe Reverb reissue'),
  C('us-blackface', 'Princeton Reverb clean'),
  C('us-blackface', 'Fender Hot Rod Deluxe'),
  C('us-blackface', 'Blues Junior IV'),
  C('boutique-suede', 'Dumble ODS clone'),
  C('boutique-suede', 'Dumble Overdrive Special'),
  C('us-blackface', 'Two Rock Classic Reverb'),
  C('us-blackface', 'Fuchs ODS 50'),
  C('us-blackface', 'Two-Rock Classic Reverb'),
  C('us-blackface', 'Roland JC-120 Jazz Chorus'),
  C('us-blackface', 'Ampeg SVT-CL'),
  C('us-blackface', 'Silverface Bassman 50'),
  C('us-tweed', 'Fender 5E3 Tweed Deluxe'),
  C('us-tweed', '59 Bassman LTD'),
  C('us-tweed', 'Fender \'59 Bassman', 'amp'),
  C('us-tweed', 'Tweed Champ 5F1'),
  C('us-blackface', 'Supro 1624T Dual Tone'),
  C('us-tweed', 'Gibson GA-40 Les Paul'),
  C('us-tweed', 'Fender Blues Deluxe'),
  C('us-tweed', 'Victoria 20112'),
  C('us-blonde', 'Fender Brownface Deluxe 6G3'),
  C('us-blonde', 'Blonde Bassman 6G6'),
  C('us-blonde', 'Fender Tremolux'),
  C('brit-topboost', 'Vox AC30 Top Boost'),
  C('brit-topboost', 'AC-15 C1'),
  C('boutique-class-a', 'Matchless DC-30'),
  C('boutique-class-a', 'Dr. Z Maz 18 Jr'),
  C('us-tweed', 'Dr. Z Carmen Ghia'),
  C('boutique-class-a', 'Morgan AC20 Deluxe'),
  C('boutique-wood', 'Trainwreck Express'),
  C('brit-blue', 'Laney Lionheart L20H'),
  C('brit-black', 'Laney AOR Pro Tube'),
  C('brit-black', 'Laney GH100L'),
  C('brit-topboost', 'Vox Night Train'),
  C('boutique-class-a', 'Bad Cat Black Cat 30'),
  C('modern-high-gain', 'EVH 5150III 50W Red'),
  C('modern-high-gain', 'Peavey 6505+ Lead'),
  C('modern-high-gain', 'Mesa Boogie Dual Rectifier'),
  C('modern-high-gain', 'Mesa Mark IIC+'),
  C('modern-high-gain', 'Mark V 90s mode'),
  C('modern-high-gain', 'Soldano SLO-100'),
  C('modern-high-gain', 'Diezel VH4 ch3'),
  C('modern-high-gain', 'ENGL Powerball II'),
  C('modern-high-gain', 'Bogner Uberschall'),
  C('modern-high-gain', 'Peavey Invective'),
  C('modern-high-gain', 'Revv Generator 120 purple'),
  C('brit-orange', 'Orange Rockerverb 100 MKIII'),
  C('modern-high-gain', 'PRS Archon 100'),
  C('modern-high-gain', 'Victory Kraken'),
  C('modern-high-gain', 'Splawn Nitro'),
  C('modern-high-gain', 'Fortin Natas'),
  // Pedals
  C('overdrive', 'Ibanez TS808 Tube Screamer', 'pedal'),
  C('overdrive', 'TS9', 'pedal'),
  C('overdrive', 'Klon Centaur gold', 'pedal'),
  C('overdrive', 'Paul Cochrane Timmy', 'pedal'),
  C('overdrive', 'Boss BD-2 Blues Driver', 'pedal'),
  C('overdrive', 'Boss SD-1', 'pedal'),
  C('overdrive', 'Fulltone OCD v2', 'pedal'),
  C('overdrive', 'Analogman King of Tone', 'pedal'),
  C('overdrive', 'Marshall Bluesbreaker pedal', 'pedal'),
  C('overdrive', 'Wampler Plexi-Drive', 'pedal'),
  C('distortion', 'ProCo RAT 2', 'pedal'),
  C('distortion', 'Boss DS-1', 'pedal'),
  C('distortion', 'Boss HM-2 swedish', 'pedal'),
  C('distortion', 'MXR Distortion+', 'pedal'),
  C('distortion', 'Friedman BE-OD', 'pedal'),
  C('distortion', 'Marshall Guv\'nor', 'pedal'),
  C('fuzz', 'Dunlop Fuzz Face', 'pedal'),
  C('fuzz', 'EHX Big Muff Pi', 'pedal'),
  C('fuzz', 'Tone Bender MKII', 'pedal'),
  C('fuzz', 'ZVEX Fuzz Factory', 'pedal'),
  C('fuzz', 'Fuzzrite', 'pedal'),
  C('boost', 'Dallas Rangemaster treble booster', 'pedal'),
  C('boost', 'Xotic EP Booster', 'pedal'),
  C('boost', 'MXR Micro Amp', 'pedal'),
  C('boost', 'EHX LPB-1', 'pedal'),
  C('boost', 'Xotic RC Booster', 'pedal'),
  // Preamps and studio
  C('preamp', 'Tech 21 SansAmp GT2', 'pedal'),
  C('preamp', 'Mesa Triaxis', 'outboard'),
  C('preamp', 'Marshall JMP-1', 'outboard'),
  C('preamp', 'Darkglass B7K Ultra', 'pedal'),
  C('preamp', 'Neve 1073 mic pre', 'outboard'),
  C('preamp', 'Universal Audio LA-2A', 'outboard'),
  // Family decides
  C('overdrive', 'Plexi', 'pedal'),
  C('brit-plexi', 'Plexi', 'amp'),
  // Fallbacks by tone type
  C('standard', 'My amp capture', 'amp', { tone_type: 'hi_gain' }),
  C('standard', 'Something clean', 'amp', { tone_type: 'clean' }),
  C('fuzz', 'Unknown pedal', 'pedal', { tone_type: 'fuzz' }),
  C('preamp', 'Mystery box', 'outboard'),
  C('standard', 'Mystery amp', 'amp'),
  C('standard', 'Mystery capture', ''),
  // Metadata
  C('brit-80s', 'capture 3', 'amp', { gear_make: 'Marshall', gear_model: 'JCM800 2203', gear_type: 'amp' }),
  C('modern-high-gain', 'capture 3', 'amp', { gear_make: 'Mesa/Boogie', gear_model: 'Dual Rectifier', gear_type: 'amp_cab' }),
  C('overdrive', 'capture', 'amp', { gear_make: 'Ibanez', gear_model: 'TS808', gear_type: 'pedal' }),
  // Tags and description
  C('modern-high-gain', 'Rhythm tone', 'amp', {}, { tags: ['metal', 'djent'] }),
  C('us-blackface', 'Nice clean', 'amp', {}, { description: 'A 1966 Fender Twin Reverb, mic’d with an SM57' }),
  C('brit-80s', 'JCM800 into a 4x12', 'amp', {}, { description: 'Mesa 4x12 cab with V30s' }),
  C('brit-80s', 'Hot', 'amp', {}, { makes: ['Marshall'] }),
];

let fail = 0;
for (const c of cases) {
  const tone = {
    id: 1,
    title: c.title,
    description: c.description ?? null,
    gear: c.gear,
    makes: (c.makes ?? []).map((name, id) => ({ id, name })),
    tags: (c.tags ?? []).map((name, id) => ({ id, name })),
  };
  const block = { tone, models: [], model: { id: 1, model_url: 'x.nam', name: 'Standard', size: 'standard', tone_id: 1 }, namJson: { metadata: c.meta } };
  const got = chooseIcon(captureInfo(block as never), set, isIcon);
  const ok = got?.icon === c.expect;
  if (!ok) fail++;
  if (!ok || process.argv.includes('-v')) {
    console.log(`${ok ? 'ok  ' : 'FAIL'} ${c.title.padEnd(36)} -> ${(got?.icon ?? '-').padEnd(17)} ${got?.rule ? `rule ${got.rule.id} "${got.keyword}" in ${got.field}` : 'fallback'}${ok ? '' : ` (expected ${c.expect})`}`);
  }
}

// Two captures: the amp's picture over the pedal's, rule over fallback.
const blk = (title: string, gear: string) => ({ tone: { id: 1, title, description: null, gear }, models: [], model: { id: 1, model_url: 'x.nam', name: '', size: 'standard', tone_id: 1 }, namJson: null });
const chain = { nam: blk('Ibanez TS9', 'pedal'), nam2: blk('Marshall JCM800', 'amp'), ir: null } as unknown as Preset;
const pick = autoIcon(chain, set, isIcon);
if (pick?.icon !== 'brit-80s' || pick.block !== 2) {
  console.log(`FAIL chain TS9 -> JCM800 gave ${pick?.icon} from block ${pick?.block}`);
  fail++;
}

// A capture with no gear and no tone does not hide a known pedal.
const vague = { nam: blk('Mystery box', 'pedal'), nam2: blk('Mystery capture', ''), ir: null } as unknown as Preset;
const vaguePick = autoIcon(vague, set, isIcon);
if (vaguePick?.icon !== 'overdrive') {
  console.log(`FAIL chain unknown pedal -> unknown capture gave ${vaguePick?.icon}`);
  fail++;
}

console.log(`${cases.length + 2 - fail}/${cases.length + 2} cases, ${DEFAULT_ICON_RULES.length} rules, ${DEFAULT_ICON_RULES.reduce((n, r) => n + r.keywords.length, 0)} keywords${bad ? `, ${bad} bad rules` : ''}`);
process.exit(fail || bad ? 1 : 0);
