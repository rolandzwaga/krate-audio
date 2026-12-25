// lane-b16-build.mjs -- lane B16: the build that lanes T16 and A16 use (specs/krate-demo-phase16 tasks.md T023; plan
// §3.13; spec "Lanes" row B16). Run by the main loop, nothing else running; never by an agent. Reads no stdin, asks
// nothing, opens no socket, installs nothing: both install switches of the phase tree are checked OFF first.
//
// CLI: node specs/krate-demo-phase16/evidence/lane-b16-build.mjs <data file>
//
// Steps: one capped Release build of the data file's plugin and of the demo host in the phase tree; the compiler warning
// check on its log; size and SHA-256 of both binaries; buildProblems(), the check the next lanes make of this record, so
// that a build of uncommitted sources fails here and not in lane T16.
// Record: records/lane-b16-<plugin>/result.json (shape: tasks.md "Frozen record shapes") and the two logs, replaced by each
// run that passes the preconditions. A binary that is missing or was not built is null.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition (nothing built,
// nothing written, the earlier record stays).
import fs from 'node:fs';
import path from 'node:path';

import { cappedBuild, warningCheck } from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import {
  abs, buildProblems, busyMachine, checkInstallsOff, checkList, errText, headCommit, laneRecords, PHASE_TREE, phaseBase,
  readAcceptanceData, sha256File, writeJson,
} from './lane-common.mjs';

const USAGE = 'usage: node specs/krate-demo-phase16/evidence/lane-b16-build.mjs <data file>';
const HOST_TARGET = 'krate_demo_host';

const PLANNED = {
  build: 'the plugin and the host built in the phase tree',
  'build.warnings': 'no compiler warning in the build log',
  'binary.host': 'the host\'s binary hashed',
  'binary.plugin': 'the plugin\'s binary hashed',
  usable: 'the next lanes accept this record',
};

/** The lane; gives the exit code. The seams are for the tests; `repo` is where a repository-relative path starts. */
export function main(argv, {
  repo = '', say = console.log, busy = busyMachine, head = headCommit, build = cappedBuild, warnings = warningCheck,
  problems = buildProblems,
} = {}) {
  const at = (p) => path.posix.join(repo, p);

  // ---- preconditions: nothing is built or written before these hold -------------------------------------------------
  let data;
  let record;
  try {
    if (argv.length !== 1) throw new Error(USAGE);
    data = readAcceptanceData(argv[0], { needsTrial: false });
    for (const name of ['bundle', 'host']) {
      if (!data[name].startsWith(`${PHASE_TREE}/`)) throw new Error(`${name} ${data[name]} is not in ${PHASE_TREE}, where this lane builds`);
    }
    if (!data.bundle.endsWith('.vst3')) throw new Error(`bundle ${data.bundle} does not end with .vst3`);
    checkInstallsOff(at(`${PHASE_TREE}/CMakeCache.txt`));
    const why = busy();
    if (why) throw new Error(`the machine is busy: ${why}`);
    record = {
      schemaVersion: 1, lane: 'b16', plugin: data.plugin, head: head(), phaseBase: phaseBase(), pass: false,
      binaries: { host: null, plugin: null }, build: null, warnings: null,
    };
  } catch (err) {
    say(`lane-b16: refused: ${errText(err)}`);
    return 2;
  }

  const out = at(laneRecords(data.plugin, 'b16'));
  fs.rmSync(abs(out), { recursive: true, force: true });
  fs.mkdirSync(abs(out), { recursive: true });
  const { check, finish } = checkList('lane-b16', PLANNED, say);

  // ---- the build ----------------------------------------------------------------------------------------------------
  const target = path.posix.basename(data.bundle, '.vst3');
  record.build = build(at(PHASE_TREE), [target, HOST_TARGET], `${out}/build.log`);
  if (check('build', record.build.exitCode === 0, record.build)) {
    record.warnings = warnings(record.build.log, `${out}/warnings.log`);
    check('build.warnings', record.warnings.exitCode === 0, record.warnings);

    const files = { host: data.host, plugin: `${data.bundle}/Contents/x86_64-win/${target}.vst3` };
    for (const [key, file] of Object.entries(files)) {
      const stat = fs.statSync(abs(at(file)), { throwIfNoEntry: false });
      if (stat?.isFile()) record.binaries[key] = { path: file, bytes: stat.size, sha256: sha256File(at(file)) };
      check(`binary.${key}`, record.binaries[key] !== null, `${file} missing after the build`);
    }

    if (record.warnings.exitCode === 0 && record.binaries.host && record.binaries.plugin) {
      const found = problems({ ...record, pass: true });
      check('usable', found.length === 0, found);
    }
  }

  // ---- the record ---------------------------------------------------------------------------------------------------
  const { pass, lastLine } = finish(null);
  record.pass = pass;
  writeJson(`${out}/result.json`, record);
  say(`record ${out}/result.json`);
  say(lastLine);
  return pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
