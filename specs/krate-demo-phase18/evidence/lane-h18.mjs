// lane-h18.mjs -- lane H18 of Krate Demo Phase 18: the hand-written demonstration to the final video with the application's
// own commands, the checks of that video, and the judgement of its frames (specs/krate-demo-phase18 tasks.md T028, plan 3.9;
// spec FR-025, FR-025a, SC-019). Run by the main loop on an unlocked, quiet desktop; never by an agent, never in a gate.
// Works for any plugin: everything about it comes from the data file and from lane-data.json beside its run configuration.
// Asks nothing, opens no socket, installs nothing.
//
// CLI: node specs/krate-demo-phase18/evidence/lane-h18.mjs prepare <data file>
//      node specs/krate-demo-phase18/evidence/lane-h18.mjs run <data file> --voices <folder>
//      node specs/krate-demo-phase18/evidence/lane-h18.mjs judge <data file> [--keep <folder>]
//
// prepare makes the project anew and prints the narration script's path and the file name each voice needs. run imports the
// voices, records, renders and checks, and writes the frames and judgement.md. judge starts nothing: it reads the verdicts
// that the main loop wrote into judgement.md. With --keep it then copies the project to an absolute folder outside the
// repository and F:/tmp, empty or not there yet, and compares every file.
//
// Neither the voice folder nor the kept folder is in an output line or in a file. import-voice is started in the voice folder
// with `--from .`, because it writes its arguments into the project's lock file.
//
// Records: records/lane-h18/ beside the data file: prepare.json, result.json, logs/, ffprobe.json, execution-log.json (of the
// segment with the covered highlight, or the first one), judgement.md and frames/. Project and media stay in
// F:/tmp/krate-demo-phase18/<plugin>/lane-h18/.
//
// Exit codes: 0 passed; 1 a check failed or the judgement is open; 2 usage or a failed precondition, nothing started, or a
// snapshot without factory presets, which prepare sees after init and metadata. The last line names the check.
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { framePair } from '../../krate-demo-phase16/evidence/acceptance-frames.mjs';
import { makeProject } from '../../krate-demo-phase16/evidence/trial.mjs';
import { AFTER_MS, LEAD_MS, TAIL_MS, visibleChanges } from '../../krate-demo-phase16/evidence/trial-rules.mjs';
import {
  abs, APP_DIR, busyMachine, checkList, errText, headCommit, hostProcesses, loadApp, MAIN_TS, readAcceptanceData, readLaneData,
  readVersioned, recordsFolder, redactor, requireReady, runApp, runChild, SCRATCH_18, sha256File, writeJson,
} from './lane-common.mjs';

const app = await loadApp({
  'src/assembly/check.ts': ['checkVideo'],
  'src/assembly/deps.ts': ['nodeRenderFs'],
  'src/assembly/ffmpeg.ts': ['runTool'],
  'src/assembly/schemas.ts': ['requireAssembly'],
  'src/capture/ffmpeg-recorder.ts': ['locateTools'],
  'src/capture/seams.ts': ['createMediaProbe', 'productionSeams'],
  'src/capture/win32-query.ts': ['notificationState'],
  'src/engine/execution-log.ts': ['readExecutionLog'],
  'src/engine/jobs.ts': ['readRunRecord'],
  'src/host/clock.ts': ['systemClock'],
  'src/metadata/snapshot.ts': ['readSnapshot'],
  'src/narration/constants.ts': ['INPUT_FORMATS'],
  'src/project/hash.ts': ['hashFile'],
  'src/project/index.ts': ['openProject'],
  'src/project/kinds.ts': ['expectedPath', 'KIND_RULES'],
  'src/project/paths.ts': ['isInside'],
  'src/validator/catalog.ts': ['indexCatalog'],
  'src/validator/presentation-state.ts': ['indexSchema', 'visibleIn'],
  'src/validator/presentation-walk.ts': ['followView'],
  'src/validator/timeline.ts': ['releaseModel', 'resolveSegment'],
});

const LANE = 'lane-h18';
const SCRIPT = 'specs/krate-demo-phase18/evidence/lane-h18.mjs';
const USAGE = `usage: node ${SCRIPT} prepare <data file>.json | run <data file>.json --voices <folder> | `
  + 'judge <data file>.json [--keep <absolute folder>]';
const SHOWN_LINES = 15; // of the output of a child that failed
const MAX_ATTEMPTS = 2; // the first one and one retry
const MADE = ['init', 'metadata', 'validate', 'narration-script'];
const FINISHED = ['import-voice', 'run', 'preview', 'export', 'status'];

