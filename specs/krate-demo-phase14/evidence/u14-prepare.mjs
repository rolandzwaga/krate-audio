// u14-prepare.mjs -- lane U14, step 1: the narration script and the pronunciation list for the user
// (specs/krate-demo-phase14 tasks.md T022; plan §10.2, binding; spec "Lanes" row U14). Run by the main loop after lane
// B14 passed for HEAD; never by an agent. Reads no stdin, asks nothing, opens no socket, builds and installs nothing.
// Profundum is loaded from the phase tree, by the bundle path of lane B14's record.
//
// CLI: node specs/krate-demo-phase14/evidence/u14-prepare.mjs        (no arguments)
//
// Preconditions, before anything is launched or written: busyMachine() null; apps/krate-demo/node_modules installed;
// requireLaneB14ForHead(); the Profundum reference demo.json and run-configuration.json present, the latter read through
// the application's readRunConfiguration (version, then schema).
//
// Then, each command as `node src/cli/main.ts ...` from apps/krate-demo, its output in a log under the scratch folder:
//   1. init --module <B14 Profundum.vst3> in F:/tmp/krate-demo-phase14/u14-project (replaced by each run); the two
//      reference files copied in;
//   2. metadata, with TEMP and TMP in the scratch folder, so its work directory is not in the user's temp folder;
//   3. validate;
//   4. narration-script --out F:/tmp/krate-demo-phase14/u14 (narration-script.txt, narration-script.json);
//   5. the current list of plugins/profundum/demo/metadata.json, read through readSidecar, to
//      F:/tmp/krate-demo-phase14/u14/pronunciation.json; the script must carry the same list.
// F:/tmp/krate-demo-phase14/u14 is never cleared: only these three files are written there. No record enters the
// repository; u14-record.mjs writes lane U14's record.
//
// Exit codes: 0 every check passed; 1 a check failed (the last line names which; a check that could not run counts as
// failed); 2 usage or a failed precondition (nothing launched, nothing written).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

