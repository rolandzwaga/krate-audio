#!/usr/bin/env node
// ==============================================================================
// gen-membrane-air-loading.js -- generate kAirLoadingTargetScale for
// plugins/membrum/src/dsp/membrane_modes.h (Membrum). Referenced by the header
// comment; committed here so the table can be regenerated deterministically
// (fix plan T4.6, MB-244 / MB-198). Reads nothing; prints the C++ array.
//
// Each entry is the factor the mode's pure Bessel ratio is multiplied by at
// airLoading = 1:
//   scale_k = target(m,n) * 1.5933 / kMembraneRatios[k]
// where target(m,n) is the mode's frequency relative to (1,1) at airLoading 1
// and 1.5933 is the (1,1) Bessel ratio j_11 / j_01.
//
// Targets (ratio to (1,1)):
//   (0,1), (1,1): anchors, scale 1.0 (Size -> f0 keeps its meaning).
//   (2,1) 1.50, (3,1) 2.00, (4,1) 2.44, (5,1) 2.90: Rossing, "Acoustics of
//     Drums", Physics Today 45(3):40-47, 1992 (after Rossing & Kvistad 1976).
//     These four keep the values shipped since Phase 8C bit-identical (the
//     (2,1) entry 1.1192 was rounded up from 1.11905; 1.50 is met within 0.02 %).
//   Fletcher & Rossing, The Physics of Musical Instruments, 2nd ed., 1998:
//     measured with kettle, Table 18.2 (after Christian et al. 1984):
//       (1,2) 2.00, (2,2) 2.86, (0,3) 2.71
//     calculated with kettle, Table 18.1:
//       (3,2) 3.28, (6,1) 3.38, (1,3) 3.38, (4,2) 3.80
//   Every other mode takes the scale of the nearest tabulated mode in the same
//   n family with a smaller m; a mode whose n family has no tabulated member
//   with a smaller m takes the scale of the tabulated mode with the same m and
//   the highest n below it (or, when none is below, the nearest n).
//
// The script checks that every (m,n) family is strictly monotonic in m and in
// n at airLoading 0 and 1 (each frequency is linear in airLoading, so the two
// endpoints prove every value in between) and exits non-zero on a violation.
//
// Usage:  node tools/gen-membrane-air-loading.js
// ==============================================================================
'use strict';

// kMembraneRatios and the (m, n) index of each of the 48 modes, copied from
// membrane_modes.h (Abramowitz & Stegun Table 9.5 zeros, j_mn / j_01).
const RATIOS = [
  1.0000, 1.5933, 2.1357, 2.2954, 2.6528, 2.9173, 3.1554, 3.5001,
  3.5984, 3.6475, 4.0589, 4.1316, 4.2304, 4.6009, 4.6099, 4.8320,
  4.9033, 5.0838, 5.1309, 5.4124, 5.5408, 5.5535, 5.6509, 5.9765,
  6.0194, 6.1528, 6.1633, 6.2097, 6.4826, 6.5282, 6.6683, 6.7453,
  6.8479, 6.9428, 7.0710, 7.1712, 7.3281, 7.4063, 7.4725, 7.5193,
  7.6101, 7.6655, 7.8592, 7.8925, 8.0710, 8.1350, 8.1607, 8.1611,
];
const ORDER_M = [
  0, 1, 2, 0, 3, 1, 4, 2,
  0, 5, 3, 6, 1, 4, 7, 2,
  0, 8, 5, 3, 1, 9, 6, 4,
  10, 2, 7, 0, 11, 5, 8, 3,
  1, 12, 6, 9, 4, 13, 2, 0,
  7, 10, 14, 5, 3, 8, 1, 11,
];
const RADIAL_N = [
  1, 1, 1, 2, 1, 2, 1, 2,
  3, 1, 2, 1, 3, 2, 1, 3,
  4, 1, 2, 3, 4, 1, 2, 3,
  1, 4, 2, 5, 1, 3, 2, 4,
  5, 1, 3, 2, 4, 1, 5, 6,
  3, 2, 1, 4, 5, 3, 6, 2,
];
const R11 = 1.5933;

