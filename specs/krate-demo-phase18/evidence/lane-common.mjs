// Shared helpers of the Krate Demo Phase 18 evidence scripts (specs/krate-demo-phase18 tasks.md T012, plan 3.9). Exports
// only, no CLI. Passes on Phase 16's helpers and adds this phase's paths, the lane data file, what a lane asks before it
// starts anything, git without a calling hook's variables, and the classes of files of the spec's "Terms". Names no plugin:
// the plugin comes from the data files. Reads no stdin, asks nothing, opens no socket.
//
// A path is relative to the repository or absolute, as in Phase 16's helpers.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, buildProblems, busyMachine, checkInstallsOff, hostProcesses, laneRecords, loadApp, PHASE_TREE, readVersioned, seedProblem,
} from '../../krate-demo-phase16/evidence/lane-common.mjs';

export * from '../../krate-demo-phase16/evidence/lane-common.mjs';

// Projects, media and full logs; never the repository.
export const SCRATCH_18 = 'F:/tmp/krate-demo-phase18';

const START_RECORD = 'specs/krate-demo-phase18/evidence/records/start.md';

const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);
const isText = (v) => typeof v === 'string' && v.trim() !== '';

// ---- paths and the start record ---------------------------------------------------------------------------------------

/** The commit of the one line `## Phase base: <40 hex>`. Throws for none, for two and for a short one. */
export function phaseBase18(file = START_RECORD) {
  const lines = fs.readFileSync(abs(file), 'utf8').split(/\r?\n/).filter((line) => line.startsWith('## Phase base:'));
  if (lines.length !== 1) throw new Error(`${file}: ${lines.length} lines "## Phase base:", there must be one`);
  const m = /^## Phase base: ([0-9a-f]{40})\s*$/.exec(lines[0]);
  if (!m) throw new Error(`${file}: the line "${lines[0]}" is not "## Phase base: <40 hex digits>"`);
  return m[1];
}

/** The folder of the records, beside the data file: a later phase's run does not write into this phase's folder. */
export const recordsFolder = (dataFile) => `${path.dirname(dataFile)}/records`.replaceAll('\\', '/');

// ---- lane data --------------------------------------------------------------------------------------------------------

const relativePath = (v) => (isText(v) && !/[\\:]/.test(v) && !v.startsWith('/') && !v.split('/').includes('..') ? null
  : 'is no path relative to the repository or the application, with "/", that stays inside it');

// One rule per member: null, or what is wrong with the value.
const LANE_DATA_RULES = {
  schemaVersion: () => null, // readVersioned
  generationTest: relativePath, // to apps/krate-demo; the other two to the repository
  snapshotFolder: relativePath,
  demonstration: relativePath,
  coveredHighlight: (v) => (v === null || isObject(v) ? null : 'is no object and not null'),
};
const COVERED_RULES = {
  segmentId: (v) => (isText(v) ? null : 'is no text'),
  clearsWithoutVisibleChange: (v) => (Number.isInteger(v) && v >= 0 ? null : 'is no number of clears'),
};

function memberProblems(value, rules, prefix = '') {
  const problems = Object.keys(value).filter((name) => !Object.hasOwn(rules, name)).map((name) => `unknown member ${prefix}${name}`);
  for (const [name, rule] of Object.entries(rules)) {
    if (!Object.hasOwn(value, name)) problems.push(`member ${prefix}${name} is missing`);
    else if (rule(value[name]) !== null) problems.push(`${prefix}${name} ${rule(value[name])}`);
  }
  return problems;
}

/**
 * The lane data (plan 4.3) of an acceptance data object: lane-data.json beside its run configuration. Throws naming
 * everything that is wrong with it. Does not ask that the files it names exist.
 */
export function readLaneData({ runConfiguration }) {
  const file = path.join(path.dirname(runConfiguration), 'lane-data.json');
  const data = readVersioned(file, { what: 'lane data file' });
  const problems = memberProblems(data, LANE_DATA_RULES);
  if (isObject(data.coveredHighlight)) problems.push(...memberProblems(data.coveredHighlight, COVERED_RULES, 'coveredHighlight.'));
  if (problems.length > 0) throw new Error(`lane data file ${file}: ${problems.join('; ')}`);
  return data;
}

// ---- before a lane starts anything ------------------------------------------------------------------------------------

async function usableConfiguration({ runConfiguration }, at) {
  const { readRunConfiguration } = await loadApp({ 'src/engine/run-configuration.ts': ['readRunConfiguration'] });
  const read = await readRunConfiguration(path.dirname(abs(at(runConfiguration))));
  if (!read.ok) {
    throw new Error(`the run configuration ${runConfiguration} is not usable: ${[read.pointer, read.message].filter(isText).join(' ')}`);
  }
  const problem = seedProblem(read.configuration);
  if (problem !== null) throw new Error(`${problem}, so the editor would look for an update on the network (${runConfiguration})`);
  return read.configuration;
}

