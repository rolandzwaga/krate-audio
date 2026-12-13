#!/usr/bin/env node
//
// compare-block-rate-fingerprints.js
// =============================================================================
// Compares two reference fingerprints of a plugin (the CSV its hidden
// <Plugin>_BlockRate_ReferenceFingerprint case writes through
// Krate::TestSupport::writeReferenceFingerprint, tests/test_helpers/
// block_rate_probe.h): every scenario rendered at 44.1 kHz / 512, one row each,
//   plugin,scenario,peak_db,rms_db,centroid_hz,tail_ms,latency_ms,pitch_hz,band_00..band_23
// A task that may change what a plugin renders at the reference configuration
// (flag REFERENCE-SOUND, specs/block-rate-audit/fix-plan.md) writes one before
// and one after its fix and runs this on the pair. Rows are matched by
// (plugin, scenario); every metric beyond the B2 tolerance is printed:
//   peak and RMS 0.5 dB; band distance (RMS over the 24 band differences)
//   1.5 dB, with the worst band; centroid 5 %; tail 10 % when both are numbers;
//   pitch 3 cents per window; latency equal (0.001 ms).
// A scenario present in one file only is a reported row. A row whose level or
// band distance moves by more than 2 dB carries LARGE (the REFERENCE-SOUND stop
// rule). A tolerance compare, never a bit-exact digest.
//
// Usage: node tools/compare-block-rate-fingerprints.js <before.csv> <after.csv>
//        node tools/compare-block-rate-fingerprints.js --self-test
// Exit codes: 0 = nothing beyond the tolerances, 1 = rows beyond them,
//             2 = usage or parse error.
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');

const NUM_BANDS = 24;
const TOL = {
  levelDb: 0.5,
  bandDistanceDb: 1.5,
  centroidPct: 5.0,
  tailPct: 10.0,
  pitchCents: 3.0,
  latencyMs: 0.001,
  largeDb: 2.0,
};
const BAND_LO_HZ = 40.0;
const BAND_HI_HZ = 16000.0;

class InputError extends Error {}

/// RFC 4180-style rows: fields optionally in double quotes, "" inside quotes is a quote.
function parseCsv(text, file) {
  const rows = [];
  let row = [];
  let field = '';
  let quoted = false;
  let wasQuoted = false;
  const endField = () => {
    row.push(field);
    field = '';
    wasQuoted = false;
  };
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (quoted) {
      if (c === '"' && text[i + 1] === '"') {
        field += '"';
        i++;
      } else if (c === '"') {
        quoted = false;
      } else {
        field += c;
      }
    } else if (c === '"') {
      if (field !== '' || wasQuoted) throw new InputError(`${file}: a quote inside an unquoted field (row ${rows.length + 1})`);
      quoted = true;
      wasQuoted = true;
    } else if (c === ',') {
      endField();
    } else if (c === '\n' || c === '\r') {
      if (c === '\r' && text[i + 1] === '\n') i++;
      endField();
      rows.push(row);
      row = [];
    } else {
      field += c;
    }
  }
  if (quoted) throw new InputError(`${file}: an unterminated quoted field`);
  if (field !== '' || row.length > 0) {
    endField();
    rows.push(row);
  }
  return rows.filter((r) => !(r.length === 1 && r[0] === ''));
}

function number(text, what, file) {
  const t = text.trim();
  const v = Number(t);
  if (t === '' || !Number.isFinite(v)) throw new InputError(`${file}: ${what} is not a number: "${text}"`);
  return v;
}