import {
  bundleOf, busyMachine, pronunciationHash, REPO_ROOT, requireLaneB14ForHead, SCRATCH_DIR, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase14/evidence/u14-prepare.mjs';
const USAGE = `usage: node ${SCRIPT} (no arguments)`;
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');
const MAIN_TS = 'src/cli/main.ts';
const REFERENCE = 'apps/krate-demo/tests/fixtures/demo-files/profundum-reference';
const REFERENCE_FILES = ['demo.json', 'run-configuration.json'];
const SIDECAR = 'plugins/profundum/demo/metadata.json';

const PROJECT_DIR = `${SCRATCH_DIR}/u14-project`;
const TEMP_DIR = `${SCRATCH_DIR}/u14-temp`;
const LOG_DIR = `${SCRATCH_DIR}/u14-logs`;
const USER_DIR = `${SCRATCH_DIR}/u14`;   // what the user reads; never cleared
const LIST_FILE = `${USER_DIR}/pronunciation.json`;
const COMMAND_GUARD_MS = 10 * 60_000;    // a hang guard, not a timing bar

const abs = (p) => path.resolve(REPO_ROOT, p);
const errText = (err) => (err instanceof Error ? err.message : String(err));

// Runs `node src/cli/main.ts <args>`; resolves { code, error, timedOut, log, tail }.
function runCommand(name, args, env = process.env) {
  return new Promise((resolve) => {
    const log = `${LOG_DIR}/${name}.log`;
    const fd = fs.openSync(log, 'w');
    const child = spawn(process.execPath, [MAIN_TS, ...args], { cwd: APP_DIR, env, windowsHide: true, stdio: ['ignore', fd, fd] });
    let timedOut = false;
    const guard = setTimeout(() => {
      timedOut = true;
      spawnSync('taskkill', ['/F', '/T', '/PID', String(child.pid)], { windowsHide: true });
    }, COMMAND_GUARD_MS);
    let done = false;
    const finish = (code, error) => {
      if (done) return;
      done = true;
      clearTimeout(guard);
      fs.closeSync(fd);
      const tail = fs.readFileSync(log, 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '').slice(-15);
      resolve({ code, error, timedOut, log, tail });
    };
    child.once('error', (err) => finish(null, err.message));
    child.once('exit', (code) => finish(code, null));
  });
}

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`u14-prepare: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let hostExe;
  let bundle;
  let readSidecar;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    if (!fs.existsSync(path.join(APP_DIR, 'node_modules', 'ajv', 'package.json'))) {
      throw new Error('apps/krate-demo/node_modules is not installed (run npm ci there first)');
    }
    const b14 = requireLaneB14ForHead();
    hostExe = abs(b14.binaries.krateDemoHost.path);
    bundle = bundleOf(b14.binaries.profundum.path);
    for (const f of [...REFERENCE_FILES.map((name) => `${REFERENCE}/${name}`), SIDECAR]) {
      if (!fs.existsSync(abs(f))) throw new Error(`${f} missing`);
    }
    const app = (p) => import(pathToFileURL(path.join(APP_DIR, p)).href);
    ({ readSidecar } = await app('src/metadata/sidecar.ts'));
    const { readRunConfiguration } = await app('src/engine/run-configuration.ts');
    const cfg = await readRunConfiguration(abs(REFERENCE));
    if (!cfg.ok) throw new Error(`${REFERENCE}/run-configuration.json: ${cfg.reason}: ${cfg.message}`);
  } catch (err) {
    console.log(`u14-prepare: refused: ${errText(err)}`);
    return 2;
  }

  const checks = [];
  const check = (id, title, pass, detail = []) => {
    checks.push({ id, pass });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
    if (!pass) for (const line of detail) console.log(`  ${line}`);
    return pass;
  };

  for (const d of [PROJECT_DIR, TEMP_DIR, LOG_DIR]) fs.rmSync(d, { recursive: true, force: true });
  for (const d of [TEMP_DIR, LOG_DIR, USER_DIR]) fs.mkdirSync(d, { recursive: true });

  // ---- 1. to 4. the project and the script --------------------------------------------------------------------------
  const temp = path.resolve(TEMP_DIR);
  const steps = [
    ['init', ['init', PROJECT_DIR, '--module', bundle], process.env],
    ['metadata', ['metadata', PROJECT_DIR, '--host', hostExe, '--sidecar', abs(SIDECAR)], { ...process.env, TEMP: temp, TMP: temp }],
    ['validate', ['validate', PROJECT_DIR], process.env],
    ['narration-script', ['narration-script', PROJECT_DIR, '--out', USER_DIR], process.env],
  ];
  let good = true;
  for (const [name, args, env] of steps) {
    if (!good) {
      check(name, `krate-demo ${name} exits 0`, false, ['not run: an earlier step failed']);
      continue;
    }
    const r = await runCommand(name, args, env);
    good = check(name, `krate-demo ${name} exits 0 (exit ${r.code}, log ${r.log})`, r.code === 0 && !r.timedOut,
      [...(r.error ? [r.error] : []), ...(r.timedOut ? [`killed after ${COMMAND_GUARD_MS} ms`] : []), ...r.tail]);
    if (good && name === 'init') {
      for (const f of REFERENCE_FILES) fs.copyFileSync(abs(`${REFERENCE}/${f}`), path.join(PROJECT_DIR, f));
    }
  }

  // ---- 5. the current list, the same in the script ------------------------------------------------------------------
  let script = null;
  try {
    if (!good) throw new Error('not run: an earlier step failed');
    const list = readSidecar(abs(SIDECAR)).sidecar.pronunciation;
    const hash = pronunciationHash(list);
    writeJson(LIST_FILE, list);
    const read = JSON.parse(fs.readFileSync(`${USER_DIR}/narration-script.json`, 'utf8'));
    if (read.schemaVersion !== 1) throw new Error(`narration-script.json: schemaVersion ${read.schemaVersion}, this lane reads 1`);
    const inScript = pronunciationHash(read.pronunciation);
    if (inScript !== hash) throw new Error(`the script's list has the hash ${inScript}, the sidecar's ${hash}`);
    script = read;
    check('list', `the current list (${list.length} entries, hash ${hash}) is in the sidecar and in the script`, list.length > 0,
      ['the sidecar\'s list is empty']);
  } catch (err) {
    check('list', 'the current list is in the sidecar and in the script', false, [errText(err)]);
  }

  const failed = checks.filter((c) => !c.pass).map((c) => c.id);
  if (failed.length === 0) {
    console.log(`\nFor the user, in ${USER_DIR}: narration-script.txt, narration-script.json, pronunciation.json`);
    console.log(`1. Correct "pronunciation" in ${SIDECAR}.`);
    console.log('2. Record each text and put the files into one folder outside the repository and outside F:/tmp; keep that folder:');
    for (const s of script.segments) console.log(`   ${s.expectedFileName}`);
    console.log(`   (accepted: ${script.acceptedExtensions.join(', ')})`);
    console.log('Then: node specs/krate-demo-phase14/evidence/u14-record.mjs <folder>\n');
  }
  console.log(failed.length === 0
    ? `u14-prepare: PASS ${checks.length}/${checks.length} checks`
    : `u14-prepare: FAIL ${failed.join(', ')} (${checks.length - failed.length}/${checks.length} checks passed)`);
  return failed.length === 0 ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
