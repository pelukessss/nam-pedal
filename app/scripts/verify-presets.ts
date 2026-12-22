// Checks the preset wire format against the firmware's parser.
// Usage: node scripts/verify-presets.ts [path to a host build of tools/preset_io_cli]
//   Without the argument: TypeScript-only checks (key, dump round trip).
//   With it: the '#' lines the app writes are fed to the firmware's ParseLine,
//   and its dump is parsed back here, so both sides agree field by field.
import { execFileSync } from 'node:child_process';
import { MAX_MODELS, MAX_MODELS_LEGACY, modelKey, parsePresetDump, presetWriteLines, defaultPedalPresets, NAME_MAX, NAME_MAX_LEGACY, PRESETS_BEGIN, PRESETS_END } from '../src/lib/presets.ts';

let failures = 0;
const check = (ok: boolean, what: string) => {
  if (!ok) {
    failures++;
    console.log(`FAIL ${what}`);
  }
};

// Same value as preset_io_test (ModelKey(476289, 1234)).
check(modelKey(476289, 1234) === 4165307209, `modelKey ${modelKey(476289, 1234)}`);
check(modelKey(0, 0) === 0, 'modelKey(0, 0)');

const data = defaultPedalPresets();
data.presets[2] = { ...data.presets[2], name: 'Città & Co.', gain: -7, rel: 355, k1: modelKey(10, 0), m1: 3, k2: 0, m2: 1, color: 4 };
// 24 characters, and the widest value of every field (the longest line).
data.presets[5] = { ...data.presets[5], name: 'Ventiquattro caratteri X' };
data.presets[7] = {
  ...data.presets[7], name: 'WWWWWWWWWWWWWWWWWWWWWWWW', k1: 4294967295, k2: 4294967295, m1: 63, m2: 63,
  gain: -20, vol: -30, lvl2: -12, trim: -12, bass: -12, mid: -12, treb: -12, thr: -100, att: 200, rel: 500,
};
data.globals.ch = 2;
data.current = 2;

// What the firmware would print for the same state: the write lines minus '#',
// renamed, inside the markers.
const lines = presetWriteLines(data);
const dump = [
  PRESETS_BEGIN,
  'version=1 presets=8 current=3 models=4 fw=0.18 namemax=24 maxmodels=64',
  lines[1].replace(/^#G/, 'global'),
  ...lines.slice(2, -1).map((l) => l.replace(/^#P/, 'preset')),
  PRESETS_END,
].join('\r\n');
const back = parsePresetDump(dump);
check(JSON.stringify(back.presets) === JSON.stringify(data.presets), 'presets round trip');
check(JSON.stringify(back.globals) === JSON.stringify(data.globals), 'globals round trip');
check(back.current === 2 && back.firmware === '0.18' && back.nameMax === NAME_MAX && back.maxModels === MAX_MODELS, 'header');
check(back.presets[5].name.length === 24, '24-character name');
check(lines.every((l) => l.length < 256), `line length under kMaxLine (${Math.max(...lines.map((l) => l.length))})`);

// Firmware 0.6: no namemax, so 16; names are cut to 16 when written to it.
const old = parsePresetDump(dump.replace(' namemax=24 maxmodels=64', '').replace('fw=0.18', 'fw=0.6'));
check(old.nameMax === NAME_MAX_LEGACY, 'firmware 0.6 takes 16');
check(old.maxModels === MAX_MODELS_LEGACY, 'firmware before 0.18 reads 16 models');
const oldLine = presetWriteLines(old)[2 + 5];
check(oldLine.endsWith(`name=${Buffer.from('Ventiquattro caratteri X'.slice(0, 16).trimEnd(), 'latin1').toString('hex')}`), 'name cut to 16 for firmware 0.6');
check(lines.every((l) => /^[\x20-\x7e]*$/.test(l)), 'ASCII only on the wire');

const cli = process.argv[2];
if (cli) {
  const out = execFileSync(cli, { input: lines.join('\n') + '\n' }).toString();
  const fw = parsePresetDump(out);
  check(out.includes('T3K-WRITE-OK'), `firmware accepted the lines: ${out.split('\n')[0]}`);
  check(JSON.stringify(fw.presets) === JSON.stringify(data.presets), 'firmware presets equal');
  check(JSON.stringify(fw.globals) === JSON.stringify(data.globals), 'firmware globals equal');
}

console.log(failures ? `${failures} FAILURES` : 'OK');
process.exit(failures ? 1 : 0);
