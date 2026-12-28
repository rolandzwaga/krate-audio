// lane-l22.mjs -- lane L22: a real talk-then-listen recording of Profundum with voice files, and whether the first note after
// each narration wait starts at least 300 ms after the voice (specs/krate-demo-phase22 tasks.md T060; plan sections 6 and 10;
// spec SC-029). Run by the main loop on the user's desktop; never by an agent, never in a gate. Reads no stdin, asks nothing,
// opens no socket, installs nothing.
//
// CLI: node specs/krate-demo-phase22/evidence/lane-l22.mjs prepare
//      node specs/krate-demo-phase22/evidence/lane-l22.mjs run --voices <folder>
//      node specs/krate-demo-phase22/evidence/lane-l22.mjs judge
//
// What the user does first: before `run`, puts one voice file for each narration entry into a folder outside the repository
// (`prepare` prints the names and texts), unlocks the desktop, turns notifications off, and leaves mouse and keyboard alone
// until the last line. After it, watches the video and says whether the pace is right.
//
// prepare: after lane B22. Makes the project F:/tmp/krate-demo-phase22/lane-l22/project (`init`, the lanes' run configuration
//   with its seed, `metadata`), puts type-feature_deep_dive.json into it as demo.json, validates it and writes the narration
//   script beside it. Never replaces a project: lane E22 may need it. Delete its folder to start over.
// run: imports the voice files, records, exports and measures. Can be repeated on the same project. The voice folder is only
//   listed and read; its path is in no output line and in no file, `<voices>` stands in its place.
// judge: starts nothing. Reads the user's answer, which the main loop writes into answers.json: "pace" is "yes" or "no", and
//   "reason" says why for a no.
//
// The measure: the time of the first note comes from the execution log and is carried into the finished video by the
// assembly's plugin parts, which hold every freeze of the picture. The voice starts where the assembly's subtitles say and is
// as long as the log says. Only the first narration wait of a segment counts, as in the application: a note after a later one
// is later still.
//
// Record: records/lane-l22/ with result.json, answers.json, one log per command, and measured/ (the execution logs and the
// assembly). The project and all media stay in the scratch folder.
//
// Exit codes: 0 passed; 1 a check failed or the judgement is open (the last line says which); 2 usage or a failed
// precondition, nothing started or written.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  abs, APP_DIR, busyMachine, checkInstallsOff, checkList, errText, headCommit, hostProcesses, laneConfiguration, laneRecords,
  laneScratch, loadApp, MAIN_TS, makeLaneProject, PHASE_TREE, readVersioned, redactor, runApp, runChild, sha256File, writeJson,
} from './lane-common.mjs';

const {
  expectedPath, INPUT_FORMATS, isInside, locateTools, notificationState, productionSeams, readExecutionLog, requireAssembly,
} = await loadApp({
  'src/assembly/schemas.ts': ['requireAssembly'],
  'src/capture/ffmpeg-recorder.ts': ['locateTools'],
  'src/capture/seams.ts': ['productionSeams'],
  'src/capture/win32-query.ts': ['notificationState'],
  'src/engine/execution-log.ts': ['readExecutionLog'],
  'src/narration/constants.ts': ['INPUT_FORMATS'],
  'src/project/kinds.ts': ['expectedPath'],
  'src/project/paths.ts': ['isInside'],
});

const LANE = 'lane-l22';
const SCRIPT = 'specs/krate-demo-phase22/evidence/lane-l22.mjs';
const USAGE = `usage: node ${SCRIPT} prepare | run --voices <folder> | judge`;
const EXAMPLE = 'apps/krate-demo/authoring/examples/profundum/type-feature_deep_dive.json';
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const HOST = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const BUNDLE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`; // by explicit path, never a system folder

const MIN_GAP_MS = 300; // SC-029
const MIN_WAITS = 3; // FR-007
const NOTE_ACTIONS = ['play_note', 'play_chord', 'play_events', 'play_pattern'];

const CLEANUP = { cleanup: 'no host process is left' };
const PREPARE_CHECKS = {
  project: 'a project with the run configuration and the metadata of the built plugin',
  demo: 'the example is valid in it',
  script: 'the narration script was written',
  waits: `at least ${MIN_WAITS} segments have a narration wait, and a note follows each`,
  ...CLEANUP,
};
const RUN_CHECKS = {
  'import-voice': 'the voice files were imported',
  run: 'every segment was recorded',
  timing: 'every segment was recorded with the timing of its voice, none with a misfit',
  export: 'the video was made',
  note: 'a note follows the narration wait in every segment that has one',
  gap: `each of these notes starts at least ${MIN_GAP_MS} ms after the voice's end`,
  ...CLEANUP,
};
const PACE_CHECK = { pace: 'the user says that the pace is right' };
const QUESTION = 'Is the pace right? The voice describes a function, then the synth plays alone, then the next part starts.';

