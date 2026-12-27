// lane-b22.mjs -- lane B22: the demo host and Profundum built, then the snapshot, the authoring pack and the change report
// made from that build (specs/krate-demo-phase22 tasks.md T057; plan sections 6 and 10). Run by the main loop, nothing else
// running; never by an agent. Reads no stdin, asks nothing, opens no socket, installs nothing: both install switches of the
// phase tree are checked OFF first.
//
// CLI: node specs/krate-demo-phase22/evidence/lane-b22.mjs        (no arguments)
//
// What the user does first: closes every host that has Profundum loaded.
//
// Preconditions (exit 2 naming the cause, before anything is built or written): the phase tree configured, with both install
// switches OFF and KRATE_PRESENTATION_API ON; the sidecar and the seven type examples present; the lanes' run configuration
// with its seed; CMake answers; no demo host and no build or test running.
//
// Steps: one capped Release build of krate_demo_host and Profundum and the compiler warning check on its log; a project
// (`init`, the run configuration, `metadata`); `metadata` again, which must find no change; `export-pack` without and with
// --changes-from, the old snapshot being changedCopy() of the new one; `catalog-diff` of the two with the seven examples.
//
// Record: records/lane-b22/ (replaced by each run that passes the preconditions): result.json and one log per command. The
// project and the packs stay in the scratch folder until the next run.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { cacheValue, cappedBuild, CMAKE, readCache, warningCheck } from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import {
  abs, busyMachine, checkInstallsOff, checkList, errText, headCommit, hostProcesses, laneConfiguration, laneRecords,
  laneScratch, loadApp, makeLaneProject, PHASE_TREE, phaseBase, readVersioned, redactor, requireTool, runApp, sha256File, writeJson,
} from './lane-common.mjs';
import { changedCopy } from './trial-rules.mjs';

