#!/usr/bin/env node
// Checks the macOS plugin bundles a user actually receives: the .vst3 / .component / .app bundles under a directory
// (an unpacked CI artifact, or an expanded release pkg's Payload).
//
//   node tools/check-macos-bundles.js <dir>
//   node tools/check-macos-bundles.js --self-test        (Linux / macOS only: needs POSIX modes and symlinks)
//
// For every bundle found under <dir> (a bundle's nested bundles are part of it), it requires:
//   - every file in a Contents/MacOS directory is executable;
//   - every symlink resolves to a path inside the bundle (no absolute link, no dangling link);
//   - on macOS, `codesign --verify --strict --deep` passes for .vst3 and .component bundles.
// A directory holding no bundle, or a bundle with no Contents/MacOS binary, fails: never a vacuous pass.
//
// Why: every released .component failed auval with "OpenAComponent: result: 4" (user report, Innexus 1.1.4 and
// Gradus 1.12.0, 2026-12-19). upload-artifact had dropped the execute bit from every binary, and the AU's
// Resources/plugin.vst3 was the SDK's absolute symlink into the CI build tree, sealed by the signature as a link
// and shipped as a copy. CI's auval tested the build tree, never the shipped bundle.
// Exit 0 when every bundle passes, 1 with a report otherwise, 2 on a usage error.
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');

const BUNDLE_EXT = new Set(['.vst3', '.component', '.app']);
const SIGNED_EXT = new Set(['.vst3', '.component']);

function findBundles(dir, out = []) {
  for (const ent of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, ent.name);
    if (!ent.isDirectory()) continue;
    if (BUNDLE_EXT.has(path.extname(ent.name))) out.push(p);
    else findBundles(p, out);
  }
  return out;
}

function checkBundle(root, { codesign }) {
  const errors = [];
  let binaries = 0;
  const walk = (dir) => {
    for (const ent of fs.readdirSync(dir, { withFileTypes: true })) {
      const p = path.join(dir, ent.name);
      const rel = path.relative(root, p);
      if (ent.isSymbolicLink()) {
        const target = fs.readlinkSync(p);
        const resolved = path.resolve(path.dirname(p), target);
        if (path.isAbsolute(target)) {
          errors.push(`${rel} is an absolute symlink to ${target}`);
        } else if (resolved !== root && !resolved.startsWith(root + path.sep)) {
          errors.push(`${rel} -> ${target} leaves the bundle`);
        } else if (!fs.existsSync(resolved)) {
          errors.push(`${rel} -> ${target} is dangling`);
        }
        continue;
      }
      if (ent.isDirectory()) {
        walk(p);
        continue;
      }
      if (path.basename(dir) === 'MacOS' && path.basename(path.dirname(dir)) === 'Contents') {
        binaries++;
        if ((fs.statSync(p).mode & 0o111) === 0) errors.push(`${rel} is not executable`);
      }
    }
  };
  walk(root);
  if (binaries === 0) errors.push('no Contents/MacOS binary');
  if (codesign && process.platform === 'darwin' && SIGNED_EXT.has(path.extname(root))) {
    try {
      execFileSync('codesign', ['--verify', '--strict', '--deep', '--verbose=2', root], { stdio: 'pipe' });
    } catch (e) {
      errors.push(`codesign --verify --strict --deep failed:\n      ${String(e.stderr).trim().split('\n').join('\n      ')}`);
    }
  }
  return errors;
}

function checkDir(dir, opts) {
  const bundles = findBundles(dir);
  if (bundles.length === 0) return { ok: false, lines: [`no .vst3 / .component / .app bundle under ${dir}`] };
  const lines = [];
  let ok = true;
  for (const b of bundles) {
    const errors = checkBundle(b, opts);
    lines.push(`${errors.length ? 'FAIL' : 'ok  '} ${path.relative(dir, b)}`);
    for (const e of errors) lines.push(`    ${e}`);
    if (errors.length) ok = false;
  }
  return { ok, lines };
}

function selfTest() {
  if (process.platform === 'win32') {
    console.error('check-macos-bundles --self-test needs POSIX modes and symlinks: run it on Linux or macOS');
    return 2;
  }
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'check-macos-bundles-'));
  const make = (name, { mode = 0o755, link } = {}) => {
    const root = path.join(tmp, name, 'X.component');
    fs.mkdirSync(path.join(root, 'Contents', 'MacOS'), { recursive: true });
    fs.mkdirSync(path.join(root, 'Contents', 'Resources'), { recursive: true });
    const bin = path.join(root, 'Contents', 'MacOS', 'X');
    fs.writeFileSync(bin, 'bin');
    fs.chmodSync(bin, mode);
    if (link) fs.symlinkSync(link, path.join(root, 'Contents', 'Resources', 'plugin.vst3'));
    return path.join(tmp, name);
  };
  const cases = [
    { name: 'good', dir: make('good', { link: '../MacOS' }), ok: true },
    { name: 'binary without execute bit', dir: make('nox', { mode: 0o644 }), ok: false },
    { name: 'absolute symlink', dir: make('abs', { link: '/Users/runner/work/build/VST3/Release/X.vst3' }), ok: false },
    { name: 'relative symlink out of the bundle', dir: make('esc', { link: '../../../X.vst3' }), ok: false },
    { name: 'dangling symlink', dir: make('dang', { link: 'missing.vst3' }), ok: false },
    { name: 'no bundle', dir: fs.mkdtempSync(path.join(tmp, 'empty-')), ok: false },
  ];
  let failed = 0;
  for (const c of cases) {
    const r = checkDir(c.dir, { codesign: false });
    const pass = r.ok === c.ok;
    if (!pass) failed++;
    console.log(`${pass ? 'PASS' : 'FAIL'} ${c.name}: expected ${c.ok ? 'ok' : 'a failure'}, got ${r.ok ? 'ok' : 'a failure'}`);
  }
  fs.rmSync(tmp, { recursive: true, force: true });
  console.log(failed ? `self-test: ${failed} case(s) failed` : 'self-test: all cases pass');
  return failed ? 1 : 0;
}

function main(argv) {
  if (argv[0] === '--self-test') return selfTest();
  if (argv.length !== 1 || !fs.existsSync(argv[0])) {
    console.error('usage: node tools/check-macos-bundles.js <dir> | --self-test');
    return 2;
  }
  const dir = path.resolve(argv[0]);
  const r = checkDir(dir, { codesign: true });
  console.log(r.lines.join('\n'));
  if (process.platform !== 'darwin') console.log('(not macOS: codesign verification skipped)');
  return r.ok ? 0 : 1;
}

process.exitCode = main(process.argv.slice(2));
