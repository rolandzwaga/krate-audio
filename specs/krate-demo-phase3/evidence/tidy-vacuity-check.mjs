// SC-010 vacuity guard (specs/krate-demo-phase3 tasks.md T016, plan PD15 "Vacuity guard", binding; risk R14).
// tools/run-clang-tidy.ps1 drops a .cpp that has no compile-database entry with only an INFO line
// ("Skipping (not in compile_commands.json on this platform): <path>", run-clang-tidy.ps1:362), so a tidy run on an OFF
// database would report 0 warnings on presentation code it never read.
//   node tidy-vacuity-check.mjs --db <compile_commands.json>   requires an entry whose command holds
//        KRATE_PRESENTATION_API=1 and an entry for plugins/shared/src/presentation/vst3/presentation_transport.cpp
//   node tidy-vacuity-check.mjs --log <tidy log>               fails on a skipped presentation or fixture TU (the
//        one allowed skip: apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp, probe code, not tidied)
//   node tidy-vacuity-check.mjs --self-test                    seeded databases and logs in a temp directory
// --db and --log may be given together. Exit 0 only when every check holds. Reads no stdin, asks nothing.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { REPO_ROOT } from './lane-common.mjs';

const DEFINE = 'KRATE_PRESENTATION_API=1';
const TRANSPORT_TU = 'plugins/shared/src/presentation/vst3/presentation_transport.cpp';
const SKIP_MARKER = 'Skipping (not in compile_commands.json on this platform):';
const ALLOWED_SKIP = 'apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp';

// A text file as PowerShell may write it: UTF-8 (with or without BOM) or UTF-16LE with BOM. A log read in the wrong
// encoding would show no skip line at all, which is exactly the vacuous pass this guard exists to stop.
function readText(file) {
  const buf = fs.readFileSync(file);
  if (buf.length >= 2 && buf[0] === 0xff && buf[1] === 0xfe) return buf.subarray(2).toString('utf16le');
  const text = buf.toString('utf8');
  return text.charCodeAt(0) === 0xfeff ? text.slice(1) : text;
}