/// Map "plugin\0scenario" -> fingerprint of one scenario.
function loadFingerprint(text, file) {
  const rows = parseCsv(text, file);
  if (rows.length === 0) throw new InputError(`${file}: empty`);
  const header = rows[0];
  const want = ['plugin', 'scenario', 'peak_db', 'rms_db', 'centroid_hz', 'tail_ms', 'latency_ms', 'pitch_hz'];
  for (let b = 0; b < NUM_BANDS; b++) want.push(`band_${String(b).padStart(2, '0')}`);
  if (header.join(',') !== want.join(',')) {
    throw new InputError(`${file}: the header is not\n  ${want.join(',')}\nbut\n  ${header.join(',')}`);
  }
  const out = new Map();
  for (let i = 1; i < rows.length; i++) {
    const r = rows[i];
    const where = `row ${i + 1}`;
    if (r.length !== want.length) throw new InputError(`${file}: ${where} has ${r.length} fields, want ${want.length}`);
    const fp = {
      plugin: r[0],
      scenario: r[1],
      peakDb: number(r[2], `${where} peak_db`, file),
      rmsDb: number(r[3], `${where} rms_db`, file),
      centroidHz: number(r[4], `${where} centroid_hz`, file),
      tailMs: r[5].trim() === 'n/a' ? null : number(r[5], `${where} tail_ms`, file),
      latencyMs: number(r[6], `${where} latency_ms`, file),
      pitchHz: r[7].trim() === '' ? [] : r[7].split(';').map((p, k) => number(p, `${where} pitch_hz[${k}]`, file)),
      bandsDb: r.slice(8).map((b, k) => number(b, `${where} band_${String(k).padStart(2, '0')}`, file)),
    };
    const key = `${fp.plugin}\u0000${fp.scenario}`;
    if (out.has(key)) throw new InputError(`${file}: scenario "${fp.scenario}" of ${fp.plugin} appears twice`);
    out.set(key, fp);
  }
  return out;
}

function fmt(v, digits = 4) {
  return Number.isFinite(v) ? String(Number(v.toPrecision(digits))) : String(v);
}

function bandLabel(b) {
  const lo = BAND_LO_HZ * Math.pow(BAND_HI_HZ / BAND_LO_HZ, b / NUM_BANDS);
  return `band_${String(b).padStart(2, '0')} (from ${fmt(lo, 4)} Hz)`;
}

/// Every metric of one scenario beyond its tolerance: [{metric, text, large}].
function compareScenario(a, b) {
  const out = [];
  const level = (metric, x, y) => {
    const d = y - x;
    if (Math.abs(d) > TOL.levelDb) {
      out.push({ metric, large: Math.abs(d) > TOL.largeDb,
        text: `${fmt(x)} -> ${fmt(y)} dB, ${d >= 0 ? '+' : ''}${fmt(d)} dB (tolerance ${TOL.levelDb} dB)` });
    }
  };
  level('peak_db', a.peakDb, b.peakDb);
  level('rms_db', a.rmsDb, b.rmsDb);
  {
    let s2 = 0;
    let worst = 0;
    for (let k = 0; k < NUM_BANDS; k++) {
      const d = b.bandsDb[k] - a.bandsDb[k];
      s2 += d * d;
      if (Math.abs(d) > Math.abs(b.bandsDb[worst] - a.bandsDb[worst])) worst = k;
    }
    const dist = Math.sqrt(s2 / NUM_BANDS);
    if (dist > TOL.bandDistanceDb) {
      const wd = b.bandsDb[worst] - a.bandsDb[worst];
      out.push({ metric: 'band_distance_db', large: dist > TOL.largeDb,
        text: `${fmt(dist)} dB (tolerance ${TOL.bandDistanceDb} dB); worst ${bandLabel(worst)}: ` +
          `${fmt(a.bandsDb[worst])} -> ${fmt(b.bandsDb[worst])} dB, ${wd >= 0 ? '+' : ''}${fmt(wd)} dB` });
    }
  }
  {
    const pct = a.centroidHz > 0 ? (100 * (b.centroidHz - a.centroidHz)) / a.centroidHz : (b.centroidHz > 0 ? Infinity : 0);
    if (Math.abs(pct) > TOL.centroidPct) {
      out.push({ metric: 'centroid_hz', large: false,
        text: `${fmt(a.centroidHz, 6)} -> ${fmt(b.centroidHz, 6)} Hz, ${fmt(pct)} % (tolerance ${TOL.centroidPct} %)` });
    }
  }
  if (a.tailMs !== null && b.tailMs !== null) {
    const pct = a.tailMs > 0 ? (100 * (b.tailMs - a.tailMs)) / a.tailMs : (b.tailMs !== a.tailMs ? Infinity : 0);
    if (Math.abs(pct) > TOL.tailPct) {
      out.push({ metric: 'tail_ms', large: false,
        text: `${fmt(a.tailMs, 6)} -> ${fmt(b.tailMs, 6)} ms, ${fmt(pct)} % (tolerance ${TOL.tailPct} %)` });
    }
  }
  if (Math.abs(b.latencyMs - a.latencyMs) > TOL.latencyMs) {
    out.push({ metric: 'latency_ms', large: false,
      text: `${fmt(a.latencyMs, 6)} -> ${fmt(b.latencyMs, 6)} ms (must be equal)` });
  }
  const windows = Math.max(a.pitchHz.length, b.pitchHz.length);
  for (let k = 0; k < windows; k++) {
    const x = k < a.pitchHz.length ? a.pitchHz[k] : 0;
    const y = k < b.pitchHz.length ? b.pitchHz[k] : 0;
    if (x <= 0 && y <= 0) continue;
    if (x <= 0 || y <= 0) {
      out.push({ metric: `pitch_hz[${k}]`, large: false, text: `measured in one file only: ${fmt(x, 7)} -> ${fmt(y, 7)} Hz` });
      continue;
    }
    const cents = 1200 * Math.log2(y / x);
    if (Math.abs(cents) > TOL.pitchCents) {
      out.push({ metric: `pitch_hz[${k}]`, large: false,
        text: `${fmt(x, 7)} -> ${fmt(y, 7)} Hz, ${fmt(cents)} cents (tolerance ${TOL.pitchCents} cents)` });
    }
  }
  return out;
}

