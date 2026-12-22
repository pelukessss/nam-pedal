// Last step of `npm run build`: writes dist/sw.js from src/sw.js with the list
// of every file in the build (firmware included, when staged) and its hash. The
// version is a hash of all of it, so browsers update exactly when something in
// the build changed.
import { createHash } from 'node:crypto';
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

const APP = join(dirname(fileURLToPath(import.meta.url)), '..');
const DIST = join(APP, 'dist');
const template = readFileSync(join(APP, 'src', 'sw.js'), 'utf8');

const files = readdirSync(DIST, { recursive: true, withFileTypes: true })
  .filter((e) => e.isFile())
  .map((e) => join(e.parentPath, e.name))
  .map((path) => ({ path, url: relative(DIST, path).split(sep).map(encodeURIComponent).join('/') }))
  .filter(({ url }) => url !== 'sw.js')
  .sort((a, b) => (a.url < b.url ? -1 : 1))
  .map(({ path, url }) => {
    const bytes = readFileSync(path);
    return { url, size: bytes.length, integrity: `sha256-${createHash('sha256').update(bytes).digest('base64')}` };
  });

const list = files.map((f) => `  ${JSON.stringify([f.url, f.integrity])},`).join('\n');
const version = createHash('sha256').update(template).update(list).digest('hex').slice(0, 12);
const fill = (text, marker, value) => {
  if (!text.includes(marker)) throw new Error(`build-sw: ${marker} not found in src/sw.js`);
  return text.replace(marker, () => value);
};
writeFileSync(join(DIST, 'sw.js'), fill(fill(template, '__VERSION__', version), '/* __FILES__ */', `\n${list}\n`));

const mb = files.reduce((n, f) => n + f.size, 0) / 1024 / 1024;
console.log(`service worker ${version}: ${files.length} files, ${mb.toFixed(1)} MB available offline`);
