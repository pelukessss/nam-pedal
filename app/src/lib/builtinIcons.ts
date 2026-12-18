// Built-in pictures for library entries, drawn as SVG in the style of the
// pedal's mockup: gear on a light studio backdrop, readable at 64x64. An entry
// stores `builtin:<id>` in its `image` (icon.ts), so backups stay small.

export interface BuiltinIcon {
  id: string;
  label: string;
  svg: string;
}

// Light backdrop with a soft floor shadow under the object.
const backdrop = (shadow: string) => `
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#dcd6cd"/><stop offset="1" stop-color="#b9b3aa"/>
    </linearGradient>
    <filter id="blur"><feGaussianBlur stdDeviation="10"/></filter>
  </defs>
  <rect width="512" height="512" fill="url(#bg)"/>
  <ellipse ${shadow} fill="#7d776f" opacity="0.6" filter="url(#blur)"/>`;

const knobs = (n: number, x0: number, dx: number, y: number, r: number, cap = '#ebe1c8', ring = '#141414') =>
  Array.from({ length: n }, (_, i) => {
    const cx = x0 + i * dx;
    return `<circle cx="${cx}" cy="${y}" r="${r}" fill="${ring}"/><circle cx="${cx}" cy="${y}" r="${r * 0.68}" fill="${cap}"/>`;
  }).join('');

const grille = (x: number, y: number, w: number, h: number, base: string, line: string) =>
  `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="10" fill="${base}"/>` +
  Array.from({ length: Math.floor(w / 9) }, (_, i) =>
    `<rect x="${x + 4 + i * 9}" y="${y}" width="3" height="${h}" fill="${line}"/>`).join('');

// Stompbox: body colour, knob count, label, LED colour.
const pedal = (body: string, edge: string, text: string, label: string, nKnobs: number, led = '#e62828') => `
  ${backdrop('cx="256" cy="456" rx="150" ry="26"')}
  <rect x="130" y="56" width="252" height="396" rx="30" fill="${edge}"/>
  <rect x="140" y="64" width="232" height="380" rx="24" fill="${body}"/>
  ${nKnobs === 1 ? knobs(1, 256, 0, 138, 34, '#f0f0f0', '#1a1a1a')
    : knobs(nKnobs, nKnobs === 2 ? 206 : 190, nKnobs === 2 ? 100 : 66, 134, 28, '#f0f0f0', '#1a1a1a')}
  <circle cx="256" cy="206" r="11" fill="${led}"/>
  <text x="256" y="268" font-family="Arial, Helvetica, sans-serif" font-weight="700" font-size="34" fill="${text}" text-anchor="middle">${label}</text>
  <circle cx="256" cy="370" r="42" fill="#9c9ca2"/><circle cx="256" cy="370" r="28" fill="#d4d4d9"/>`;

export const BUILTIN_ICONS: BuiltinIcon[] = [
  {
    id: 'amp-head',
    label: 'Testata',
    svg: `${backdrop('cx="256" cy="432" rx="210" ry="30"')}
      <rect x="196" y="98" width="120" height="34" rx="12" fill="#2a2826"/>
      <rect x="40" y="126" width="432" height="290" rx="24" fill="#1c1a19"/>
      ${grille(62, 148, 388, 150, '#c4aa78', '#aa9164')}
      <rect x="62" y="312" width="388" height="84" rx="8" fill="#cdb46e"/>
      ${knobs(8, 98, 45, 354, 16)}
      <rect x="196" y="196" width="120" height="40" rx="6" fill="#ebe1c8"/>`,
  },
  {
    id: 'combo',
    label: 'Combo',
    svg: `${backdrop('cx="256" cy="462" rx="200" ry="28"')}
      <rect x="198" y="40" width="116" height="30" rx="12" fill="#2a2826"/>
      <rect x="56" y="64" width="400" height="390" rx="26" fill="#1c1a19"/>
      <rect x="76" y="84" width="360" height="70" rx="8" fill="#c9c9cc"/>
      ${knobs(7, 112, 48, 119, 15, '#1a1a1a', '#7a7a7e')}
      ${grille(76, 170, 360, 264, '#3a3633', '#2a2725')}
      <rect x="206" y="380" width="100" height="30" rx="5" fill="#d8d0bc"/>`,
  },
  {
    id: 'cab',
    label: 'Cassa 4×12',
    svg: `${backdrop('cx="256" cy="468" rx="210" ry="28"')}
      <rect x="46" y="44" width="420" height="420" rx="26" fill="#1c1a19"/>
      ${grille(68, 66, 376, 376, '#3b3a3d', '#2e2d30')}
      ${[[162, 160], [350, 160], [162, 348], [350, 348]].map(([x, y]) =>
        `<circle cx="${x}" cy="${y}" r="74" fill="#2b2a2d" opacity="0.65"/><circle cx="${x}" cy="${y}" r="24" fill="#4a494d" opacity="0.7"/>`).join('')}
      <rect x="216" y="400" width="80" height="24" rx="5" fill="#ebe1c8"/>`,
  },
  { id: 'overdrive', label: 'Overdrive', svg: pedal('#34a55f', '#288c50', '#f0f0e6', 'DRIVE', 3) },
  { id: 'distortion', label: 'Distorsore', svg: pedal('#f08a24', '#cf6f12', '#1c1a19', 'DIST', 3) },
  { id: 'fuzz', label: 'Fuzz', svg: pedal('#c62f3a', '#a5232d', '#f5ece0', 'FUZZ', 2) },
  { id: 'boost', label: 'Boost', svg: pedal('#3a7bd5', '#2c62ad', '#f0f4fa', 'BOOST', 1, '#46d26e') },
  {
    id: 'preamp',
    label: 'Preamp rack',
    svg: `${backdrop('cx="256" cy="372" rx="230" ry="24"')}
      <rect x="24" y="170" width="464" height="186" rx="12" fill="#2b2b2e"/>
      <rect x="24" y="170" width="30" height="186" rx="8" fill="#8f8f95"/><rect x="458" y="170" width="30" height="186" rx="8" fill="#8f8f95"/>
      <circle cx="39" cy="200" r="7" fill="#2b2b2e"/><circle cx="39" cy="326" r="7" fill="#2b2b2e"/>
      <circle cx="473" cy="200" r="7" fill="#2b2b2e"/><circle cx="473" cy="326" r="7" fill="#2b2b2e"/>
      ${knobs(5, 120, 62, 263, 24, '#c9c9cc', '#121212')}
      <rect x="400" y="226" width="40" height="18" rx="4" fill="#e8b83a"/>
      <circle cx="420" cy="290" r="10" fill="#e62828"/>`,
  },
];

const PREFIX = 'builtin:';
export const isBuiltin = (image: string) => image.startsWith(PREFIX);
export const builtinRef = (id: string) => PREFIX + id;
export const builtinById = (ref: string) => BUILTIN_ICONS.find((i) => PREFIX + i.id === ref);

/** SVG data URL of a built-in picture, for <img> and for the canvas. */
export const builtinUrl = (icon: BuiltinIcon) =>
  `data:image/svg+xml;charset=utf-8,${encodeURIComponent(
    `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">${icon.svg}</svg>`,
  )}`;
