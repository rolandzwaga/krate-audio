#!/usr/bin/env node
//
// check-presentation-absent.js
// =============================================================================
// Proves a bundle carries no Presentation API code: the transport interface's IID bytes are absent (PD18).
//
// Krate Demo's Presentation API is an optional, Windows-only build (KRATE_PRESENTATION_API, OFF by default; user
// ruling R-OPT). A product bundle built with the option OFF must not hold the interface at all (FR-115, SC-028). The
// search key is the 16 bytes of kPresentationInterfaceUuid, parsed from
// plugins/shared/src/presentation/presentation_contract.h at run time (so the check follows the v1 freeze), in the two
// byte orders a Windows binary can hold (extern/vst3sdk/pluginterfaces/base/funknown.h):
//   UUID order  the raw array, and INLINE_UID without COM_COMPATIBLE (funknown.h:48-59)
//   COM order   INLINE_UID with COM_COMPATIBLE (funknown.h:36-47): u3 u2 u1 u0  u5 u4  u7 u6  u8 .. u15
// An optimiser may emit the 16 bytes as two 8-byte immediates (two `mov r64, imm64`) instead of one constant, so a hit
// is the whole 16 bytes in either order, or both 8-byte halves of one order anywhere in the same file. The positive
// control on the ON KrateDemoFixture.vst3 (T122) proves the search sees the interface as MSVC emits it.
//
// Every regular file under each bundle directory is read (the PE under Contents/x86_64-win/ and the resources). A
// bundle path that does not exist, or a bundle with no file under Contents/x86_64-win/, is exit 2, never a pass.
//
// Usage: node tools/check-presentation-absent.js <bundle.vst3> [<bundle.vst3> ...] | --self-test
// Exit codes: 0 = no hit in any bundle, 1 = a hit (printed `file: presentation interface IID (<order>) at offset <n>`),
//             2 = usage error, a missing or empty bundle, or a header that does not give exactly 16 bytes.
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');

const REPO_ROOT = path.resolve(__dirname, '..');
const HEADER_PATH = path.join(REPO_ROOT, 'plugins', 'shared', 'src', 'presentation', 'presentation_contract.h');

/** The 16 bytes of kPresentationInterfaceUuid, parsed from presentation_contract.h (exit 2 unless exactly 16). */
function interfaceUuidBytes(headerText) {
  const m = /\bkPresentationInterfaceUuid\s*=\s*\{([^}]*)\}/.exec(headerText);
  if (!m) return null;
  const tokens = m[1].split(',').map((t) => t.trim()).filter((t) => t !== '');
  const bytes = tokens.map((t) => (/^0[xX][0-9a-fA-F]{1,2}$/.test(t) ? parseInt(t, 16) : /^\d{1,3}$/.test(t) ? Number(t) : NaN));
  if (bytes.length !== 16 || bytes.some((b) => !Number.isInteger(b) || b < 0 || b > 255)) return null;
  return bytes;
}

/** The search patterns: { uuidOrder, comOrder } (16 bytes each), halves derived by the caller. */
function iidPatterns(uuid) {
  const u = uuid;
  return {
    uuidOrder: Buffer.from(u),
    // funknown.h:36-47 (COM_COMPATIBLE): l1 and l2's halves are stored little-endian, l3 and l4 big-endian.
    comOrder: Buffer.from([u[3], u[2], u[1], u[0], u[5], u[4], u[7], u[6], ...u.slice(8, 16)]),
  };
}

/** [{ order, offset }]: whole-16 hits, or both 8-byte halves of one order in one buffer (one file). */
function findIid(buffer, patterns) {
  const hits = [];
  for (const [order, label] of [['uuidOrder', 'UUID order'], ['comOrder', 'COM order']]) {
    const p = patterns[order];
    const whole = buffer.indexOf(p);
    if (whole >= 0) {
      hits.push({ order: label, offset: whole });
      continue;
    }
    const first = buffer.indexOf(p.subarray(0, 8));
    const second = buffer.indexOf(p.subarray(8, 16));
    if (first >= 0 && second >= 0) hits.push({ order: `${label}, 8-byte halves; second half at offset ${second}`, offset: first });
  }
  return hits;
}

/** Every regular file under dir (symbolic links are not followed). */
function regularFiles(dir) {
  const out = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...regularFiles(p));
    else if (entry.isFile()) out.push(p);
  }
  return out;
}

