// acceptance.mjs -- lane A16 of Krate Demo Phase 16: the acceptance file to the final video with the application's own
// commands, and steps 1 to 9 of plan section 19.5 (specs/krate-demo-phase16 tasks.md T040, plan §2.1 and §3.12; spec FR-017
// to FR-024, SC-014, SC-015, SC-018). Run by the main loop on an unlocked, quiet desktop; never by an agent, never in a gate.
// Asks nothing, opens no socket, installs nothing. Nothing is resumed: each run starts again from its inputs.
//
// CLI: node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --voices <folder>
//      node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --judge
//
// Inputs of a run: the data file and what it names, the records of lanes B16 and V16 for its plugin, and the user's folder
// with the voice files, which is only listed and read. The folder's path is in no output line and in no file: `<voices>`
// stands in its place. import-voice is started in the folder with `--from .`, because it writes its arguments into the
// project's lock file.
//
// The run makes the finished project first. The regeneration checks then work in copies of it, one per change, so that a
// change that goes wrong fails its own check only. A failed command of the finished project ends the run; every check that
// was not made yet counts as failed.
//
// --judge starts nothing. It reads the answers in judgement.md and writes the verdict into result.json. Of the data file it
// reads the plugin's name only.
//
// Record: records/lane-a16-<plugin>/ with result.json (shape: tasks.md "Frozen record shapes"), judgement.md, frames/,
// trace.json, logs/ and the two system listings, which stay local. The project, its copies and all media stay in
// F:/tmp/krate-demo-phase16/<plugin>/lane-a16/, which lane U16 needs.
//
// Exit codes: 0 passed, only with --judge; 1 a check failed or the judgement is open; 2 usage or a failed precondition,
// nothing started or written.
import fs from 'node:fs';
import path from 'node:path';
import { performance } from 'node:perf_hooks';

import { APP_MODULES, collectFacts, evaluate, PLANNED, projectState } from './acceptance-checks.mjs';
import { framePair, judgementMarkdown, parseJudgement, verdictOf } from './acceptance-frames.mjs';
import {
  abs, APP_DIR, buildProblems, busyMachine, checkList, compareListings, errText, headCommit, hostProcesses, laneRecords, listing,
  loadApp, MAIN_TS, phaseBase, readAcceptanceData, readVersioned, redactor, runApp, runChild, SCRATCH_DIR, seedProblem, sha256File,
  writeJson,
} from './lane-common.mjs';
import { checkRecord, readTrial } from './trial-record.mjs';
import { visibleChanges } from './trial-rules.mjs';

export { collectFacts, evaluate, PLANNED, projectState } from './acceptance-checks.mjs';
export { framePair, judgementMarkdown, parseJudgement, verdictOf } from './acceptance-frames.mjs';

const app = await loadApp({
  ...APP_MODULES,
  'src/assembly/check.ts': ['checkVideo'],
  'src/assembly/deps.ts': ['nodeRenderFs'],
  'src/assembly/ffmpeg.ts': ['runTool'],
  'src/assembly/schemas.ts': ['requireAssembly'],
  'src/capture/ffmpeg-recorder.ts': ['locateTools'],
  'src/capture/seams.ts': ['createMediaProbe', 'productionSeams'],
  'src/capture/win32-query.ts': ['notificationState'],
  'src/host/clock.ts': ['systemClock'],
  'src/metadata/snapshot.ts': ['readSnapshot'],
  'src/narration/constants.ts': ['FREEZE_HOLD_MAX_MS', 'INPUT_FORMATS', 'VOICE_FIRST'],
  'src/narration/holds.ts': ['freezePoints'],
  'src/project/paths.ts': ['isInside'],
  'src/validator/catalog.ts': ['indexCatalog'],
  'src/validator/presentation-state.ts': ['indexSchema', 'visibleIn'],
  'src/validator/presentation-walk.ts': ['followView'],
  'src/validator/timeline.ts': ['releaseModel', 'resolveSegment'],
});

