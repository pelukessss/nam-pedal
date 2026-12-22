// The pictures the pedal shows in PLAY beside the preset name, drawn as SVG
// in the style of the pedal's mockup: gear on a light studio backdrop,
// readable at 96x96. The amps recall the classic styles by covering, grille
// cloth, panel and knobs only: no makers' names or logos. Colours, cloth and
// knobs follow the full-screen face with the same number (tools/make_faces.py):
// when one changes, change the other.
//
// The firmware carries the same pictures (model_icons.cpp, made from this
// file by tools/make_icons.py) and the bank names one per entry by `num`. So
// `num` never changes and a new picture takes the next number: change a
// drawing or add one here, then run tools/make_icons.py and rebuild the
// firmware.

export interface BuiltinIcon {
  num: number; // 1..255, the number the bank stores (0 = no picture)
  id: string; // the name the app's library and backups store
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

type KnobStyle = 'goldcap' | 'silvercap' | 'black' | 'cream' | 'chrome' | 'alu' | 'soft' | 'pointed' | 'pointedcream';

// One knob, at noon. Same names and looks as knob_body() in tools/make_faces.py
// (goldcap = plexi, silvercap = blackface, black = pedal).
function knob(cx: number, y: number, r: number, style: KnobStyle): string {
  const disc = (k: number, fill: string) => `<circle cx="${cx}" cy="${y}" r="${r * k}" fill="${fill}"/>`;
  const line = (fill: string) =>
    `<rect x="${cx - r * 0.13}" y="${y - r * 0.95}" width="${r * 0.26}" height="${r * 0.75}" fill="${fill}"/>`;
  switch (style) {
    case 'goldcap':
      return disc(1, '#111') + disc(0.62, '#e3c25a');
    case 'silvercap':
      return disc(1, '#0e0e0e') + disc(0.94, '#2a2a2e') + disc(0.48, '#d3d6db');
    case 'black':
      return disc(1, '#45464a') + disc(0.86, '#161617') + line('#f4f4f4');
    case 'cream':
      return disc(1, '#a99f86') + disc(0.92, '#f3ead0') + line('#3a2a1e');
    case 'chrome':
      return disc(1, '#6f7278') + disc(0.9, '#dcdee2') + line('#1c1c1c');
    case 'alu':
      return disc(1, '#5a5c60') + disc(0.9, '#c9cacd') + disc(0.32, '#2a2c30');
    case 'soft':
      return disc(1, '#26323a') + disc(0.74, '#dbe3e3');
    case 'pointed':
    case 'pointedcream': {
      const [base, wing, mark] = style === 'pointed' ? ['#1c1c1e', '#050506', '#f4f4f0'] : ['#b8a981', '#f2e8cc', '#3a2c20'];
      const w = r * 0.36, t = r * 0.14;
      return `${disc(0.85, base)}<path d="M${cx - w} ${y + r} V${y - r * 0.3} L${cx - t} ${y - r * 1.3} H${cx + t} L${cx + w} ${y - r * 0.3} V${y + r} Z" fill="${wing}"/>
        <rect x="${cx - r * 0.13}" y="${y - r * 1.2}" width="${r * 0.26}" height="${r * 0.8}" fill="${mark}"/>`;
    }
  }
}

const knobs = (n: number, x0: number, dx: number, y: number, r: number, style: KnobStyle) =>
  Array.from({ length: n }, (_, i) => knob(x0 + i * dx, y, r, style)).join('');

// Stompbox: body colour, label, knob count and style, LED colour.
const pedal = (body: string, edge: string, text: string, label: string, nKnobs: number, style: KnobStyle, led = '#e62828') => `
  ${backdrop('cx="256" cy="456" rx="150" ry="26"')}
  <rect x="130" y="56" width="252" height="396" rx="30" fill="${edge}"/>
  <rect x="140" y="64" width="232" height="380" rx="24" fill="${body}"/>
  ${nKnobs === 1 ? knobs(1, 256, 0, 138, 34, style)
    : knobs(nKnobs, nKnobs === 2 ? 206 : 190, nKnobs === 2 ? 100 : 66, 134, 28, style)}
  <circle cx="256" cy="206" r="11" fill="${led}"/>
  <text x="256" y="268" font-family="Arial, Helvetica, sans-serif" font-weight="700" font-size="34" fill="${text}" text-anchor="middle">${label}</text>
  <circle cx="256" cy="370" r="42" fill="#9c9ca2"/><circle cx="256" cy="370" r="28" fill="#d4d4d9"/>`;


// Grille cloths and coverings, as SVG patterns (each picture is its own document).
const PATTERNS = {
  // Light basket weave, flecked: the classic British 60s head and cab.
  basket: `<pattern id="grille" width="14" height="14" patternUnits="userSpaceOnUse">
      <rect width="14" height="14" fill="#d3cab6"/><rect width="7" height="7" fill="#b9ae98"/><rect x="7" y="7" width="7" height="7" fill="#c3b8a2"/>
      <circle cx="3" cy="10" r="1.6" fill="#4a453d"/><circle cx="10" cy="3" r="1.6" fill="#4a453d"/></pattern>`,
  // Black cloth with a faint weave and a gold check: the British 80s look.
  black: `<pattern id="grille" width="60" height="50" patternUnits="userSpaceOnUse">
      <rect width="60" height="50" fill="#252424"/><path d="M5 0V50 M15 0V50 M25 0V50 M35 0V50 M45 0V50 M55 0V50" stroke="#2e2d2c" stroke-width="5"/>
      <path d="M30 0V50 M0 25H60" stroke="#5c4c28" stroke-width="4"/></pattern>`,
  // Mid grey cloth with a light weave: British heads with a black front panel.
  grey: `<pattern id="grille" width="10" height="10" patternUnits="userSpaceOnUse">
      <rect width="10" height="10" fill="#4f4e4b"/><rect width="5" height="5" fill="#424140"/><rect x="5" y="5" width="5" height="5" fill="#494846"/></pattern>`,
  // Silver cloth checked by dark threads: the American mid 60s combo.
  silver: `<pattern id="grille" width="32" height="27" patternUnits="userSpaceOnUse">
      <rect width="32" height="27" fill="#bcc0c6"/><path d="M16 0V27 M0 13.5H32" stroke="#4a4f66" stroke-width="5"/></pattern>`,
  // Oxblood cloth with darker threads: tweed and blonde amps.
  oxblood: `<pattern id="grille" width="10" height="10" patternUnits="userSpaceOnUse">
      <rect width="10" height="10" fill="#642a20"/><rect width="10" height="3" fill="#4c1f18"/><rect width="2" height="10" fill="#56241b"/></pattern>`,
  // Dark maroon-brown cloth under a light diamond lattice: the British top-boost combo.
  diamond: `<pattern id="grille" width="45" height="62" patternUnits="userSpaceOnUse">
      <rect width="45" height="62" fill="#4a211c"/><path d="M22.5 0 L45 31 L22.5 62 L0 31 Z" fill="none" stroke="#e2dabc" stroke-width="4.5"/></pattern>`,
  // Black cloth under a thin light lattice: the suede-covered boutique head.
  blackdiamond: `<pattern id="grille" width="45" height="66" patternUnits="userSpaceOnUse">
      <rect width="45" height="66" fill="#1c1b1d"/><path d="M22.5 0 L45 33 L22.5 66 L0 33 Z" fill="none" stroke="#b4c4b8" stroke-width="3.5"/></pattern>`,
  // Dark grey cloth with scattered silver threads: the boutique class A amps.
  sparkle: `<pattern id="grille" width="22" height="18" patternUnits="userSpaceOnUse">
      <rect width="22" height="18" fill="#4a4744"/><path d="M2 3h6 M13 8h5 M6 14h5" stroke="#8d8981" stroke-width="2.5"/></pattern>`,
  // Light cloth in a fine blue-grey check: the blue British head.
  lightcheck: `<pattern id="grille" width="16" height="16" patternUnits="userSpaceOnUse">
      <rect width="16" height="16" fill="#e6e0cc"/><path d="M8 0V16 M0 8H16" stroke="#8d939b" stroke-width="4"/></pattern>`,
  // Varnished wood instead of cloth.
  wood: `<pattern id="grille" width="392" height="46" patternUnits="userSpaceOnUse">
      <rect width="392" height="46" fill="#cc6c26"/><path d="M0 9 Q98 1 196 9 T392 9 M0 25 Q98 33 196 25 T392 25 M0 38 Q98 33 196 38 T392 38" fill="none" stroke="#a9521a" stroke-width="4"/></pattern>`,
  // Horizontal slats: the standard amp only.
  slats: `<pattern id="grille" width="24" height="24" patternUnits="userSpaceOnUse">
      <rect width="24" height="24" fill="#0b1114"/><rect y="3" width="24" height="16" fill="#5f767c"/><rect y="3" width="24" height="4" fill="#8aa2a8"/></pattern>`,
  // Perforated steel: modern high gain.
  mesh: `<pattern id="grille" width="16" height="16" patternUnits="userSpaceOnUse">
      <rect width="16" height="16" fill="#5a5c60"/><circle cx="8" cy="8" r="5" fill="#1b1c1e"/></pattern>`,
};
const TWEED = `<pattern id="cover" width="18" height="18" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
    <rect width="18" height="18" fill="#dcb872"/><rect width="8" height="18" fill="#a87b3c"/><rect x="12" width="3" height="18" fill="#7d5a29"/></pattern>`;
const BLONDE = `<pattern id="cover" width="12" height="12" patternUnits="userSpaceOnUse">
    <rect width="12" height="12" fill="#e6d6ae"/><circle cx="6" cy="6" r="2" fill="#d6c496"/></pattern>`;

type Pattern = keyof typeof PATTERNS;
const knobRow = (n: number, x0: number, x1: number, y: number, r: number, style: KnobStyle) =>
  knobs(n, x0, n > 1 ? (x1 - x0) / (n - 1) : 0, y, r, style);

interface HeadStyle {
  cover: string; // fill of the covering
  coverDefs?: string;
  piping: string; // thin border around the grille
  grille: Pattern;
  panel: string; // control strip
  panelEdge: string;
  knobs: KnobStyle;
  nKnobs: number;
  plate?: string; // small blank plate on the grille
  extra?: string; // drawn last
}

// A head on top of nothing: handle, cabinet, grille above, controls below.
const head = (h: HeadStyle) => `${backdrop('cx="256" cy="432" rx="216" ry="30"')}
  <defs>${PATTERNS[h.grille]}${h.coverDefs ?? ''}</defs>
  <rect x="190" y="90" width="132" height="40" rx="14" fill="#1d1c1b"/>
  <rect x="32" y="120" width="448" height="300" rx="26" fill="${h.cover}"/>
  <rect x="54" y="140" width="404" height="160" rx="10" fill="${h.piping}"/>
  <rect x="60" y="146" width="392" height="148" rx="7" fill="url(#grille)"/>
  ${h.plate ? `<rect x="196" y="186" width="120" height="34" rx="6" fill="${h.plate}"/>` : ''}
  <rect x="54" y="312" width="404" height="88" rx="8" fill="${h.panelEdge}"/>
  <rect x="58" y="316" width="396" height="80" rx="6" fill="${h.panel}"/>
  ${knobRow(h.nKnobs, 104, 408, 356, 17, h.knobs)}
  ${h.extra ?? ''}`;

// A combo: controls on top, grille below with the speaker behind it. m widens
// the covering around panel and grille (tweed shows more of it).
const combo = (h: HeadStyle, m = 0) => `${backdrop('cx="256" cy="462" rx="206" ry="28"')}
  <defs>${PATTERNS[h.grille]}${h.coverDefs ?? ''}</defs>
  <rect x="196" y="34" width="120" height="34" rx="12" fill="#1d1c1b"/>
  <rect x="48" y="62" width="416" height="394" rx="28" fill="${h.cover}"/>
  <rect x="${70 + m}" y="${82 + m}" width="${372 - 2 * m}" height="78" rx="8" fill="${h.panelEdge}"/>
  <rect x="${74 + m}" y="${86 + m}" width="${364 - 2 * m}" height="70" rx="6" fill="${h.panel}"/>
  ${knobRow(h.nKnobs, 110 + m, 402 - m, 121 + m, 16, h.knobs)}
  <rect x="${70 + m}" y="${176 + m}" width="${372 - 2 * m}" height="${258 - 2 * m}" rx="10" fill="${h.piping}"/>
  <rect x="${76 + m}" y="${182 + m}" width="${360 - 2 * m}" height="${246 - 2 * m}" rx="7" fill="url(#grille)"/>
  ${h.plate ? `<rect x="206" y="384" width="100" height="28" rx="5" fill="${h.plate}"/>` : ''}
  ${h.extra ?? ''}`;

export const BUILTIN_ICONS: BuiltinIcon[] = [
  {
    num: 1,
    id: 'brit-plexi',
    label: 'Britannico anni \u201960 (plexi)',
    svg: head({ cover: '#151414', piping: '#e9e4d6', grille: 'basket', panel: '#d9b44a', panelEdge: '#a8862c', knobs: 'goldcap', nKnobs: 8, plate: '#e9e4d6' }),
  },
  {
    num: 2,
    id: 'brit-80s',
    label: 'Britannico anni \u201980',
    svg: head({ cover: '#151414', piping: '#d9b44a', grille: 'black', panel: '#d9b44a', panelEdge: '#a8862c', knobs: 'goldcap', nKnobs: 7, plate: '#e9e4d6' }),
  },
  {
    num: 3,
    id: 'us-blackface',
    label: 'Americano anni \u201960 (blackface)',
    svg: combo({ cover: '#151414', piping: '#d8d8d8', grille: 'silver', panel: '#141414', panelEdge: '#5a5a5a', knobs: 'silvercap', nKnobs: 7, plate: '#d8d8d8' }),
  },
  {
    num: 4,
    id: 'us-tweed',
    label: 'Tweed anni \u201950',
    svg: combo({ cover: 'url(#cover)', coverDefs: TWEED, piping: '#3a2a18', grille: 'oxblood', panel: '#c9ccd0', panelEdge: '#8c9096', knobs: 'pointed', nKnobs: 4 }, 22),
  },
  {
    num: 5,
    id: 'us-blonde',
    label: 'Blonde anni \u201960',
    svg: head({ cover: 'url(#cover)', coverDefs: BLONDE, piping: '#f2ead6', grille: 'oxblood', panel: '#5e3a24', panelEdge: '#3e2516', knobs: 'cream', nKnobs: 6 }),
  },
  {
    num: 6,
    id: 'brit-topboost',
    label: 'Britannico top boost',
    svg: combo({ cover: '#1a1918', piping: '#e9e1cc', grille: 'diamond', panel: '#74162a', panelEdge: '#4a0c1a', knobs: 'pointed', nKnobs: 5 }),
  },
  {
    num: 7,
    id: 'modern-high-gain',
    label: 'High gain moderno',
    svg: head({
      cover: '#0f0f10', piping: '#9a9ea4', grille: 'mesh', panel: '#1b1b1d', panelEdge: '#9a9ea4', knobs: 'black', nKnobs: 6,
      extra: '<rect x="58" y="302" width="396" height="8" rx="3" fill="#d22828"/>',
    }),
  },
  {
    num: 8,
    id: 'cab-412',
    label: 'Cabinet',
    svg: `${backdrop('cx="256" cy="468" rx="210" ry="28"')}
      <defs>${PATTERNS.basket}</defs>
      <rect x="46" y="44" width="420" height="420" rx="26" fill="#151414"/>
      <rect x="64" y="62" width="384" height="384" rx="10" fill="#e9e4d6"/>
      <rect x="70" y="68" width="372" height="372" rx="7" fill="url(#grille)"/>
      ${[[163, 163], [349, 163], [163, 349], [349, 349]].map(([x, y]) =>
        `<circle cx="${x}" cy="${y}" r="74" fill="#6d6555" opacity="0.35"/><circle cx="${x}" cy="${y}" r="24" fill="#5a5345" opacity="0.4"/>`).join('')}
      <rect x="206" y="404" width="100" height="26" rx="5" fill="#e9e4d6"/>`,
  },
  { num: 9, id: 'overdrive', label: 'Overdrive', svg: pedal('#34a55f', '#288c50', '#f0f0e6', 'DRIVE', 3, 'black') },
  { num: 10, id: 'distortion', label: 'Distorsore', svg: pedal('#f08a24', '#cf6f12', '#1c1a19', 'DIST', 3, 'black') },
  { num: 11, id: 'fuzz', label: 'Fuzz', svg: pedal('#c62f3a', '#a5232d', '#f5ece0', 'FUZZ', 2, 'chrome') },
  { num: 12, id: 'boost', label: 'Boost', svg: pedal('#3a7bd5', '#2c62ad', '#f0f4fa', 'BOOST', 1, 'cream', '#46d26e') },
  {
    num: 13,
    id: 'preamp',
    label: 'Preamp rack',
    svg: `${backdrop('cx="256" cy="372" rx="230" ry="24"')}
      <rect x="24" y="170" width="464" height="186" rx="12" fill="#2b2b2e"/>
      <rect x="24" y="170" width="30" height="186" rx="8" fill="#8f8f95"/><rect x="458" y="170" width="30" height="186" rx="8" fill="#8f8f95"/>
      <circle cx="39" cy="200" r="7" fill="#2b2b2e"/><circle cx="39" cy="326" r="7" fill="#2b2b2e"/>
      <circle cx="473" cy="200" r="7" fill="#2b2b2e"/><circle cx="473" cy="326" r="7" fill="#2b2b2e"/>
      <rect x="70" y="204" width="372" height="7" rx="3" fill="#b42828"/>
      ${knobs(5, 120, 62, 270, 24, 'alu')}
      <rect x="400" y="226" width="40" height="18" rx="4" fill="#e8b83a"/>
      <circle cx="420" cy="290" r="10" fill="#e62828"/>`,
  },
  {
    num: 14,
    id: 'brit-orange',
    label: 'Britannico arancione',
    svg: head({ cover: '#e8761e', piping: '#f2eee4', grille: 'basket', panel: '#f6f5f2', panelEdge: '#b9b2a2', knobs: 'black', nKnobs: 6 }),
  },
  {
    num: 15,
    id: 'brit-black',
    label: 'Britannico pannello nero',
    svg: head({ cover: '#151414', piping: '#e9e9e4', grille: 'grey', panel: '#3e3f43', panelEdge: '#8e9096', knobs: 'silvercap', nKnobs: 6 }),
  },
  // Recalls no amp in particular. The pedal shows its face for entries without
  // a picture too (kStandardFace in model_faces.h).
  {
    num: 16,
    id: 'standard',
    label: 'Standard',
    svg: head({ cover: '#34424a', piping: '#96aaae', grille: 'slats', panel: '#246470', panelEdge: '#a0b4b8', knobs: 'soft', nKnobs: 6 }),
  },
  {
    num: 17,
    id: 'boutique-wood',
    label: 'Boutique in legno',
    svg: head({ cover: '#c0601e', piping: '#7a3812', grille: 'wood', panel: '#8a3e16', panelEdge: '#5e280c', knobs: 'pointed', nKnobs: 5 }),
  },
  {
    num: 18,
    id: 'boutique-suede',
    label: 'Boutique scamosciato',
    svg: head({ cover: '#864424', piping: '#ced0d2', grille: 'blackdiamond', panel: '#2a2a2d', panelEdge: '#bec0c4', knobs: 'pointed', nKnobs: 6 }),
  },
  {
    num: 19,
    id: 'boutique-class-a',
    label: 'Boutique classe A',
    svg: combo({ cover: '#1a1a1b', piping: '#dcdad2', grille: 'sparkle', panel: '#161618', panelEdge: '#8a8880', knobs: 'pointedcream', nKnobs: 6 }),
  },
  {
    num: 20,
    id: 'brit-blue',
    label: 'Britannico blu',
    svg: head({ cover: '#2c467a', piping: '#f0eee6', grille: 'lightcheck', panel: '#bcbfc4', panelEdge: '#7c8088', knobs: 'pointedcream', nKnobs: 5 }),
  },
];

/** Pictures by the number the bank and the firmware use. */
export const iconByNum = (num: number | undefined) => BUILTIN_ICONS.find((i) => i.num === num);

/**
 * The full-screen face the pedal shows in PLAY for a picture (same number):
 * the fixed background as the firmware stores it (tools/make_faces.py writes
 * public/faces/<num>.png next to model_faces.cpp). Knob pointers, texts and
 * meters are drawn on top by the pedal.
 */
export const faceUrl = (icon: BuiltinIcon) => `${import.meta.env.BASE_URL}faces/${icon.num}.png`;
export const iconById = (id: string | undefined) => BUILTIN_ICONS.find((i) => i.id === id);

/** SVG data URL of a picture, for <img> and for tools/make_icons.py. */
export const builtinUrl = (icon: BuiltinIcon) =>
  `data:image/svg+xml;charset=utf-8,${encodeURIComponent(
    `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">${icon.svg}</svg>`,
  )}`;