// Repo-relative, forward slashes, lower case (Windows paths compare case-insensitively).
function repoRelative(p, root) {
  let s = p.trim().replace(/\\/g, '/');
  if (path.isAbsolute(s)) s = path.relative(root, s).replace(/\\/g, '/');
  return s.replace(/^\.\//, '').toLowerCase();
}

export function checkDb(dbFile, root = REPO_ROOT) {
  let entries;
  try {
    entries = JSON.parse(readText(dbFile));
  } catch (e) {
    return { ok: false, lines: [`${dbFile}: not readable JSON (${e.message})`] };
  }
  if (!Array.isArray(entries)) return { ok: false, lines: [`${dbFile}: not a compile database array`] };
  const commandOf = (e) => (typeof e.command === 'string' ? e.command : Array.isArray(e.arguments) ? e.arguments.join(' ') : '');
  const withDefine = entries.filter((e) => commandOf(e).includes(DEFINE)).length;
  const transport = entries.some((e) => {
    if (typeof e.file !== 'string') return false;
    const file = path.isAbsolute(e.file) ? e.file : path.join(e.directory ?? '', e.file);
    return repoRelative(file, root) === TRANSPORT_TU;
  });
  const lines = [
    `${entries.length} entries; ${withDefine} with ${DEFINE}`,
    `${TRANSPORT_TU}: ${transport ? 'present' : 'ABSENT'}`,
  ];
  if (withDefine === 0) lines.push(`FAIL no entry carries ${DEFINE}: the database is from an OFF configuration`);
  if (!transport) lines.push(`FAIL no entry for ${TRANSPORT_TU}`);
  return { ok: withDefine > 0 && transport, lines };
}

function forbiddenSkip(rel) {
  if (rel === ALLOWED_SKIP) return false;
  return rel.startsWith('plugins/shared/src/presentation/')
    || rel.startsWith('plugins/shared/tests/test_presentation')
    || rel.startsWith('apps/krate-demo/fixture-plugin/');
}

export function checkLog(logFile, root = REPO_ROOT) {
  const text = readText(logFile);
  if (text.trim() === '') return { ok: false, lines: [`${logFile}: empty log`] };
  const lines = [];
  let ok = true;
  let skipped = 0;
  for (const line of text.split(/\r?\n/)) {
    const at = line.indexOf(SKIP_MARKER);
    if (at < 0) continue;
    skipped += 1;
    const rel = repoRelative(line.slice(at + SKIP_MARKER.length), root);
    if (forbiddenSkip(rel)) {
      ok = false;
      lines.push(`FAIL skipped ${rel}: a presentation or fixture TU clang-tidy never read`);
    } else if (rel === ALLOWED_SKIP) {
      lines.push(`allowed skip ${rel} (probe code, not tidied)`);
    }
  }
  lines.unshift(`${skipped} skipped TU line(s)`);
  return { ok, lines };
}

function selfTest() {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p3-tidy-vacuity-'));
  const failures = [];
  const expect = (label, result, wanted) => {
    if (result.ok !== wanted) failures.push(`${label}: expected ${wanted ? 'pass' : 'fail'}, got ${result.ok ? 'pass' : 'fail'}`);
  };
  const root = path.join(tmp, 'repo');
  const write = (name, content) => {
    const file = path.join(tmp, name);
    fs.writeFileSync(file, typeof content === 'string' || Buffer.isBuffer(content) ? content : JSON.stringify(content));
    return file;
  };
  const dir = path.join(root, 'build', 'windows-ninja').replace(/\\/g, '/');
  const entry = (rel, defines) => ({
    directory: dir,
    command: `clang-cl.exe /nologo -DWIN32 ${defines} /c ${path.join(root, rel).replace(/\\/g, '/')}`,
    file: path.join(root, rel).replace(/\\/g, '/'),
  });
  try {
    const transportOn = entry(TRANSPORT_TU, `-D${DEFINE}`);
    const otherOn = entry('plugins/shared/tests/test_presentation_vst3.cpp', `-D${DEFINE}`);
    const offEntry = entry('plugins/shared/src/ui/update_banner_view.cpp', '-DRELEASE=1');
    expect('db: ON with the transport TU', checkDb(write('ok.json', [offEntry, transportOn, otherOn]), root), true);
    expect('db: without the define', checkDb(write('nodef.json', [offEntry, entry(TRANSPORT_TU, '-DRELEASE=1')]), root), false);
    expect('db: without the transport TU', checkDb(write('notu.json', [offEntry, otherOn]), root), false);
    const relFile = { directory: root.replace(/\\/g, '/'), arguments: ['clang-cl.exe', `/D${DEFINE}`, TRANSPORT_TU], file: TRANSPORT_TU };
    expect('db: relative file, arguments form', checkDb(write('rel.json', [relFile]), root), true);
    expect('db: not JSON', checkDb(write('bad.json', '{ nope'), root), false);

    const info = (rel) => `[INFO] ${SKIP_MARKER} ${rel.replace(/\//g, '\\')}`;
    const tail = '[INFO] Analyzing 3 file(s)\nWarnings: 0\n';
    expect('log: a skipped presentation TU', checkLog(write('skip-pres.log', `${info('plugins/shared/src/presentation/vst3/presentation_host_adapter.cpp')}\n${tail}`), root), false);
    expect('log: a skipped presentation test', checkLog(write('skip-test.log', `${info('plugins/shared/tests/test_presentation_contract.cpp')}\n${tail}`), root), false);
    expect('log: a skipped fixture TU', checkLog(write('skip-fix.log', `${info('apps/krate-demo/fixture-plugin/src/fixture_provider.cpp')}\n${tail}`), root), false);
    expect('log: only the allowed skip', checkLog(write('allowed.log', `${info(ALLOWED_SKIP)}\n${info('plugins/shared/tests/test_libcurl_fetch.cpp')}\n${tail}`), root), true);
    const utf16 = Buffer.concat([Buffer.from([0xff, 0xfe]), Buffer.from(`${info('plugins/shared/src/presentation/vst3/presentation_transport.cpp')}\r\n${tail}`, 'utf16le')]);
    expect('log: UTF-16 log with a skipped presentation TU', checkLog(write('utf16.log', utf16), root), false);
    expect('log: empty', checkLog(write('empty.log', ''), root), false);
  } catch (e) {
    failures.push(`threw: ${e.message}`);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
  if (failures.length > 0) {
    for (const f of failures) process.stderr.write(`self-test FAIL ${f}\n`);
    return false;
  }
  process.stdout.write('self-test PASS (db: 5, log: 6)\n');
  return true;
}

function report(label, result) {
  process.stdout.write(`${label}: ${result.ok ? 'PASS' : 'FAIL'}\n${result.lines.map((l) => `  ${l}\n`).join('')}`);
  return result.ok;
}

const args = process.argv.slice(2);
function usage() {
  process.stderr.write('usage: tidy-vacuity-check.mjs [--db <compile_commands.json>] [--log <tidy log>] | --self-test\n');
  process.exit(2);
}
if (args.length === 1 && args[0] === '--self-test') {
  process.exitCode = selfTest() ? 0 : 1;
} else {
  const opts = {};
  for (let i = 0; i < args.length; i += 2) {
    if ((args[i] !== '--db' && args[i] !== '--log') || args[i + 1] === undefined || opts[args[i]]) usage();
    opts[args[i]] = args[i + 1];
  }
  if (!opts['--db'] && !opts['--log']) usage();
  let ok = true;
  for (const [flag, check] of [['--db', checkDb], ['--log', checkLog]]) {
    if (!opts[flag]) continue;
    if (!fs.existsSync(opts[flag])) ok = report(`${flag} ${opts[flag]}`, { ok: false, lines: ['file not found'] }) && ok;
    else ok = report(`${flag} ${opts[flag]}`, check(opts[flag])) && ok;
  }
  process.exitCode = ok ? 0 : 1;
}
