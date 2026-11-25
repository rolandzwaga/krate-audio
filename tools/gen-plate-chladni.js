#!/usr/bin/env node
// ==============================================================================
// gen-plate-chladni.js -- generate the free-plate Chladni modal table for
// plate_modes.h (Membrum). Referenced by the header comment; committed here so
// the table can be regenerated / extended deterministically.
//
// Free-plate power law:
//   chladni(m,n) = (m + 2n)^P * (1 + kappa*n)
// with P = 1.7, kappa = 0.11. m = nodal diameters, n = nodal circles.
// P = 1.7 is a design choice inside the published 1.4-2.4 range for cymbals,
// handbells and church bells (Chladni's law as summarised from Fletcher &
// Rossing 1998 p. 680 and Rossing & Fletcher pp. 73-74; the audit read the
// summary, not those pages); the earlier attribution to Rossing & Peterson
// could not be traced (Wilbur & Rossing 1996, ASA 5pMU8, gives the per-family
// law f = C_n (m+2n)^P_n with no numeric exponent).
// Rigid-body modes (0,0) translation and (1,0) tilt are excluded; the
// fundamental is (2,0). Modes are sorted ascending by chladni value (ties
// broken by m then n for determinism) and normalized to the (2,0) fundamental.
//
// Strike weights (fix plan T4.9, MB-204): for every emitted (m,n) the script
// also solves the FLAT free circular plate (Kirchhoff, Poisson ratio 0.3,
// radius 1) for the radial shape W(r) = J_m(lambda r) + C I_m(lambda r) with
// the free-edge conditions at r = 1 (radial bending moment M_r = 0 and the
// Kelvin-Kirchhoff effective shear V_r = 0; Leissa 1969, NASA SP-160, sec.
// 2.1.3). C comes from the moment condition. Root order: for m = 0 and m = 1
// the j-th elastic root is n = j (rigid (0,0)/(1,0) excluded); for m >= 2 the
// j-th root is n = j - 1. Each shape is normalised to unit modal mass
// (integral_0^1 W^2 r dr = 1, sign chosen so W(1) > 0) and sampled at
// rho_i = i / 32. The script exits non-zero unless every solved shape has
// exactly n sign changes on (0,1) and (0,1) gives lambda^2 = 9.003 within
// 0.5 % with its nodal circle at r = 0.680 within 0.005.
//
// Usage:  node tools/gen-plate-chladni.js [count]
//   count defaults to 96. Prints the C++ arrays (indices, ratios, then
//   kPlateFlatLambdaSq and kPlateRadialShape).
// ==============================================================================
'use strict';

const P = 1.7;
const KAPPA = 0.11;
const count = parseInt(process.argv[2] || '96', 10);

function chladni(m, n) {
  return Math.pow(m + 2 * n, P) * (1 + KAPPA * n);
}

// Enumerate a generous (m,n) grid, exclude rigid-body modes, sort, take `count`.
const modes = [];
for (let m = 0; m <= 40; ++m) {
  for (let n = 0; n <= 40; ++n) {
    if (m === 0 && n === 0) continue; // translation
    if (m === 1 && n === 0) continue; // tilt
    modes.push({ m, n, c: chladni(m, n) });
  }
}
modes.sort((a, b) => (a.c - b.c) || (a.m - b.m) || (a.n - b.n));
const sel = modes.slice(0, count);

const f0 = chladni(2, 0); // fundamental normalization
const ratios = sel.map((e) => e.c / f0);

// ---- Emit C++ ---------------------------------------------------------------
function fmtIndices() {
  const lines = [];
  for (let i = 0; i < sel.length; i += 8) {
    const row = sel.slice(i, i + 8)
      .map((e) => `{${e.m}, ${e.n}}`).join(', ');
    lines.push('    ' + row + ',');
  }
  return lines.join('\n');
}
function fmtRatios() {
  const lines = [];
  for (let i = 0; i < ratios.length; i += 8) {
    const row = ratios.slice(i, i + 8)
      .map((r) => r.toFixed(4).padStart(9) + 'f').join(', ');
    lines.push('    ' + row + ',');
  }
  return lines.join('\n');
}

console.log(`// count = ${sel.length}, P = ${P}, kappa = ${KAPPA}`);
console.log(`inline constexpr PlateModeIndices kPlateIndices[kPlateMaxModeCount] = {`);
console.log(fmtIndices());
console.log(`};`);
console.log(``);
console.log(`inline constexpr float kPlateRatios[kPlateMaxModeCount] = {`);
console.log(fmtRatios());
console.log(`};`);

