// The redirected, seeded test profile of Krate Demo Phase 27 (specs/krate-demo-phase27 FR-064, SC-017; tasks.md T010):
// Phase 17's wrapper for all nine plugins, with a record of each run. Every start of a plugin's code goes through it:
// opening an editor starts an update check, and most older editor cases do not redirect the settings folder.
//
//   node specs/krate-demo-phase27/evidence/test-profile.mjs [--step <n>] <command> [args...]
//
// The command runs without a shell, its output passed on byte for byte as it comes, with APPDATA, LOCALAPPDATA and
// USERPROFILE in a fresh directory. That directory holds an update_state.json per plugin whose last check is now, so the
// update checker's 24 h cooldown is running (plugins/shared/src/update/update_checker.cpp:40-45). A check that ran
// anyway rewrites the file.
//
// The record: one line { step, head, command, exit, lastLine } per run in records/gates/<step>.jsonl. <step> is the
// number of the commit in plan 8.1, from --step, else from records/gates/current-step. `exit` and `lastLine` are those
// after the settings check. `lastLine` is the last non-empty line of the command's stdout, or of its stderr when stdout
// has none: the two arrive on separate pipes, so their common order is not known. Only the command line writes records;
// a lane script that calls makeProfile or runWithProfile keeps its own.
//
// Exit code: the command's own; 1 with a last line "GATE RED settings: ..." when a seed changed; 2 when nothing was
// started (no step, no command, or the command cannot be started: reason on stderr, no record). Node built-ins only.
import { execFileSync, spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { seedUpdateState } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';

// stringPluginName of the nine plugins/<p>/src/version.h, which <p>_update_config.h gives the checker as its pluginName.
const PLUGINS = ['Iterum', 'Disrumpo', 'Ruinae', 'Innexus', 'Gradus', 'Membrum', 'Seraphis', 'Vorago', 'Profundum'];
const ROOT = 'F:/tmp/krate-demo-phase27';
const EVIDENCE = path.dirname(fileURLToPath(import.meta.url));
const RECORDS = path.join(EVIDENCE, 'records', 'gates');

/**
 * A fresh profile directory under `root`, laid out like a Windows user profile, with each plugin's update state seeded.
 * `now` returns milliseconds. baseEnv is copied, never changed. -> { root, dir, env, seeds: [{ plugin, path, bytes }] }
 */
export function makeProfile({ root = ROOT, baseEnv = process.env, now = Date.now } = {}) {
  fs.mkdirSync(root, { recursive: true });
  const dir = fs.mkdtempSync(path.join(path.resolve(root), 'profile-'));
  const user = path.join(dir, 'user');
  const redirected = {
    APPDATA: path.join(user, 'AppData', 'Roaming'),
    LOCALAPPDATA: path.join(user, 'AppData', 'Local'),
    USERPROFILE: user,
  };
  for (const folder of Object.values(redirected)) fs.mkdirSync(folder, { recursive: true });

  // Windows names are case-insensitive, but a copied environment is a plain object: drop every spelling first.
  const kept = Object.entries(baseEnv).filter(([key]) => !Object.hasOwn(redirected, key.toUpperCase()));
  const env = { ...Object.fromEntries(kept), ...redirected };

  const epoch = Math.floor(now() / 1000);
  const seeds = PLUGINS.map((plugin) => {
    const seed = seedUpdateState(redirected.APPDATA, plugin, epoch);
    return { plugin, path: seed.path, bytes: Buffer.from(seed.content) };
  });
  return { root, dir, env, seeds };
}

// The plugins whose seed is not byte-equal to what makeProfile wrote; a missing or unreadable file is a change.
function changedPlugins({ seeds }) {
  const unchanged = (seed) => {
    try {
      return fs.readFileSync(seed.path).equals(seed.bytes);
    } catch {
      return false;
    }
  };
  return seeds.filter((seed) => !unchanged(seed)).map((seed) => seed.plugin);
}

/** True when every plugin's seed file is byte-equal to what makeProfile wrote. */
export function seedUnchanged(profile) {
  return changedPlugins(profile).length === 0;
}

/**
 * Removes the profile directory; throws, and deletes nothing, when it is not a folder below the profile's root. The
 * retries cover a file that Windows still holds just after the child ended.
 */
export function removeProfile({ dir, root = ROOT }) {
  const rel = path.relative(root, dir);
  if (rel === '' || rel.split(path.sep)[0] === '..' || path.isAbsolute(rel)) {
    throw new Error(`test-profile: ${dir} is not a folder below ${root}; nothing deleted`);
  }
  fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
}

/**
 * Runs a command to its end with a profile of its own, then removes the profile; writes no record. `options` are
 * makeProfile's, and `stdio` for spawnSync: 'pipe' returns the output instead of passing it on.
 * -> { status, signal, error, stdout, stderr, seedUnchanged, changedPlugins }: the first five as spawnSync gives them
 * (status null when the command was killed by a signal or did not start; error set when it did not start).
 */
export function runWithProfile(command, args = [], { stdio = 'inherit', ...options } = {}) {
  const profile = makeProfile(options);
  try {
    const { status, signal, error, stdout, stderr } =
      spawnSync(command, args, { env: profile.env, stdio, maxBuffer: Infinity });
    const changed = changedPlugins(profile);
    return { status, signal, error, stdout, stderr, seedUnchanged: changed.length === 0, changedPlugins: changed };
  } finally {
    removeProfile(profile);
  }
}

// Passes a stream on unchanged and remembers its last non-empty line. -> { last(), openLine() }: openLine is true when
// the output does not end with a newline.
function passOn(from, to) {
  const decoder = new TextDecoder();
  let last = '';
  let rest = '';
  const take = (line) => {
    if (line.trim() !== '') last = line.trimEnd();
  };
  from.on('data', (chunk) => {
    to.write(chunk);
    const lines = (rest + decoder.decode(chunk, { stream: true })).split('\n');
    rest = lines.pop();
    lines.forEach(take);
  });
  return {
    last: () => {
      take(rest);
      return last;
    },
    openLine: () => rest !== '',
  };
}

// Runs a command to its end and passes its output on while it runs. -> { status, lastLine, openLine }; rejects when the
// command does not start.
function runPassingOn(command, args, env) {
  return new Promise((resolve, reject) => {
    const child = spawn(command, args, { env, stdio: ['inherit', 'pipe', 'pipe'] });
    const out = passOn(child.stdout, process.stdout);
    const err = passOn(child.stderr, process.stderr);
    child.on('error', reject);
    child.on('close', (status) => resolve({ status, lastLine: out.last() || err.last(), openLine: out.openLine() }));
  });
}

// The step of a run: --step's value, else the content of current-step. Throws when there is none, or when it is not a
// number of plan 8.1 (it becomes a file name).
function stepOf(given, records) {
  let step = given;
  if (step === undefined) {
    try {
      step = fs.readFileSync(path.join(records, 'current-step'), 'utf8').trim();
    } catch (error) {
      if (error.code !== 'ENOENT') throw error;
    }
  }
  if (!step) throw new Error('no step: pass --step <n> or write records/gates/current-step');
  if (!/^\d+[a-z]?$/.test(step)) throw new Error(`${JSON.stringify(step)} is not a step`);
  return step;
}

const gitHead = () => execFileSync('git', ['rev-parse', 'HEAD'], { cwd: EVIDENCE, encoding: 'utf8' }).trim();

/**
 * The command line; resolves to the exit code. `options` are makeProfile's, `records` (the folder of the records) and
 * `head` (the commit to record): the tests pass their own.
 */
export async function main(argv, { records = RECORDS, head, ...options } = {}) {
  const hasStep = argv[0] === '--step';
  const [command, ...args] = hasStep ? argv.slice(2) : argv;
  if (!command) {
    console.error('usage: node specs/krate-demo-phase27/evidence/test-profile.mjs [--step <n>] <command> [args...]');
    return 2;
  }
  let step;
  let commit;
  try {
    step = stepOf(hasStep ? argv[1] : undefined, records);
    commit = head ?? gitHead();
  } catch (error) {
    console.error(`test-profile: nothing started: ${error.message}`);
    return 2;
  }

  const profile = makeProfile(options);
  let exit;
  let lastLine;
  try {
    const run = await runPassingOn(command, args, profile.env);
    exit = run.status ?? 1;
    lastLine = run.lastLine;
    const changed = changedPlugins(profile);
    if (changed.length > 0) {
      exit = 1;
      lastLine = `GATE RED settings: the seeded update_state.json of ${changed.join(', ')} changed during the run `
        + '(an update check ran)';
      console.log(`${run.openLine ? '\n' : ''}${lastLine}`);
    }
  } catch (error) {
    console.error(`test-profile: cannot start ${command}: ${error.message}`);
    return 2;
  } finally {
    removeProfile(profile);
  }

  const shown = [command, ...args].map((arg) => (/\s/.test(arg) ? `"${arg}"` : arg)).join(' ');
  fs.mkdirSync(records, { recursive: true });
  fs.appendFileSync(path.join(records, `${step}.jsonl`),
    `${JSON.stringify({ step, head: commit, command: shown, exit, lastLine })}\n`);
  return exit;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