const key = (m, n) => `${m},${n}`;
const indexOf = new Map();
for (let k = 0; k < 48; ++k) indexOf.set(key(ORDER_M[k], RADIAL_N[k]), k);

// Tabulated scales.
const tab = new Map();
tab.set(key(0, 1), 1.0); // anchor
tab.set(key(1, 1), 1.0); // anchor
// Rossing 1992: the values shipped since Phase 8C, kept bit-identical.
tab.set(key(2, 1), 1.1192);
tab.set(key(3, 1), 1.2012);
tab.set(key(4, 1), 1.2321);
tab.set(key(5, 1), 1.2668);
// Fletcher & Rossing 1998: Table 18.2 measured, else Table 18.1 calculated.
const frTargets = [
  [1, 2, 2.00], [2, 2, 2.86], [0, 3, 2.71],                 // Table 18.2
  [3, 2, 3.28], [6, 1, 3.38], [1, 3, 3.38], [4, 2, 3.80],   // Table 18.1
];
for (const [m, n, t] of frTargets) {
  const k = indexOf.get(key(m, n));
  tab.set(key(m, n), Number((t * R11 / RATIOS[k]).toFixed(4)));
}

// The anchors are not measurements of a shift, so they are never a source for
// another mode: (0,2) takes (0,3)'s scale, not (0,1)'s 1.0.
const isAnchor = (m, n) => n === 1 && m <= 1;
const source = (m, n) => (isAnchor(m, n) ? undefined : tab.get(key(m, n)));

function scaleFor(m, n) {
  const own = tab.get(key(m, n));
  if (own !== undefined) return own;
  // Nearest tabulated member of the same n family with a smaller m.
  for (let mm = m - 1; mm >= 0; --mm) {
    const s = source(mm, n);
    if (s !== undefined) return s;
  }
  // Same m: the highest tabulated n below this one, else the nearest above.
  for (let nn = n - 1; nn >= 1; --nn) {
    const s = source(m, nn);
    if (s !== undefined) return s;
  }
  for (let nn = n + 1; nn <= 10; ++nn) {
    const s = source(m, nn);
    if (s !== undefined) return s;
  }
  throw new Error(`no source scale for (${m},${n})`);
}

const scales = [];
for (let k = 0; k < 48; ++k) scales.push(scaleFor(ORDER_M[k], RADIAL_N[k]));

// ---- Monotonicity check at airLoading 0 and 1 ------------------------------
let violations = 0;
for (const air of [0, 1]) {
  const f = (k) => RATIOS[k] * (1 + air * (scales[k] - 1));
  for (let k = 0; k < 48; ++k) {
    const m = ORDER_M[k], n = RADIAL_N[k];
    for (const [dm, dn] of [[1, 0], [0, 1]]) {
      const j = indexOf.get(key(m + dm, n + dn));
      if (j === undefined) continue;
      if (!(f(j) > f(k))) {
        console.error(`violation at airLoading ${air}: f(${m + dm},${n + dn}) = ` +
          `${f(j).toFixed(4)} <= f(${m},${n}) = ${f(k).toFixed(4)}`);
        ++violations;
      }
    }
  }
}
if (violations > 0) {
  console.error(`${violations} monotonicity violation(s)`);
  process.exit(1);
}

// ---- Emit C++ ---------------------------------------------------------------
const lines = [];
for (let i = 0; i < 48; i += 8) {
  lines.push('    ' + scales.slice(i, i + 8).map((s) => s.toFixed(4) + 'f').join(', ') +
    (i + 8 < 48 ? ',' : ''));
}
console.log('constexpr std::array<float, 48> kAirLoadingTargetScale = {');
console.log(lines.join('\n'));
console.log('};');