// ---- the measure --------------------------------------------------------------------------------------------------------

const waitIndexOf = (actions) => actions.findIndex((a) => a.type === 'wait' && a.untilNarrationEnds === true);
// 0.1 ms is coarser than the rounding to samples on both sides, and finer than the 1 ms that must be told apart.
const rounded = (ms) => Math.round(ms * 10) / 10;

/** Why a segment's recording did not follow its voice; [] when all did. `logs` holds the execution logs by segment ID. */
export function timingProblems(demo, logs) {
  return demo.segments.flatMap(({ id }) => {
    const timing = logs.get(id).narrationTiming;
    return timing?.source === 'voice' ? [] : [`${id}: recorded with the file's timing (${timing?.reason ?? 'the log says nothing about a voice'})`];
  });
}

/**
 * The first note after the narration wait of each segment that has one: a row with its time and that of the voice's end, in
 * ms of the finished video. `withoutNote` names the segments whose wait no note follows, `tooEarly` says what is wrong with
 * the time of a note. `assembly` is that of the export.
 */
export function measureNotes(demo, logs, assembly) {
  const rows = [];
  const withoutNote = [];
  const tooEarly = [];
  for (const { id, actions, narrationSegmentId } of demo.segments) {
    const waitAction = waitIndexOf(actions);
    if (waitAction === -1) continue;
    const row = { segmentId: id, waitAction, voiceEndMs: null, noteMs: null, gapMs: null };
    rows.push(row);

    const log = logs.get(id);
    const notes = log.actions.filter((a) => Number(a.path.split('/')[4]) > waitAction)
      .flatMap((a) => a.midi ?? []).filter((e) => e.type === 'noteOn').map((e) => e.sample);
    if (notes.length === 0) {
      withoutNote.push(id);
      continue;
    }

    // From the recording into the mix. A freeze ends one part and starts the next at the same source sample.
    const source = log.capture.content.startSample + Math.min(...notes);
    const parts = assembly.audio.plugin.filter((p) => p.file === expectedPath('plugin-audio', id));
    const part = parts.find((p) => p.fromSample <= source && source < p.toSample);
    const cues = assembly.cues.filter((c) => c.narrationSegmentId === narrationSegmentId);
    const voiceMs = log.narrationTiming?.voiceDurationMs;
    if (part === undefined || cues.length === 0 || voiceMs === undefined) {
      tooEarly.push(`${id}: ${part === undefined ? 'its first note' : 'its voice'} is not in the ${voiceMs === undefined ? 'log' : 'assembly'}`);
      continue;
    }
    const { audioRate } = assembly.format;
    const noteMs = (part.atSample * 1000) / audioRate + ((source - part.fromSample) * 1000) / part.sourceRate;

    // The voice starts with its segment. The subtitle has that time in whole ms, the segment's first part to the sample,
    // unless the picture freezes at the very start.
    const firstPartMs = (parts[0].atSample * 1000) / audioRate;
    const voiceEndMs = (Math.abs(firstPartMs - cues[0].startMs) <= 1 ? firstPartMs : cues[0].startMs) + voiceMs;
    if (Math.abs(voiceEndMs - cues.at(-1).endMs) > 1) {
      tooEarly.push(`${id}: the assembly has another voice than the recording was made for`);
      continue;
    }

    Object.assign(row, { voiceEndMs: rounded(voiceEndMs), noteMs: rounded(noteMs), gapMs: rounded(noteMs - voiceEndMs) });
    if (row.gapMs < MIN_GAP_MS) tooEarly.push(`${id}: the first note starts ${row.gapMs} ms after the voice's end`);
  }
  return { rows, withoutNote, tooEarly };
}

