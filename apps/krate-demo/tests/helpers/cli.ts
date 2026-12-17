// The CLI child process and its environment (plan section 6 "Processes", section 7 "Helpers"; FR-006, SC-011).
// runCliChild starts the module package.json's `krate-demo` script names, so the child runs exactly what
// `npm run krate-demo` runs.

import { spawnSync } from 'node:child_process';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));

/**
 * A copy of `base` with each override set and each `removed` name deleted, every letter case of a name replaced
 * (a Windows environment block must not carry two spellings of one name; run-headless.mjs:134-141).
 */
export function withEnv(
  base: NodeJS.ProcessEnv,
  overrides: Readonly<Record<string, string>>,
  removed: readonly string[] = [],
): NodeJS.ProcessEnv {
  const drop = new Set([...Object.keys(overrides), ...removed].map((name) => name.toUpperCase()));
  const kept = Object.entries(base).filter(([name]) => !drop.has(name.toUpperCase()));
  return { ...Object.fromEntries(kept), ...overrides };
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** The absolute path of the module `scripts['krate-demo']` runs (`node <path>`, resolved against the package). */
export function resolveCliEntry(): string {
  const pkg: unknown = JSON.parse(fs.readFileSync(path.join(PACKAGE_DIR, 'package.json'), 'utf8'));
  const script = isRecord(pkg) && isRecord(pkg.scripts) ? pkg.scripts['krate-demo'] : undefined;
  const entry = typeof script === 'string' ? /^node (\S+\.ts)$/.exec(script)?.[1] : undefined;
  if (entry === undefined) throw new Error('package.json scripts["krate-demo"] is not "node <file>.ts"');
  return path.resolve(PACKAGE_DIR, entry);
}

export interface ChildResult {
  readonly status: number | null;
  readonly signal: NodeJS.Signals | null;
  readonly stdout: string;
  readonly stderr: string;
}

/** Runs the CLI in a child process; killed after 20 s (then `signal` is set). */
export function runCliChild(
  args: readonly string[],
  options: { readonly cwd: string; readonly env: NodeJS.ProcessEnv },
): ChildResult {
  const result = spawnSync(process.execPath, [resolveCliEntry(), ...args], {
    cwd: options.cwd,
    env: options.env,
    encoding: 'utf8',
    timeout: 20_000,
  });
  // A child that could not start at all; a timeout also sets `error` but reports the kill in `signal`.
  if (result.error !== undefined && result.signal === null) throw result.error;
  return { status: result.status, signal: result.signal, stdout: result.stdout, stderr: result.stderr };
}