const commandChecks = (names) => Object.fromEntries(names.map((name) => [`cmd.${name}`, `${name} ended with exit code 0`]));
const PREPARE_CHECKS = {
  ...commandChecks(MADE),
  frames: 'the demonstration shows the changes whose frames are judged',
};
const RUN_CHECKS = {
  ...commandChecks([...MADE, ...FINISHED]),
  attempts: `every segment was recorded in at most ${MAX_ATTEMPTS} attempts`,
  artifacts: 'every kind of artifact is there and current',
  video: '1920 x 1080, 60/1, H.264, AAC 48 kHz, and the application\'s own check of the video passes',
  'r1.missed': 'no visible change was missed',
  'r1.seen': 'as many visible changes were seen as the segment\'s presentation actions and page selections make',
  audio: 'every segment with notes was heard where sound was expected',
  cleanup: 'every cleanup step was done and no host is left running',
  frames: 'the frames for the judgement were made',
};
const JUDGE_CHECKS = {
  run: 'every check of the run passed',
  video: 'the video is the one the run checked',
  judge: 'every frame pair is judged with pass and a reason',
};
const KEEP_CHECK = { keep: 'the copy holds every file of the project with its size and SHA-256, and no other' };

const inside = (dir, relative) => path.join(dir, ...relative.split('/'));
const namesIn = (dir) => (fs.existsSync(dir) ? fs.readdirSync(dir) : []);
const parseDemo = (bytes) => JSON.parse(new TextDecoder().decode(bytes)); // drops a byte order mark, as the validator does

// ---- notifications --------------------------------------------------------------------------------------------------------

// SHQueryUserNotificationState, which the application asks, also says "accepts notifications" while Do Not Disturb is on.
// https://learn.microsoft.com/en-us/uwp/api/windows.ui.notifications.toastnotificationmanagerforuser.notificationmode
const NOTIFICATION_MODES = ['Unrestricted', 'PriorityOnly', 'AlarmsOnly'];
const MODE_SCRIPT = `$ErrorActionPreference = 'Stop'
$null = [Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
[string][Windows.UI.Notifications.ToastNotificationManager]::GetDefault().NotificationMode`;

/** One of NOTIFICATION_MODES, or 'unknown', also on a Windows without the property. `run` is the application's ToolRunner. */
export async function notificationMode(run, env) {
  try {
    const args = ['-NoProfile', '-NonInteractive', '-EncodedCommand', Buffer.from(MODE_SCRIPT, 'utf16le').toString('base64')];
    const { status, stdout } = await run('powershell.exe', args, { env, timeoutMs: 30_000 });
    const mode = stdout.trim();
    return status === 0 && NOTIFICATION_MODES.includes(mode) ? mode : 'unknown';
  } catch {
    return 'unknown';
  }
}

const SEAMS = {
  say: console.log, repoRoot: abs('.'), scratch: SCRATCH_18, home: os.homedir(),
  runApp, runChild, runTool: app.runTool, hosts: () => hostProcesses(), busy: busyMachine,
  desktop: () => app.notificationState(app.productionSeams.runTool, { ...process.env }),
  notifications: () => notificationMode(app.productionSeams.runTool, { ...process.env }),
  tools: () => app.locateTools({ ...process.env }, fs.existsSync),
  beforeCheck: () => {},
};

// ---- what the demonstration shows -----------------------------------------------------------------------------------------

const changesView = (action) => action.type === 'presentation' || action.type === 'select_page';

/** How many visible changes the capture check of a segment must see. `covered` is lane-data.json's coveredHighlight. */
export const expectedVisibleChanges = ({ actions }, covered) =>
  actions.filter(changesView).length - (covered?.clearsWithoutVisibleChange ?? 0);

/** The highlight, the panel that opens over it and the clear of the hidden highlight, as framePair takes them. */
function coveredPassage(demo, snapshot, segmentId) {
  const index = demo.segments.findIndex((s) => s.id === segmentId);
  const segment = demo.segments[index];
  const resolved = app.resolveSegment(segment, index, app.indexCatalog(snapshot), app.releaseModel({}, undefined));
  const views = segment.actions.flatMap((action, k) => {
    const { path: actionPath, atMs } = resolved.actions[k];
    return changesView(action) ? [{ name: action.action, elementId: action.elementId, actionPath, startMs: atMs, endMs: atMs }] : [];
  });
  const highlight = views.findIndex((v) => v.name === 'highlight');
  const expand = views.findIndex((v, i) => i > highlight && v.name === 'expand');
  const clear = views.findIndex((v, i) => i > expand && v.name?.startsWith('clear_'));
  if (highlight < 0 || expand < 0 || clear < 0) throw new Error(`segment ${segmentId} has no highlight, expand and clear in this order`);
  const endOf = (i) => views[i + 1]?.startMs ?? resolved.durationMs;
  // Each state must stay long enough for the frame after its start and the one before its end.
  for (const [i, neededMs] of [[highlight, AFTER_MS + TAIL_MS + LEAD_MS], [expand, AFTER_MS + TAIL_MS + LEAD_MS], [clear, AFTER_MS + TAIL_MS]]) {
    const ms = endOf(i) - views[i].startMs;
    if (ms < neededMs) throw new Error(`segment ${segmentId}: ${views[i].name} shows for ${ms} ms, its frames need ${neededMs} ms`);
  }
  return { highlight: views[highlight], expand: views[expand], clear: views[clear] };
}