const LANE = 'lane-a16';
const SCRIPT = 'specs/krate-demo-phase16/evidence/acceptance.mjs';
const USAGE = `usage: node ${SCRIPT} <data file>.json --voices <folder> | <data file>.json --judge`;
const EVIDENCE = 'specs/krate-demo-phase16/evidence';
const HOST_RULES = 'apps/krate-demo/host/tests/host-source-rules.test.mjs';
const PACKAGE_JSON = 'apps/krate-demo/package.json';
const DEPENDENCY_MAPS = ['dependencies', 'devDependencies', 'optionalDependencies', 'peerDependencies'];
const ADDED_SILENCE_MS = 1000;
const SHOWN_LINES = 15; // of the output of a child that failed

/** Why the run ends before all of its checks. */
class Stopped extends Error {}

const inProject = (project, relative) => path.join(project, ...relative.split('/'));
const parseDemo = (bytes) => JSON.parse(new TextDecoder().decode(bytes)); // drops a byte order mark, as the validator does
const jsonText = (value) => `${JSON.stringify(value, null, 2)}\n`;
const namesIn = (dir) => (fs.existsSync(dir) ? fs.readdirSync(dir) : []);

const SEAMS = {
  say: console.log, repoRoot: abs('.'), scratch: SCRATCH_DIR,
  runApp, runChild, runTool: app.runTool, listing, compareListings, hosts: () => hostProcesses(),
  busy: busyMachine, desktop: () => app.notificationState(app.productionSeams.runTool, { ...process.env }),
  tools: () => app.locateTools({ ...process.env }, fs.existsSync), problems: buildProblems, voiceFirst: app.VOICE_FIRST,
};

// ---- preconditions ------------------------------------------------------------------------------------------------------

/** The run configuration's bytes. */
async function usableConfiguration(data, at) {
  const read = await app.readRunConfiguration(path.dirname(at(data.runConfiguration)));
  if (!read.ok) throw new Error(`the run configuration ${data.runConfiguration} is not usable: ${read.message}`);
  const problem = seedProblem(read.configuration);
  if (problem !== null) throw new Error(`${problem}, so the editor would look for an update on the network (${data.runConfiguration})`);
  return fs.readFileSync(at(data.runConfiguration));
}

// The record of an earlier lane for the data file's plugin.
function laneRecord(data, lane, name, at) {
  const file = `${laneRecords(data.plugin, lane)}/${name}`;
  const title = `lane ${lane.toUpperCase()}`;
  if (!fs.existsSync(at(file))) throw new Error(`run ${title} first (${file} is missing)`);
  const record = readVersioned(at(file), { what: `${title}'s record` });
  if (record.plugin !== data.plugin) throw new Error(`${title}'s record is about ${record.plugin}, the data file about ${data.plugin}`);
  return record;
}

function requireBuild(data, at, problems) {
  const record = laneRecord(data, 'b16', 'result.json', at);
  const found = problems(record);
  if (found.length > 0) throw new Error(`run lane B16 first (${found.join('; ')})`);
  if (record.binaries.host.path !== data.host || !record.binaries.plugin.path.startsWith(`${data.bundle}/`)) {
    throw new Error('lane B16 built another plugin or host than the data file names');
  }
}

// The trial's trial.json; `demoBytes` must be its last round's file.
function usableTrial(data, demoBytes, at) {
  const found = checkRecord(at(data.trialRecord));
  if (found.length > 0) throw new Error(`${data.trialRecord}: ${found.join('; ')}`);
  const trial = readTrial(at(data.trialRecord));
  if (trial.plugin !== data.plugin) throw new Error(`${data.trialRecord} is a trial of ${trial.plugin}, the data file is about ${data.plugin}`);
  const { round } = trial.rounds.at(-1);
  if (!fs.readFileSync(path.join(at(data.trialRecord), 'rounds', String(round), 'demo.json')).equals(demoBytes)) {
    throw new Error(`${data.demoFile} is not the demo.json of the last round of ${data.trialRecord}`);
  }
  return trial;
}