// ---- Free circular plate radial shapes (T4.9) --------------------------------
const NU = 0.3;            // Poisson ratio
const NSAMP = 33;          // rho_i = i / 32
const QUAD = 1024;         // trapezoid points over one period (spectral accuracy)

// Integer-order Bessel functions. The power series keeps full RELATIVE
// precision for small arguments (where J_m and I_m are tiny near the plate
// centre); it is used for I_m everywhere (positive terms, no cancellation) and
// for J_m below x = m + 4 (little cancellation there). Above that, J_m comes
// from its periodic integral representation, for which the trapezoid rule is
// exponentially accurate.
function besselSeries(m, x, alternating) {
  let t = 1;
  for (let i = 1; i <= m; ++i) t *= (0.5 * x) / i;   // (x/2)^m / m!
  const q = 0.25 * x * x;
  let s = t;
  for (let k = 0; k < 400; ++k) {
    t *= q / ((k + 1) * (k + 1 + m));
    s += alternating && (k % 2 === 0) ? -t : t;
    if (Math.abs(t) < 1e-18 * Math.abs(s)) break;
  }
  return s;
}
function besselJ(m, x) {
  if (m < 0) return (m % 2 ? -1 : 1) * besselJ(-m, x);
  if (x < m + 4) return besselSeries(m, x, true);
  let s = 0;
  for (let i = 0; i < QUAD; ++i) {
    const t = (2 * Math.PI * i) / QUAD;
    s += Math.cos(m * t - x * Math.sin(t));
  }
  return s / QUAD;
}
function besselI(m, x) {
  return besselSeries(Math.abs(m), x, false);
}
// Values and first / second derivatives (in the argument) at x.
function jDerivs(m, x) {
  const jm2 = besselJ(m - 2, x), jm1 = besselJ(m - 1, x), j0 = besselJ(m, x);
  const jp1 = besselJ(m + 1, x), jp2 = besselJ(m + 2, x);
  return { v: j0, d1: 0.5 * (jm1 - jp1), d2: 0.25 * (jm2 - 2 * j0 + jp2) };
}
function iDerivs(m, x) {
  const im2 = besselI(m - 2, x), im1 = besselI(m - 1, x), i0 = besselI(m, x);
  const ip1 = besselI(m + 1, x), ip2 = besselI(m + 2, x);
  return { v: i0, d1: 0.5 * (im1 + ip1), d2: 0.25 * (im2 + 2 * i0 + ip2) };
}
// Free-edge conditions at r = 1 for W = J_m(lambda r) + C I_m(lambda r):
//   M_r ~ W'' + nu (W' - m^2 W)                         = 0
//   V_r ~ (lap W)' - (1 - nu) m^2 (W' - W)              = 0
// with lap J_m(lambda r) = -lambda^2 J_m, lap I_m(lambda r) = +lambda^2 I_m.
function edgeTerms(m, lam) {
  const J = jDerivs(m, lam), I = iDerivs(m, lam);
  const m2 = m * m, l2 = lam * lam, l3 = l2 * lam;
  const MJ = l2 * J.d2 + NU * (lam * J.d1 - m2 * J.v);
  const MI = l2 * I.d2 + NU * (lam * I.d1 - m2 * I.v);
  const VJ = -l3 * J.d1 - (1 - NU) * m2 * (lam * J.d1 - J.v);
  const VI = l3 * I.d1 - (1 - NU) * m2 * (lam * I.d1 - I.v);
  return { MJ, MI, VJ, VI, Iv: I.v };
}
// Frequency determinant scaled by 1 / I_m(lambda): bounded, no poles.
function freqDet(m, lam) {
  const t = edgeTerms(m, lam);
  return (t.MJ * t.VI - t.MI * t.VJ) / (t.Iv * t.Iv);
}
function elasticRoots(m, count) {
  const roots = [];
  const step = 0.01;
  let a = 0.5, fa = freqDet(m, a);
  while (roots.length < count) {
    const b = a + step, fb = freqDet(m, b);
    if (fa === 0 || fa * fb < 0) {
      let lo = a, hi = b, flo = fa;
      for (let it = 0; it < 80; ++it) {
        const mid = 0.5 * (lo + hi), fm = freqDet(m, mid);
        if ((flo < 0) === (fm < 0)) { lo = mid; flo = fm; } else { hi = mid; }
      }
      roots.push(0.5 * (lo + hi));
    }
    a = b; fa = fb;
    if (a > 200) throw new Error(`no root ${roots.length + 1} for m=${m}`);
  }
  return roots;
}
function shapeFn(m, lam) {
  const t = edgeTerms(m, lam);
  const C = -t.MJ / t.MI;
  return (r) => besselJ(m, lam * r) + C * besselI(m, lam * r);
}
function countSignChanges(vals) {
  let changes = 0, prev = 0;
  for (const v of vals) {
    if (v === 0) continue;
    if (prev !== 0 && (v < 0) !== (prev < 0)) ++changes;
    prev = v;
  }
  return changes;
}

