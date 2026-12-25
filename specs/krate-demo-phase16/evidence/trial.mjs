// trial.mjs -- lane T16 of Krate Demo Phase 16: the trial in which an LLM of the user's choice writes the acceptance file
// (specs/krate-demo-phase16 tasks.md T031, plan §3.10; spec FR-012 to FR-015, FR-028, FR-029, FR-033, SC-013). Run by the
// user and the main loop; never by an agent, never in a gate. Asks nothing, opens no socket, sends nothing to the LLM.
//
// CLI: node specs/krate-demo-phase16/evidence/trial.mjs start <data file>
//      ... round <reply file> [--file <demo.json>] [--with-sentence] | feedback <text file> | finish | confirm | --check   [--trial <record folder>]
//
// start     checks the data file, its manual, its run configuration and lane B16's record, makes a project with the phase
//           tree's plugin, and stores all that the LLM gets in specs/krate-demo/trials/<date>-<plugin>-phase16-<n>/.
// round     stores a whole reply, validates its file and writes message.txt, which goes back to the LLM. --file names the
//           demo file when the LLM saved it itself and its reply holds no json block (FR-013).
// feedback  after a complete round: the text file's bytes go back. Takes back finish and confirm.
// finish    writes record.md with the user's fields.
// confirm   prints the outline and the narration, and stores that the user agrees with them.
// --check   exit 0 only on a complete and confirmed record that meets the bar. Writes nothing.
//
// Without --trial a command takes the newest attempt. The rounds are validated in the project trialScratch() names; when it
// is gone it is made again from the record.
//
// Exit codes: 0 done or passed; 1 a step or the check failed; 2 usage, a failed precondition or a reply without exactly one
// json block, with the record unchanged.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { isDeepStrictEqual } from 'node:util';

import { runRound } from '../../krate-demo-phase8/evidence/lane-t8-trial.mjs';
import {
  abs, buildProblems, busyMachine, checkList, errText, laneRecords, loadApp, readAcceptanceData, readVersioned, runApp,
  SCRATCH_DIR, seedProblem, TRIALS_DIR, writeJson,
} from './lane-common.mjs';
import { checkRecord, readTrial, recordMarkdown, settle } from './trial-record.mjs';
import { countRounds, requestText } from './trial-rules.mjs';

export { checkRecord, confirmationProblem, readTrial, settle } from './trial-record.mjs';

const app = await loadApp({
  'src/engine/run-configuration.ts': ['readRunConfiguration'],
  'src/metadata/bundle-hash.ts': ['bundleSha256'],
  'src/validator/host-profile.ts': ['DEFAULT_RUN_CONFIGURATION'],
});

const LANE = 'lane-t16';
const SCRIPT = 'specs/krate-demo-phase16/evidence/trial.mjs';
const USAGE = `usage: node ${SCRIPT} start <data file> | round <reply file> [--file <demo.json>] `
  + '[--with-sentence] | feedback <text file> | finish '
  + '| confirm | --check, all but start also with [--trial <record folder>]';
// How many operands each command takes.
const OPERANDS = { start: 1, round: 1, feedback: 1, finish: 0, confirm: 0, '--check': 0 };
const ATTEMPT_NAME = /^(\d{4}-\d{2}-\d{2})-([a-z0-9]+)-phase16-([1-9]\d*)$/;
const LAST_ROUND_WITHIN_BAR = 6;   // FR-013; whether the bar is met says countRounds
const PLANNED = { record: 'the trial record is complete, meets the bar and is confirmed' };

/** A step that failed after the preconditions held: exit 1. Every other error is a refusal: exit 2. */
class StepFailed extends Error {}

const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const roundFile = (dir, n, name) => path.join(dir, 'rounds', String(n), name);

function parse(argv) {
  const args = [...argv];
  const take = (option, count) => (args.includes(option) ? args.splice(args.indexOf(option), count) : null);
  const trial = take('--trial', 2);
  const withSentence = take('--with-sentence', 1) !== null;
  const saved = take('--file', 2);
  const [command = '', ...operands] = args;
  if (!Object.hasOwn(OPERANDS, command) || operands.length !== OPERANDS[command] || operands.some((o) => o.startsWith('--'))
    || (withSentence && command !== 'round') || (saved !== null && (command !== 'round' || saved.length !== 2)) || (trial !== null && (command === 'start' || trial.length !== 2))) {
    throw new Error(USAGE);
  }
  return { command, operand: operands[0], trial: trial?.[1], withSentence, savedFile: saved?.[1] };
}