// ---- preconditions ------------------------------------------------------------------------------------------------------

// What both commands that start the host need. Throws what does not hold; starts nothing but queries of the machine's state.
function requireMachine({ at, hosts, busy }) {
  checkInstallsOff(at(`${PHASE_TREE}/CMakeCache.txt`));
  for (const file of [HOST, BUNDLE]) if (!fs.existsSync(abs(at(file)))) throw new Error(`${file} is missing: run lane B22 first`);
  const running = hosts();
  if (running.length > 0) throw new Error(`a demo host process runs: ${running.join(', ')}`);
  const why = busy();
  if (why) throw new Error(`the machine is busy: ${why}`);
}

// One voice file for each narration entry, in a folder outside the repository. The messages do not name the folder.
function requireVoices(folder, demo, at) {
  if (!fs.statSync(folder, { throwIfNoEntry: false })?.isDirectory()) throw new Error('no such folder with voice files');
  if (isInside(fs.realpathSync.native(abs(at('.'))), fs.realpathSync.native(folder))) {
    throw new Error('the folder with the voice files is inside the repository');
  }
  const names = fs.readdirSync(folder).map((name) => path.parse(name));
  for (const { id } of demo.narration) {
    const count = names.filter(({ name, ext }) => name === id && Object.hasOwn(INPUT_FORMATS, ext.toLowerCase())).length;
    if (count !== 1) throw new Error(`${count === 0 ? 'no' : 'more than one'} voice file for ${id}`);
  }
}

/** The demo file. Throws what does not hold. */
async function requireRunnable(folder, project, seams) {
  const { at, desktop, tools } = seams;
  if (!fs.existsSync(path.join(project, 'project.json'))) throw new Error('there is no project: run `prepare` first');
  await laneConfiguration(project); // again: `run` opens the real editor
  const bytes = fs.readFileSync(abs(at(EXAMPLE)));
  if (!fs.readFileSync(path.join(project, 'demo.json')).equals(bytes)) {
    throw new Error(`the project's demo.json is not ${EXAMPLE}: delete the project's folder and run \`prepare\` again`);
  }
  const demo = JSON.parse(bytes.toString('utf8'));
  requireVoices(folder, demo, at);
  const found = tools();
  if ('missing' in found) throw new Error(found.missing);
  requireMachine(seams);
  const state = await desktop();
  if (state === 'QUNS_NOT_PRESENT') throw new Error('the desktop is locked');
  if (state === 'unknown') throw new Error('it is not known whether the desktop is unlocked: the query failed');
  return demo;
}

// ---- the commands -------------------------------------------------------------------------------------------------------

const succeeded = ({ exitCode, timedOut }) => exitCode === 0 && !timedOut;
const endOf = ({ exitCode, timedOut, stderr }) => ({ exitCode, timedOut, stderr });

/** Runs `steps`, then the check for a host that is left; gives what `finish` of the list gives. */
async function runSteps({ check, finish }, steps, hosts) {
  let stopped = null;
  try {
    await steps();
  } catch (err) {
    stopped = errText(err);
  }
  try {
    const left = hosts();
    check('cleanup', left.length === 0, left);
  } catch (err) {
    check('cleanup', false, errText(err));
  }
  return finish(stopped);
}