const rootCache = new Map();
function rootFor(m, n) {
  const j = m >= 2 ? n + 1 : n;   // 1-based elastic root index
  const have = rootCache.get(m) || [];
  if (have.length < j) rootCache.set(m, elasticRoots(m, j));
  return rootCache.get(m)[j - 1];
}

const FINE = 4000;
const lambdaSq = [];
const shapes = [];
for (const e of sel) {
  const lam = rootFor(e.m, e.n);
  const W = shapeFn(e.m, lam);
  // Fine grid: sign-change check and unit modal mass (Simpson on W^2 r).
  const fine = [];
  for (let i = 0; i <= FINE; ++i) fine.push(W(i / FINE));
  let mass = 0;
  for (let i = 0; i <= FINE; ++i) {
    const r = i / FINE;
    const wgt = (i === 0 || i === FINE) ? 1 : (i % 2 ? 4 : 2);
    mass += wgt * fine[i] * fine[i] * r;
  }
  mass /= 3 * FINE;
  const sign = fine[FINE] < 0 ? -1 : 1;
  const norm = sign / Math.sqrt(mass);
  const interior = fine.slice(1, FINE);
  if (countSignChanges(interior) !== e.n) {
    console.error(`(${e.m},${e.n}): ${countSignChanges(interior)} sign changes, want ${e.n}`);
    process.exit(1);
  }
  const samp = [];
  for (let i = 0; i < NSAMP; ++i) {
    let v = W(i / (NSAMP - 1)) * norm;
    if (Math.abs(v) < 1e-30) v = 0;  // keep every literal inside float range
    samp.push(v);
  }
  if (countSignChanges(samp.map((v) => parseFloat(v.toPrecision(6)))) !== e.n) {
    console.error(`(${e.m},${e.n}): sampled shape loses a sign change`);
    process.exit(1);
  }
  lambdaSq.push(lam * lam);
  shapes.push(samp);
}

// Self-check against the textbook (0,1) free-edge mode (nu = 0.3).
{
  const k01 = sel.findIndex((e) => e.m === 0 && e.n === 1);
  const l2 = lambdaSq[k01];
  if (Math.abs(l2 / 9.003 - 1) > 0.005) {
    console.error(`(0,1) lambda^2 = ${l2}, want 9.003 +/- 0.5 %`);
    process.exit(1);
  }
  const W = shapeFn(0, Math.sqrt(l2));
  let lo = 0.3, hi = 0.95;
  for (let it = 0; it < 80; ++it) {
    const mid = 0.5 * (lo + hi);
    if ((W(lo) < 0) === (W(mid) < 0)) lo = mid; else hi = mid;
  }
  const r0 = 0.5 * (lo + hi);
  if (Math.abs(r0 - 0.680) > 0.005) {
    console.error(`(0,1) nodal radius = ${r0}, want 0.680 +/- 0.005`);
    process.exit(1);
  }
}

function fmtF(v) {
  return (v === 0 ? '0.0' : v.toPrecision(6)) + 'f';
}
console.log(``);
console.log('// NOLINTBEGIN(modernize-use-std-numbers) -- generated eigenvalues and shape samples; ' +
            'a value near e, sqrt3 or log10e is a coincidence, not that constant');
console.log(`inline constexpr float kPlateFlatLambdaSq[kPlateMaxModeCount] = {`);
for (let i = 0; i < lambdaSq.length; i += 8) {
  console.log('    ' + lambdaSq.slice(i, i + 8).map((v) => fmtF(v)).join(', ') + ',');
}
console.log(`};`);
console.log(``);
console.log(`inline constexpr float kPlateRadialShape[kPlateMaxModeCount][kPlateRadialSamples] = {`);
shapes.forEach((s, k) => {
  console.log(`    // [${k}] (m=${sel[k].m}, n=${sel[k].n})`);
  console.log('    {');
  for (let i = 0; i < s.length; i += 8) {
    console.log('        ' + s.slice(i, i + 8).map((v) => fmtF(v)).join(', ') + ',');
  }
  console.log('    },');
});
console.log(`};`);
console.log('// NOLINTEND(modernize-use-std-numbers)');