// ---- the trials and their projects ------------------------------------------------------------------------------------

const attempts = (trialsDir) => (fs.existsSync(trialsDir) ? fs.readdirSync(trialsDir) : [])
  .map((name) => ATTEMPT_NAME.exec(name)).filter((m) => m !== null)
  .map(([name, date, plugin, n]) => ({ name, date, plugin, n: Number(n) }));

function newestTrial(trialsDir) {
  const all = attempts(trialsDir);
  if (all.length === 0) throw new Error(`no trial of this phase in ${trialsDir} (run start)`);
  const date = all.map((a) => a.date).sort().at(-1);
  const newest = all.filter((a) => a.date === date).sort((a, b) => a.n - b.n);
  if (new Set(newest.map((a) => a.plugin)).size > 1) {
    throw new Error(`more than one trial of ${date}: ${newest.map((a) => a.name).join(', ')}; name one with --trial <record folder>`);
  }
  return path.join(trialsDir, newest.at(-1).name);
}

function localDate() {
  const now = new Date();
  return [now.getFullYear(), now.getMonth() + 1, now.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
}

/**
 * Where the rounds of a trial are validated: <scratch>/<plugin>/trial/<attempt>/project. Lane V16 reads the project there. No
 * two trials of a plugin have the same attempt number, whatever their dates.
 */
export function trialScratch({ plugin, attempt }, scratch = SCRATCH_DIR) {
  const folder = path.resolve(scratch, plugin, 'trial', String(attempt));
  return { folder, project: path.join(folder, 'project'), tmp: path.join(folder, 'tmp') };
}

/**
 * Makes the trial's project: init, the bytes of the run configuration, then metadata, whose host sessions already get the
 * configuration's seeds (R10). With `packInto` it writes the pack there too and resolves its listing. `run` is runApp.
 */
export async function makeProject(project, { module, host, sidecar, configuration, env, packInto }, run = runApp) {
  const step = async (...args) => {
    const end = await run(`krate-demo ${args[0]}`, args, { env });
    if (end.exitCode !== 0) {
      const how = end.timedOut ? 'ran into its time limit' : `ended with exit code ${end.exitCode}`;
      throw new StepFailed(`${end.label} ${how}: ${end.stderr.trim()}`);
    }
    return end.stdout;
  };
  await step('init', project, '--module', module);
  fs.writeFileSync(path.join(project, 'run-configuration.json'), configuration);
  await step('metadata', project, '--host', host, '--sidecar', sidecar);
  return packInto === undefined ? undefined : step('export-pack', project, '--out', packInto);
}

// Makes the project in an empty scratch folder; whatever an earlier try left there goes.
async function makeAnew({ folder, project, tmp }, data, options, { at, makeProject: make }) {
  fs.rmSync(folder, { recursive: true, force: true });
  fs.mkdirSync(tmp, { recursive: true });
  return make(project, { module: at(data.bundle), host: at(data.host), sidecar: at(data.sidecar), env: { TEMP: tmp, TMP: tmp }, ...options });
}

// ---- start ------------------------------------------------------------------------------------------------------------

// The run configuration's bytes; throws when a trial cannot be run under it.
async function usableConfiguration(file, at) {
  const read = await app.readRunConfiguration(path.dirname(at(file)));
  if (!read.ok) throw new Error(`the run configuration ${file} is ${read.reason}: ${read.pointer ?? ''} ${read.message}`);
  const seeds = seedProblem(read.configuration);
  if (seeds !== null) throw new Error(`${seeds}, so the editor would look for an update on the network (${file})`);
  if (!isDeepStrictEqual(read.configuration.process, app.DEFAULT_RUN_CONFIGURATION)) {
    // runRound compares the command's report with its own, made under the default, and would refuse every round.
    throw new Error(`"process" in ${file} is not the application's default, the only one a round can be validated under`);
  }
  return fs.readFileSync(read.path);
}

function requireBuild(data, at, problems) {
  const file = `${laneRecords(data.plugin, 'b16')}/result.json`;
  if (!fs.existsSync(at(file))) throw new Error(`run lane B16 first (${file} is missing)`);
  const record = readVersioned(at(file), { what: 'lane B16\'s record' });
  if (record.plugin !== data.plugin) throw new Error(`lane B16's record is about ${record.plugin}, the data file about ${data.plugin}`);
  const found = problems(record);
  if (found.length > 0) throw new Error(`run lane B16 first (${found.join('; ')})`);
  if (record.binaries.host.path !== data.host || !record.binaries.plugin.path.startsWith(`${data.bundle}/`)) {
    throw new Error('lane B16 built another plugin or host than the data file names');
  }
}

async function start(argument, seams) {
  const { at, say, trialsDir, busy } = seams;
  // Nothing is started or written before these hold.
  const data = readAcceptanceData(at(argument), { needsTrial: false });
  const dataFile = path.relative(at('.'), at(argument)).replaceAll('\\', '/');
  if (dataFile.startsWith('../') || path.isAbsolute(dataFile)) throw new Error(`the data file ${argument} is outside the repository`);
  if (!fs.existsSync(at(data.manual.file))) throw new Error(`the manual ${data.manual.file} is missing`);
  const manual = fs.readFileSync(at(data.manual.file));
  const configuration = await usableConfiguration(data.runConfiguration, at);
  requireBuild(data, at, seams.problems);
  const why = busy();
  if (why) throw new Error(`the machine is busy: ${why}`);

  const date = seams.today();
  const attempt = seams.attempt ?? Math.max(0, ...attempts(trialsDir).filter((a) => a.plugin === data.plugin).map((a) => a.n)) + 1;
  const dir = path.join(trialsDir, `${date}-${data.plugin}-phase16-${attempt}`);
  fs.mkdirSync(trialsDir, { recursive: true });
  try {
    fs.mkdirSync(dir);
  } catch (err) {
    throw err.code === 'EEXIST' ? new Error(`the trial record ${dir} already exists`) : err;
  }

  let pack;
  try {
    const scratch = trialScratch({ plugin: data.plugin, attempt }, seams.scratch);
    const listing = await makeAnew(scratch, data, { configuration, packInto: dir }, seams);
    pack = /^pack (\S+)/.exec(listing)[1];
    const manualSha256 = sha256(manual);
    for (const name of ['plugin-metadata.json', 'plugin-build.json']) {
      fs.copyFileSync(path.join(scratch.project, 'metadata', name), path.join(dir, name));
    }
    fs.writeFileSync(path.join(dir, 'run-configuration.json'), configuration);
    fs.writeFileSync(path.join(dir, 'pack-listing.txt'), listing);
    fs.writeFileSync(path.join(dir, 'manual.html'), manual);
    fs.writeFileSync(path.join(dir, 'request.md'), requestText({ manualUrl: data.manual.url, manualSha256 }));
    writeJson(path.join(dir, 'trial.json'), {
      schemaVersion: 1, attempt, date, plugin: data.plugin, packListingSha256: sha256(listing), manualSha256, rounds: [],
      dataFile, manualUrl: data.manual.url, runConfigurationSha256: sha256(configuration),
    });
  } catch (err) {
    fs.rmSync(dir, { recursive: true, force: true });
    throw new StepFailed(errText(err));
  }
  say(`trial ${dir} started`);
  say('  1. fill in the text after each ":" in the first lines of request.md; change no other line');
  say(`  2. in a fresh chat give the LLM of your choice ${pack}/, the whole manual.html in one piece, and request.md`);
  say(`  3. save its whole reply unchanged in a text file, then: node ${SCRIPT} round <reply file>`);
  return 0;
}

// ---- the commands on a started trial ----------------------------------------------------------------------------------

// Every round.json, in order; settle has brought them up to date.
const roundsOf = (dir) => readTrial(dir).rounds.map(({ round }) => readJson(roundFile(dir, round, 'round.json')));
const isComplete = (round) => round.errors === 0 && round.missing.length === 0;
const stateOf = ({ errors, missing }) => (errors > 0 ? `${errors} errors` : `missing points ${missing.join(', ')}`);

// The last round's round.json; throws when the round is not complete. A complete round is never before the bar round,
// because the first one is the bar round.
function completeRound(dir) {
  const last = roundsOf(dir).at(-1);
  if (last === undefined) throw new Error('no round is stored yet');
  if (!isComplete(last)) throw new Error(`round ${last.round} is not complete: ${stateOf(last)}`);
  return last;
}

// The same for a round whose file the user keeps: nothing was sent back after it.
function finalRound(dir) {
  const last = completeRound(dir);
  if (last.feedback) throw new Error(`round ${last.round} was answered with feedback: store the reply with round first`);
  return last.round;
}

// The project and the environment runRound needs. A project that is not the one the trial was started with is made again.
async function roundContext(dir, seams) {
  const { at, say } = seams;
  const trial = readTrial(dir);
  const scratch = trialScratch(trial, seams.scratch);
  const { project, tmp } = scratch;
  const isStored = (name, folder = '') => {
    const file = path.join(project, folder, name);
    return fs.existsSync(file) && fs.readFileSync(file).equals(fs.readFileSync(path.join(dir, name)));
  };
  const sameMetadata = () => isStored('plugin-metadata.json', 'metadata');
  if (!fs.existsSync(path.join(project, 'project.json')) || !isStored('run-configuration.json') || !sameMetadata()) {
    const data = readAcceptanceData(at(trial.dataFile), { needsTrial: false });
    const { bundleSha256 } = readVersioned(path.join(dir, 'plugin-build.json'), { what: 'plugin build' });
    if (app.bundleSha256(at(data.bundle)) !== bundleSha256) {
      throw new Error(`the trial's project is gone, and ${data.bundle} is another build than the trial's: start a new attempt`);
    }
    say('the trial\'s project is gone; it is made again');
    await makeAnew(scratch, data, { configuration: fs.readFileSync(path.join(dir, 'run-configuration.json')) }, seams);
    if (!sameMetadata()) throw new Error('the project made again has other plugin metadata than the trial\'s: start a new attempt');
  }
  fs.mkdirSync(tmp, { recursive: true });
  return { projectDir: project, env: { ...process.env, TEMP: tmp, TMP: tmp } };
}

async function round(dir, reply, seams) {
  const { say, withSentence } = seams;
  const savedFile = seams.savedFile === undefined ? undefined : path.resolve(seams.savedFile);
  const before = roundsOf(dir).at(-1);
  if (before !== undefined && isComplete(before) && !before.feedback) {
    throw new Error(`round ${before.round} is complete and nothing was sent back: finish, or give feedback first`);
  }
  const result = await runRound(dir, path.resolve(reply), { withSentence, savedFile, ...await roundContext(dir, seams) });
  if (result.code !== 0) {
    const why = result.lines.join('\n');   // for a reply without exactly one json block with the format reminder
    throw result.code === 2 ? new Error(why) : new StepFailed(why);
  }
  settle(dir);

  // runRound's own lines follow Phase 8's count and name its commands, so none of them is printed.
  const rounds = roundsOf(dir);
  const last = rounds.at(-1);
  const count = countRounds(rounds);
  say(`round ${last.round} stored${last.polish ? ' (polish round, outside the count)' : ''}: `
    + `${last.errors > 0 ? '' : 'valid, '}${isComplete(last) ? 'complete' : stateOf(last)}; `
    + `${last.warnings} warnings, ${last.reviewItems} review items`);
  if (!count.meetsBar && last.round >= LAST_ROUND_WITHIN_BAR) {
    say(`the trial misses the bar (round ${LAST_ROUND_WITHIN_BAR}): stop here. A new attempt starts when the format text or the `
      + 'catalog is corrected (FR-016)');
  } else if (isComplete(last)) {
    say(`paste-backs to the first complete round: ${count.pasteBacks}`);
    say(`next: node ${SCRIPT} finish, or, to have something changed, feedback <text file>`);
  } else {
    say(`next: send the LLM ${roundFile(dir, last.round, 'message.txt')}, unchanged, in the same chat; then round <reply file>`);
  }
  return 0;
}

function feedback(dir, textFile, { say }) {
  const last = completeRound(dir);
  const text = fs.readFileSync(path.resolve(textFile));
  if (text.toString('utf8').trim() === '') throw new Error(`the feedback ${textFile} is empty`);
  const { finishedAt, confirmation, ...open } = readTrial(dir);
  const message = roundFile(dir, last.round, 'message.txt');
  // In this order: settle takes back a message without its marker, and the trial is never finished with one.
  writeJson(path.join(dir, 'trial.json'), open);
  fs.writeFileSync(message, text);
  writeJson(roundFile(dir, last.round, 'round.json'), { ...last, feedback: true });
  if (finishedAt !== undefined || confirmation !== undefined) say('the trial is open again: finish and confirm are needed once more');
  say(`next: send the LLM ${message}, unchanged, in the same chat; then round <reply file>`);
  return 0;
}

function finish(dir, _, { say }) {
  finalRound(dir);
  const record = path.join(dir, 'record.md');
  const text = recordMarkdown(dir);
  fs.writeFileSync(record, text);
  writeJson(path.join(dir, 'trial.json'), { ...readTrial(dir), finishedAt: new Date().toISOString() });
  const shown = /^(?:Paste-backs:|\| \| In|\| Video type|\| Approximate duration)/;
  text.split('\n').filter((line) => shown.test(line)).forEach((line) => say(line));
  say(`next: fill in "Your fields" and "Lessons" in ${record}, then: node ${SCRIPT} confirm`);
  return 0;
}

function confirm(dir, _, { say }) {
  const last = finalRound(dir);
  const bytes = fs.readFileSync(roundFile(dir, last, 'demo.json'));
  const demo = JSON.parse(new TextDecoder().decode(bytes));   // drops a byte order mark, as the validator does
  say(`round ${last}: ${demo.title}`);
  say('Outline:');
  readJson(roundFile(dir, last, 'validation-report.json')).outline
    .forEach(({ title, purpose, durationMs }, i) => say(`  ${i + 1}. ${title} (${durationMs} ms): ${purpose}`));
  say('Narration:');
  demo.narration.forEach(({ id, text }) => say(`  ${id}: ${text}`));
  const demoSha256 = sha256(bytes);
  writeJson(path.join(dir, 'trial.json'), { ...readTrial(dir), confirmation: { demoSha256, at: new Date().toISOString() } });
  say(`confirmed: demo.json with SHA-256 ${demoSha256}`);
  say(`next: node ${SCRIPT} --check, or, when something above is not right, feedback <text file>`);
  return 0;
}

function checkTrial(dir, { say }) {
  const problems = checkRecord(dir);
  problems.forEach((problem) => say(`  ${problem}`));
  const { check, finish: end } = checkList(LANE, PLANNED, say);
  if (check('record', problems.length === 0, { problems: problems.length })) say(`paste-backs: ${countRounds(roundsOf(dir)).pasteBacks}`);
  const { pass, lastLine } = end(null);
  say(lastLine);
  return pass ? 0 : 1;
}

/**
 * Resolves the exit code. The seams are for the tests: `repo` is where a repository-relative path starts, `attempt` the
 * number of a new record, `busy` and `problems` are the checks of the machine and of lane B16's record.
 */
export async function main(argv, {
  say = console.log, today = localDate, attempt, makeProject: make = makeProject, trialsDir = TRIALS_DIR, scratch = SCRATCH_DIR,
  repo = abs('.'), busy = busyMachine, problems = buildProblems,
} = {}) {
  const at = (p) => path.resolve(repo, p);
  try {
    const { command, operand, trial, withSentence, savedFile } = parse(argv);
    const seams = { at, say, today, attempt, makeProject: make, trialsDir: at(trialsDir), scratch, busy, problems, withSentence, savedFile };
    if (command === 'start') return await start(operand, seams);

    const dir = trial === undefined ? newestTrial(seams.trialsDir) : at(trial);
    readTrial(dir);   // the version, before anything else
    say(`trial ${dir}`);
    if (command === '--check') return checkTrial(dir, seams);
    settle(dir);   // puts right what an interrupted command left
    return await { round, feedback, finish, confirm }[command](dir, operand, seams);
  } catch (err) {
    const failed = err instanceof StepFailed;
    say(`${LANE}: ${failed ? 'FAIL' : 'refused'}: ${errText(err)}`);
    return failed ? 1 : 2;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