// The folder holds the files of lane V16's record, unchanged, and no other one import-voice would take or refuse. The lane's
// scratch folder is emptied, so no voice file may be in there.
function requireVoices(folder, { files }, { repoRoot, scratch }) {
  if (!fs.statSync(folder, { throwIfNoEntry: false })?.isDirectory()) throw new Error('no such folder with voice files');
  const real = fs.realpathSync.native(folder);
  for (const [root, what] of [[repoRoot, 'the repository'], [path.dirname(scratch), 'the temporary folder F:/tmp']]) {
    if (fs.existsSync(root) && app.isInside(fs.realpathSync.native(root), real)) {
      throw new Error(`the folder with the voice files is inside ${what}`);
    }
  }
  for (const { name, sha256 } of files) {
    const file = path.join(folder, name);
    if (!fs.existsSync(file)) throw new Error(`the voice file ${name} is missing`);
    if (sha256File(file) !== sha256) throw new Error(`the voice file ${name} is not the file lane V16 checked`);
  }
  for (const entry of fs.readdirSync(folder, { withFileTypes: true })) {
    const { name: stem, ext } = path.parse(entry.name);
    const matches = Object.hasOwn(app.INPUT_FORMATS, ext.toLowerCase()) || files.some((f) => f.narrationId === stem);
    if (!entry.isDirectory() && matches && !files.some((f) => f.name === entry.name)) {
      throw new Error(`the folder has the file ${entry.name}, which lane V16 did not check`);
    }
  }
}

/** The two changed demo files of the regeneration checks; throws when an edit changes nothing. */
function editedDemos(demo, { segmentEdit, narrationEdit }) {
  const segment = structuredClone(demo);
  const { segmentId, actionIndex, member, value } = segmentEdit;
  const action = segment.segments.find((s) => s.id === segmentId)?.actions[actionIndex];
  if (typeof action?.[member] !== 'number') throw new Error(`segmentEdit: action ${actionIndex} of segment ${segmentId} has no ${member}`);
  if (action[member] === value) throw new Error(`segmentEdit: the ${member} is ${value} already, so nothing would change`);
  action[member] = value;

  const text = structuredClone(demo);
  const entry = text.narration.find((n) => n.id === narrationEdit.narrationId);
  if (entry === undefined) throw new Error(`narrationEdit: the demo file has no narration ${narrationEdit.narrationId}`);
  if (entry.text === narrationEdit.text) throw new Error('narrationEdit: the text is the file\'s own, so nothing would change');
  entry.text = narrationEdit.text;
  return { segment, text };
}

/** All a run needs. Starts nothing but the queries of the machine's state, writes nothing, throws what does not hold. */
async function preconditions(dataFile, folder, seams) {
  const at = (relative) => path.join(seams.repoRoot, ...relative.split('/'));
  const data = readAcceptanceData(dataFile, { needsTrial: true });
  const configuration = await usableConfiguration(data, at);
  requireBuild(data, at, seams.problems);
  if (!fs.existsSync(at(data.sidecar))) throw new Error(`${data.sidecar} is missing`);
  const demoBytes = fs.readFileSync(at(data.demoFile));
  const trial = usableTrial(data, demoBytes, at);
  const demo = parseDemo(demoBytes);
  const edited = editedDemos(demo, data);

  const demoSha256 = sha256File(at(data.demoFile));
  const v16 = laneRecord(data, 'v16', 'record.json', at);
  if (v16.pass !== true) throw new Error('lane V16 did not pass');
  if (v16.demoSha256 !== demoSha256) throw new Error('lane V16\'s record is about another demo.json: run its check again');
  requireVoices(folder, v16, seams);

  const tools = seams.tools();
  if ('missing' in tools) throw new Error(tools.missing);
  const head = headCommit();
  const base = phaseBase();
  const state = await seams.desktop();
  if (state === 'QUNS_NOT_PRESENT') throw new Error('the desktop is locked');
  if (state === 'unknown') throw new Error('it is not known whether the desktop is unlocked: the query failed');
  const busy = seams.busy();
  if (busy) throw new Error(`the machine is busy: ${busy}`);
  return { at, data, configuration, demoBytes, demoSha256, demo, edited, trial, v16, tools, head, base };
}

// ---- parts of the run ---------------------------------------------------------------------------------------------------

