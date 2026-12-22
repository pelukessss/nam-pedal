// The rules the app starts with for picking a library entry's picture on its
// own (see iconRules.ts for how they are applied). The user can change, add
// or switch off any of them in the app ("Regole icone"); this table is what
// "Ripristina predefinite" brings back.
//
// Each line: picture, gear families the rule applies to, priority, keywords,
// and keywords that rule it out. Keywords ignore case, accents, spaces and
// punctuation ("JCM 800", "jcm-800" and "JCM800" are the same); a trailing *
// also matches longer words ("5150*" finds 5150III). The highest priority
// wins. Rough scale: 100-110 a specific model, 90 a style or builder with one
// sound, 50-70 a brand or a common word, 20-40 a generic word.
//
// Families: amp, pedal, preamp (rack and studio gear), cab (IRs). A capture
// whose gear type is unknown is matched against every rule.

import type { IconRule, IconFallback } from './iconRules';

type Row = [icon: string, gear: string, priority: number, keywords: string, exclude?: string];

const AMP = 'amp,preamp';
const PEDAL = 'pedal';
const PRE = 'amp,preamp,pedal';

const ROWS: Row[] = [
  // --- British 60s/70s: the plexi era --------------------------------------
  ['brit-plexi', AMP, 100, 'plexi*, super lead, superlead, super bass, superbass, super tremolo, jtm*, jmp, jmp 50, jmp 100, jmp50, jmp100, 1987, 1987x, 1987hw, 2245, 1974x, 2061x, 18 watt, 18w, marshall major, sv20*, sv 20, studio vintage, marshall origin, origin 20, origin 50'],
  ['brit-plexi', AMP, 95, '1959, 1959slp, 1959hw, 1959rr, 1959 slp, 1959 hw, slp', 'bassman, fender, gibson, champ, tweed, deluxe, les paul, 5f6, 5f6a'],
  ['brit-plexi', AMP, 95, 'bluesbreaker, blues breaker, 1962, 1962hw, jtm45 combo', 'fender, pedal'],
  ['brit-plexi', AMP, 95, 'klipp, park 75, park 50, selmer'],
  ['brit-plexi', AMP, 95, 'metropoulos, germino, ceriatone, mojotone, ceriatone 50, plexi clone'],
  ['brit-plexi', AMP, 95, 'suhr sl68, sl68, sl 68, badger, suhr badger'],
  ['brit-plexi', AMP, 90, 'brown sound, variac, el34 plexi, kt66, black flag'],

  // --- British 80s: JCM800 and the hot-rodded heads that followed ----------
  ['brit-80s', AMP, 100, 'jcm*, 2203, 2204, 2203x, 2204x, 2203kk, 2210, 2205, 4010, 4104, 4210, 2100, 2500, 2550, 2555*, silver jubilee, jubilee'],
  ['brit-80s', AMP, 100, 'dsl*, tsl*, jvm*, jmd*, sc20, studio classic, mode four, marshall 6100, 30th anniversary, kerry king'],
  ['brit-80s', AMP, 100, 'friedman be*, smallbox, small box, friedman smallbox, pink taco, be100, be 100, be50, be 50, be deluxe, brown eye, browneye, hbe, dirty shirley, friedman jj, jj junior, runt, buxom betty, steve stevens, jake e lee'],
  ['brit-80s', AMP, 100, 'bogner shiva, shiva, ecstasy, bogner ecstasy, goldfinger, helios, 101b, 3534'],
  ['brit-80s', AMP, 95, 'cornford, carol ann, triptik, mojave scorpion, 3 monkeys, three monkeys, bad monkey amp, jet city 20, jca*'],
  ['brit-80s', AMP, 90, 'friedman, bogner, hot rodded plexi, hot plexi, modded marshall, modded 800, cameron, ccv, atomica, naylor'],
  ['brit-80s', AMP, 60, 'marshall, marshal'],

  // --- American 60s: blackface and silverface Fender, and their heirs ------
  ['us-blackface', AMP, 100, 'twin reverb, twinreverb, deluxe reverb, deluxereverb, princeton reverb, super reverb, pro reverb, vibrolux*, vibro champ, vibrochamp, vibroverb, bandmaster reverb, dual showman, super six, quad reverb'],
  ['us-blackface', AMP, 100, 'blackface*, black face, bf, silverface*, silver face, sf, ab763, aa763, aa1069, ab568, ab165, aa864, aa964, bassman 50, bassman 100, bassman 135, bassman ten'],
  ['us-blackface', AMP, 100, 'hot rod deluxe, hotrod deluxe, hot rod deville, hotrod deville, hrd, blues junior, blues jr, bluesjr, tonemaster, tone master, pro junior, champion*, frontman, cyber twin, mustang'],
  ['us-blackface', AMP, 100, 'two rock, tworock, bludotone, fuchs, odr, zinky, alessandro, carr, carr skylark, tone king, imperial, headstrong, lil king'],
  // Supro: silver cloth, so by looks it goes here and not with the tweeds.
  ['us-blackface', AMP, 100, 'supro*, thunderbolt, dual tone, coronado, black magick'],
  // --- British heads with a black front panel ------------------------------
  ['brit-black', AMP, 100, 'hiwatt*, dr103, dr 103, dr504, dr 504, custom 100, custom 50, dr201, sa212, sound city, laney supergroup, supergroup, la100bl, la 100bl'],
  ['brit-black', AMP, 100, 'laney aor, aor, gh100l, gh50l, gh100, gh50, vh100r, tt100'],
  ['brit-black', AMP, 90, 'laney'],
  ['us-blackface', AMP, 100, 'jazz chorus, jc120, jc 120, jc40, jc 40, jc22, roland jc, roland cube, polytone, acoustic 360, lone star, lonestar, mesa lonestar'],
  ['us-blackface', AMP, 100, 'ampeg*, svt*, b15*, b 15, portaflex, v4b, gemini, reverberocket, ampeg vt22, vt40'],
  ['us-blackface', AMP, 70, 'twin, deluxe, princeton, vibrolux, super, pro, bandmaster, clean american', 'tweed, blonde, brown, 5e3, 5f, 6g'],
  ['us-blackface', AMP, 55, 'fender'],

  // --- Tweed: the 50s Fender circuits and the American amps of that age ----
  ['us-tweed', AMP, 105, 'tweed*, 5e3*, 5f1, 5f2, 5f2a, 5f4, 5f6, 5f6a, 5f8, 5f8a, 5e5, 5e7, 5e8, 5d3, 5c1, 5f11, 5g9'],
  ['us-tweed', AMP, 105, '59 bassman, 1959 bassman, bassman 59, bassman ltd, 57 deluxe, 57 custom, 57 champ, 57 twin, 57 bandmaster, 1957, high powered tweed, high power tweed, tweed deluxe, tweed champ, tweed twin, tweed pro, tweed harvard, harvard'],
  ['us-tweed', AMP, 100, 'blues deluxe, blues deville, bassbreaker, bass breaker, valco, gibson ga*, ga40, ga 40, ga5, ga 5, ga20, ga 20, ga79, les paul amp, skylark, kalamazoo, silvertone, airline, national, gretsch amp, danelectro amp, harmony amp, magnatone*'],
  ['us-tweed', AMP, 100, 'victoria*, lazy j, lazyj, swart*, space tone, atomic space tone, dr z carmen, dr z route 66, clark amplification, tyler, kendrick, 3rd power'],
  ['us-tweed', AMP, 70, 'champ, bassman', 'blackface, silverface, bassman 50, bassman 100, bassman 135, 6g'],

  // --- Blonde and brownface: Fender's early 60s -----------------------------
  ['us-blonde', AMP, 105, 'blonde, blond, brownface*, brown face, brown deluxe, brown princeton, brown concert, 6g*, tremolux, vibrasonic, fender concert, concert, showman, vibro king, vibroking, bandmaster 6g7, twin 6g8, bassman 6g6, super 6g4'],

  // --- British top boost: AC30 and the EL84 class A amps --------------------
  ['brit-topboost', AMP, 100, 'ac30*, ac 30, ac15*, ac 15, ac10, ac 10, ac4, ac 4, ac50, ac100, ac20, ac 20, top boost, topboost, tb, jmi'],
  ['brit-topboost', AMP, 100, 'night train, nighttrain, budda, superdrive 18, 65amps, 65 amps, divided by 13, divided 13, d13, rsa23, jrt, tone king falcon'],
  ['brit-topboost', AMP, 70, 'vox*, el84, class a, chime'],

  // --- Boutique heads and combos with a look of their own -------------------
  ['boutique-wood', AMP, 105, 'trainwreck*, liverpool'],
  ['boutique-suede', AMP, 105, 'dumble, ods, ods100, ods 100, overdrive special, steel string singer, sss', 'two rock, tworock, bludotone, fuchs'],
  // Dark cloth and a black panel, whatever the colour of the covering.
  ['boutique-class-a', AMP, 105, 'matchless*, dc30, dc 30, hc30, bad cat*, black cat 30, hot cat, morgan ac20, morgan sw, dr z*, drz, maz 18, maz 38, maz18, maz38, z wreck, zwreck', 'carmen, route 66'],
  ['boutique-class-a', AMP, 100, 'c30, chieftain, spitfire, lightning, independence, clubman'],
  ['brit-blue', AMP, 105, 'lionheart, l5t, laney l5, l20h, l20t, lt20'],

  // --- British orange: the orange-covered heads, from the 70s to the Rockerverb
  ['brit-orange', AMP, 105, 'orange or*, or120, or100, or80, or50, or30, or15, or 15, orange graphic, graphic 120, overdrive 120, pics only, ad30, ad 30, ad50, ad140, ad200, rockerverb*, rocker 15, rocker 30, rocker 32, thunderverb, dark terror, dual terror, tiny terror, micro terror, jim root terror, orange terror, th30, th100, ob1, cr120, crush pro, matamp'],
  ['brit-orange', AMP, 60, 'orange'],

  // --- Modern high gain -------------------------------------------------------
  ['modern-high-gain', AMP, 105, '5150*, 6505*, 6534*, 5153*, evh*, invective, xxx, triple xxx, jsx, butcher, ultra plus, vtm, peavey 6505, block letter'],
  ['modern-high-gain', AMP, 105, 'rectifier*, recto*, dual rec, triple rec, single rec, mini rec, dual rectifier, triple rectifier, roadster, road king, roadking, rectoverb, rect o verb, rectifier verb, stiletto, f50, f100, mark iic*, mark ii*, mark iii, mark iv, mark v, mark vii, mark 2, mark 3, mark 4, mark 5, mark 7, iic, iic plus, c plus, mark five, jp2c, jp 2c, jp2c*, triple crown, tc50, tc100, badlander, boogie mark, five fifty, electra dyne, transatlantic, ta30'],
  ['modern-high-gain', AMP, 105, 'soldano, slo, slo100, slo 100, slo30, slo 30, slo50, avenger, hot rod 50, hot rod 100, hr50, decatone, sr50, super lead overdrive'],
  ['modern-high-gain', AMP, 105, 'diezel*, vh4, vh 4, herbert, hagen, vhx, d moll, dmoll, einstein, vh micro, vh4 pedal'],
  ['modern-high-gain', AMP, 105, 'engl*, powerball, fireball, engl savage, invader, ironball, blackmore, steve morse, e650, e645, e670, e765, e606, gigmaster, screamer 50, engl special edition, retro tube'],
  ['modern-high-gain', AMP, 105, 'uberschall, uber schall, ubershall, bogner uber, krank*, krankenstein, randall*, satan, kh103, rm100, rm4, warhead, thrasher, splawn*, nitro, quickrod, quick rod, super stock, revv*, revv generator, revv d20, revv g20, fortin*, natas, meshuggah, sigil, framus dragon'],
  ['modern-high-gain', AMP, 105, 'hughes kettner, triamp, grandmeister, coreblade, switchblade, tubemeister, black spirit, prs archon, archon, mt15, mt 15, mt100, mt 100, victory kraken, kraken, sheriff, ironheart, irt*, bugera, 6262, 6260, 333xl, driftwood, purple nightmare, granophyre, omega granophyre, egnater, tourmaster, tweaker, blackstar*, ht5, series one, jet city, peavey, mesa, boogie, evh 5150iii, ampeg vh140, vh140c, line 6 spider'],
  ['modern-high-gain', AMP, 40, 'metal, djent, thall, high gain, higain, hi gain, chug, death metal, metalcore, deathcore, thrash, nu metal, shred, br00tal, brutal'],

  // --- Cabinets (IRs and cab-only captures) -----------------------------------
  ['cab-412', 'cab', 60, '4x12, 412, 2x12, 212, 1x12, 112, 4x10, 410, 1x15, 115, 8x10, 810, 2x10, 210, cab*, cabinet, v30, vintage 30, greenback*, g12*, celestion, creamback, 1960*, eminence, jensen, oversized, ir, impulse'],

  // --- Pedals: overdrive -------------------------------------------------------
  ['overdrive', PEDAL, 100, 'tube screamer, tubescreamer, screamer, ts808*, ts 808, ts9*, ts 9, ts10, ts 10, ts mini, tsmini, ts7, ts5, ts 5, tsv808, ts9dx, od808, od 808, od9, od 9, sd9, sd 9, maxon, ts'],
  ['overdrive', PEDAL, 100, 'klon*, centaur, ktr, kloon, klone, soul food, soulfood, j rockett archer, tumnus, timmy, timothy, zendrive, zen drive, dumbleland, dumble, mosferatu, ocd, fulltone ocd, fulldrive, full drive, bluesbreaker, blues breaker, bb preamp, bluesdriver, blues driver, bd2*, bd 2, sd1*, sd 1, super overdrive, od1, od 1, od3, od 3, od2, od200, dod 250, overdrive preamp 250'],
  ['overdrive', PEDAL, 100, 'king of tone, kot, prince of tone, morning glory, plumes, precision drive, horizon precision, jan ray, janray, duellist, ethos, hot cake, hotcake, odr1, odr 1, odr, nobels, sparkle drive, honey bee, honeybee, morning star, the dude, mojo mojo, crowther, epic drive, bluesky, bad monkey, ibanez, maxon od, kingsley, wampler, jhs, bondi, zoom od, keeley, paisley, double barrel, golden era, tone city, cream pie, mxr hot, steel string, sss pedal, rumble seat'],
  ['overdrive', PEDAL, 60, 'plexi, amp in a box, marshall in a box, dumble in a box, drive, overdrive, od, screamer'],

  // --- Pedals: distortion ------------------------------------------------------
  ['distortion', PEDAL, 100, 'rat, rat2, rat 2, turbo rat, turborat, proco, pro co, ruetz, you dirty rat, ds1*, ds 1, ds2, ds 2, distortion plus, mxr distortion, metal zone, metalzone, mt2, mt 2, hm2*, hm 2, heavy metal, guvnor, guv nor, shredmaster, jackhammer, crunch box, crunchbox, riot, suhr riot, be od, beod, be od deluxe, dirty shirley pedal, revv g3, revv g4, revv g2, g3, g4, pinnacle, angry charlie, hot rod plexi, hotrod plexi, dod grunge, grunge, boss ml2, ml2, metal core, xtortion, x drive, nano distortion, ross distortion, the rat'],
  ['distortion', PEDAL, 60, 'distortion, dist, distorsore, high gain, metal, djent, 5150 pedal, recto pedal, amp in a box high gain'],

  // --- Pedals: fuzz ------------------------------------------------------------
  ['fuzz', PEDAL, 105, 'fuzz face, fuzzface, big muff*, bigmuff, muff*, rams head, ram s head, tone bender*, tonebender*, fuzz factory, fuzzfactory, superfuzz, super fuzz, fuzzrite, fuzz rite, maestro, fz1*, fz 1, octavia, octavio, octave fuzz, bosstone, jordan bosstone, shin ei, shinei, zvex, woolly mammoth, wooly mammoth, arbiter, fuzz war, fuzzlord, hizumitas, green russian, russian muff, triangle muff, sovtek, op amp muff, bender, si fuzz, germanium fuzz, silicon fuzz, mkii, mk ii, mk 1 5, mki, foxx tone machine, tone machine, uni vibe fuzz, vibe fuzz, buzzaround, fuzzlord chime, harmonic percolator, percolator, mosrite, fuzz master, fuzzstar'],
  ['fuzz', PEDAL, 60, 'fuzz*'],

  // --- Pedals: boost -----------------------------------------------------------
  ['boost', PEDAL, 100, 'treble booster, treble boost, rangemaster*, range master, ep booster, epbooster, ep boost, ep3, ep 3, echoplex preamp, echoplex, lpb1*, lpb 1, micro amp, microamp, mxr micro amp, sho, super hard on, spark booster, spark boost, spark mini, rc booster, rcbooster, rc boost, fet boost, clean boost, cleanboost, mosfet boost, linear power booster, fet preamp, timmy boost, ac booster, bb booster, dallas, brian may, mini booster, pure boost, prescription, the boost, katana boost'],
  ['boost', PEDAL, 60, 'boost*, booster, clean boost'],

  // --- Preamps: rack, preamp pedals, studio gear ------------------------------
  ['preamp', PRE, 110, 'sansamp*, sans amp, tech 21, tech21, bass driver, bassdriver, psa1, psa 1, gt2, gt 2, character series, fly rig, flyrig, triaxis, mesa studio preamp, studio preamp, quad preamp, mesa quad, jmp1, jmp 1, mp1, mp 1, ada mp*, rocktron, piranha, prophesy, x88r, x 88, x99, bogner fish, fish preamp, rivera, engl e530, e530, e570, e580, synergy, syn1, syn 1, syn2, syn 2, two notes, le lead, le crunch, le clean, le bass, darkglass, b7k*, b3k, microtubes, alpha omega, vintage microtubes, scr di, scrdi, ampeg scr, bass preamp, gk preamp, plexi preamp rack'],
  ['preamp', PRE, 110, 'neve*, 1073, 1084, api 312, api 512*, api 3124, ua 610, universal audio 610, 610b, solo 610, la2a, la 2a, 1176, pultec, eqp1a, eqp 1a, ssl, distressor, fairchild, studer, ampex, tape, console, channel strip, mic pre, micpre, di box, avalon, manley, chandler, tg2, tg1, great river, golden age, warm audio, wa73, wa273, bae, heritage audio, 160vu, dbx 160, ln 1176'],
  ['preamp', 'preamp,pedal', 40, 'preamp*, pre amp, rack, studio, outboard, compressor, equalizer, eq'],
];