/** Checks the bundles; returns the exit code. headerText defaults to the real presentation_contract.h. */
function main(args, log = console.log, err = console.error, headerText = null) {
  if (args.length === 0) {
    err('usage: node tools/check-presentation-absent.js <bundle.vst3> [<bundle.vst3> ...] | --self-test');
    return 2;
  }
  let text = headerText;
  if (text === null) {
    try {
      text = fs.readFileSync(HEADER_PATH, 'utf8');
    } catch (e) {
      err(`check-presentation-absent: cannot read ${HEADER_PATH}: ${e.message}`);
      return 2;
    }
  }
  const uuid = interfaceUuidBytes(text);
  if (!uuid) {
    err(`check-presentation-absent: kPresentationInterfaceUuid in ${HEADER_PATH} does not parse to exactly 16 bytes`);
    return 2;
  }
  const patterns = iidPatterns(uuid);

  let errors = 0;
  let hits = 0;
  for (const bundle of args) {
    let stat = null;
    try {
      stat = fs.statSync(bundle);
    } catch {
      stat = null;
    }
    if (!stat || !stat.isDirectory()) {
      err(`${bundle}: not a bundle directory`);
      ++errors;
      continue;
    }
    const binDir = path.join(bundle, 'Contents', 'x86_64-win');
    if (!fs.existsSync(binDir) || !fs.statSync(binDir).isDirectory() || regularFiles(binDir).length === 0) {
      err(`${bundle}: no file under Contents/x86_64-win/`);
      ++errors;
      continue;
    }
    for (const file of regularFiles(bundle)) {
      for (const hit of findIid(fs.readFileSync(file), patterns)) {
        log(`${file}: presentation interface IID (${hit.order}) at offset ${hit.offset}`);
        ++hits;
      }
    }
  }
  if (errors) return 2;
  if (hits) return 1;
  log(`check-presentation-absent: no presentation interface IID in ${args.length} bundle(s)`);
  return 0;
}

/** Deterministic filler bytes (xorshift32), so a self-test run is reproducible. */
function fillerBytes(length, seed) {
  const out = Buffer.alloc(length);
  let x = seed >>> 0 || 1;
  for (let i = 0; i < length; ++i) {
    x ^= x << 13; x >>>= 0;
    x ^= x >>> 17;
    x ^= x << 5; x >>>= 0;
    out[i] = x & 0xff;
  }
  return out;
}

function selfTest() {
  let headerText;
  try {
    headerText = fs.readFileSync(HEADER_PATH, 'utf8');
  } catch (e) {
    console.log(`self-test FAIL: cannot read ${HEADER_PATH}: ${e.message}`);
    return 1;
  }
  const uuid = interfaceUuidBytes(headerText);
  let failed = 0;
  let total = 0;
  const expect = (name, got, want) => {
    ++total;
    if (got !== want) { ++failed; console.log(`self-test FAIL: ${name}: want ${want}, got ${got}`); }
  };

  expect('the real header parses to 16 bytes', Array.isArray(uuid) ? uuid.length : -1, 16);
  if (!uuid) {
    console.log(`check-presentation-absent self-test: ${failed} FAILED`);
    return 1;
  }
  // The COM order is built here from funknown.h:36-47 by hand, independent of iidPatterns.
  const uuidOrder = Buffer.from(uuid);
  const comOrder = Buffer.from([uuid[3], uuid[2], uuid[1], uuid[0], uuid[5], uuid[4], uuid[7], uuid[6], ...uuid.slice(8)]);

  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'check-presentation-absent-'));
  const quiet = () => {};
  try {
    let seed = 0x9e3779b9;
    // A fake bundle: a PE stand-in under Contents/x86_64-win/ and a resource file, the PE carrying `payload`.
    const makeBundle = (name, payload, withBinary = true) => {
      const bundle = path.join(root, name, 'Fake.vst3');
      fs.mkdirSync(path.join(bundle, 'Contents', 'Resources'), { recursive: true });
      fs.writeFileSync(path.join(bundle, 'Contents', 'Resources', 'editor.uidesc'), fillerBytes(512, ++seed));
      if (withBinary) {
        fs.mkdirSync(path.join(bundle, 'Contents', 'x86_64-win'), { recursive: true });
        fs.writeFileSync(path.join(bundle, 'Contents', 'x86_64-win', 'Fake.vst3'),
          Buffer.concat([fillerBytes(4096, ++seed), payload, fillerBytes(4096, ++seed)]));
      }
      return bundle;
    };
    const run = (args) => main(args, quiet, quiet, headerText);

    expect('random bytes only', run([makeBundle('random', Buffer.alloc(0))]), 0);
    expect('the COM order embedded', run([makeBundle('com', comOrder)]), 1);
    expect('the UUID order embedded', run([makeBundle('uuid', uuidOrder)]), 1);
    expect('the two COM halves separated by 7 other bytes',
      run([makeBundle('com-split', Buffer.concat([comOrder.subarray(0, 8), fillerBytes(7, 77), comOrder.subarray(8)]))]), 1);
    expect('only the first half', run([makeBundle('half', comOrder.subarray(0, 8))]), 0);
    expect('a missing path', run([path.join(root, 'missing', 'Nope.vst3')]), 2);
    expect('a bundle without Contents/x86_64-win/', run([makeBundle('no-binary', Buffer.alloc(0), false)]), 2);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
  console.log(failed ? `check-presentation-absent self-test: ${failed} FAILED` : `check-presentation-absent self-test: ${total} cases OK`);
  return failed ? 1 : 0;
}

if (require.main === module) {
  try {
    const args = process.argv.slice(2);
    process.exitCode = args.includes('--self-test') ? selfTest() : main(args);
  } catch (e) {
    console.error(`check-presentation-absent: ${e && e.stack ? e.stack : e}`);
    process.exitCode = 2;
  }
}

module.exports = { interfaceUuidBytes, iidPatterns, findIid, main };
