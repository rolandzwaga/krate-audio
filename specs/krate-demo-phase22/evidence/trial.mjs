// trial.mjs -- lane T22 of Krate Demo Phase 22: an LLM of the user's choice writes a demo file of one new video type
// (specs/krate-demo-phase22 tasks.md T058; plan section 10; spec "Rules of T22", SC-027). Seven trials, one for each type,
// in any order and on any day. Run by the user; never by an agent, never in a gate. The script calls no model and opens no
// socket: the user gives the LLM what it writes and saves the LLM's replies.
//
// CLI: node specs/krate-demo-phase22/evidence/trial.mjs start <type> [--old-snapshot <file>]
//      ... round <record folder> <reply file>
//      ... --check <record folder>
//
// start    makes a project with the plugin that lane B22 built, and stores all that the LLM gets in
//          specs/krate-demo/trials/<date>-profundum-phase22-<type>-<n>/: the pack, manual.html and request.md. The pack for
//          feature_update has changes.json; its old snapshot is --old-snapshot, or a changed copy of the current one.
// round    stores a whole reply, validates its file and prints the message that goes back to the LLM.
// --check  judges a closed trial. Writes nothing.
//
// Exit codes: 0 done or passed; 1 a step or a check failed; 2 usage, a missing precondition or a reply without exactly one
// json block, with nothing started or stored.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { isDeepStrictEqual } from 'node:util';

import {
  countTrial, extractJsonBlock, requestProblems, REQUEST_TEMPLATE,
} from '../../krate-demo-phase8/evidence/lane-common.mjs';
import { runRound } from '../../krate-demo-phase8/evidence/lane-t8-trial.mjs';
import {
  abs, busyMachine, checkList, errText, laneConfiguration, laneScratch, loadApp, makeLaneProject, PHASE_TREE, readVersioned, runApp,
  TRIALS_DIR, writeJson,
} from './lane-common.mjs';
import { changedCopy, FIELDS, incompleteMessage, PASTE_SENTENCE, requestText, typeProblems } from './trial-rules.mjs';

const app = await loadApp({
  'src/cli/validation-inputs.ts': ['contextOf'],
  'src/metadata/bundle-hash.ts': ['bundleSha256'],
  'src/metadata/diff.ts': ['readOldSnapshot'],
  'src/metadata/snapshot.ts': ['readSnapshot', 'serializeSnapshot'],
  'src/validator/catalog.ts': ['indexCatalog'],
  'src/validator/demo-types.ts': ['DEMO_TYPES'],
  'src/validator/gate.ts': ['validateDemo'],
  'src/validator/render-text.ts': ['renderReportText'],
  'src/validator/semantic-identity.ts': ['compareVersions'],
  'src/validator/timeline.ts': ['hasUsedNarrationWait', 'releaseModel', 'resolveSegment'],
});