/** The demo file with one parameter ID that the plugin does not have. */
function withUnknownParameter(demo) {
  const planted = structuredClone(demo);
  const action = planted.segments.flatMap((s) => s.actions).find((a) => a.parameterId !== undefined);
  action.parameterId = `${action.parameterId}_unknown`;
  return planted;
}

/** How much longer a segment's picture could be frozen (FREEZE_HOLD_MAX_MS at each place its recording has for it). */
function freezeMsLeft({ missingMs }, { capture, narrationTiming }) {
  const samples = app.freezePoints(narrationTiming?.holdPoints ?? []).map(({ marker }) =>
    (marker === null ? capture.content.endSample : capture.markers.find((m) => m.marker === marker).sample));
  return new Set(samples).size * app.FREEZE_HOLD_MAX_MS - missingMs;
}

/** The project as the importer takes it, read now. */
async function narrationProject(project) {
  const pm = await app.openProject(project);
  return { pm, demo: parseDemo(fs.readFileSync(path.join(project, 'demo.json'))), status: await pm.status() };
}
const readinessOf = async (project) => app.createNarrationImporter().readiness(await narrationProject(project));

/** checkVideo's message or null, and the length ffprobe gives. */
async function videoFacts(file, project, tools, runTool) {
  const job = { projectDir: project, tools, env: { ...process.env }, signal: new AbortController().signal, work: path.dirname(file) };
  const assembly = app.requireAssembly(fs.readFileSync(inProject(project, app.expectedPath('assembly-config', undefined)), 'utf8'));
  let problem = null;
  try {
    await app.checkVideo(path.basename(file), assembly, { ...job, run: runTool, clock: app.systemClock, fs: app.nodeRenderFs });
  } catch (err) {
    problem = errText(err);
  }
  const { stdout } = await runTool({ exe: tools.ffprobe, cwd: job.work, env: job.env, signal: job.signal,
    args: ['-v', 'error', '-show_entries', 'format=duration', '-of', 'json', path.basename(file)] }, app.systemClock);
  try {
    return { problem, durationMs: Math.round(Number(JSON.parse(stdout).format.duration) * 1000) };
  } catch (err) {
    return { problem: problem ?? `its length cannot be read: ${errText(err)}` };
  }
}

// ---- the run ------------------------------------------------------------------------------------------------------------