async function prepare(seams) {
  const { at, scratch, records, hosts, app, say } = seams;
  const project = path.join(abs(scratch), 'project');
  let configuration;
  let bytes;
  try {
    if (fs.existsSync(project)) {
      throw new Error(`the project exists already: ${project}. \`run\` can be repeated on it; delete it to start over`);
    }
    for (const file of [EXAMPLE, SIDECAR]) if (!fs.existsSync(abs(at(file)))) throw new Error(`${file} is missing`);
    bytes = fs.readFileSync(abs(at(EXAMPLE)));
    configuration = await laneConfiguration();
    requireMachine(seams);
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const list = checkList(LANE, PREPARE_CHECKS, say);
  const { check } = list;
  const clean = redactor(os.homedir(), '<home>');
  const command = (label, args) => app(label, args, { log: `${records}/prepare-${args[0]}.log`, clean });
  const demo = JSON.parse(bytes.toString('utf8'));
  const script = path.join(abs(scratch), 'script');

  const { pass, lastLine } = await runSteps(list, async () => {
    try {
      await makeLaneProject(project, { module: at(BUNDLE), host: at(HOST), sidecar: at(SIDECAR), configuration }, command);
    } catch (err) {
      check('project', false, errText(err));
      return;
    }
    check('project', true);
    fs.writeFileSync(path.join(project, 'demo.json'), bytes);
    const validated = await command('krate-demo validate', ['validate', project]);
    if (!check('demo', succeeded(validated), { ...endOf(validated), stdout: validated.stdout })) return;
    const written = await command('krate-demo narration-script', ['narration-script', project, '--out', script]);
    check('script', succeeded(written), endOf(written));

    const waits = demo.segments.filter(({ actions }) => waitIndexOf(actions) !== -1);
    const withoutNote = waits.filter(({ actions }) => !actions.slice(waitIndexOf(actions) + 1)
      .some((a) => a.type === 'midi' && NOTE_ACTIONS.includes(a.action))).map(({ id }) => id);
    check('waits', waits.length >= MIN_WAITS && withoutNote.length === 0, { waits: waits.length, withoutNote });
  }, hosts);

  if (pass) {
    say(`\nproject ${project}\nnarration script ${script}\nThe voice files, one for each entry (${Object.keys(INPUT_FORMATS).join(', ')}):`);
    for (const { id, text } of demo.narration) say(`  ${id}.wav: ${text}`);
    say(`then: node ${SCRIPT} run --voices <folder>\n`);
  } else {
    // Made by this call, so that `prepare` can be started again.
    fs.rmSync(project, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }
  say(lastLine);
  return pass ? 0 : 1;
}

async function run(given, seams) {
  const { at, scratch, records, hosts, app, child, head, say } = seams;
  const folder = path.resolve(given);
  const withoutVoices = redactor(folder, '<voices>');
  const withoutHome = redactor(os.homedir(), '<home>');
  const clean = (value) => withoutHome(withoutVoices(value)); // the voice folder first: it can be inside the other one
  const print = (line) => say(clean(line));

  const project = path.join(abs(scratch), 'project');
  let demo;
  let result;
  try {
    demo = await requireRunnable(folder, project, seams);
    result = { schemaVersion: 1, lane: 'l22', head: head(), startedAt: new Date().toISOString(), demoSha256: sha256File(at(EXAMPLE)),
      minGapMs: MIN_GAP_MS, pass: false, checks: [], segments: [], video: null, commands: [] };
  } catch (err) {
    print(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  // An answer belongs to one video.
  for (const name of ['result.json', 'answers.json', 'measured']) {
    fs.rmSync(abs(`${records}/${name}`), { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }

  const list = checkList(LANE, RUN_CHECKS, print);
  const { check } = list;
  const inProject = (kind, key) => path.join(project, ...expectedPath(kind, key).split('/'));
  /** One command of the application, whose check has its name. */
  const command = async (name, start) => {
    const end = await start({ log: `${records}/${name}.log`, clean });
    result.commands.push({ command: name, exitCode: end.exitCode, timedOut: end.timedOut, wallMs: end.wallMs });
    return check(name, succeeded(end), endOf(end));
  };

  const { checks, pass, lastLine } = await runSteps(list, async () => {
    // Started in the user's folder, because import-voice writes its arguments into the project's lock file.
    const imports = ['import-voice', project, '--from', '.'];
    if (!await command('import-voice', (options) =>
      child(imports[0], process.execPath, [path.join(APP_DIR, MAIN_TS), ...imports], { cwd: folder, ...options }))) return;
    if (!await command('run', (options) => app('krate-demo run', ['run', project, '--host', abs(at(HOST))], options))) return;

    const logs = new Map(demo.segments.map(({ id }) => [id, readExecutionLog(fs.readFileSync(inProject('execution-log', id), 'utf8'))]));
    for (const [id, log] of logs) writeJson(`${records}/measured/${id}.execution-log.json`, clean(log));
    const misfits = timingProblems(demo, logs); // before the export, which refuses a segment that does not fit
    check('timing', misfits.length === 0, misfits);

    if (!await command('export', (options) => app('krate-demo export', ['export', project], options))) return;
    const assembly = requireAssembly(fs.readFileSync(inProject('assembly-config', undefined), 'utf8'));
    writeJson(`${records}/measured/assembly.json`, clean(assembly));
    const { rows, withoutNote, tooEarly } = measureNotes(demo, logs, assembly);
    result.segments = rows;
    for (const r of rows) print(`  ${r.segmentId}: voice ends at ${r.voiceEndMs} ms, first note at ${r.noteMs} ms, ${r.gapMs} ms later`);
    check('note', rows.length > 0 && withoutNote.length === 0, { segments: rows.length, withoutNote });
    check('gap', rows.length > 0 && tooEarly.length === 0, tooEarly);
    const video = inProject('final-video', undefined);
    result.video = { file: video, sha256: sha256File(video) };
  }, hosts);

  result.checks = checks.map(({ id, pass: passed, detail }) => ({ id, pass: passed, detail }));
  writeJson(`${records}/result.json`, clean(result));
  print(`record ${records}/result.json`);
  if (pass) {
    writeJson(`${records}/answers.json`, { schemaVersion: 1, videoSha256: result.video.sha256, question: QUESTION, pace: null, reason: null });
    print(`\nWatch ${result.video.file} with sound. ${QUESTION}`);
    print(`Write "pace": "yes" or "no", with a "reason" for a no, into ${records}/answers.json.\nthen: node ${SCRIPT} judge\n`);
  }
  print(pass ? `${LANE}: pending-judgement: ${checks.length}/${checks.length} checks passed; pace is open` : lastLine);
  return 1;
}

/** Why the user's answer does not pass the video with this hash; null when it does. */
function paceProblem(file, videoSha256) {
  try {
    const { videoSha256: seen, pace, reason } = readVersioned(file, { what: 'the user\'s answer' });
    if (seen !== videoSha256) return `${file} is about another video`;
    if (pace === 'yes') return null;
    return pace === 'no' ? `the user says no: ${reason ?? 'no reason given'}` : `${file}: "pace" is neither "yes" nor "no", so it is open`;
  } catch (err) {
    return errText(err);
  }
}

function judge({ records, say }) {
  const file = `${records}/result.json`;
  let result;
  try {
    if (!fs.existsSync(abs(file))) throw new Error(`there is no recording to judge: start \`run\` first (${file} is missing)`);
    result = readVersioned(file, { what: 'lane L22\'s record' });
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  const { check, finish } = checkList(LANE, { ...RUN_CHECKS, ...PACE_CHECK }, say);
  for (const { id, pass, detail } of result.checks) if (id !== 'pace') check(id, pass === true, detail);
  const problem = paceProblem(`${records}/answers.json`, result.video?.sha256);
  check('pace', problem === null, problem);
  const { checks, pass, lastLine } = finish(null);
  writeJson(file, { ...result, pass, checks: checks.map(({ id, pass: passed, detail }) => ({ id, pass: passed, detail })) });
  say(lastLine);
  return pass ? 0 : 1;
}

/** The lane; gives the exit code. The seams are for the tests; `repo` is where a repository-relative path starts. */
export async function main(argv, {
  repo = '', scratch = laneScratch('l22'), say = console.log, head = headCommit, hosts = () => hostProcesses(), busy = busyMachine,
  desktop = () => notificationState(productionSeams.runTool, { ...process.env }),
  tools = () => locateTools({ ...process.env }, fs.existsSync), app = runApp, child = runChild,
} = {}) {
  const at = (p) => path.posix.join(repo, p);
  const seams = { at, scratch, records: at(laneRecords('l22')), say, head, hosts, busy, desktop, tools, app, child };
  const [command, option, folder] = argv;
  if (command === 'prepare' && argv.length === 1) return prepare(seams);
  if (command === 'run' && option === '--voices' && argv.length === 3) return run(folder, seams);
  if (command === 'judge' && argv.length === 1) return judge(seams);
  // An argument in the wrong place could be the user's folder, so the line repeats none.
  say(`${LANE}: refused: ${USAGE}`);
  return 2;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