const LANE = 'lane-t22';
const SCRIPT = 'specs/krate-demo-phase22/evidence/trial.mjs';
const PLUGIN = 'profundum';
const MODULE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`;
const HOST = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const MANUAL = 'specs/krate-demo-phase16/evidence/projects/profundum/manual.html';
const MANUAL_ADDRESS = 'https://krateaudio.com/profundum/manual.html';
const PACK = `${PLUGIN}-authoring-pack`;

const UPDATE = 'feature_update';
// The eighth type had its trials in Phases 8 and 16.
const TYPES = app.DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough');
const USAGE = `usage: node ${SCRIPT} start <type> [--old-snapshot <file>] | round <record folder> <reply file> | `
  + `--check <record folder>; --old-snapshot only with ${UPDATE}`;

const START_FILES = ['manual.html', 'pack-listing.txt', 'plugin-build.json', 'plugin-metadata.json', 'run-configuration.json'];
const CHECKS = {
  record: 'what the LLM got is unchanged',
  request: 'the request is the fixed text with the fields filled in, and names nothing of the plugin',
  replies: 'every round holds the whole reply, its file and what went back, unedited',
  bar: 'a file has everything in round 6 at the latest',
  file: 'the last file is valid and has the type, the provenance and the waits that the request asks for',
};
const UPDATE_CHECKS = { ...CHECKS, changes: 'changes.json is made from the recorded old snapshot and names two versions' };

/** Exit 2: nothing was started or stored. An error without `exitCode` is a failed step, exit 1. */
const refuse = (message) => { throw Object.assign(new Error(message), { exitCode: 2 }); };

const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');
const sha256Of = (file) => sha256(fs.readFileSync(file));
const readText = (file) => fs.readFileSync(file, 'utf8');
const readJson = (file) => JSON.parse(readText(file));
const roundFile = (dir, n, name) => path.join(dir, 'rounds', String(n), name);

function readTrial(dir) {
  try {
    return readVersioned(path.join(dir, 'trial.json'), { what: 'trial record' });
  } catch (err) {
    return refuse(errText(err));
  }
}

// ---- start ----------------------------------------------------------------------------------------------------------

/** The version in the bundle's moduleinfo.json, known before any host starts. The file has commas that JSON does not allow. */
function moduleVersion(module) {
  const file = path.join(module, 'Contents', 'Resources', 'moduleinfo.json');
  return /"Category":\s*"Audio Module Class"[^}]*?"Version":\s*"([\d.]+)"/.exec(readText(file))?.[1]
    ?? refuse(`${file} names no version of the plugin`);
}

/** The bytes of a real old snapshot of the plugin. */
function realOldSnapshot(file, module) {
  if (!fs.existsSync(file)) refuse(`the old snapshot ${file} is missing`);
  const bytes = fs.readFileSync(file);
  const old = app.readOldSnapshot(bytes);
  if (!old.ok) refuse(`the old snapshot ${file}: ${old.reason}`);
  const { id, version } = old.snapshot.plugin;
  if (id !== PLUGIN) refuse(`the old snapshot ${file} is of ${id}, not of ${PLUGIN}`);
  const current = moduleVersion(module);
  if (app.compareVersions(version, current) >= 0) refuse(`the old snapshot ${file}: version ${version} is not lower than ${current}`);
  return bytes;
}

function localDate() {
  const now = new Date();
  return [now.getFullYear(), now.getMonth() + 1, now.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
}

/** One more than the highest attempt of the type, whatever its date. */
function nextAttempt(trialsDir, type) {
  const name = new RegExp(`^\\d{4}-\\d{2}-\\d{2}-${PLUGIN}-phase22-${type}-(\\d+)$`);
  const names = fs.existsSync(trialsDir) ? fs.readdirSync(trialsDir) : [];
  return Math.max(0, ...names.map((n) => Number(name.exec(n)?.[1] ?? 0))) + 1;
}

/** Where a trial's rounds are validated; the record's name is the folder's. */
const scratchOf = (dir, seams) => path.join(seams.scratch, path.basename(dir));

/** Makes the project of a trial in an empty scratch folder and gives its path. */
async function makeProject(dir, configuration, { run, module, host, scratch }) {
  const folder = scratchOf(dir, { scratch });
  fs.rmSync(folder, { recursive: true, force: true });
  const project = path.join(folder, 'project');
  await makeLaneProject(project, { module, host, sidecar: SIDECAR, configuration }, run);
  return project;
}

async function start([type, ...options], seams) {
  const { say, run, module, host } = seams;
  if (type === undefined || type.startsWith('--')) refuse(USAGE);
  if (!TYPES.includes(type)) refuse(`unknown type "${type}"; one of ${TYPES.join(', ')}`);
  if (options.length > 0 && (type !== UPDATE || options.length !== 2 || options[0] !== '--old-snapshot')) refuse(USAGE);
  for (const file of [module, host]) if (!fs.existsSync(file)) refuse(`${file} is missing (run lane B22 first)`);
  const real = options.length === 0 ? undefined : realOldSnapshot(path.resolve(options[1]), module);
  const configuration = await seams.configuration();
  const manual = fs.readFileSync(abs(MANUAL));
  const why = seams.busy();
  if (why) refuse(`the machine is busy: ${why}`);

  const date = seams.today();
  const attempt = nextAttempt(seams.trialsDir, type);
  const dir = path.join(seams.trialsDir, `${date}-${PLUGIN}-phase22-${type}-${attempt}`);
  const at = (name) => path.join(dir, name);
  fs.mkdirSync(seams.trialsDir, { recursive: true });
  fs.mkdirSync(dir);
  try {
    const project = await makeProject(dir, configuration, seams);
    for (const name of ['plugin-metadata.json', 'plugin-build.json']) fs.copyFileSync(path.join(project, 'metadata', name), at(name));
    let oldSnapshot;
    if (type === UPDATE) {
      const bytes = real ?? Buffer.from(app.serializeSnapshot(changedCopy(app.readSnapshot(at('plugin-metadata.json')))));
      fs.writeFileSync(at('old-snapshot.json'), bytes);
      oldSnapshot = { origin: real === undefined ? 'changed copy' : 'real', sha256: sha256(bytes) };
    }
    const pack = await run('krate-demo export-pack', ['export-pack', project, '--out', dir,
      ...(oldSnapshot === undefined ? [] : ['--changes-from', at('old-snapshot.json')])]);
    if (pack.exitCode !== 0) {
      throw new Error(`${pack.label} ${pack.timedOut ? 'ran into its time limit' : `ended with exit code ${pack.exitCode}`}: `
        + pack.stderr.trim());
    }
    fs.writeFileSync(at('pack-listing.txt'), pack.stdout);
    fs.writeFileSync(at('run-configuration.json'), configuration);
    fs.writeFileSync(at('manual.html'), manual);
    fs.writeFileSync(at('request.md'), requestText({ manualUrl: MANUAL_ADDRESS, manualSha256: sha256(manual), type }));
    writeJson(at('trial.json'), {
      schemaVersion: 1, type, attempt, date, plugin: PLUGIN, manualUrl: MANUAL_ADDRESS,
      files: Object.fromEntries(START_FILES.map((name) => [name, sha256Of(at(name))])),
      ...(oldSnapshot === undefined ? {} : { oldSnapshot }), rounds: [],
    });
  } catch (err) {
    fs.rmSync(dir, { recursive: true, force: true });
    throw err;
  }
  say(`trial ${dir} started`);
  say('  1. in request.md you may write your wishes after "Approximate duration:", "Audience:", "Tone:", "Depth:" and');
  say('     "Musical style:". Name no control, preset or page of the plugin, and change nothing else');
  say(`  2. in a new chat give the LLM of your choice every file of ${PACK}/, the whole manual.html in one piece, and the text of`);
  say('     request.md');
  say('  3. save its whole reply unchanged in a text file, then:');
  say(`     node ${SCRIPT} round "${dir}" <reply file>`);
  return 0;
}

// ---- the request ----------------------------------------------------------------------------------------------------

/** What is wrong with the request: another text than the fixed one with fields, or a field that names something of the plugin. */
function wrongRequest(dir, trial) {
  // An editor may change line ends and leave blanks at the end of a line.
  const plain = (text) => text.replaceAll(/[ \t\r]+$/gm, '').trimEnd();
  const text = plain(readText(path.join(dir, 'request.md')));
  const lines = text.split('\n');
  const values = Object.fromEntries(Object.entries(FIELDS)
    .map(([field, label]) => [field, lines.find((line) => line.startsWith(`${label} `))?.slice(label.length + 1)]));
  const wanted = requestText({ ...values, type: trial.type, manualUrl: trial.manualUrl, manualSha256: trial.files['manual.html'] });
  if (text !== plain(wanted)) return ['request.md is not the fixed text with its fields filled in'];

  // Phase 8 judges the values, in its own request; there the duration may not be empty.
  const own = REQUEST_TEMPLATE.split('\n').map((line) => {
    const field = Object.keys(FIELDS).find((name) => name !== 'type' && FIELDS[name] === line);
    return field === undefined ? line : `${line} ${values[field] ?? '-'}`;
  }).join('\n');
  return requestProblems(own, readJson(path.join(dir, PACK, 'catalog.json'))).map((problem) => `request.md: ${problem}`);
}

// ---- rounds ---------------------------------------------------------------------------------------------------------

const roundNames = (dir) => (fs.existsSync(path.join(dir, 'rounds')) ? fs.readdirSync(path.join(dir, 'rounds')) : []);
const roundNumbers = (dir) => roundNames(dir).filter((name) => /^[1-9]\d*$/.test(name)).map(Number).sort((a, b) => a - b);

function contextOf(dir) {
  const file = path.join(dir, 'plugin-metadata.json');
  const configuration = readVersioned(path.join(dir, 'run-configuration.json'), { what: 'run configuration' });
  return app.contextOf(app.readSnapshot(file), sha256Of(file), configuration.process);
}

/** The errors of a round's file by its report, and the sentences for what a valid file lacks. */
function judge(dir, n, trial, context) {
  const bytes = fs.readFileSync(roundFile(dir, n, 'demo.json'));
  const report = readJson(roundFile(dir, n, 'validation-report.json'));
  // A report that calls the file valid is not believed.
  if (!report.valid || !app.validateDemo(new Uint8Array(bytes), context).report.valid) {
    return { round: n, errors: Math.max(1, report.findings.filter((f) => f.severity === 'error').length), lacking: [] };
  }
  const demo = JSON.parse(new TextDecoder().decode(bytes));   // drops a byte order mark, as the validator does
  const catalog = app.indexCatalog(context.snapshot);
  const release = app.releaseModel(context.runConfiguration, undefined);   // as the validator, which has no plugin facts here
  const lacking = typeProblems(demo, { type: trial.type, manualSha256: trial.files['manual.html'] }, {
    hasUsedNarrationWait: (segment, i) => app.hasUsedNarrationWait(app.resolveSegment(segment, i, catalog, release)),
  });
  return { round: n, errors: 0, lacking };
}

const isComplete = ({ errors, lacking }) => errors === 0 && lacking.length === 0;
/** Phase 8's count; what a valid file lacks counts as errors do. */
const countOf = (rounds) => countTrial(rounds.map(({ round, errors, lacking }) => ({ round, errors: errors + lacking.length })));

/** What goes back to the LLM after a round; null when its file has everything. */
function messageOf(dir, { round, errors, lacking }) {
  if (errors > 0) return `${readText(roundFile(dir, round, 'report.txt'))}\n${PASTE_SENTENCE}\n`;
  return lacking.length > 0 ? `${incompleteMessage(lacking)}\n` : null;
}

/**
 * Adds to the last round what Phase 8's runRound does not know: what a valid file lacks, and its message. A round after such
 * a file counts, so it is no polish round. May run again at any time. Gives all rounds.
 */
function settle(dir, trial) {
  const context = contextOf(dir);
  const rounds = roundNumbers(dir).map((n) => judge(dir, n, trial, context));
  const last = rounds.at(-1);
  if (last === undefined) return rounds;
  const file = roundFile(dir, last.round, 'round.json');
  writeJson(file, { ...readJson(file), polish: false, lacking: last.lacking });
  const message = messageOf(dir, last);
  if (message !== null) fs.writeFileSync(roundFile(dir, last.round, 'message.txt'), message);
  writeJson(path.join(dir, 'trial.json'), { ...trial, rounds });
  return rounds;
}

/** The trial's project. When it is gone, because the scratch folder was emptied, it is made again from the record. */
async function projectOf(dir, seams) {
  const project = path.join(scratchOf(dir, seams), 'project');
  const isStored = (file, name) => fs.existsSync(path.join(project, file))
    && sha256Of(path.join(project, file)) === sha256Of(path.join(dir, name));
  const isSame = () => isStored('metadata/plugin-metadata.json', 'plugin-metadata.json');
  if (fs.existsSync(path.join(project, 'project.json')) && isSame() && isStored('run-configuration.json', 'run-configuration.json')) {
    return project;
  }
  const { module, host, say } = seams;
  for (const file of [module, host]) if (!fs.existsSync(file)) refuse(`${file} is missing (run lane B22 first)`);
  if (app.bundleSha256(module) !== readJson(path.join(dir, 'plugin-build.json')).bundleSha256) {
    refuse(`the trial's project is gone, and ${module} is another build than the trial's: start a new trial`);
  }
  say('the trial\'s project is gone; it is made again');
  await makeProject(dir, fs.readFileSync(path.join(dir, 'run-configuration.json')), seams);
  if (!isSame()) throw new Error('the project made again has other plugin metadata than the trial\'s: start a new trial');
  return project;
}

async function round(dir, reply, seams) {
  const { say } = seams;
  const trial = readTrial(dir);
  const wrong = wrongRequest(dir, trial);
  if (wrong.length > 0) refuse(wrong.join('; '));
  const before = settle(dir, trial).at(-1);
  if (before !== undefined && isComplete(before)) {
    refuse(`round ${before.round} has everything, so the trial is closed: node ${SCRIPT} --check "${dir}"`);
  }

  const projectDir = await projectOf(dir, seams);
  const temp = path.join(scratchOf(dir, seams), 'tmp');
  fs.mkdirSync(temp, { recursive: true });
  const env = { ...process.env, TEMP: temp, TMP: temp };
  const result = await runRound(dir, path.resolve(reply), { withSentence: true, projectDir, env });
  if (result.code !== 0) {
    // This lane has no record.md that counts the reminders.
    const why = result.lines.join('\n').replace(/ \(count it in record\.md[^)]*\)/, '');
    throw Object.assign(new Error(why), { exitCode: result.code });
  }

  const rounds = settle(dir, trial);
  const last = rounds.at(-1);
  if (isComplete(last)) {
    say(`round ${last.round} stored: the file has everything; paste-backs: ${countOf(rounds).pasteBacks}`);
    say(`next: node ${SCRIPT} --check "${dir}"`);
    return 0;
  }
  say(`round ${last.round} stored: ${last.errors > 0 ? `errors: ${last.errors}` : 'the file is valid, but lacks something the request asks for'}`);
  if (!countTrial([{ round: last.round + 1, errors: 0 }]).meetsBar) {
    say(`the trial misses the bar (${last.round} rounds): stop here. The format text or the catalog is corrected, then a new trial of `
      + 'this type starts');
    return 0;
  }
  say(`next: send the LLM this message, unchanged, in the same chat (${roundFile(dir, last.round, 'message.txt')}):`);
  say('');
  say(messageOf(dir, last).trimEnd());
  say('');
  say(`then: node ${SCRIPT} round "${dir}" <reply file>`);
  return 0;
}

// ---- --check --------------------------------------------------------------------------------------------------------

function recordProblems(dir, trial) {
  const problems = START_FILES.filter((name) => sha256Of(path.join(dir, name)) !== trial.files[name])
    .map((name) => `${name} SHA-256 differs from the one in trial.json`);
  const listed = Object.fromEntries([...readText(path.join(dir, 'pack-listing.txt')).matchAll(/^file (\S+) .*sha256=([0-9a-f]{64})\r?$/gm)]
    .map(([, name, hash]) => [name, hash]));
  const pack = path.join(dir, PACK);
  const found = Object.fromEntries(fs.readdirSync(pack, { recursive: true, withFileTypes: true }).filter((e) => e.isFile())
    .map((e) => path.join(e.parentPath, e.name)).map((file) => [path.relative(pack, file).replaceAll('\\', '/'), sha256Of(file)]));
  if (!isDeepStrictEqual(found, listed)) problems.push(`${PACK}/ does not hold exactly the files that pack-listing.txt lists`);
  if (readJson(path.join(pack, 'catalog.json')).snapshot?.sha256 !== trial.files['plugin-metadata.json']) {
    problems.push(`${PACK}/catalog.json is not from plugin-metadata.json`);
  }
  return problems;
}

/** What is wrong with a stored round, everything found again from its files. */
function roundProblems(dir, judged, trial) {
  const n = judged.round;
  const at = (name) => roundFile(dir, n, name);
  const reply = fs.readFileSync(at('reply.txt'));
  const demo = fs.readFileSync(at('demo.json'));
  const report = readJson(at('validation-report.json'));
  const kept = readJson(at('round.json'));
  const block = extractJsonBlock(reply);
  const message = fs.existsSync(at('message.txt')) ? readText(at('message.txt')) : null;
  return Object.entries({
    'reply.txt was changed': sha256(reply) !== kept.replySha256,
    'demo.json was changed': sha256(demo) !== kept.demoSha256,
    'demo.json is not the one json block of reply.txt': !block.ok || !demo.equals(block.bytes),
    'validation-report.json is about another file': report.demoFile?.sha256 !== sha256(demo),
    'validation-report.json is about another snapshot': report.snapshot?.sha256 !== trial.files['plugin-metadata.json'],
    'validation-report.json calls the file valid, and it is not': report.valid && judged.errors > 0,
    'report.txt is not the text of validation-report.json': app.renderReportText(report) !== readText(at('report.txt')),
    'message.txt is not the message for this file': message !== messageOf(dir, judged),
  }).filter(([, isWrong]) => isWrong).map(([text]) => `round ${n}: ${text}`);
}

function repliesProblems(dir, rounds, trial) {
  if (!isDeepStrictEqual(roundNames(dir).sort(), rounds.map((_, i) => String(i + 1)).sort())) return ['rounds/ does not hold rounds from 1 on'];
  const problems = rounds.flatMap((r) => roundProblems(dir, r, trial));
  if (!isDeepStrictEqual(trial.rounds, rounds)) problems.push('trial.json names other rounds than the stored ones');
  return problems;
}

function changesProblems(dir, { oldSnapshot }) {
  const { from, to } = readVersioned(path.join(dir, PACK, 'changes.json'), { version: 1, what: 'change report' });
  return Object.entries({
    'trial.json does not say whether the old snapshot is a real one or a changed copy': !['real', 'changed copy'].includes(oldSnapshot?.origin),
    'old-snapshot.json was changed': sha256Of(path.join(dir, 'old-snapshot.json')) !== oldSnapshot?.sha256,
    'changes.json is not made from old-snapshot.json': from.snapshotSha256 !== oldSnapshot?.sha256,
    'changes.json names the same plugin version twice': from.pluginVersion === to.pluginVersion,
  }).filter(([, isWrong]) => isWrong).map(([text]) => text);
}

function checkTrial(dir, { say }) {
  const trial = readTrial(dir);
  const { check, finish } = checkList(LANE, trial.type === UPDATE ? UPDATE_CHECKS : CHECKS, say);
  // A file that is missing or cannot be read fails the check that needs it.
  const judged = (id, problemsOf) => {
    let problems;
    try {
      problems = problemsOf();
    } catch (err) {
      problems = [errText(err)];
    }
    check(id, problems.length === 0, { problems });
  };
  let rounds;
  const roundsOf = () => {
    if (rounds !== undefined) return rounds;
    const context = contextOf(dir);
    const found = roundNumbers(dir).map((n) => judge(dir, n, trial, context));
    if (found.length === 0) throw new Error('no round is stored');
    rounds = found;
    return rounds;
  };

  judged('record', () => recordProblems(dir, trial));
  judged('request', () => wrongRequest(dir, trial));
  judged('replies', () => repliesProblems(dir, roundsOf(), trial));
  judged('bar', () => {
    const { firstValidRound, pasteBacks, meetsBar } = countOf(roundsOf());
    if (meetsBar) say(`paste-backs: ${pasteBacks}`);
    return meetsBar ? [] : [firstValidRound === null ? 'no file has everything' : `the first file that has everything is in round ${firstValidRound}`];
  });
  judged('file', () => {
    const { round: n, errors, lacking } = roundsOf().at(-1);
    return errors > 0 ? [`round ${n} has errors: ${errors}`] : lacking;
  });
  if (trial.type === UPDATE) judged('changes', () => changesProblems(dir, trial));

  const { pass, lastLine } = finish(null);
  say(lastLine);
  return pass ? 0 : 1;
}

// ---- the command line -----------------------------------------------------------------------------------------------

/** Resolves the exit code. The seams are for the tests; `run` stands for the application's command line. */
export async function main(argv, seams = {}) {
  const all = {
    say: console.log, today: localDate, busy: busyMachine, run: runApp, configuration: laneConfiguration, module: abs(MODULE), host: abs(HOST),
    trialsDir: abs(TRIALS_DIR), scratch: path.resolve(laneScratch('t22')), ...seams,
  };
  const [command, ...operands] = argv;
  try {
    if (command === 'start') return await start(operands, all);
    if (operands.some((operand) => operand.startsWith('--'))) refuse(USAGE);
    if (command === 'round' && operands.length === 2) return await round(path.resolve(operands[0]), operands[1], all);
    if (command === '--check' && operands.length === 1) return checkTrial(path.resolve(operands[0]), all);
    return refuse(USAGE);
  } catch (err) {
    const refused = err.exitCode === 2;
    all.say(`${LANE}: ${refused ? 'refused' : 'FAIL'}: ${errText(err)}`);
    return refused ? 2 : 1;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