/**
 * The frame pairs of the judgement: [{ id, segmentId, what, first, second }], each frame { change, side } for framePair. The
 * first two parameters that change visibly, and the covered passage if the lane data names one. Throws when one is missing.
 */
export function shownMoments(demo, snapshot, { coveredHighlight }) {
  const visible = visibleChanges(demo, snapshot, app);
  const changes = visible.filter((c, i) => visible.findIndex((o) => o.parameterId === c.parameterId) === i).slice(0, 2);
  if (changes.length < 2) throw new Error(`${changes.length} parameters with a visible change, 2 are needed`);
  const moments = changes.map((change, i) => ({
    id: `parameter-${i + 1}`, segmentId: change.segmentId,
    what: `${change.elementId} shows ${change.parameterId} at ${change.before}, then at ${change.after}`,
    first: { change, side: 'before' }, second: { change, side: 'after' },
  }));
  if (coveredHighlight === null) return moments;
  const { segmentId } = coveredHighlight;
  const { highlight, expand, clear } = coveredPassage(demo, snapshot, segmentId);
  return [...moments, {
    id: 'covered-1', segmentId, what: `${highlight.elementId} is highlighted, then ${expand.elementId} is open over it`,
    first: { change: highlight, side: 'after' }, second: { change: expand, side: 'after' },
  }, {
    id: 'covered-2', segmentId, what: `just before and just after the clear: ${expand.elementId} is open and nothing on it changes`,
    first: { change: clear, side: 'before' }, second: { change: clear, side: 'after' },
  }];
}

const snapshotOf = (project) => app.readSnapshot(inside(project, app.expectedPath('plugin-metadata', undefined)));

// ---- preconditions ----------------------------------------------------------------------------------------------------------

/** What prepare and run need. Starts nothing but the queries of the machine's state; throws what does not hold. */
async function readInputs(dataFile, seams) {
  const at = (relative) => inside(seams.repoRoot, relative);
  const data = readAcceptanceData(dataFile, { needsTrial: false });
  const { gitDiffQuiet, hosts, busy } = seams;
  await requireReady(data, { repo: seams.repoRoot, gitDiffQuiet, hosts, busy });
  if (!fs.existsSync(at(data.sidecar))) throw new Error(`${data.sidecar} is missing`);
  const laneData = readLaneData({ runConfiguration: at(data.runConfiguration) });
  const demoBytes = fs.readFileSync(at(laneData.demonstration));
  const demo = parseDemo(demoBytes);
  const covered = laneData.coveredHighlight?.segmentId;
  if (covered !== undefined && !demo.segments.some((s) => s.id === covered)) {
    throw new Error(`lane-data.json: ${laneData.demonstration} has no segment ${covered}`);
  }
  return {
    at, data, laneData, demoBytes, demo, head: headCommit(), demoSha256: sha256File(at(laneData.demonstration)),
    runConfigurationSha256: sha256File(at(data.runConfiguration)), ...placesOf(dataFile, data.plugin, seams),
  };
}

function placesOf(dataFile, plugin, { scratch }) {
  const lane = path.join(scratch, plugin, LANE);
  return { lane, project: path.join(lane, 'project'), tmp: path.join(lane, 'tmp'), records: path.join(abs(recordsFolder(dataFile)), LANE) };
}

/** prepare.json; throws when prepare did not pass, or passed for other inputs than today's. */
function preparedProject({ data, demoSha256, runConfigurationSha256, head, project, records }) {
  const file = path.join(records, 'prepare.json');
  if (!fs.existsSync(file) || !fs.existsSync(project)) throw new Error('run prepare first');
  const prepared = readVersioned(file, { what: 'the record of prepare' });
  const now = { plugin: data.plugin, demoSha256, runConfigurationSha256, head };
  const changed = Object.keys(now).filter((name) => prepared[name] !== now[name]);
  if (changed.length > 0) throw new Error(`run prepare again: ${changed.join(', ')} changed since`);
  if (sha256File(path.join(project, 'demo.json')) !== demoSha256) throw new Error('run prepare again: the project\'s demo.json was changed');
  if (namesIn(inside(project, 'execution/runs')).length > 0) throw new Error('run prepare again: the project has a recording run');
  return prepared;
}

/** The path without links. The part of it that does not exist yet is added as it is. */
function realPath(p) {
  if (fs.lstatSync(p, { throwIfNoEntry: false }) || path.dirname(p) === p) return fs.realpathSync.native(p);
  return path.join(realPath(path.dirname(p)), path.basename(p));
}

/** Throws when `folder`, a real path, is a place that a lane empties or git commits. */
function requireOutside(folder, title, { repoRoot, scratch }) {
  for (const [root, what] of [[repoRoot, 'the repository'], [path.dirname(scratch), 'the temporary folder F:/tmp']]) {
    if (app.isInside(realPath(root), folder)) throw new Error(`${title} is inside ${what}`);
  }
}

