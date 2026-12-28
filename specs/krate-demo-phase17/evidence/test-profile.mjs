// The redirected, seeded test profile of Krate Demo Phase 17 (specs/krate-demo-phase17 SC-032; tasks.md T001): Phase
// 13's wrapper for both plugins. Every run of a test executable goes through it: opening a plugin's editor starts an
// update check, and most older editor cases do not redirect the settings folder.
//
//   node specs/krate-demo-phase17/evidence/test-profile.mjs <command> [args...]
//
// The command runs without a shell, on this process's stdio, with APPDATA, LOCALAPPDATA and USERPROFILE in a fresh
// directory. That directory holds an update_state.json per plugin whose last check is now, so the update checker's 24 h
// cooldown is running (plugins/shared/src/update/update_checker.cpp:40-45). A check that ran anyway rewrites the file
// (:193-195).
//
// Exit code: the command's own; 1 with a last line "GATE RED settings: ..." when a seed changed; 2 when nothing was
// started (no command, or the command cannot be started: reason on stderr). Node built-ins only.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { seedUpdateState } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';

const PLUGINS = ['Profundum', 'Seraphis'];
const ROOT = 'F:/tmp/krate-demo-phase17';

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
 * Runs a command to its end with a profile of its own, then removes the profile. `options` are makeProfile's.
 * -> { status, signal, error, seedUnchanged, changedPlugins }: the first three as spawnSync gives them (status null when
 * the command was killed by a signal or did not start; error set when it did not start).
 */
export function runWithProfile(command, args = [], options = {}) {
  const profile = makeProfile(options);
  try {
    const { status, signal, error } = spawnSync(command, args, { env: profile.env, stdio: 'inherit' });
    const changed = changedPlugins(profile);
    return { status, signal, error, seedUnchanged: changed.length === 0, changedPlugins: changed };
  } finally {
    removeProfile(profile);
  }
}

/** The command line; returns the exit code. `options` are makeProfile's (the tests pass a root of their own). */
export function main(argv, options = {}) {
  const [command, ...args] = argv;
  if (!command) {
    console.error('usage: node specs/krate-demo-phase17/evidence/test-profile.mjs <command> [args...]');
    return 2;
  }
  const run = runWithProfile(command, args, options);
  if (run.error) {
    console.error(`test-profile: cannot start ${command}: ${run.error.message}`);
    return 2;
  }
  if (!run.seedUnchanged) {
    console.log(`GATE RED settings: the seeded update_state.json of ${run.changedPlugins.join(' and ')} changed during `
      + 'the run (an update check ran)');
    return 1;
  }
  return run.status ?? 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
