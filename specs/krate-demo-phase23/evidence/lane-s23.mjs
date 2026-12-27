// lane-s23.mjs -- lane S23 of Krate Demo Phase 23: the four highlight looks and today's frame on one real recording of
// Profundum, for the user to choose from (specs/krate-demo-phase23 tasks.md T051; plan 10 row S23; spec SC-029, FR-002).
// Run by the main loop on the user's unlocked desktop after lane B23 first; never by an agent, never in a gate. Builds and
// installs nothing, asks nothing, opens no socket, generates no input and sends nothing to the host itself.
//
// CLI: node specs/krate-demo-phase23/evidence/lane-s23.mjs record
//      node specs/krate-demo-phase23/evidence/lane-s23.mjs choose --look <name> [--keep <name>...]
//
// What the user does first: unlocks the desktop, turns notifications off, leaves mouse and keyboard alone until the last
// line. Then watches the five clips and chooses.
//
// record: the preconditions, then a project in the scratch folder with one generated demo.json of version 1. It has a segment
// for each style, and in each a ramp turns Weight while it is highlighted. `krate-demo validate` and `krate-demo run` do the
// rest; FFmpeg cuts a clip and a still out of each recording. The last line is `FAIL choice` with exit code 1 when all went
// well, because the user's answer is still open.
// choose: writes the user's answer about the clips of the last `record`. It may be given again.
//
// Records: records/lane-s23/still-<style>.png, and result.json { schemaVersion, lane, passed, look, keep, binaries, date },
// which only `choose` writes. The clips, the project and the logs stay in F:/tmp/krate-demo-phase23/lane-s23/ until the next
// `record`, which clears both folders.
//
// Exit codes: 0 passed, only with choose; 1 a check failed or the choice is open; 2 usage or a missing precondition, nothing
// started or written. The last line is `lane-s23: PASS <n>/<n> checks` or names the checks.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { abs, errText, hostProcesses } from '../../krate-demo-phase16/evidence/lane-common.mjs';
import { leftoverProblems } from '../../krate-demo-phase25/evidence/lane-w25.mjs';
import {
  BINARIES, busyMachine, checkList, loadApp, readVersioned, RECORDS_DIR, redactor, requireSameBinaries, runApp, runChild,
  SCRATCH_DIR, seedProject, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase23/evidence/lane-s23.mjs';
const LANE = 'lane-s23';
const USAGE = `usage: node ${SCRIPT} record | choose --look <name> [--keep <name>...]`;
const FIRST = `${RECORDS_DIR}/lane-b23-first`;
const OUT = `${RECORDS_DIR}/${LANE}`;
const RECORDING = 'recording.json'; // in the scratch folder: what `choose` is about

/** What the user chooses from (spec FR-001). */
export const LOOKS = Object.freeze(['spotlight', 'glow', 'snap', 'tint']);
/** The segments and clips, in this order: the looks, then today's frame for comparison. */
export const STYLES = Object.freeze([...LOOKS, 'demo_focus']);

const PLUGIN = 'profundum';
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const PARAMETER = 'macro.weight';
const ELEMENT = 'the_mass.macro_weight'; // on the Main page, which shows when a segment starts
const FROM = 0.2;
const TO = 0.8;
// One segment, in ms: a note, the highlight, the ramp once the look is at rest, the picture without the highlight.
const HIGHLIGHT_AT = 500;
const RAMP_AT = 1500;
const RAMP = 2500;
const CLEAR_AT = 4500;
const SEGMENT = 6500; // the released note may sound for 2 s (rule segment_not_ended)
const STILL_AT = RAMP_AT + RAMP / 2;

const RECORD_CHECKS = {
  project: 'a project with the run configuration and the metadata of the built plugin',
  validate: 'krate-demo validate accepts the demo file',
  run: 'krate-demo run recorded all segments',
  clips: 'a clip of each segment',
  stills: 'a still of each segment, exactly the plugin\'s window',
  noHostLeft: 'no host process is left',
  choice: 'the user has chosen',
};
const CHOOSE_CHECKS = { clips: 'the five clips are those of the recording', choice: 'the user has chosen' };

// ---- the demo file ----------------------------------------------------------------------------------------------------

/** The generated demo.json for a snapshot of Profundum. Throws when the plugin does not declare one of the styles. */
export function demoFile(snapshot) {
  const { schema, capabilities } = snapshot.presentation ?? {};
  const missing = STYLES.filter((style) => ![schema, capabilities].every((d) => d?.highlightStyles?.includes(style)));
  if (missing.length > 0) throw new Error(`the snapshot declares no highlight style ${missing.join(', ')}`);

  const wait = (durationMs) => ({ type: 'wait', durationMs });
  const references = [{ catalog: PARAMETER }];
  return {
    schemaVersion: 1,
    pluginId: snapshot.plugin.id,
    pluginVersion: snapshot.build.pluginVersion,
    title: 'Lane S23: the highlight looks',
    targetDurationMs: STYLES.length * SEGMENT,
    segments: STYLES.map((style, i) => ({
      id: style,
      title: `The look ${style}`,
      purpose: `Turn Weight up under one low note while it is highlighted with the style ${style}.`,
      documentationReferences: references,
      startTimeMs: i * SEGMENT,
      entry: { parameters: [{ parameterId: PARAMETER, value: FROM }] },
      actions: [
        { type: 'midi', action: 'play_note', note: 36, velocity: 100, durationMs: CLEAR_AT },
        wait(HIGHLIGHT_AT),
        { type: 'presentation', action: 'highlight', elementId: ELEMENT, arguments: { style } },
        wait(RAMP_AT - HIGHLIGHT_AT),
        { type: 'set_parameter', parameterId: PARAMETER, value: TO, rampDurationMs: RAMP },
        wait(CLEAR_AT - RAMP_AT),
        { type: 'presentation', action: 'clear_highlight', elementId: ELEMENT },
        wait(SEGMENT - CLEAR_AT),
      ],
      narrationSegmentId: `${style}_voice`,
    })),
    narration: STYLES.map((style) => ({
      id: `${style}_voice`, demoSegmentId: style, text: 'Weight turns up while it is highlighted.', estimatedDurationMs: 3000, references,
    })),
  };
}

/** The snapshot of Profundum that lane B23 first left in `folder`, as bytes. */
function snapshotBytes(folder) {
  const files = fs.readdirSync(folder, { recursive: true }).filter((name) => name.endsWith('.json')).map((name) => path.join(folder, name));
  const snapshots = files.map((file) => fs.readFileSync(file)).filter((bytes) => {
    const value = JSON.parse(bytes.toString('utf8'));
    return value?.plugin?.id === PLUGIN && value.adapter !== undefined;
  });
  if (snapshots.length !== 1) throw new Error(`${snapshots.length} snapshots of ${PLUGIN} in the record of lane B23 first`);
  return snapshots[0];
}

// ---- FFmpeg -----------------------------------------------------------------------------------------------------------

// The frames from `from` up to `to`, counted as src/assembly does. The recording is the editor's client area only, in the
// BT.601 matrix without a tag.
const frames = (frameRate, from, to) => `fps=${frameRate}:start_time=0:round=near,trim=start_frame=${from}:end_frame=${to},setpts=PTS-STARTPTS`;
const QUIET = ['-hide_banner', '-nostdin', '-y', '-v', 'error'];

const clipArgs = ({ video, audio, frameRate, startSeconds, seconds, from, to }, out) => [...QUIET,
  '-i', video, '-ss', String(startSeconds), '-t', String(seconds), '-i', audio, '-map', '0:v', '-map', '1:a',
  '-vf', `${frames(frameRate, from, to)},setparams=colorspace=smpte170m,format=yuv420p`,
  '-c:v', 'libx264', '-crf', '12', '-c:a', 'aac', '-b:a', '192k', out];

const stillArgs = ({ video, frameRate, still }, out) => [...QUIET,
  '-i', video, '-vf', `${frames(frameRate, still, still + 1)},scale=in_color_matrix=bt601:in_range=tv,format=rgb24`, '-frames:v', '1', out];

/** `960x600` of a PNG file (its IHDR chunk comes first). */
function pngSize(file) {
  const bytes = fs.readFileSync(file);
  return `${bytes.readUInt32BE(16)}x${bytes.readUInt32BE(20)}`;
}

// ---- record -----------------------------------------------------------------------------------------------------------

/** What Windows says about the desktop, as the capture controller asks it. */
async function desktopState() {
  const app = await loadApp({ 'src/capture/win32-query.ts': ['notificationState'], 'src/capture/seams.ts': ['productionSeams'] });
  return app.notificationState(app.productionSeams.runTool, { ...process.env });
}

const SEAMS = {
  repo: '', scratch: `${SCRATCH_DIR}/${LANE}`, say: console.log, app: runApp, tool: runChild, busy: busyMachine,
  hosts: hostProcesses, desktop: desktopState, locate: undefined, hostGoneMs: undefined,
};

async function recordPreconditions({ repo, busy, hosts, desktop, locate }) {
  const at = (file) => path.posix.join(repo, file);
  const app = await loadApp({
    'src/capture/ffmpeg-recorder.ts': ['locateTools'], 'src/engine/run-configuration.ts': ['readRunConfiguration'],
    'src/metadata/snapshot.ts': ['parseSnapshot'], 'src/cli/validation-inputs.ts': ['contextOf'],
    'src/validator/gate.ts': ['validateDemo'], 'src/validator/render-text.ts': ['renderReportText'],
    'src/engine/execution-log.ts': ['readExecutionLog'], 'src/assembly/timeline.ts': ['contentFramesOf'],
    'src/project/kinds.ts': ['expectedPath'],
  });
  if (!fs.existsSync(abs(at(`${FIRST}/result.json`)))) throw new Error('run lane B23 first (it has no record)');
  const first = readVersioned(at(`${FIRST}/result.json`), { what: 'record of lane B23 first' });
  if (first.passed !== true) throw new Error('run lane B23 first (its record did not pass)');
  const binaries = requireSameBinaries(first, { repo });
  const snapshot = app.parseSnapshot(snapshotBytes(abs(at(FIRST))), 'of lane B23 first');
  const demo = demoFile(snapshot);
  const { report } = app.validateDemo(Buffer.from(JSON.stringify(demo)), app.contextOf(snapshot, '0'.repeat(64), undefined));
  if (!report.valid) throw new Error(`the generated demo file is not valid:\n${app.renderReportText(report)}`);

  const running = hosts();
  if (running.length > 0) throw new Error(`another host process runs: ${running.join(', ')}`);
  const why = busy();
  if (why) throw new Error(`the machine is busy: ${why}`);
  const state = await desktop();
  if (['QUNS_NOT_PRESENT', 'unknown'].includes(state)) throw new Error(`the desktop is not known to be unlocked (${state})`);
  const tools = (locate ?? app.locateTools)({ ...process.env }, fs.existsSync);
  if ('missing' in tools) throw new Error(tools.missing);
  return { app, binaries, demo, ffmpeg: tools.ffmpeg };
}

/** Where the segment `id` is in its recording, from its execution log. */
function takeOf(project, id, { readExecutionLog, contentFramesOf, expectedPath }) {
  const file = (kind) => path.join(project, expectedPath(kind, id));
  const { capture } = readExecutionLog(fs.readFileSync(file('execution-log'), 'utf8'));
  const { content, configuration: { frameRate, videoSize }, host: { sampleRate }, latency: { preRollOffsetMs } } = capture;
  const seconds = (content.endSample - content.startSample) / sampleRate;
  const { frameOf } = contentFramesOf({ content, sampleRate, preRollOffsetMs, frameRate }, seconds * 1000);
  return {
    video: file('screen-recording'), audio: file('plugin-audio'), frameRate, window: `${videoSize.width}x${videoSize.height}`,
    startSeconds: content.startSample / sampleRate, seconds, from: frameOf(0), to: frameOf(seconds * 1000), still: frameOf(STILL_AT),
  };
}

async function record({ app, binaries, demo, ffmpeg }, seams) {
  const { repo, say } = seams;
  const at = (file) => path.posix.join(repo, file);
  const [out, work] = [abs(at(OUT)), abs(seams.scratch)];
  for (const dir of [out, work]) {
    fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
    fs.mkdirSync(dir, { recursive: true });
  }
  const project = path.join(work, 'project');
  const inWork = (name) => path.join(work, name);
  const host = abs(at(BINARIES.host));
  const bundle = path.resolve(abs(at(BINARIES.profundum)), '../../..');
  const { check, finish } = checkList(LANE, RECORD_CHECKS, say);
  /** null, or how the child ended when it did not succeed. */
  const problemOf = ({ label, exitCode, timedOut, stdout, stderr }) => (exitCode === 0 && !timedOut ? null
    : { label, exitCode, timedOut, tail: `${stdout}${stderr}`.trim().split(/\r?\n/).slice(-15) });
  const command = async (name, ...args) =>
    problemOf(await seams.app(`krate-demo ${name}`, [name, ...args], { log: inWork(`logs/${name}.log`) }));

  const steps = async () => {
    let problem = await command('init', project, '--module', bundle);
    if (problem === null) {
      seedProject(project); // before `metadata`, whose host sessions need the seed too
      writeJson(path.join(project, 'demo.json'), demo);
      problem = await command('metadata', project, '--host', host, '--sidecar', abs(SIDECAR));
    }
    if (!check('project', problem === null, problem)) return;
    problem = await command('validate', project);
    if (!check('validate', problem === null, problem)) return;
    problem = await command('run', project, '--host', host);
    if (!check('run', problem === null, problem)) return;

    const takes = STYLES.map((style) => ({ style, take: takeOf(project, style, app) }));
    const cut = async (name, args) => {
      const ended = problemOf(await seams.tool(`ffmpeg ${name}`, ffmpeg, args, { cwd: work, log: inWork(`logs/${name}.log`) }));
      return ended ?? (fs.existsSync(args.at(-1)) ? null : `${name} was not written`);
    };
    const clips = {};
    const clipProblems = [];
    for (const { style, take } of takes) {
      const file = inWork(`clip-${style}.mp4`);
      const wrong = await cut(path.basename(file), clipArgs(take, file));
      if (wrong === null) clips[style] = sha256File(file);
      else clipProblems.push(wrong);
    }
    const stillProblems = [];
    for (const { style, take } of takes) {
      const file = inWork(`still-${style}.png`);
      const wrong = await cut(path.basename(file), stillArgs(take, file));
      if (wrong !== null) stillProblems.push(wrong);
      else if (pngSize(file) !== take.window) stillProblems.push(`${path.basename(file)} is ${pngSize(file)}, the window ${take.window}`);
    }
    const cutAll = check('clips', clipProblems.length === 0, clipProblems);
    if (!check('stills', stillProblems.length === 0, stillProblems) || !cutAll) return;
    for (const style of STYLES) fs.copyFileSync(inWork(`still-${style}.png`), path.join(out, `still-${style}.png`));
    writeJson(inWork(RECORDING), { schemaVersion: 1, binaries, clips });
  };

  let stopped = null;
  try {
    await steps();
  } catch (err) {
    stopped = errText(err);
  }
  try {
    const left = await leftoverProblems(seams.hosts, seams.hostGoneMs);
    check('noHostLeft', left.length === 0, left);
  } catch (err) {
    check('noHostLeft', false, errText(err)); // an unreadable list never counts as "none left"
  }

  const done = fs.existsSync(inWork(RECORDING));
  if (done) {
    check('choice', false, 'no answer yet');
    say('\nThe clips, in this order; the last one is today\'s frame, for comparison:');
    for (const style of STYLES) say(`  ${style}: ${inWork(`clip-${style}.mp4`)}`);
    say(`\nThe user watches them and chooses one look, and says which others stay beside it. Then:`);
    say(`  node ${SCRIPT} choose --look <name> [--keep <name>...]     (${LOOKS.join(', ')})\n`);
  }
  const { lastLine } = finish(stopped);
  say(lastLine);
  return 1; // the choice is open, whatever else passed
}

// ---- choose -----------------------------------------------------------------------------------------------------------

class UsageError extends Error {
  constructor() {
    super(USAGE);
  }
}

/** `--look <name> [--keep <name>...]`; --keep may also be given several times. */
function answerOf(args) {
  const given = { '--look': [], '--keep': [] };
  let option = null;
  for (const [i, arg] of args.entries()) {
    if (Object.hasOwn(given, arg)) {
      if (args[i + 1] === undefined || args[i + 1].startsWith('--')) throw new UsageError();
      option = arg;
    } else if (option === null || arg.startsWith('--')) {
      throw new UsageError();
    } else {
      given[option].push(arg);
    }
  }
  const { '--look': looks, '--keep': keep } = given;
  if (looks.length !== 1) throw new UsageError();
  const [look] = looks;
  for (const name of [look, ...keep]) {
    if (!LOOKS.includes(name)) throw new Error(`${name} is none of the looks: ${LOOKS.join(', ')}`);
  }
  const twice = keep.find((name, i) => keep.indexOf(name) !== i);
  if (twice !== undefined) throw new Error(`--keep names ${twice} twice`);
  if (keep.includes(look)) throw new Error(`--keep names ${look}, the chosen look; it stays anyway`);
  return { look, keep };
}

function choose(args, { repo, scratch, say }) {
  const { look, keep } = answerOf(args);
  const inWork = (name) => path.join(abs(scratch), name);
  if (!fs.existsSync(inWork(RECORDING))) throw new Error('there are no five clips; run this script with `record` first');
  const { binaries, clips } = readVersioned(inWork(RECORDING), { what: 'recording' });
  const wrong = STYLES.map((style) => `clip-${style}.mp4`)
    .filter((name, i) => !fs.existsSync(inWork(name)) || sha256File(inWork(name)) !== clips[STYLES[i]]);
  if (wrong.length > 0) throw new Error(`${wrong.join(', ')}: missing or changed since the recording; run this script with \`record\` again`);

  const { check, finish } = checkList(LANE, CHOOSE_CHECKS, say);
  check('clips', true);
  const result = { schemaVersion: 1, lane: 's23', passed: true, look, keep, binaries, date: new Date().toISOString() };
  const file = path.posix.join(repo, OUT, 'result.json');
  writeJson(file, redactor(os.homedir(), '<home>')(result));
  check('choice', true);
  say(`demo_focus becomes ${look}; beside it ${keep.length > 0 ? keep.join(', ') : 'nothing'} stays. Record ${OUT}/result.json`);
  say(finish(null).lastLine);
  return 0;
}

// ---- main -------------------------------------------------------------------------------------------------------------

/** The command line; gives the exit code. The seams are for the tests; `repo` is where a repository-relative path starts. */
export async function main(argv, seams = {}) {
  const all = { ...SEAMS, ...seams };
  const [mode, ...rest] = argv;
  let ready;
  try {
    if (mode === 'choose') return choose(rest, all);
    if (mode !== 'record' || rest.length > 0) throw new UsageError();
    ready = await recordPreconditions(all);
  } catch (err) {
    all.say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  return record(ready, all);
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
