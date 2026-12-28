// lane-b23.mjs -- lane B23 of Krate Demo Phase 23 (tasks.md T050; plan 10 rows B23 first and B23 final; spec SC-023, SC-032).
// Run by the main loop after the code is committed, nothing else running; never by an agent. Reads no stdin, asks nothing,
// opens no socket and downloads nothing. Every tree it builds in has both install switches OFF, so it installs nothing.
//
// CLI: node specs/krate-demo-phase23/evidence/lane-b23.mjs first|final
//
// What the user does first: closes every host that has Profundum or Seraphis loaded.
//
// Preconditions (exit 2 naming the cause, before anything is built or written): the ON tree configured, with both install
// switches OFF and KRATE_PRESENTATION_API ON; the sidecars and the two run configurations with their update seeds; no
// uncommitted source; CMake answers; no demo host, build or test running. For `final` also pluginval, the two committed
// metadata fixtures, and no OFF_TREE left by an interrupted run.
//
// Steps of both modes: the listing of the system folders; one capped build of the host, the fixture plugin and both
// bundles in the ON tree, with the compiler warning check on its log; per plugin a project and its `metadata`, whose
// snapshot must declare SCHEMA_REVISION and the measuring styles; the switches read again; the listing again, unchanged.
//
// `final` adds, on the ON tree: revision and styles equal to those of the committed fixtures; `export-pack`; the bundle
// check, which must find the interface; pluginval at strictness 5, by path, behind a test profile. Then OFF_TREE,
// configured with the option and both installs OFF: both bundles and three test programs; the warning check on a log that
// names every file, because the tree is new; the gate of SC-023; the bundle check, which must find nothing; each plugin's
// fingerprint case in both trees, compared. OFF_TREE is deleted at the end in every case.
//
// The ON tree's test programs are not built here: the gate before this lane made them. One that is missing or older than its
// plugin's library ends `final` before OFF_TREE is made.
//
// Records, replaced by each run that passes the preconditions: records/lane-b23-first/ (result.json, the logs and both
// snapshots as plugin-metadata-<plugin>.json) and records/lane-b23/. `binaries` has the hashes that requireSameBinaries()
// compares for the later lanes. The two listing-*.json hold real paths of this machine and stay local (.gitignore).
// Projects, packs, shard logs and fingerprints stay in the scratch folder until the next run.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { abs, errText, hostProcesses } from '../../krate-demo-phase16/evidence/lane-common.mjs';
import { foundInterface, runPluginval } from '../../krate-demo-phase17/evidence/lane-b17-build.mjs';
import {
  cacheValue, cappedBuild, CMAKE, PLUGINVAL, readCache, requireCommittedSources, runLogged,
} from '../../krate-demo-phase17/evidence/lane-common.mjs';
import { FILTER, ranCases } from '../../krate-demo-phase17/evidence/off-tree.mjs';
import { laneConfiguration, makeLaneProject } from '../../krate-demo-phase22/evidence/lane-common.mjs';
import {
  BINARIES, busyMachine, checkList, compareListings, headCommit, installSwitches, listing, phaseBase, readVersioned, RECORDS_DIR,
  redactor, requireTool, runApp, SCRATCH_DIR, sha256File, TREE, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase23/evidence/lane-b23.mjs';
const PROFILE_WRAPPER = 'specs/krate-demo-phase17/evidence/test-profile.mjs';
const MODES = { first: 'b23-first', final: 'b23' };

const offTreeIn = (scratch) => `${scratch}/off-tree`;
export const OFF_TREE = offTreeIn(SCRATCH_DIR);

const ON_TARGETS = ['krate_demo_host', 'KrateDemoFixture', 'Profundum', 'Seraphis'];
const TEST_PROGRAMS = ['profundum_tests', 'seraphis_tests', 'shared_tests'];
const OFF_TARGETS = ['Profundum', 'Seraphis', ...TEST_PROGRAMS];
const OFF_SWITCHES = ['KRATE_PRESENTATION_API', 'VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];

const SCHEMA_REVISION = 2;
const MEASURING_STYLES = ['measure_dark', 'measure_light'];
const ALLOCATION_CASES = ['Profundum_ProcessAllocatesNothing', 'Seraphis_ProcessAllocatesNothing'];

const DEMO_FILES = 'apps/krate-demo/tests/fixtures/demo-files';
// `configuration` is the folder of the run configuration whose seed keeps this plugin's editor from an update check.
const PLUGINS = {
  profundum: {
    name: 'Profundum',
    fixture: `${DEMO_FILES}/profundum/plugin-metadata-presentation.json`,
    configuration: 'specs/krate-demo-phase16/evidence/projects/profundum',
  },
  seraphis: {
    name: 'Seraphis',
    fixture: `${DEMO_FILES}/seraphis/plugin-metadata.json`,
    configuration: 'specs/krate-demo-phase18/evidence/projects/seraphis',
  },
};
const IDS = Object.keys(PLUGINS);
const sidecarOf = (id) => `plugins/${id}/demo/metadata.json`;
const bundleOf = (tree, id) => `${tree}/VST3/Release/${PLUGINS[id].name}.vst3`; // by explicit path, never a system folder

/** The planned checks of a mode: { id: title }, in the order of the last line. */
function plannedChecks(final) {
  const each = (id, title) => IDS.map((plugin) => [`${id}.${plugin}`, `${PLUGINS[plugin].name}: ${title}`]);
  return Object.fromEntries([
    ['on.build', 'the host, the fixture plugin and both bundles built in the ON tree'],
    ['on.warnings', 'no compiler warning in the log of the ON build'],
    ['on.binaries', 'the host and both plugins present'],
    ...(final ? [['on.tests', 'the test programs of the ON tree are as new as the plugins\' libraries']] : []),
    ...IDS.flatMap((plugin) => [
      [`metadata.${plugin}`, `${PLUGINS[plugin].name}: a project with the metadata of the built plugin`],
      [`declares.${plugin}`, `${PLUGINS[plugin].name}: revision ${SCHEMA_REVISION} and the measuring styles`],
      ...(final ? [
        [`fixture.${plugin}`, `${PLUGINS[plugin].name}: revision and styles are those of the committed fixture`],
        [`pack.${plugin}`, `${PLUGINS[plugin].name}: export-pack makes a pack`],
      ] : []),
    ]),
    ...(final ? [
      ...each('on.bundle', 'the bundle check finds the interface in the ON bundle'),
      ...each('pluginval', 'pluginval at strictness 5 passes for the ON bundle'),
      ['off.configure', 'the OFF tree configured, with its three switches OFF'],
      ['off.build', 'both bundles and the three test programs built in the OFF tree'],
      ['off.switches', 'the three switches of the OFF tree still OFF after the build'],
      ['off.warnings', 'no compiler warning in the log of the OFF build'],
      ['off.gate', 'the gate of SC-023 is green'],
      ['off.allocationCases', 'both ProcessAllocatesNothing cases ran in it'],
      ...each('off.bundle', 'the bundle check finds nothing in the OFF bundle'),
      ...each('fingerprint', 'renders the same in both trees'),
    ] : []),
    ['on.switches', 'the switches of the ON tree unchanged by the build'],
    ['listing', 'the system folders unchanged'],
    ...(final ? [['off.removed', 'the OFF tree deleted']] : []),
  ]);
}

// ---- pure rules -------------------------------------------------------------------------------------------------------

/** What is wrong with the switches in the cache of `tree`: an install that is not OFF, or KRATE_PRESENTATION_API not `api`; or null. */
function switchProblem(tree, api) {
  try {
    const text = readCache(tree);
    installSwitches(text);
    const value = cacheValue(text, 'KRATE_PRESENTATION_API');
    return value === api ? null : `${tree}: KRATE_PRESENTATION_API is "${value}", it must be ${api}`;
  } catch (err) {
    return `${tree}: ${errText(err)}`;
  }
}

/** CMake's arguments for the OFF tree. `depsFolders` are the folder names of the ON tree's _deps, so nothing is downloaded. */
function configureArgs(repo, onTree, offTree, depsFolders) {
  return [
    '-S', repo, '-B', offTree, '-G', 'Visual Studio 17 2022', '-A', 'x64',
    '-DCMAKE_BUILD_TYPE=Release', '-DSMTG_CXX_STANDARD=20', '-DVSTWORK_BUILD_TESTS=ON',
    ...OFF_SWITCHES.map((name) => `-D${name}=OFF`),
    '-DGIT_EXECUTABLE=C:/Program Files/Git/cmd/git.exe',
    '-DFETCHCONTENT_FULLY_DISCONNECTED=ON', // a dependency that is not listed below fails instead of being downloaded
    ...depsFolders.filter((name) => name.endsWith('-src')).map((name) =>
      `-DFETCHCONTENT_SOURCE_DIR_${name.slice(0, -'-src'.length).toUpperCase()}=${onTree}/_deps/${name}`),
  ];
}

/** What a snapshot declares about the presentation; null without a presentation schema. */
function declaredBy({ presentation }) {
  if (!presentation) return null;
  return {
    schemaRevision: presentation.schema.schemaRevision,
    schemaStyles: presentation.schema.highlightStyles,
    capabilityStyles: presentation.capabilities.highlightStyles,
  };
}

const declaresMeasuring = (declared) => declared !== null && declared.schemaRevision === SCHEMA_REVISION
  && [declared.schemaStyles, declared.capabilityStyles].every((styles) => MEASURING_STYLES.every((name) => styles.includes(name)));

// ---- the lane ---------------------------------------------------------------------------------------------------------

/**
 * The lane; gives the exit code. The seams are for the tests: `repo` is where a repository-relative path starts, `run`
 * starts every program as runLogged does, `app` the application's command line, `removeTree` deletes a folder.
 */
export async function main(argv, {
  repo = '', scratch = SCRATCH_DIR, say = console.log, busy = busyMachine, hosts = hostProcesses, tool = requireTool,
  head = headCommit, committed = requireCommittedSources, configuration = laneConfiguration, list = listing, run = runLogged,
  app = runApp, removeTree = (dir) => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 500 }),
} = {}) {
  const [mode] = argv;
  const final = mode === 'final';
  const LANE = `lane-${Object.hasOwn(MODES, mode ?? '') ? MODES[mode] : 'b23'}`;
  const at = (p) => path.posix.join(repo, p);
  const onTree = at(TREE);
  const offTree = offTreeIn(scratch);

  // ---- preconditions: nothing is built or written before these hold -------------------------------------------------
  const seeded = {};
  const fixtures = {};
  let depsFolders;
  let record;
  try {
    if (argv.length !== 1 || !Object.hasOwn(MODES, mode)) throw new Error(`usage: node ${SCRIPT} first|final`);
    const problem = switchProblem(onTree, 'ON');
    if (problem) throw new Error(problem);
    for (const file of [...IDS.map(sidecarOf), ...(final ? [PLUGINVAL, ...IDS.map((id) => PLUGINS[id].fixture)] : [])]) {
      if (!fs.existsSync(abs(at(file)))) throw new Error(`${file} is missing`);
    }
    for (const id of IDS) seeded[id] = await configuration(PLUGINS[id].configuration);
    if (final) {
      for (const id of IDS) fixtures[id] = declaredBy(readVersioned(at(PLUGINS[id].fixture), { what: 'metadata fixture' }));
      depsFolders = fs.readdirSync(abs(`${onTree}/_deps`));
      if (fs.existsSync(offTree)) throw new Error(`${offTree} already exists (an interrupted run left it): delete that folder first`);
    }
    committed();
    tool('cmake', [CMAKE, '--version'], 'cmake version');
    const running = hosts();
    if (running.length > 0) throw new Error(`krate_demo_host.exe runs: ${running.join(', ')}`);
    const why = busy();
    if (why) throw new Error(`the machine is busy: ${why}`);
    record = {
      schemaVersion: 1, lane: MODES[mode], script: SCRIPT, startedAt: new Date().toISOString(), head: head(), phaseBase: phaseBase(),
      passed: false, binaries: {}, declared: {}, runs: [], commands: [],
    };
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const out = at(`${RECORDS_DIR}/${LANE}`);
  const work = `${scratch}/${LANE}`;
  for (const dir of [abs(out), work]) {
    fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
    fs.mkdirSync(dir, { recursive: true });
  }
  const { check, finish } = checkList(LANE, plannedChecks(final), say);
  const clean = redactor(os.homedir(), '<home>');

  // One program, its output in `log`; the home folder leaves the log when the program has ended.
  const logged = (command, args, log, options) => {
    const end = run(command, args, log, options);
    fs.writeFileSync(abs(log), clean(fs.readFileSync(abs(log), 'utf8')));
    record.runs.push(end);
    return end;
  };
  const node = (name, args, options) => logged(process.execPath, args, `${out}/${name}.log`, options);
  const passed = (id, end) => check(id, end.exitCode === 0, end);
  // _CL_=/MP6 because the SDK adds an unbounded /MP (extern/vst3sdk/cmake/modules/SMTG_PlatformToolset.cmake:87).
  const build = (side, tree, targets) => cappedBuild(tree, targets, `${out}/build-${side}.log`,
    { env: { ...process.env, _CL_: '/MP6' }, run: logged });
  const warnings = (side) => passed(`${side}.warnings`, node(`warnings-${side}`, ['tools/check-build-warnings.js', `${out}/build-${side}.log`]));
  const bundleCheck = (side, tree, id) => node(`bundle-${side}-${id}`, ['tools/check-presentation-absent.js', abs(bundleOf(tree, id))]);

  // One command of the application, its output in the record's `<name>.log`.
  const command = async (name, args) => {
    const end = await app(`krate-demo ${args[0]}`, args, { log: `${out}/${name}.log`, clean });
    record.commands.push({ log: `${name}.log`, exitCode: end.exitCode, timedOut: end.timedOut, wallMs: end.wallMs });
    return end;
  };

  // The project of a plugin, what its snapshot declares, and in `final` its pack.
  const metadata = async (id) => {
    const project = path.resolve(work, id);
    const inputs = { module: at(bundleOf(TREE, id)), host: at(BINARIES.host), sidecar: at(sidecarOf(id)), configuration: seeded[id] };
    try {
      await makeLaneProject(project, inputs, (label, args) => command(`${args[0]}-${id}`, args));
    } catch (err) {
      check(`metadata.${id}`, false, errText(err));
      return;
    }
    check(`metadata.${id}`, true);
    const snapshot = path.join(project, 'metadata', 'plugin-metadata.json');
    if (!final) fs.copyFileSync(snapshot, abs(`${out}/plugin-metadata-${id}.json`));
    const declared = declaredBy(readVersioned(snapshot, { what: 'snapshot' }));
    record.declared[id] = declared;
    check(`declares.${id}`, declaresMeasuring(declared), declared);
    if (!final) return;
    check(`fixture.${id}`, declared !== null && JSON.stringify(declared) === JSON.stringify(fixtures[id]), { declared, fixture: fixtures[id] });
    passed(`pack.${id}`, await command(`export-pack-${id}`, ['export-pack', project, '--out', path.resolve(work, `pack-${id}`)]));
  };

  // SC-023 in a tree of its own. A failed step ends this part only.
  const offTreeProofs = () => {
    const configured = logged(CMAKE, configureArgs(abs(at('.')).replaceAll('\\', '/'), abs(onTree).replaceAll('\\', '/'), offTree, depsFolders),
      `${out}/configure-off.log`);
    // Never a build in a tree whose switches are not OFF: it would install into the system.
    const problem = configured.exitCode === 0 ? switchProblem(offTree, 'OFF') : null;
    if (!check('off.configure', configured.exitCode === 0 && problem === null, problem ?? configured)) return;
    const built = passed('off.build', build('off', offTree, OFF_TARGETS));
    const after = switchProblem(offTree, 'OFF');
    check('off.switches', after === null, after);
    if (!built) return;
    warnings('off');

    const cases = `${out}/cases-off.tsv`;
    // --base, because the default scope starts at HEAD, which holds the phase.
    const gate = node('gate-off', [PROFILE_WRAPPER, process.execPath, 'tools/run-gate.js', '--base', record.phaseBase, '--share', '4',
      '--filter', FILTER, '--bin', `${offTree}/bin/Release`, '--out', `${work}/gate-off`, '--case-times', cases, ...TEST_PROGRAMS]);
    check('off.gate', gate.exitCode === 0 && gate.lastLine.startsWith('GATE GREEN'), gate);
    const ran = fs.existsSync(abs(cases)) ? ranCases(fs.readFileSync(abs(cases), 'utf8')) : [];
    const missing = ALLOCATION_CASES.filter((name) => !ran.includes(name));
    check('off.allocationCases', missing.length === 0, { missing });

    for (const id of IDS) passed(`off.bundle.${id}`, bundleCheck('off', offTree, id));
    for (const id of IDS) {
      const folder = (side) => `${work}/fingerprint-${side}`;
      const failed = Object.entries({ off: offTree, on: onTree }).map(([side, tree]) => node(`fingerprint-${side}-${id}`,
        [PROFILE_WRAPPER, abs(`${tree}/bin/Release/${id}_tests.exe`), `${PLUGINS[id].name}_BlockRate_ReferenceFingerprint`],
        { env: { ...process.env, BLOCK_RATE_FINGERPRINT_DIR: folder(side) } })).find((end) => end.exitCode !== 0);
      const file = `${id}-fingerprint.csv`; // tests/test_helpers/block_rate_probe.h, writeReferenceFingerprint
      passed(`fingerprint.${id}`, failed ?? node(`compare-${id}`,
        ['tools/compare-block-rate-fingerprints.js', `${folder('off')}/${file}`, `${folder('on')}/${file}`]));
    }
  };

  const steps = async () => {
    if (!passed('on.build', build('on', onTree, ON_TARGETS))) return;
    warnings('on');
    const missing = Object.values(BINARIES).filter((file) => !fs.existsSync(abs(at(file))));
    if (!check('on.binaries', missing.length === 0, { missing })) return;
    record.binaries = Object.fromEntries(
      Object.entries(BINARIES).map(([key, file]) => [key, { path: file, sha256: sha256File(at(file)) }]));
    if (final) {
      const changed = (file) => fs.statSync(abs(`${onTree}/${file}`), { throwIfNoEntry: false })?.mtimeMs;
      const old = IDS.filter((id) => !(changed(`bin/Release/${id}_tests.exe`) >= changed(`lib/Release/${id}_core.lib`)));
      if (!check('on.tests', old.length === 0, `build ${old.map((id) => `${id}_tests`).join(', ')} in ${TREE} first`)) return;
    }

    for (const id of IDS) await metadata(id);
    if (!final) return;

    for (const id of IDS) {
      const end = bundleCheck('on', onTree, id);
      // Exit code 1 alone is also Node's for a script that it cannot start.
      check(`on.bundle.${id}`, end.exitCode === 1 && foundInterface(fs.readFileSync(abs(end.log), 'utf8')), end);
    }
    for (const id of IDS) {
      const end = runPluginval(bundleOf(onTree, id), `${out}/pluginval-${id}.log`, { run: logged, root: work });
      check(`pluginval.${id}`, end.exitCode === 0 && end.seedUnchanged, end);
    }
    offTreeProofs();
  };

  const [before, after] = [`${out}/listing-before.json`, `${out}/listing-after.json`];
  let stopped = null;
  try {
    list(abs(before));
    await steps();
  } catch (err) {
    stopped = errText(err);
  }

  // ---- what every run looks at, also a red one ----------------------------------------------------------------------
  const problem = switchProblem(onTree, 'ON');
  check('on.switches', problem === null, problem);
  if (final) {
    try {
      removeTree(offTree);
      check('off.removed', true);
    } catch (err) {
      check('off.removed', false, `delete ${offTree}: ${errText(err)}`);
    }
  }
  try {
    list(abs(after));
    const { identical, lines } = compareListings(before, after); // a listing that was not written is not identical
    check('listing', identical, lines.slice(0, 5));
  } catch (err) {
    check('listing', false, errText(err));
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