function requireVoices(folder, { narration }, seams) {
  if (!fs.statSync(folder, { throwIfNoEntry: false })?.isDirectory()) throw new Error('no such folder with voice files');
  requireOutside(realPath(folder), 'the folder with the voice files', seams);
  const files = fs.readdirSync(folder).map((name) => path.parse(name)).filter(({ ext }) => Object.hasOwn(app.INPUT_FORMATS, ext.toLowerCase()));
  for (const { id } of narration) {
    const count = files.filter(({ name }) => name === id).length;
    if (count !== 1) throw new Error(`${count} voice files for the narration ${id}, there must be one, ${id}.wav`);
  }
}

/** The state of the desktop; gives a line to print when it cannot be told whether notifications are off. */
async function requireDesktop(seams) {
  const state = await seams.desktop();
  if (state === 'QUNS_NOT_PRESENT') throw new Error('the desktop is locked');
  if (state === 'unknown') throw new Error('it is not known whether the desktop is unlocked: the query failed');
  const mode = await seams.notifications();
  if (mode === 'Unrestricted') throw new Error('notifications are on: turn on Do Not Disturb');
  return mode === 'unknown' ? 'it is not known whether notifications are off: turn on Do Not Disturb if it is not on' : null;
}

// ---- children ---------------------------------------------------------------------------------------------------------------

/** Runs the application's commands one by one and keeps the record of each in `commands`. */
function commandRunner({ records, tmp }, commands, { clean, print, seams }) {
  const env = { TEMP: tmp, TMP: tmp };
  const command = async (args, cwd) => {
    const log = `logs/${String(commands.length + 1).padStart(2, '0')}-${args[0]}.log`;
    const options = { env, clean, log: path.join(records, log) };
    const end = cwd === undefined ? await seams.runApp(args[0], args, options)
      : await seams.runChild(args[0], process.execPath, [path.join(APP_DIR, MAIN_TS), ...args], { ...options, cwd }); // runApp has its own
    const exitCode = end.timedOut ? null : end.exitCode;
    commands.push({ command: args[0], args: clean(args), exitCode, timedOut: end.timedOut, wallMs: end.wallMs, log });
    print(`  ${args[0]}: ${end.timedOut ? 'ran into its time limit' : `exit code ${exitCode}`}, ${(end.wallMs / 1000).toFixed(1)} s`);
    if (exitCode !== 0) {
      const lines = `${end.stdout}${end.stderr}`.split(/\r?\n/).filter((l) => l.trim() !== '');
      lines.slice(-SHOWN_LINES).forEach((line) => print(`    ${line}`));
    }
    return end;
  };
  const required = async (args, cwd) => {
    if ((await command(args, cwd)).exitCode !== 0) throw new Error(`${args[0]} failed`);
  };
  return { command, required };
}

function checkCommands(commands, check) {
  for (const { command, exitCode, timedOut } of commands) check(`cmd.${command}`, exitCode === 0, { exitCode, timedOut });
}

// ---- prepare ----------------------------------------------------------------------------------------------------------------