/// { lines, beyond }: the report of a before / after pair.
function compareFingerprints(before, after) {
  const lines = [];
  let beyond = 0;
  const keys = [...new Set([...before.keys(), ...after.keys()])].sort();
  for (const key of keys) {
    const a = before.get(key);
    const b = after.get(key);
    const [plugin, scenario] = key.split('\u0000');
    const head = `${plugin} | ${scenario}`;
    if (!a || !b) {
      ++beyond;
      lines.push(`BEYOND ${head} | scenario: present in the ${a ? 'before' : 'after'} file only`);
      continue;
    }
    for (const r of compareScenario(a, b)) {
      ++beyond;
      lines.push(`BEYOND ${head} | ${r.metric}: ${r.text}${r.large ? ' LARGE' : ''}`);
    }
  }
  lines.push(beyond === 0
    ? `compare-block-rate-fingerprints: OK - ${keys.length} scenarios within the B2 tolerances`
    : `compare-block-rate-fingerprints: ${beyond} row(s) beyond the B2 tolerances in ${keys.length} scenarios`);
  return { lines, beyond };
}

/// { code, lines } for the arguments (no --self-test).
function run(args) {
  if (args.length !== 2) {
    return { code: 2, lines: ['usage: node tools/compare-block-rate-fingerprints.js <before.csv> <after.csv>'] };
  }
  try {
    const read = (f) => {
      if (!fs.existsSync(f)) throw new InputError(`${f}: no such file`);
      return loadFingerprint(fs.readFileSync(f, 'utf8'), f);
    };
    const { lines, beyond } = compareFingerprints(read(args[0]), read(args[1]));
    return { code: beyond > 0 ? 1 : 0, lines };
  } catch (err) {
    if (err instanceof InputError) return { code: 2, lines: [`compare-block-rate-fingerprints: ${err.message}`] };
    throw err;
  }
}

