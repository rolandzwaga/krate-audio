// Shared helpers of the Krate Demo Phase 23 lane scripts (specs/krate-demo-phase23 tasks.md T034, plan 10). Exports only,
// no CLI. Passes on by name the helpers of Phase 16 that hold no folder of a phase, and adds this phase's folders, its base,
// the check of the install switches, the child runners, the check of lane B23's binaries and the seed of a lane's project.
// Reads no stdin, asks nothing, opens no socket.
//
// A path is relative to the repository or absolute, as in Phase 16's helpers.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  abs, redactor, runApp as runApp16, runChild as runChild16, sha256File,
} from '../../krate-demo-phase16/evidence/lane-common.mjs';
import { cacheValue } from '../../krate-demo-phase17/evidence/lane-common.mjs';
import { phaseBase18 } from '../../krate-demo-phase18/evidence/lane-common.mjs';

export {
  bundleOf, busyMachine, checkInstallsOff, checkList, compareListings, headCommit, listing, loadApp, readVersioned, redactor,
  requireTool, sha256File, writeJson,
} from '../../krate-demo-phase16/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase23/evidence/records';
// Projects, media and full logs; never the repository.
export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase23';
export const TREE = 'build/krate-demo-probes'; // the ON tree; both install switches OFF

const bundleBinary = (name) => `${TREE}/VST3/Release/${name}.vst3/Contents/x86_64-win/${name}.vst3`;
/** What lane B23 builds and the later lanes run, by the key of its record; never in a system folder. */
export const BINARIES = Object.freeze({
  host: `${TREE}/bin/Release/krate_demo_host.exe`,
  profundum: bundleBinary('Profundum'),
  seraphis: bundleBinary('Seraphis'),
});

const START_RECORD = `${RECORDS_DIR}/start.md`; // written by T001
const INSTALL_SWITCHES = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];

// ---- before a lane ----------------------------------------------------------------------------------------------------

/** The commit of the one heading `## Phase base: <40 hex>` of records/start.md; throws for none, for two and for a short one. */
export const phaseBase = (file = START_RECORD) => phaseBase18(file);

/** Both install switches of a CMakeCache.txt text as { name: 'OFF' }; throws when one of them is anything else or missing. */
export function installSwitches(cacheText) {
  return Object.fromEntries(INSTALL_SWITCHES.map((name) => {
    const value = cacheValue(cacheText, name);
    if (value !== 'OFF') throw new Error(`${name} is "${value}", it must be OFF (the build would install into the system)`);
    return [name, value];
  }));
}

/**
 * Throws unless host and plugins are still those of lane B23's record, whose `binaries` is
 * { <key of BINARIES>: { path, sha256 } }. Gives that object, for the record of the lane that asked. `repo` is where a
 * repository-relative path starts, for the tests.
 */
export function requireSameBinaries(record, { repo = '' } = {}) {
  const problems = Object.entries(BINARIES).flatMap(([key, file]) => {
    const recorded = record?.binaries?.[key]?.sha256;
    if (!recorded) return [`its record has no SHA-256 of ${key}`];
    const onDisk = path.posix.join(repo, file);
    if (!fs.existsSync(abs(onDisk))) return [`${file} is missing`];
    return sha256File(onDisk) === recorded ? [] : [`${file} changed since its record`];
  });
  if (problems.length > 0) throw new Error(`run lane B23 first (${problems.join('; ')})`);
  return record.binaries;
}

// ---- children ---------------------------------------------------------------------------------------------------------

const withoutHome = redactor(os.homedir(), '<home>');

// Phase 16's runners put TEMP and TMP into Phase 16's folder unless `env` names others, so `env` always names this phase's.
// The lane's own `clean` goes first: its folder can lie inside the home folder.
function ownOptions({ env = {}, clean = (text) => text, ...options }) {
  const temp = path.resolve(SCRATCH_DIR, 'tmp');
  fs.mkdirSync(temp, { recursive: true });
  const others = Object.entries(env).filter(([name]) => !/^te?mp$/i.test(name));
  return { ...options, env: { ...Object.fromEntries(others), TEMP: temp, TMP: temp }, clean: (text) => withoutHome(clean(text)) };
}

/**
 * Phase 16's runChild (options `cwd`, `env`, `log`, `guardMs`, `clean`). TEMP and TMP are this phase's, whatever `env` says,
 * and the user's home folder is `<home>` in the log and in both outputs, also without a `clean`.
 */
export const runChild = (label, exe, args, options = {}) => runChild16(label, exe, args, ownOptions(options));

/** The application's command line: Phase 16's runApp, with the same TEMP, TMP and `<home>` as runChild. */
export const runApp = (label, args, options = {}) => runApp16(label, args, ownOptions(options));

// ---- a lane's project -------------------------------------------------------------------------------------------------

const CONFIGURATION_FILE = 'run-configuration.json';
// Its update seed keeps the editor from looking for an update on the network.
const CONFIGURATION = `specs/krate-demo-phase16/evidence/projects/profundum/${CONFIGURATION_FILE}`;
// Where Profundum keeps its editor's zoom, and the steps (plugins/shared/src/ui/editor_zoom.h, editor_zoom_store.cpp).
const ZOOM_SEED = { relativePath: 'Krate Audio/Profundum/ui_state.json', key: 'zoom_percent', steps: [1, 1.25, 1.5, 1.75, 2] };

/**
 * Writes the run configuration into the existing folder `project`: the committed bytes, or with `zoomPercent` (100, 125,
 * 150, 175 or 200) one that records the editor at that zoom. The member `zoomSeed` only describes where the zoom is stored,
 * and the engine passes it on without setting a step. So the stored zoom is a seed file of its own, and `videoSize` grows
 * with the editor, because the recorder refuses another size.
 */
export function seedProject(project, { zoomPercent } = {}) {
  const target = path.join(abs(project), CONFIGURATION_FILE);
  if (zoomPercent === undefined) {
    fs.copyFileSync(abs(CONFIGURATION), target);
    return;
  }
  const factor = ZOOM_SEED.steps.find((step) => step * 100 === zoomPercent);
  if (factor === undefined) throw new Error(`${zoomPercent} % is no zoom step of the editor`);
  const configuration = JSON.parse(fs.readFileSync(abs(CONFIGURATION), 'utf8'));
  const { width, height } = configuration.capture.videoSize;
  configuration.capture.videoSize = { width: width * factor, height: height * factor };
  configuration.seeds.push({ relativePath: ZOOM_SEED.relativePath, content: `${JSON.stringify({ [ZOOM_SEED.key]: zoomPercent })}\n` });
  configuration.zoomSeed = ZOOM_SEED;
  fs.writeFileSync(target, `${JSON.stringify(configuration, null, 2)}\n`);
}