// Lane B18 is Phase 16's build script for this phase's data file, so its record lies in Phase 16's folder.
function usableBuild(data, at, gitDiffQuiet) {
  const file = `${laneRecords(data.plugin, 'b16')}/result.json`;
  if (!fs.existsSync(abs(at(file)))) throw new Error(`run lane B18 first (${file} is missing)`);
  const record = readVersioned(at(file), { what: 'lane B18\'s record' });
  if (record.plugin !== data.plugin) throw new Error(`lane B18's record is about ${record.plugin}, the data file about ${data.plugin}`);
  const binaries = Object.fromEntries(Object.entries(record.binaries ?? {})
    .map(([key, binary]) => [key, isText(binary?.path) ? { ...binary, path: at(binary.path) } : binary]));
  const problems = buildProblems({ ...record, binaries }, { gitDiffQuiet });
  if (problems.length > 0) throw new Error(`run lane B18 first (${problems.join('; ')})`);
  const { host, plugin } = record.binaries;
  if (host.path !== data.host) throw new Error(`lane B18 built the host ${host.path}, the data file names ${data.host}`);
  if (!plugin.path.startsWith(`${data.bundle}/`)) throw new Error(`lane B18 built the plugin ${plugin.path}, the data file names ${data.bundle}`);
  return record;
}

/**
 * What a lane asks before it starts a command of the application or a host (plan 3.9): the run configuration is usable and
 * keeps the editor off the network, lane B18's build is the one the data file names and nothing it was built from has
 * changed, both install switches of the phase tree are OFF, no host process runs and the machine is not busy. Throws naming
 * the first that does not hold. Gives { configuration, build }: the configuration as the application reads it, with its
 * defaults, and lane B18's record. Starts only the queries of git and of the process list, and writes nothing.
 *
 * The seams are for the tests; `repo` is where a repository-relative path starts, `gitDiffQuiet` is that of buildProblems.
 */
export async function requireReady(data, { repo = '', gitDiffQuiet, hosts = hostProcesses, busy = busyMachine } = {}) {
  const at = (p) => path.posix.join(repo, p);
  const configuration = await usableConfiguration(data, at);
  const build = usableBuild(data, at, gitDiffQuiet);
  checkInstallsOff(at(`${PHASE_TREE}/CMakeCache.txt`));
  const running = hosts();
  if (running.length > 0) throw new Error(`another host process runs: ${running.join(', ')}`);
  const why = busy();
  if (why) throw new Error(`the machine is busy: ${why}`);
  return { configuration, build };
}

// ---- git --------------------------------------------------------------------------------------------------------------

/**
 * Runs git in the repository, without a shell; another one is `git(['-C', folder, ...])`. Gives { status, stdout }, stdout as
 * UTF-8 text; git's own error text goes to this process's stderr. `env` is the environment to start from: every variable
 * GIT_* is taken out, because a GIT_DIR of a calling hook would redirect the command. Throws when git could not be run.
 */
export function git(args, { env = process.env, input } = {}) {
  const clean = Object.fromEntries(Object.entries(env).filter(([name]) => !name.toUpperCase().startsWith('GIT_')));
  const r = spawnSync('git', args, {
    cwd: abs('.'), env: clean, input, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20, stdio: ['pipe', 'pipe', 'inherit'],
  });
  if (r.error) throw new Error(`git ${args[0]} failed: ${r.error.message}`);
  return { status: r.status, stdout: r.stdout };
}

// ---- the classes of files (spec "Terms") ------------------------------------------------------------------------------

const PIPELINE = [
  /^apps\/krate-demo\//, /^plugins\/shared\/src\/presentation\//, /^\.github\/workflows\/demo-ci\.yml$/,
  /^tools\/(?:lint-demo-[^/]*\.js|lint-plugin-presentation[^/]*|lint-presentation-api-guard\.js|check-presentation-absent\.js)$/,
];
const TEST_PLACE = /(?:^|\/)(?:tests|fixtures|examples|fixture-plugin|probes)\/|\.test\.[^/]*$/;

const isPipelineFile = (file) => PIPELINE.some((pattern) => pattern.test(file));

/** Is it pipeline source? `file` as git prints it. A test file and the acceptance scripts of Phase 16 are not. */
export const isPipeline = (file) => isPipelineFile(file) && !TEST_PLACE.test(file);

/** Is it a test file of the pipeline? */
export const isTestFile = (file) => isPipelineFile(file) && TEST_PLACE.test(file);