async function prepare(dataFile, seams) {
  const clean = redactor(seams.home, '<home>');
  const print = (line) => seams.say(clean(line));
  let inputs;
  try {
    inputs = await readInputs(dataFile, seams);
  } catch (err) {
    print(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  const { at, data, laneData, demoBytes, demo, head, demoSha256, runConfigurationSha256, lane, project, tmp, records } = inputs;
  for (const dir of [records, lane]) {
    fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
    fs.mkdirSync(dir, { recursive: true });
  }
  fs.mkdirSync(tmp);

  const commands = [];
  const { command, required } = commandRunner(inputs, commands, { clean, print, seams });
  const { check, finish } = checkList(LANE, PREPARE_CHECKS, print);
  const script = path.join(lane, 'script');
  let stopped = null;
  let framesProblem = null;
  try {
    await makeProject(project, { module: at(data.bundle), host: at(data.host), sidecar: at(data.sidecar),
      configuration: fs.readFileSync(at(data.runConfiguration)) }, (label, args) => command(args));
    const snapshot = snapshotOf(project);
    if (snapshot.adapter.presets.length === 0) {
      print(`${LANE}: refused: the snapshot has no factory preset`);
      return 2;
    }
    fs.writeFileSync(path.join(project, 'demo.json'), demoBytes);
    await required(['validate', project]);
    await required(['narration-script', project, '--out', script]);
    try {
      shownMoments(demo, snapshot, laneData);
    } catch (err) {
      framesProblem = errText(err);
    }
  } catch (err) {
    stopped = errText(err);
  }
  checkCommands(commands, check);
  if (stopped === null) check('frames', framesProblem === null, { problems: [framesProblem] });
  const { pass, lastLine } = finish(stopped);
  if (pass) {
    writeJson(path.join(records, 'prepare.json'), clean({ schemaVersion: 1, lane: 'h18', plugin: data.plugin, head, demoSha256,
      runConfigurationSha256, commands }));
    const { segments } = readVersioned(path.join(script, 'narration-script.json'), { what: 'the narration script' });
    print(`\nnarration script: ${path.join(script, 'narration-script.txt')}`);
    print('One voice file for each, in one folder outside the repository and F:/tmp:');
    for (const { expectedFileName, text } of segments) print(`  ${expectedFileName}: ${text}`);
    print(`Then, on the unlocked desktop with Do Not Disturb on: node ${SCRIPT} run <data file> --voices <folder>\n`);
  }
  print(lastLine);
  return pass ? 0 : 1;
}

// ---- the checks of the finished project --------------------------------------------------------------------------------------

/** The segments of the demonstration with their execution logs. */
const readLogs = (project, demo) => new Map(demo.segments.map(({ id }) =>
  [id, app.readExecutionLog(fs.readFileSync(inside(project, app.expectedPath('execution-log', id)), 'utf8'))]));

const captureCheck = (log, name) => log.capture?.checks.find((c) => c.name === name);

function attemptProblems(project) {
  const runs = namesIn(inside(project, 'execution/runs'));
  if (runs.length === 0) return ['no recording run'];
  return runs.flatMap((runId) => app.readRunRecord(fs.readFileSync(inside(project, `execution/runs/${runId}/run-record.json`), 'utf8'))
    .segments.filter((s) => s.attempts.length > MAX_ATTEMPTS).map((s) => `${s.id}: ${s.attempts.length} attempts`));
}

async function artifactProblems(project) {
  const { lines } = await (await app.openProject(project)).status();
  return app.KIND_RULES.flatMap(({ kind, keyedBy, optional }) => {
    const own = lines.filter((l) => l.kind === kind);
    // The files of a preset export (Phase 22) exist only after one, those of an optional kind (Phase 23) only when needed.
    if (own.length === 0) return keyedBy === 'publishing-preset' || optional === true ? [] : [`${kind}: none`];
    return own.filter((l) => l.state !== 'current')
      .map(({ key, state, reason }) => `${kind}${key === undefined ? '' : `:${key}`}: ${state}${reason === undefined ? '' : ` (${reason})`}`);
  });
}

const VIDEO_FACTS = [['video', 'codec_name', 'h264'], ['video', 'width', 1920], ['video', 'height', 1080], ['video', 'r_frame_rate', '60/1'],
  ['audio', 'codec_name', 'aac'], ['audio', 'sample_rate', 48000]];

/** What is wrong with the video `file`; ffprobe's answer goes through `keepProbe`. */
async function videoProblems(file, project, tools, { runTool }, keepProbe) {
  const job = { projectDir: project, tools, env: { ...process.env }, signal: new AbortController().signal, work: path.dirname(file) };
  const probed = await runTool({ exe: tools.ffprobe, cwd: job.work, env: job.env, signal: job.signal, args: ['-v', 'error',
    '-protocol_whitelist', 'file', '-show_streams', '-show_format', '-show_chapters', '-of', 'json', path.basename(file)] }, app.systemClock);
  if (probed.exitCode !== 0) return [`ffprobe ended with exit code ${probed.exitCode}: ${probed.stderrTail}`];
  const probe = JSON.parse(probed.stdout);
  keepProbe(probe);
  const problems = VIDEO_FACTS.flatMap(([kind, name, wanted]) => {
    const found = probe.streams.find((s) => s.codec_type === kind)?.[name];
    return String(found) === String(wanted) ? [] : [`${kind} ${name} is ${found}, expected ${wanted}`];
  });
  try {
    const assembly = app.requireAssembly(fs.readFileSync(inside(project, app.expectedPath('assembly-config', undefined)), 'utf8'));
    await app.checkVideo(path.basename(file), assembly, { ...job, run: runTool, clock: app.systemClock, fs: app.nodeRenderFs });
  } catch (err) {
    problems.push(errText(err));
  }
  return problems;
}

function audioProblems(demo, logs) {
  const withNotes = demo.segments.filter((s) => s.actions.some((a) => a.type === 'midi'));
  if (withNotes.length === 0) return ['no segment has a midi action, so nothing says that the plugin sounds'];
  return withNotes.flatMap(({ id }) => {
    const audio = captureCheck(logs.get(id), 'audio');
    // src/capture/verify.ts, verifyAudio: the end of the message says that sound was asked for and measured.
    return audio?.pass === true && audio.message.endsWith('audible where expected') ? [] : [`segment ${id}: ${audio?.message ?? 'no check audio'}`];
  });
}

function cleanupProblems(logs, hosts) {
  return [
    // A completed take has nothing to clean up: its steps are `not_applicable` (src/engine/cleanup.ts).
    ...[...logs].flatMap(([id, { cleanup }]) => Object.entries(cleanup)
      .map(([name, step]) => [name, typeof step === 'string' ? step : step.result])
      .filter(([, result]) => result !== 'ok' && result !== 'not_applicable')
      .map(([name, result]) => `segment ${id}: ${name}: ${result}`)),
    ...hosts.map((name) => `host process ${name} is still running`),
  ];
}

/** result.json's `frames`; a pair that could not be made is { id, segmentId, what, problem }. */
async function makeFrames(moments, logs, { project, tmp, records }, tools, { runChild: runs }) {
  const options = { cwd: project, env: { TEMP: tmp, TMP: tmp } };
  const probe = app.createMediaProbe(async (exe, args) => {
    const { exitCode, stdout } = await runs('frame times', exe, args, options);
    return { status: exitCode, stdout, stderr: '' };
  }, tools.ffprobe, { ...process.env });
  const recordingOf = (segmentId) => inside(project, app.expectedPath('screen-recording', segmentId));
  const times = new Map();
  fs.mkdirSync(path.join(records, 'frames'), { recursive: true });

  const picture = async (segmentId, { change, side }, file) => {
    const recording = recordingOf(segmentId);
    if (!times.has(segmentId)) times.set(segmentId, await probe.frameTimesMs(recording));
    const pair = framePair(logs.get(segmentId), change, times.get(segmentId));
    if (pair.problem !== undefined) throw new Error(pair.problem);
    const index = pair[`${side}Index`];
    const target = path.join(records, file);
    const { exitCode, stderr } = await runs('frame', tools.ffmpeg, ['-nostdin', '-v', 'error', '-i', recording,
      '-vf', `select=eq(n\\,${index})`, '-frames:v', '1', target], options);
    if (exitCode !== 0 || !fs.existsSync(target)) throw new Error(`FFmpeg made no picture of frame ${index}: ${stderr.trim()}`);
    return { file, sha256: sha256File(target), index, ms: pair[`${side}Ms`] };
  };

  const frames = [];
  for (const { id, segmentId, what, first, second } of moments) {
    try {
      frames.push({ id, segmentId, what, first: await picture(segmentId, first, `frames/${id}-first.png`),
        second: await picture(segmentId, second, `frames/${id}-second.png`) });
    } catch (err) {
      frames.push({ id, segmentId, what, problem: errText(err) });
    }
  }
  return frames;
}

// ---- judgement.md -----------------------------------------------------------------------------------------------------------

const cellsOf = ({ id, what, first, second }) => [id, ...[first, second].map((f) => `\`${f.file}\`, SHA-256 \`${f.sha256}\``), what];

function judgementText(frames) {
  return [
    '# Lane H18: judgement of the frames (FR-025a)',
    '',
    'Look at both frames of each pair: is what must be seen there, and is the editor free of any other window? Write `pass` or',
    `\`fail\` and the reason into the last two cells of every row, then run \`node ${SCRIPT} judge <data file>\`.`,
    '',
    '| Pair | First frame | Second frame | What must be seen | Verdict | Reason |',
    '|---|---|---|---|---|---|',
    ...frames.map((f) => `| ${cellsOf(f).join(' | ')} |  |  |`),
    '',
  ].join('\n');
}

/** { failed, problems }: what is wrong with the judgement of `frames`, and whether a pair was judged with "fail". */
function readJudgement(records, frames) {
  const file = path.join(records, 'judgement.md');
  if (!fs.existsSync(file)) return { failed: false, problems: ['judgement.md is missing'] };
  const rows = fs.readFileSync(file, 'utf8').split(/\r?\n/).filter((l) => l.startsWith('|'))
    .map((line) => line.trim().replace(/^\||\|$/g, '').split('|').map((cell) => cell.trim()));
  let failed = false;
  const problems = frames.flatMap((frame) => {
    const { id, first, second } = frame;
    for (const { file: name, sha256 } of [first, second]) {
      const picture = path.join(records, name);
      if (!fs.existsSync(picture)) return [`${id}: ${name} is missing`];
      if (sha256File(picture) !== sha256) return [`${id}: ${name} changed since the run`];
    }
    const own = rows.filter((cells) => cells[0] === id);
    if (own.length !== 1) return [`${id}: ${own.length === 0 ? 'no row' : `${own.length} rows`}`];
    const [cells] = own;
    if (cellsOf(frame).some((cell, i) => cells[i] !== cell)) return [`${id}: the row is about other frames than the run's`];
    const [verdict, ...rest] = cells.slice(4);
    const reason = rest.join('|');
    if (verdict === 'fail') {
      failed = true;
      return [`${id}: fail: ${reason}`];
    }
    if (verdict !== 'pass') return [`${id}: not filled in`];
    return reason === '' ? [`${id}: no reason`] : [];
  });
  return { failed, problems };
}

// ---- run --------------------------------------------------------------------------------------------------------------------

async function run(dataFile, folder, seams) {
  const cleanVoices = redactor(folder, '<voices>');
  const cleanHome = redactor(seams.home, '<home>');
  const clean = (value) => cleanHome(cleanVoices(value)); // the voice folder can lie below the home folder
  const print = (line) => seams.say(clean(line));
  let inputs;
  let prepared;
  let tools;
  let moments;
  try {
    inputs = await readInputs(dataFile, seams);
    prepared = preparedProject(inputs);
    moments = shownMoments(inputs.demo, snapshotOf(inputs.project), inputs.laneData);
    requireVoices(folder, inputs.demo, seams);
    tools = seams.tools();
    if ('missing' in tools) throw new Error(tools.missing);
    const note = await requireDesktop(seams);
    if (note !== null) print(note);
  } catch (err) {
    print(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  const { at, data, laneData, demo, demoSha256, head, project, records } = inputs;

  const commands = [...prepared.commands];
  const { required } = commandRunner(inputs, commands, { clean, print, seams });
  let stopped = null;
  try {
    await required(['import-voice', project, '--from', '.'], folder);
    await required(['run', project, '--host', at(data.host)]);
    await required(['preview', project]);
    await required(['export', project]);
    await required(['status', project]);
  } catch (err) {
    stopped = errText(err);
  }

  const { check, finish } = checkList(LANE, RUN_CHECKS, print);
  checkCommands(commands, check);
  let video = null;
  let frames = [];
  if (stopped === null) {
    const judged = async (id, body) => {
      let problems;
      try {
        problems = await body();
      } catch (err) {
        problems = [errText(err)];
      }
      check(id, problems.length === 0, { problems });
    };
    // A log that cannot be read fails every check that needs one.
    let logs = null;
    const allLogs = () => (logs ??= readLogs(project, demo));

    await judged('attempts', () => attemptProblems(project));
    await judged('artifacts', () => artifactProblems(project));
    await judged('video', async () => {
      const file = inside(project, app.expectedPath('final-video', undefined));
      video = { file, ...await app.hashFile(file) };
      return videoProblems(file, project, tools, seams, (probe) => writeJson(path.join(records, 'ffprobe.json'), clean(probe)));
    });

    const covered = laneData.coveredHighlight;
    const segment = covered === null ? demo.segments[0] : demo.segments.find((s) => s.id === covered.segmentId);
    const measured = () => {
      const found = captureCheck(allLogs().get(segment.id), 'ui_updates')?.measured;
      if (found === undefined) throw new Error(`segment ${segment.id}: no check ui_updates`);
      return found;
    };
    await judged('r1.missed', () => {
      writeJson(path.join(records, 'execution-log.json'), clean(allLogs().get(segment.id)));
      const { missed } = measured();
      return missed === 0 ? [] : [`segment ${segment.id}: ${missed} visible change${missed === 1 ? '' : 's'} missed`];
    });
    await judged('r1.seen', () => {
      const { seen } = measured();
      const expected = expectedVisibleChanges(segment, covered);
      return seen === expected ? [] : [`segment ${segment.id}: ${seen} visible changes seen, ${expected} expected`];
    });
    await judged('audio', () => audioProblems(demo, allLogs()));
    await judged('cleanup', () => cleanupProblems(allLogs(), seams.hosts()));
    await judged('frames', async () => {
      frames = clean(await makeFrames(moments, allLogs(), inputs, tools, seams));
      const made = frames.filter((f) => f.problem === undefined);
      if (made.length > 0) fs.writeFileSync(path.join(records, 'judgement.md'), clean(judgementText(made)));
      return frames.filter((f) => f.problem !== undefined).map((f) => `${f.id}: ${f.problem}`);
    });
  }

  const { checks: all, pass, lastLine } = finish(stopped);
  writeJson(path.join(records, 'result.json'), clean({
    schemaVersion: 1, lane: 'h18', plugin: data.plugin, head, demoSha256, verdict: pass ? 'pending-judgement' : 'failed', pass: false,
    checks: all.map(({ id, pass: ok, detail }) => ({ id, pass: ok, detail: ok ? null : detail })), video, frames, commands, keptCopy: null,
  }));
  const folderName = `${recordsFolder(dataFile)}/${LANE}`;
  print(`record ${folderName}`);
  print(pass ? `${LANE}: pending judgement: ${all.length}/${all.length} checks passed; fill in ${folderName}/judgement.md, then run judge`
    : lastLine);
  return 1;
}

// ---- judge ------------------------------------------------------------------------------------------------------------------

/** Every file below `dir`: relative path with "/" to { bytes, sha256 }. */
async function listTree(dir) {
  const files = new Map();
  for (const entry of fs.readdirSync(dir, { recursive: true, withFileTypes: true })) {
    if (entry.isDirectory()) continue;
    const file = path.join(entry.parentPath, entry.name);
    // In pieces, because a recording can be larger than the 2 GiB one read may give.
    const hash = crypto.createHash('sha256');
    for await (const chunk of fs.createReadStream(file)) hash.update(chunk);
    files.set(path.relative(dir, file).replaceAll('\\', '/'), { bytes: fs.statSync(file).size, sha256: hash.digest('hex') });
  }
  return files;
}

function differences(source, copy) {
  const problems = [];
  for (const [name, { bytes, sha256 }] of source) {
    const found = copy.get(name);
    if (!found) problems.push(`${name}: missing`);
    else if (found.bytes !== bytes) problems.push(`${name}: ${found.bytes} bytes instead of ${bytes}`);
    else if (found.sha256 !== sha256) problems.push(`${name}: another SHA-256`);
  }
  for (const name of copy.keys()) if (!source.has(name)) problems.push(`${name}: not in the project`);
  return problems;
}

function requireKeepFolder(folder, seams) {
  const title = 'the folder to keep the project in';
  requireOutside(folder, title, seams);
  const stat = fs.statSync(folder, { throwIfNoEntry: false });
  if (stat && !stat.isDirectory()) throw new Error('the path to keep the project in is no folder');
  if (stat && fs.readdirSync(folder).length > 0) throw new Error(`${title} is not empty`);
}

async function videoIsChecked(video) {
  if (video === null) return ['the run made no video'];
  if (!fs.existsSync(video.file)) return [`${video.file} is missing`];
  return (await app.hashFile(video.file)).sha256 === video.sha256 ? [] : [`${video.file} changed since the run`];
}

async function judge(dataFile, folder, seams) {
  let clean = (value) => value;
  const print = (line) => seams.say(clean(line));
  let places;
  let record;
  let target;
  try {
    if (folder !== undefined) {
      const given = redactor(folder, '<keep>');
      clean = given;
      try {
        target = realPath(path.resolve(folder));
      } catch {
        throw new Error('the folder to keep the project in cannot be reached'); // the reason names a part of its path
      }
      const real = redactor(target, '<keep>'); // of a folder that does not exist yet, redactor() knows no real path
      clean = (value) => real(given(value));
      requireKeepFolder(target, seams);
    }
    const { plugin } = readAcceptanceData(dataFile, { needsTrial: false });
    places = placesOf(dataFile, plugin, seams);
    const file = path.join(places.records, 'result.json');
    if (!fs.existsSync(file)) throw new Error(`run "prepare" and "run" first (${file} is missing)`);
    record = readVersioned(file, { what: 'the record of run' });
    if (record.plugin !== plugin) throw new Error(`${file} is about the plugin ${record.plugin}, the data file about ${plugin}`);
  } catch (err) {
    print(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const { check, finish } = checkList(LANE, folder === undefined ? JUDGE_CHECKS : { ...JUDGE_CHECKS, ...KEEP_CHECK }, print);
  const failed = record.checks.filter((c) => c.pass !== true).map((c) => c.id);
  const ranWell = check('run', record.checks.length > 0 && failed.length === 0, { failed });
  const videoFindings = await videoIsChecked(record.video);
  const sameVideo = check('video', videoFindings.length === 0, { problems: videoFindings });
  const judgement = readJudgement(places.records, record.frames.filter((f) => f.problem === undefined));
  const accepted = check('judge', judgement.problems.length === 0, { problems: judgement.problems });
  const passed = ranWell && sameVideo && accepted;
  const verdict = passed ? 'passed' : !ranWell || !sameVideo || judgement.failed ? 'failed' : 'pending-judgement';
  record = { ...record, verdict, pass: passed };
  writeJson(path.join(places.records, 'result.json'), record);

  if (passed) {
    print(`video: ${record.video.file}\n  sha256 ${record.video.sha256}`);
    if (folder !== undefined) {
      let problems;
      let source;
      try {
        source = await listTree(places.project);
        await fs.promises.cp(places.project, target, { recursive: true });
        await seams.beforeCheck();
        problems = differences(source, await listTree(target));
      } catch (err) {
        problems = [errText(err)];
      }
      if (check('keep', problems.length === 0, { problems: problems.length, first: problems.slice(0, 20) })) {
        const bytes = [...source.values()].reduce((sum, file) => sum + file.bytes, 0);
        writeJson(path.join(places.records, 'result.json'),
          { ...record, keptCopy: { files: source.size, bytes, checkedAt: new Date().toISOString() } });
        print(`kept a copy: ${source.size} files, ${bytes} bytes`);
      }
    }
  }
  const { pass, lastLine } = finish(passed ? null : 'the run or its judgement has not passed');
  print(lastLine);
  return pass ? 0 : 1;
}

/** Resolves the exit code. The seams are for the tests: see SEAMS; repository-relative paths start at `repoRoot`. */
export async function main(argv, seams = {}) {
  const used = { ...SEAMS, ...seams };
  const [form, dataFile, option, folder] = argv;
  const isData = /\.json$/i.test(dataFile ?? '');
  if (isData && form === 'prepare' && argv.length === 2) return prepare(dataFile, used);
  if (isData && form === 'run' && argv.length === 4 && option === '--voices') return run(dataFile, path.resolve(folder), used);
  if (isData && form === 'judge' && (argv.length === 2 || (argv.length === 4 && option === '--keep' && path.isAbsolute(folder)))) {
    return judge(dataFile, folder, used);
  }
  // An argument in the wrong place could be the voice folder, so the line repeats none.
  used.say(`${LANE}: refused: ${USAGE}`);
  return 2;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