export const DEFAULT_ICON_RULES: IconRule[] = ROWS.map(([icon, gear, priority, keywords, exclude], i) => ({
  id: `d${i + 1}`,
  icon,
  gear: gear.split(',') as IconRule['gear'],
  priority,
  keywords: keywords.split(',').map((k) => k.trim()).filter(Boolean),
  exclude: (exclude ?? '').split(',').map((k) => k.trim()).filter(Boolean),
  enabled: true,
}));

/**
 * No rule matched: the picture for the gear family and the capture's tone
 * type (.nam metadata tone_type), with `default` when the tone type is
 * missing. `unknown` is a capture with no gear type at all. An amp nobody
 * recognised gets the standard one, not the look of an amp it may not be.
 */
export const DEFAULT_ICON_FALLBACK: IconFallback = {
  amp: { clean: 'standard', crunch: 'standard', overdrive: 'standard', hi_gain: 'standard', fuzz: 'standard', default: 'standard' },
  pedal: { clean: 'boost', crunch: 'overdrive', overdrive: 'overdrive', hi_gain: 'distortion', fuzz: 'fuzz', default: 'overdrive' },
  preamp: { clean: 'preamp', crunch: 'preamp', overdrive: 'preamp', hi_gain: 'preamp', fuzz: 'preamp', default: 'preamp' },
  cab: { clean: 'cab-412', crunch: 'cab-412', overdrive: 'cab-412', hi_gain: 'cab-412', fuzz: 'cab-412', default: 'cab-412' },
  unknown: { clean: 'standard', crunch: 'standard', overdrive: 'standard', hi_gain: 'standard', fuzz: 'fuzz', default: 'standard' },
};
