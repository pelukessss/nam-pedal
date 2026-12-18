// Checks the preset wire format against the firmware's parser.
// Usage: node scripts/verify-presets.ts [path to a host build of tools/preset_io_cli]
//   Without the argument: TypeScript-only checks (key, dump round trip).
//   With it: the '#' lines the app writes are fed to the firmware's ParseLine,
//   and its dump is parsed back here, so both sides agree field by field.
import { execFileSync } from 'node:child_process';
import { modelKey, parsePresetDump, presetWriteLines, defaultPedalPresets, PRESETS_BEGIN, PRESETS_END } from '../src/lib/presets.ts';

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
data.globals.ch = 2;
data.current = 2;

// What the firmware would print for the same state: the write lines minus '#',
// renamed, inside the markers.
const lines = presetWriteLines(data);
const dump = [
  PRESETS_BEGIN,
  'version=1 presets=8 current=3 models=4 fw=0.6',
  lines[1].replace(/^#G/, 'global'),
  ...lines.slice(2, -1).map((l) => l.replace(/^#P/, 'preset')),
  PRESETS_END,
].join('\r\n');
const back = parsePresetDump(dump);
check(JSON.stringify(back.presets) === JSON.stringify(data.presets), 'presets round trip');
check(JSON.stringify(back.globals) === JSON.stringify(data.globals), 'globals round trip');
check(back.current === 2 && back.firmware === '0.6', 'header');
check(lines.every((l) => l.length < 192), 'line length under kMaxLine');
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
