// Shared helpers of the Krate Demo Phase 15 lane scripts (specs/krate-demo-phase15 tasks.md T036, plan §10). Exports
// only, no CLI. Re-exports what the lanes need of Phase 14's helpers (specs/krate-demo-phase14/evidence/lane-common.mjs)
// and defines this phase's RECORDS_DIR, SCRATCH_DIR and phaseBase(), and what the lanes share: reading a record, loading
// the application's modules, running a child Node process with its output in a log, and the list of checks. Reads no
// stdin, asks nothing, opens no socket.
//
// Every lane: no arguments; exit 0 passed, 1 a check failed, 2 usage or a failed precondition; the last line is
// `<lane>: PASS <n>/<n> checks` or `<lane>: FAIL <ids> (<k>/<n> checks passed)`.
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { pathToFileURL } from 'node:url';

import { REPO_ROOT } from '../../krate-demo-phase14/evidence/lane-common.mjs';

export {
  busyMachine, headCommit, SCRATCH_DIR as PHASE14_SCRATCH_DIR, sha256File, U14_FOLDER_FILE, U14_RECORD, writeJson,
} from '../../krate-demo-phase14/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase15/evidence/records';
// Projects, media and full logs; never the repository.
export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase15';
export const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');
export const MAIN_TS = 'src/cli/main.ts';
// Lane A15's record (lane-a15.mjs writes it, lane-u15.mjs reads it).
export const A15_RECORD = `${RECORDS_DIR}/lane-a15/result.json`;

const START_RECORD = `${RECORDS_DIR}/start.md`;

export const abs = (p) => path.resolve(REPO_ROOT, p);
export const errText = (err) => (err instanceof Error ? err.message : String(err));

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 14's phaseBase, which reads Phase 14's records/start.md.
export function phaseBase() {
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(fs.readFileSync(abs(START_RECORD), 'utf8'));
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// A JSON document of schemaVersion 1; throws naming `file` when it is missing, no JSON or of another version.
export function readRecord(file) {
  if (!fs.existsSync(abs(file))) throw new Error(`${file} missing`);
  let value;
  try {
    value = JSON.parse(fs.readFileSync(abs(file), 'utf8'));
  } catch (err) {
    throw new Error(`${file} is not JSON (${errText(err)})`);
  }
  if (value?.schemaVersion !== 1) throw new Error(`${file}: schemaVersion ${value?.schemaVersion}, this lane reads 1`);
  return value;
}

// The named exports of the application's modules in one object: { 'src/x.ts': ['a', 'b'] } gives { a, b }.
export async function loadApp(modules) {
  for (const name of ['ajv', 'vitest']) {
    if (!fs.existsSync(path.join(APP_DIR, 'node_modules', name, 'package.json'))) {
      throw new Error('apps/krate-demo/node_modules is not installed (run npm ci there first)');
    }
  }
  const loaded = {};
  for (const [file, names] of Object.entries(modules)) {
    const module = await import(pathToFileURL(path.join(APP_DIR, file)).href);
    for (const name of names) {
      if (module[name] === undefined) throw new Error(`apps/krate-demo/${file} exports no ${name}`);
      loaded[name] = module[name];
    }
  }
  return loaded;
}

// Runs `node <args>` from apps/krate-demo, both outputs in the file `log`; resolves { code, error, timedOut, wallMs,
// text }. `guardMs` is a hang guard, never a timing bar.
export function runNode(args, log, guardMs) {
  return new Promise((resolve) => {
    const fd = fs.openSync(log, 'w');
    const t0 = performance.now();
    const child = spawn(process.execPath, args, { cwd: APP_DIR, windowsHide: true, stdio: ['ignore', fd, fd] });
    let timedOut = false;
    const guard = setTimeout(() => {
      timedOut = true;
      spawnSync('taskkill', ['/F', '/T', '/PID', String(child.pid)], { windowsHide: true, timeout: 60_000 });
    }, guardMs);
    let done = false;
    const finish = (code, error) => {
      if (done) return;
      done = true;
      const wallMs = Math.round(performance.now() - t0);
      clearTimeout(guard);
      fs.closeSync(fd);
      resolve({ code, error, timedOut, wallMs, text: fs.readFileSync(log, 'utf8') });
    };
    child.once('error', (err) => finish(null, err.message));
    child.once('exit', (code) => finish(code, null));
  });
}

export const succeeded = ({ code, timedOut }) => code === 0 && !timedOut;

// How a runNode child ended, with its last lines, for a check's detail.
export function endOf({ code, error, timedOut, text }) {
  return { exitCode: code, ...(error === null ? {} : { error }), ...(timedOut ? { hangGuard: true } : {}),
    tail: text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-15) };
}

// The checks of one lane. `planned` maps every check's id to its title, so that a check that never ran counts as failed
// instead of being left out. `say` prints one line.
export function checkList(lane, planned, say = console.log) {
  const results = new Map();
  const check = (id, pass, detail) => {
    if (!Object.hasOwn(planned, id)) throw new Error(`${lane}: ${id} is not a planned check`);
    results.set(id, { id, title: planned[id], pass, detail });
    say(`${pass ? 'PASS' : 'FAIL'} ${id}: ${planned[id]}${pass ? '' : ` ${JSON.stringify(detail)}`}`);
    return pass;
  };
  // Gives { checks, pass, lastLine }; `stopped` is why the lane ended early, or null.
  const finish = (stopped) => {
    const ids = Object.keys(planned);
    for (const id of ids) if (!results.has(id)) check(id, false, { notRun: stopped ?? 'an earlier step failed' });
    const checks = ids.map((id) => results.get(id));
    const failed = checks.filter((c) => !c.pass).map((c) => c.id);
    return { checks, pass: failed.length === 0, lastLine: failed.length === 0
      ? `${lane}: PASS ${checks.length}/${checks.length} checks`
      : `${lane}: FAIL ${failed.join(', ')} (${checks.length - failed.length}/${checks.length} checks passed)` };
  };
  return { check, finish };
}