function selfTest() {
  const header = ['plugin', 'scenario', 'peak_db', 'rms_db', 'centroid_hz', 'tail_ms', 'latency_ms', 'pitch_hz',
    ...Array.from({ length: NUM_BANDS }, (_, b) => `band_${String(b).padStart(2, '0')}`)].join(',');
  const row = (o = {}) => {
    const v = { plugin: 'zp', scenario: 'default', peak: -6, rms: -18, centroid: 1000, tail: '250', latency: 0,
      pitch: '220', bands: Array.from({ length: NUM_BANDS }, (_, b) => -40 + b), ...o };
    return [`"${v.plugin}"`, `"${v.scenario.replace(/"/g, '""')}"`, v.peak, v.rms, v.centroid, v.tail, v.latency,
      `"${v.pitch}"`, ...v.bands].join(',');
  };
  const csv = (...rows) => `${header}\n${rows.join('\n')}\n`;
  const base = csv(row(), row({ scenario: 'preset:Pads/Warm, "Wide"', pitch: '110;220.5', tail: 'n/a' }));
  const shifted = (db) => row({ bands: Array.from({ length: NUM_BANDS }, (_, b) => -40 + b + db) });
  const cases = [
    ['identical files exit 0', base, base, 0, null],
    ['quoted fields with commas parse (identical exit 0)', base.replace(/\n/g, '\r\n'), base, 0, null],
    ['a 0.6 dB RMS move exits 1', base, base.replace(',-18,', ',-18.6,'), 1, 'rms_db'],
    ['a 0.4 dB RMS move is inside the tolerance', base, base.replace(',-18,', ',-18.4,'), 0, null],
    ['a 2.5 dB level move is LARGE', base, base.replace(',-18,', ',-20.5,'), 1, 'LARGE'],
    ['a 2.5 dB band move is LARGE', csv(row()), csv(shifted(2.5)), 1, 'LARGE'],
    ['a 1.6 dB band move is beyond, not LARGE', csv(row()), csv(shifted(1.6)), 1, 'band_distance_db'],
    ['a missing scenario exits 1', base, csv(row()), 1, 'before file only'],
    ['a 4 cent pitch move exits 1', csv(row()), csv(row({ pitch: String(220 * Math.pow(2, 4 / 1200)) })), 1, 'pitch_hz[0]'],
    ['a 6 % centroid move exits 1', csv(row()), csv(row({ centroid: 1060 })), 1, 'centroid_hz'],
    ['a tail n/a on one side is not compared', csv(row()), csv(row({ tail: 'n/a' })), 0, null],
    ['a 12 % tail move exits 1', csv(row()), csv(row({ tail: '280' })), 1, 'tail_ms'],
    ['a latency change exits 1', csv(row()), csv(row({ latency: 1.5 })), 1, 'latency_ms'],
    ['a bad header exits 2', base, base.replace('band_23', 'band_x'), 2, 'header'],
    ['a non-numeric level exits 2', base, base.replace(',-18,', ',loud,'), 2, 'not a number'],
  ];
  let failed = 0;
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'compare-block-rate-fp-'));
  try {
    const before = path.join(dir, 'before.csv');
    const after = path.join(dir, 'after.csv');
    for (const [name, a, b, wantCode, wantText] of cases) {
      fs.writeFileSync(before, a);
      fs.writeFileSync(after, b);
      const { code, lines } = run([before, after]);
      const marked = wantText === 'LARGE' ? lines.some((l) => l.endsWith(' LARGE'))
        : !wantText || lines.some((l) => l.includes(wantText));
      const notLarge = name.includes('not LARGE') ? !lines.some((l) => l.endsWith(' LARGE')) : true;
      if (code !== wantCode || !marked || !notLarge) {
        ++failed;
        console.log(`self-test FAIL: ${name}: want exit ${wantCode}${wantText ? ` naming "${wantText}"` : ''}, ` +
          `got ${code}:\n  ${lines.join('\n  ')}`);
      }
    }
    // The parser keeps a comma and a doubled quote inside a quoted field.
    const parsed = loadFingerprint(base, 'base');
    if (!parsed.has('zp\u0000preset:Pads/Warm, "Wide"') ||
        parsed.get('zp\u0000preset:Pads/Warm, "Wide"').pitchHz.join(';') !== '110;220.5') {
      ++failed;
      console.log(`self-test FAIL: quoted scenario not parsed: ${[...parsed.keys()].join(' / ')}`);
    }
    if (run([before]).code !== 2) {
      ++failed;
      console.log('self-test FAIL: one argument is not a usage error');
    }
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
  const total = cases.length + 2;
  console.log(failed ? `compare-block-rate-fingerprints --self-test: ${failed} of ${total} FAILED`
    : `compare-block-rate-fingerprints --self-test: OK - ${total} cases`);
  return failed ? 1 : 0;
}

function main() {
  const args = process.argv.slice(2);
  if (args.includes('--self-test')) return selfTest();
  const { code, lines } = run(args);
  for (const l of lines) console.log(l);
  return code;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`compare-block-rate-fingerprints: internal error: ${err.stack || err}`);
  process.exitCode = 2;
}