const SCRIPT = 'specs/krate-demo-phase22/evidence/lane-b22.mjs';
const LANE = 'lane-b22';
const TARGETS = ['krate_demo_host', 'Profundum'];
const HOST = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const BUNDLE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`; // by explicit path, never a system folder
const BINARIES = { host: HOST, plugin: `${BUNDLE}/Contents/x86_64-win/Profundum.vst3` };
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const EXAMPLES = 'apps/krate-demo/authoring/examples/profundum';
// What changedCopy() differs in from the snapshot it was made of.
const CHANGE_KINDS = ['plugin version', 'plugin bundle', 'parameter added', 'preset added'];

const PLANNED = {
  build: 'the host and Profundum built in the phase tree',
  'build.warnings': 'no compiler warning in the build log',
  'build.binaries': 'both binaries present',
  project: 'a project with the run configuration and the metadata of the built plugin',
  'metadata.again': 'a second metadata finds no change',
  pack: 'export-pack makes a pack without changes.json',
  'pack.changes': 'export-pack --changes-from makes a pack with changes.json',
  'pack.lines': `changes.json has exactly the lines ${CHANGE_KINDS.join(', ')}`,
  catalogDiff: 'catalog-diff finds all seven type examples valid',
};

/** The lane; gives the exit code. The seams are for the tests; `repo` is where a repository-relative path starts. */
export async function main(argv, {
  repo = '', scratch = laneScratch('b22'), say = console.log, busy = busyMachine, hosts = hostProcesses, tool = requireTool,
  head = headCommit, configuration = laneConfiguration, build = cappedBuild, warnings = warningCheck, app = runApp,
} = {}) {
  const at = (p) => path.posix.join(repo, p);

  // ---- preconditions: nothing is built or written before these hold -------------------------------------------------
  let seeded;
  let examples;
  let record;
  try {
    if (argv.length !== 0) throw new Error(`unexpected argument "${argv[0]}"; usage: node ${SCRIPT} (no arguments)`);
    checkInstallsOff(at(`${PHASE_TREE}/CMakeCache.txt`));
    if (cacheValue(readCache(at(PHASE_TREE)), 'KRATE_PRESENTATION_API') !== 'ON') {
      throw new Error(`${PHASE_TREE} is not configured with KRATE_PRESENTATION_API=ON`);
    }
    const { DEMO_TYPES } = await loadApp({ 'src/validator/demo-types.ts': ['DEMO_TYPES'] });
    // walkthrough.json is the example of the first type.
    examples = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough').map((type) => `${EXAMPLES}/type-${type}.json`);
    for (const file of [SIDECAR, ...examples]) if (!fs.existsSync(abs(at(file)))) throw new Error(`${file} is missing`);
    seeded = await configuration();
    tool('cmake', [CMAKE, '--version'], 'cmake version');
    const running = hosts();
    if (running.length > 0) throw new Error(`krate_demo_host.exe runs: ${running.join(', ')}`);
    const why = busy();
    if (why) throw new Error(`the machine is busy: ${why}`);
    record = {
      schemaVersion: 1, lane: 'b22', script: SCRIPT, startedAt: new Date().toISOString(), head: head(), phaseBase: phaseBase(),
      passed: false, build: null, warnings: null, binaries: {}, commands: [], oldSnapshot: null, changes: null,
    };
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const out = at(laneRecords('b22'));
  const work = abs(scratch);
  for (const dir of [abs(out), work]) {
    fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
    fs.mkdirSync(dir, { recursive: true });
  }
  const { check, finish } = checkList(LANE, PLANNED, say);
  const clean = redactor(os.homedir(), '<home>');

  // One command of the application, its output in the record's `<name>.log`.
  const command = async (name, args) => {
    const end = await app(`krate-demo ${args[0]}`, args, { log: `${out}/${name}.log`, clean });
    record.commands.push({ log: `${name}.log`, exitCode: end.exitCode, timedOut: end.timedOut, wallMs: end.wallMs });
    return { ...end, ok: end.exitCode === 0 && !end.timedOut };
  };
  const endOf = ({ exitCode, timedOut, stderr }) => ({ exitCode, timedOut, stderr });

  const steps = async () => {
    // ---- the build --------------------------------------------------------------------------------------------------
    record.build = build(at(PHASE_TREE), TARGETS, `${out}/build.log`);
    if (!check('build', record.build.exitCode === 0, record.build)) return;
    record.warnings = warnings(record.build.log, `${out}/warnings.log`);
    check('build.warnings', record.warnings.exitCode === 0, record.warnings);
    const missing = Object.values(BINARIES).filter((file) => !fs.existsSync(abs(at(file))));
    if (!check('build.binaries', missing.length === 0, { missing })) return;
    record.binaries = Object.fromEntries(
      Object.entries(BINARIES).map(([key, file]) => [key, { path: file, sha256: sha256File(at(file)) }]));

    // ---- the project, and its metadata twice --------------------------------------------------------------------------
    const project = path.join(work, 'project');
    const [host, sidecar] = [abs(at(HOST)), abs(at(SIDECAR))];
    try {
      await makeLaneProject(project, { module: at(BUNDLE), host, sidecar, configuration: seeded },
        (label, args) => command(args[0], args));
    } catch (err) {
      check('project', false, errText(err));
      return;
    }
    check('project', true);
    const again = await command('metadata-again', ['metadata', project, '--host', host, '--sidecar', sidecar]);
    check('metadata.again', again.ok && /^no change$/m.test(again.stdout), { ...endOf(again), stdout: again.stdout });

    // ---- the pack without and with the changes ------------------------------------------------------------------------
    // Where the one pack in `parent` has its changes.json; null when it has none.
    const changesIn = (parent) => {
      const files = fs.readdirSync(parent).map((pack) => path.join(parent, pack, 'changes.json'));
      return files.find((file) => fs.existsSync(file)) ?? null;
    };
    const plain = path.join(work, 'pack');
    const pack = await command('export-pack', ['export-pack', project, '--out', plain]);
    check('pack', pack.ok && changesIn(plain) === null, endOf(pack));

    const snapshot = path.join(project, 'metadata', 'plugin-metadata.json');
    const old = path.join(work, 'old-snapshot.json');
    writeJson(old, changedCopy(readVersioned(snapshot, { what: 'snapshot' })));
    record.oldSnapshot = { origin: 'changed copy', sha256: sha256File(old) };
    const withChanges = path.join(work, 'pack-with-changes');
    const changed = await command('export-pack-changes', ['export-pack', project, '--out', withChanges, '--changes-from', old]);
    const report = changed.ok ? changesIn(withChanges) : null;
    if (check('pack.changes', report !== null, endOf(changed))) {
      let problem = null;
      try {
        record.changes = readVersioned(report, { version: 1, what: 'change report' }).changes;
      } catch (err) {
        problem = errText(err);
      }
      const kinds = (record.changes ?? []).map(({ entity, change }) => `${entity} ${change}`);
      check('pack.lines', kinds.join() === CHANGE_KINDS.join(), problem ?? kinds);
    }

    // ---- the change report on the examples ----------------------------------------------------------------------------
    const diff = await command('catalog-diff',
      ['catalog-diff', old, snapshot, ...examples.flatMap((file) => ['--demo', abs(at(file))])]);
    check('catalogDiff', diff.ok, { ...endOf(diff), stdout: diff.stdout });
  };

  let stopped = null;
  try {
    await steps();
  } catch (err) {
    stopped = errText(err);
  }

  // ---- the record ---------------------------------------------------------------------------------------------------
  const { checks, pass, lastLine } = finish(stopped);
  Object.assign(record, { passed: pass, checks, lastLine, finishedAt: new Date().toISOString() });
  writeJson(`${out}/result.json`, clean(record));
  say(`record ${out}/result.json`);
  say(lastLine);
  return pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