async function acceptance(dataFile, folder, seams) {
  const clean = redactor(folder, '<voices>');
  const print = (line) => seams.say(clean(line));
  let inputs;
  try {
    inputs = await preconditions(dataFile, folder, seams);
  } catch (err) {
    print(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  const { at, data, demo, edited, tools } = inputs;
  const records = at(laneRecords(data.plugin, 'a16'));
  const lane = path.join(seams.scratch, data.plugin, LANE);
  const project = path.join(lane, 'project');
  for (const dir of [records, lane]) {
    fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
    fs.mkdirSync(dir, { recursive: true });
  }

  const t0 = performance.now();
  const now = () => Math.round(performance.now() - t0);
  const commands = [];
  /**
   * One child process: `start(options)` starts it. `place` is `project`, `planted`, a copy's name or `check`. An exit code
   * other than `expected` prints the end of the output. One that ran into its hang guard has no exit code.
   */
  const child = async (place, command, args, start, { expected = 0, logged = true } = {}) => {
    const log = logged ? `logs/${String(commands.length + 1).padStart(2, '0')}-${place}-${command.replaceAll(' ', '-')}.log` : null;
    const startedMs = now();
    const end = await start({ clean, ...(logged ? { log: path.join(records, log) } : {}) });
    const exitCode = end.timedOut ? null : end.exitCode;
    commands.push({ place, command, args: clean(args), exitCode, timedOut: end.timedOut, startedMs, endedMs: now(), log });
    print(`  ${place}: ${command}: ${end.timedOut ? 'ran into its time limit' : `exit code ${exitCode}`}, ${(end.wallMs / 1000).toFixed(1)} s`);
    if (exitCode !== expected) {
      const lines = `${end.stdout}${end.stderr}`.split(/\r?\n/).filter((l) => l.trim() !== '');
      lines.slice(-SHOWN_LINES).forEach((line) => print(`    ${line}`));
    }
    return { exitCode, stdout: end.stdout };
  };
  const tool = (command, exe, args, options = {}, how = {}) =>
    child('check', command, args, (o) => seams.runChild(command, exe, args, { cwd: abs('.'), ...options, ...o }), how);
  const krateDemo = async (place, args, how) =>
    (await child(place, args[0], args, (o) => seams.runApp(args[0], args, o), how)).exitCode;
  // runApp always starts in the application's folder.
  const importVoice = async (place, dir, from, confirm = []) => {
    const args = ['import-voice', dir, '--from', '.', ...confirm];
    return (await child(place, args[0], args, (o) =>
      seams.runChild(args[0], process.execPath, [path.join(APP_DIR, MAIN_TS), ...args], { cwd: from, ...o }))).exitCode;
  };
  const required = async (...args) => {
    const exitCode = await krateDemo('project', args);
    if (exitCode !== 0) throw new Stopped(`${args[0]} ended with exit code ${exitCode}`);
    return exitCode;
  };

  const host = ['--host', at(data.host)];
  const demoFile = path.join(project, 'demo.json');
  const planted = jsonText(withUnknownParameter(demo));
  const ran = { regen: { voice: {}, text: {}, segment: {}, gate: {} } };
  const copies = {};
  let facts = null;
  let video = null;
  let frames = [];

  /** Lines 2 to 9 of plan section 2.1: the finished project and its video. Gives the changes a viewer can see. */
  const makeProject = async () => {
    const lint = ['tools/lint-demo-no-ai.js'];
    ran.noAi = {
      selfTest: (await tool('no-ai self-test', process.execPath, [...lint, '--self-test'])).exitCode,
      scripts: (await tool('no-ai', process.execPath, [...lint, '--root', EVIDENCE])).exitCode,
    };
    if (ran.noAi.selfTest !== 0 || ran.noAi.scripts !== 0) throw new Stopped('the "no AI inside" check has a hit or did not run');
    const shown = await tool('git show', 'git', ['show', `${inputs.base}:${PACKAGE_JSON}`]);
    const mapsOf = (text) => Object.fromEntries(Object.entries(JSON.parse(text)).filter(([name]) => DEPENDENCY_MAPS.includes(name)));
    if (shown.exitCode === 0) {
      ran.dependencies = { base: mapsOf(shown.stdout), now: mapsOf(fs.readFileSync(abs(PACKAGE_JSON), 'utf8')) };
    }

    ran.listings = { before: seams.listing(path.join(records, 'listing-before.json')) };
    ran.hosts = { before: seams.hosts() };

    await required('init', project, '--module', at(data.bundle));
    fs.writeFileSync(path.join(project, 'run-configuration.json'), inputs.configuration); // `metadata` starts the host with its seeds
    await required('metadata', project, ...host, '--sidecar', at(data.sidecar));
    const snapshot = app.readSnapshot(inProject(project, app.expectedPath('plugin-metadata', undefined)));
    const visible = visibleChanges(demo, snapshot, app);
    const count = new Set(visible.map((c) => c.parameterId)).size;
    if (count < 2) throw new Stopped(`${count} parameter${count === 1 ? '' : 's'} with a visible change left in the current build, 2 are needed`);

    const runsIn = () => namesIn(inProject(project, 'execution/runs'));
    const from = { runs: runsIn(), hosts: seams.hosts() };
    fs.writeFileSync(demoFile, planted);
    ran.planted = {
      validate: await krateDemo('planted', ['validate', project], { expected: 1 }),
      run: await krateDemo('planted', ['run', project, ...host], { expected: 1 }),
      export: await krateDemo('planted', ['export', project], { expected: 1 }),
    };
    ran.planted.runs = runsIn().filter((name) => !from.runs.includes(name));
    ran.planted.hosts = seams.hosts().filter((name) => !from.hosts.includes(name));

    fs.writeFileSync(demoFile, inputs.demoBytes);
    ran.restored = { validate: await required('validate', project) };
    fs.mkdirSync(path.join(lane, 'pack'));
    await required('export-pack', project, '--out', path.join(lane, 'pack'));
    await required('narration-script', project, '--out', path.join(lane, 'script'));

    const voice = async () => {
      const exitCode = await importVoice('project', project, folder);
      if (exitCode !== 0) throw new Stopped(`import-voice ended with exit code ${exitCode}`);
    };
    const record = async () => {
      ran.restored.run = await required('run', project, ...host);
    };
    for (const step of seams.voiceFirst ? [voice, record] : [record, voice]) await step();

    await required('status', project);
    const { segments } = await readinessOf(project);
    for (const { segmentId } of segments.filter((s) => s.result === 'needs_rerecording')) {
      await required('run', project, ...host, '--segment', segmentId);
    }

    await required('preview', project);
    ran.previewBytes = fs.statSync(inProject(project, 'render/preview.mp4'), { throwIfNoEntry: false })?.size ?? 0;
    await required('export', project);
    await required('status', project);
    const file = inProject(project, app.expectedPath('final-video', undefined));
    video = { file, ...await app.hashFile(file) };
    ran.commands = commands.filter((c) => c.place === 'project');
    return visible;
  };

  const collect = async () => {
    ran.video = await videoFacts(video.file, project, tools, seams.runTool);
    ran.hostRules = (await tool('host source rules', process.execPath, ['--test', HOST_RULES])).exitCode;
    const traceFile = path.join(records, 'trace.json');
    writeJson(traceFile, clean((await app.openProject(project)).trace({ kind: 'final-video' })));
    facts = await collectFacts(project, {
      data, demoSha256: inputs.demoSha256, runConfigurationSha256: sha256File(at(data.runConfiguration)), trial: inputs.trial,
      v16: inputs.v16, bundleSha256: app.bundleSha256(at(data.bundle)), hostSha256: sha256File(at(data.host)),
      scriptDir: path.join(lane, 'script'), traceFile,
    }, app);
  };

  /** One entry of result.json's frames: the first two parameters that change visibly, a pair each. */
  const makeFrames = async (visible) => {
    fs.mkdirSync(path.join(records, 'frames'));
    // The application's probe through the lane's own runner. No log: its output is one line per frame.
    const probe = app.createMediaProbe(async (exe, args) => {
      const { exitCode, stdout } = await tool('frame times', exe, args, {}, { logged: false });
      return { status: exitCode, stdout, stderr: '' };
    }, tools.ffprobe, { ...process.env });
    const changes = visible.filter((c, i) => visible.findIndex((o) => o.parameterId === c.parameterId) === i).slice(0, 2);
    for (const [i, change] of changes.entries()) {
      const { segmentId, parameterId } = change;
      const recording = inProject(project, app.expectedPath('screen-recording', segmentId));
      const extract = async (name, index, ms, value) => {
        const file = `frames/pair-${i + 1}-${name}.png`;
        const target = path.join(records, file);
        const { exitCode } = await tool('frame', tools.ffmpeg, ['-nostdin', '-v', 'error', '-i', recording,
          '-vf', `select=eq(n\\,${index})`, '-frames:v', '1', target]);
        if (exitCode !== 0 || !fs.existsSync(target)) throw new Error(`FFmpeg made no picture of frame ${index}`);
        return { file, sha256: sha256File(target), index, ms, value };
      };
      try {
        const { log, problem: unreadable } = facts.segments.find((s) => s.id === segmentId);
        if (log === null) throw new Error(unreadable);
        const pair = framePair(log, change, await probe.frameTimesMs(recording));
        if (pair.problem !== undefined) throw new Error(pair.problem);
        frames.push({ parameterId, segmentId, before: await extract('before', pair.beforeIndex, pair.beforeMs, change.before),
          after: await extract('after', pair.afterIndex, pair.afterMs, change.after) });
      } catch (err) {
        frames.push({ parameterId, segmentId, problem: errText(err) });
      }
    }
    ran.frames = frames;
    fs.writeFileSync(path.join(records, 'judgement.md'), clean(judgementMarkdown(frames.filter((f) => f.problem === undefined))));
  };

  /**
   * One regeneration check in a copy of its own: `steps(copy, place, done)` makes the change and its commands and calls
   * `done(member, exitCode)` for each, which is false after a failure. `export` follows only when all segments fit.
   */
  const regenerate = async (name, steps) => {
    const place = `copy-${name}`;
    const codes = ran.regen[name];
    const done = (member, exitCode) => {
      codes[member] = exitCode;
      return exitCode === 0;
    };
    try {
      const copy = path.join(lane, place);
      await fs.promises.cp(project, copy, { recursive: true });
      const from = await projectState(copy, app);
      const isDone = await steps(copy, place, done);
      const readiness = await readinessOf(copy);
      if (isDone && readiness.segments.every((s) => s.result === 'fits')) done('export', await krateDemo(place, ['export', copy]));
      copies[name] = { before: from, after: await projectState(copy, app), readiness };
    } catch (err) {
      print(`  ${place}: ${errText(err)}`); // its facts are missing, so its check fails
    }
  };

  const replacedVoice = async (copy, place, done) => {
    const { items } = await app.createNarrationImporter().fit(await narrationProject(copy));
    const left = items.filter((item) => item.kind === 'segment')
      .map((item) => ({ item, ms: freezeMsLeft(item, facts.segments.find((s) => s.id === item.segmentId).log) }));
    const { item } = left.reduce((best, one) => (one.ms > best.ms ? one : best));
    const { narrationId, name } = inputs.v16.files.find((f) => f.narrationId === item.narration.narrationSegmentId);
    const replacement = path.join(lane, 'replacement');
    fs.mkdirSync(replacement);
    const { exitCode } = await tool('replacement voice', tools.ffmpeg, ['-nostdin', '-v', 'error', '-protocol_whitelist', 'file,pipe',
      '-i', name, '-map', '0:a:0', '-af', `apad=pad_dur=${ADDED_SILENCE_MS}ms`, '-c:a', 'pcm_f32le',
      path.join(replacement, `${narrationId}.wav`)], { cwd: folder });
    if (exitCode !== 0) throw new Error('FFmpeg made no replacement voice');
    return done('importVoice', await importVoice(place, copy, replacement));
  };
  const changedText = async (copy, place, done) => {
    fs.writeFileSync(path.join(copy, 'demo.json'), jsonText(edited.text));
    return done('validate', await krateDemo(place, ['validate', copy]))
      && done('importVoice', await importVoice(place, copy, folder, ['--confirm-text', data.narrationEdit.narrationId]));
  };
  const changedSegment = async (copy, place, done) => {
    fs.writeFileSync(path.join(copy, 'demo.json'), jsonText(edited.segment));
    return done('run', await krateDemo(place, ['run', copy, ...host, '--segment', data.segmentEdit.segmentId]));
  };
  const gateInCopy = async () => {
    const copy = path.join(lane, 'copy-gate');
    await fs.promises.cp(project, copy, { recursive: true });
    fs.writeFileSync(path.join(copy, 'demo.json'), planted);
    ran.regen.gate.planted = await krateDemo('copy-gate', ['export', copy], { expected: 1 });
    fs.writeFileSync(path.join(copy, 'demo.json'), inputs.demoBytes);
    ran.regen.gate.restored = await krateDemo('copy-gate', ['export', copy]);
  };

  let stopped = null;
  try {
    const visible = await makeProject();
    await collect();
    await makeFrames(visible);
    // The finished project is not written to from here on (DS9).
    await regenerate('voice', replacedVoice);
    await regenerate('text', changedText);
    await regenerate('segment', changedSegment);
    await gateInCopy();

    const { before } = ran.listings;
    const after = seams.listing(path.join(records, 'listing-after.json'));
    const unread = [before, after].filter((l) => l.code !== 0);
    ran.listings = unread.length === 0 ? seams.compareListings(before.file, after.file)
      : { identical: false, lines: unread.map((l) => `no listing: ${l.error ?? `exit code ${l.code}`}`) };
  } catch (err) {
    stopped = errText(err);
    print(`stopped: ${stopped}`);
  }
  try {
    const left = ran.hosts === undefined ? [] : seams.hosts();
    if (ran.hosts !== undefined) ran.hosts.after = left;
    for (const name of left.filter((n) => !ran.hosts.before.includes(n))) {
      print(`host process ${name} is still running; this script does not end it`);
    }
  } catch (err) {
    print(errText(err)); // no list of processes: `cleanup` fails
  }

  const { check, finish } = checkList(LANE, PLANNED, print);
  // After a stop no fact of the project counts, not even one that could still be read.
  for (const { id, pass, detail } of evaluate({ project: stopped === null ? facts : null, copies, ran })) {
    check(id, pass, pass || stopped === null ? detail : { stopped, ...detail });
  }
  const { checks: made, lastLine } = finish(stopped);
  const checks = made.map(({ id, pass, detail }) => ({ id, pass, detail }));
  const verdict = verdictOf({ checks, frames }, null);
  writeJson(path.join(records, 'result.json'), clean({
    schemaVersion: 1, lane: 'a16', plugin: data.plugin, head: inputs.head, demoSha256: inputs.demoSha256, verdict, pass: false, checks,
    video, frames, commands, trace: 'trace.json',
  }));
  print(`record ${laneRecords(data.plugin, 'a16')}`);
  print(verdict === 'failed' ? lastLine : `${LANE}: pending-judgement: ${checks.length}/${checks.length} checks passed; `
    + `answer the questions in ${laneRecords(data.plugin, 'a16')}/judgement.md, then run --judge`);
  return 1;
}

// ---- the judgement ------------------------------------------------------------------------------------------------------

function judge(dataFile, { say, repoRoot }) {
  let dir;
  let record;
  try {
    const { plugin } = readAcceptanceData(dataFile, { needsTrial: false });
    dir = path.join(repoRoot, laneRecords(plugin, 'a16'));
    const file = path.join(dir, 'result.json');
    if (!fs.existsSync(file)) throw new Error(`run lane A16 first (${laneRecords(plugin, 'a16')}/result.json is missing)`);
    record = readVersioned(file, { what: 'lane A16\'s record' });
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  let judgement = null;
  try {
    for (const { file, sha256 } of record.frames.flatMap((f) => (f.problem === undefined ? [f.before, f.after] : []))) {
      if (!fs.existsSync(path.join(dir, file))) throw new Error(`${file} is missing`);
      if (sha256File(path.join(dir, file)) !== sha256) throw new Error(`${file} changed since the run`);
    }
    judgement = parseJudgement(fs.readFileSync(path.join(dir, 'judgement.md'), 'utf8'));
  } catch (err) {
    say(`no judgement: ${errText(err)}`);
  }
  const verdict = verdictOf(record, judgement);
  writeJson(path.join(dir, 'result.json'), { ...record, verdict, pass: verdict === 'passed' });

  const failed = record.checks.filter((c) => c.pass !== true).map((c) => c.id);
  const count = `${record.checks.length - failed.length}/${record.checks.length} checks`;
  say(verdict === 'passed' ? `${LANE}: PASS ${count}`
    : verdict === 'failed' ? `${LANE}: FAIL ${failed.length > 0 ? failed.join(', ') : 's4.frames: an answer is no'} (${count} passed)`
      : `${LANE}: pending-judgement: ${count} passed; not every question about the frames is answered yes or no`);
  return verdict === 'passed' ? 0 : 1;
}

/** Resolves the exit code. The seams are for the tests: see SEAMS; repository-relative paths start at `repoRoot`. */
export async function main(argv, seams = {}) {
  const used = { ...SEAMS, ...seams };
  const [dataFile, option, folder] = argv;
  const judges = option === '--judge' && argv.length === 2;
  const runs = option === '--voices' && argv.length === 3;
  // An argument in the wrong place could be the user's folder, so the line repeats none.
  if (!(judges || runs) || !/\.json$/i.test(dataFile)) {
    used.say(`${LANE}: refused: ${USAGE}`);
    return 2;
  }
  return judges ? judge(dataFile, used) : acceptance(dataFile, path.resolve(folder), used);
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
