// Stores the messages that the engine sends in a run without an area shot, before Phase 23 changes any code
// (specs/krate-demo-phase23/tasks.md T012; plan 7.1; SC-007). Run ONCE:
// node specs/krate-demo-phase23/evidence/write-base-messages.mjs
//
// Writes apps/krate-demo/tests/fixtures/engine/phase23-base-messages.json. The test file does the run and writes the list
// itself, because the engine's test helpers import vitest and cannot run in plain Node: this script sets the variable
// that tells it to, and starts it.
//
// Exit 0: written, and the test compared it. 1: the test failed; no file is left. 2: usage, no phase base,
// apps/krate-demo/src is not that of the phase base, or the file is there already; nothing was started.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { abs, errText, git, phaseBase18 } from '../../krate-demo-phase18/evidence/lane-common.mjs';

const NAME = 'write-base-messages';
const START_RECORD = 'specs/krate-demo-phase23/evidence/records/start.md';
const APP = 'apps/krate-demo';
const SOURCES = `${APP}/src`;
const TEST = 'tests/unit/engine-base-messages.test.ts';

/** `npx vitest run <the test>` with the variable set; started through Node, because npx is a .cmd file on Windows. */
const runTest = (file) => spawnSync(process.execPath, [path.join('node_modules', 'vitest', 'vitest.mjs'), 'run', TEST], {
  cwd: abs(APP), env: { ...process.env, KRATE_DEMO_WRITE_BASE_MESSAGES: file }, stdio: ['ignore', 'inherit', 'inherit'], windowsHide: true,
}).status;

/** The phase base. Throws when the script must not run. */
function preconditions(argv, file) {
  if (argv.length > 0) throw new Error(`usage: node specs/krate-demo-phase23/evidence/${NAME}.mjs (no arguments)`);
  const base = phaseBase18(START_RECORD);
  if (git(['diff', '--quiet', base, '--', SOURCES]).status !== 0) throw new Error(`${SOURCES} is not that of the phase base ${base}`);
  if (fs.existsSync(file)) throw new Error(`${file} is there already; it is written once`);
  return base;
}

/** The seams are for tests. */
export async function main(argv, { file = abs(`${APP}/tests/fixtures/engine/phase23-base-messages.json`), run = runTest, say = console.log } = {}) {
  let base;
  try {
    base = preconditions(argv, file);
  } catch (err) {
    say(`${NAME}: refused: ${errText(err)}`);
    return 2;
  }
  const status = run(file);
  if (status !== 0 || !fs.existsSync(file)) {
    fs.rmSync(file, { force: true });
    say(`${NAME}: FAIL ${TEST} ended with ${status}`);
    return 1;
  }
  say(`${NAME}: PASS 1/1 checks (${fs.statSync(file).size} bytes written from ${base.slice(0, 9)})`);
  return 0;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
