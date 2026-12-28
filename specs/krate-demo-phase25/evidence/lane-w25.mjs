// lane-w25.mjs -- lane W25 of Krate Demo Phase 25: the later MIDI actions in two real recordings (specs/krate-demo-phase25
// tasks.md T023; plan 10.2; spec SC-018). Lane code: never a gate, never shipped. Run by the main loop only, on the user's
// unlocked desktop, after lane B25 passed for HEAD; no agent runs it. Builds nothing, installs nothing, asks nothing, opens
// no socket and generates no input.
//
// CLI: node specs/krate-demo-phase25/evidence/lane-w25.mjs        (no arguments)
//
// What the user does first: unlocks the desktop, turns notifications off, leaves mouse and keyboard alone until the last
// line. FFmpeg is on PATH or in KRATE_DEMO_FFMPEG.
//
// Preconditions (exit 2 naming the cause, before anything is launched or written): lane B25's record passed for HEAD and
// the host, the fixture and Profundum still have the recorded SHA-256; both demo files (T076), the second with its
// set_parameter at 2000 ms; no uncommitted source; Windows with an unlocked desktop; no other host process and no build or
// test running; FFmpeg found by the capture controller's own rule.
//
// Steps: the two window cases that the build stage leaves out; run 1 of w25-five-actions.json to its end; run 2 of
// w25-abort.json, aborted by the line `abort` on the stdin of `krate-demo run` when the loop reaches the action at 2000 ms;
// the list of host processes. Each run has a project of its own in a new folder below SCRATCH_DIR, which stays.
//
// Record: records/lane-w25/ (replaced by each run that passes the preconditions): result.json, runs/<name>/ (run record,
// events, execution logs). Projects, videos and command logs stay in the new folder.
//
// Exit codes: 0 passed; 1 a check failed; 2 usage or a failed precondition. The last line is `lane-w25: PASS <n>/<n> checks`
// or names what failed.

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import { requireCommittedSources } from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import { BINARIES } from '../../krate-demo-phase12/evidence/lane-b12-build.mjs';
import { exitProblems } from '../../krate-demo-phase12/evidence/lane-c12.mjs';
import {
  abs, APP_DIR, bundleOf, busyMachine, checkList, errText, headCommit, hostProcesses, loadApp, MAIN_TS, runApp, runChild,
  sha256File, writeJson,
} from '../../krate-demo-phase16/evidence/lane-common.mjs';

const EVIDENCE = 'specs/krate-demo-phase25/evidence';
const SCRIPT = `${EVIDENCE}/lane-w25.mjs`;
const B25_RESULT = `${EVIDENCE}/records/lane-b25/result.json`;
const OUT = `${EVIDENCE}/records/lane-w25`;
const SIDECAR = 'plugins/profundum/demo/metadata.json';

export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase25';
export const PROJECTS = Object.freeze({ fiveActions: `${EVIDENCE}/w25-five-actions.json`, abort: `${EVIDENCE}/w25-abort.json` });
export const RUN_CONFIGURATION = 'specs/krate-demo-phase12/evidence/projects/profundum/run-configuration.json';
// What this lane loads, at the paths lane B12 built them; lane B25 builds in the same tree.
export const B25_BINARIES = Object.freeze({
  krateDemoHost: BINARIES.krateDemoHost, fixture: BINARIES.fixture, profundum: BINARIES.profundum,
});

const ABORT_AT_MS = 2000;
const RELEASED = 'released 0 notes and 2 controllers';
const RETURN_LINES = 2;

// The MIDI message each of the five actions gives in the execution log (plan 4.5).
const KINDS = {
  pitch_bend: () => ({ type: 'pitchBend' }),
  mod_wheel: () => ({ type: 'controlChange', controller: 1 }),
  sustain_pedal: () => ({ type: 'controlChange', controller: 64 }),
  aftertouch: () => ({ type: 'channelPressure' }),
  control_change: ({ controller }) => ({ type: 'controlChange', controller }),
};

const PLANNED = {
  'window.presentation': 'presentation-fixture.test.ts passed',
  'window.b13': 'the case "spec B-13" of host-real.test.ts passed',
  'run1.completed': 'the run of the five actions completed',
  'run1.actions': 'no action failed',
  'run1.kinds': 'the execution log has the entries of all five actions',
  'run1.noReturn': 'the host returned no controller, the file did',
  'run2.aborted': 'the second run was aborted',
  'run2.cleanup': 'every cleanup step is ok',
  'run2.detail': `the cleanup ${RELEASED}`,
  'run2.returns': `the host log has ${RETURN_LINES} return_controller lines`,
  noHostLeft: 'no host process is left',
};

const POLL_MS = 10; // run events
// Hang guards, never timing bars.
const RUN_GUARD_MS = 30 * 60_000;
const COMMAND_GUARD_MS = 10 * 60_000;
const HOST_GONE_MS = 5000;

const readJson = (file) => JSON.parse(fs.readFileSync(abs(file), 'utf8'));
const readLines = (file) => fs.readFileSync(file, 'utf8').split('\n').filter((l) => l.trim() !== '').map((l) => JSON.parse(l));

// ---- the preconditions ------------------------------------------------------------------------------------------------

/**
 * Lane B25's record when it passed for `head` and each file of B25_BINARIES still has the SHA-256 recorded for its path.
 * Throws naming the first that does not hold. The seams are for the tests.
 */
export function requireLaneB25({ readJson: read = readJson, head = headCommit(), sha256 = sha256File } = {}) {
  let record;
  try {
    record = read(B25_RESULT);
  } catch (err) {
    throw new Error(`run lane B25 first (${B25_RESULT}: ${errText(err)})`);
  }
  if (record?.head !== head) {
    throw new Error(`run lane B25 first (${B25_RESULT} names HEAD ${record?.head ?? '(none)'}, required is HEAD ${head})`);
  }
  if (record.passed !== true) throw new Error(`lane B25 did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  for (const file of Object.values(B25_BINARIES)) {
    const recorded = Object.values(record.binaries ?? {}).find((b) => b?.path === file)?.sha256;
    if (recorded === undefined) throw new Error(`lane B25's record holds no SHA-256 of ${file}`);
    if (sha256(file) !== recorded) throw new Error(`${file} changed since lane B25`);
  }
  return record;
}

/** The path of the set_parameter that starts at ABORT_AT_MS in its segment; null without one. Only a wait takes time. */
export function abortSignalPath(demo) {
  for (const [i, segment] of demo.segments.entries()) {
    let atMs = 0;
    for (const [j, action] of segment.actions.entries()) {
      if (action.type === 'set_parameter' && atMs === ABORT_AT_MS) return `/segments/${i}/actions/${j}`;
      if (action.type === 'wait') atMs += action.durationMs;
    }
  }
  return null;
}

async function preconditions(requireB25, projects) {
  const b25 = requireB25();
  const demos = Object.fromEntries(Object.entries(projects).map(([name, file]) => [name, readJson(file)]));
  const signal = abortSignalPath(demos.abort);
  if (signal === null) throw new Error(`${projects.abort} has no set_parameter at ${ABORT_AT_MS} ms`);
  requireCommittedSources();

  if (process.platform !== 'win32') throw new Error('lane W25 runs on the Windows desktop only');
  const app = await loadApp({
    'src/capture/win32-query.ts': ['notificationState'],
    'src/capture/seams.ts': ['productionSeams'],
    'src/capture/ffmpeg-recorder.ts': ['locateTools'],
    'src/engine/execution-log.ts': ['readExecutionLog'],
    'src/engine/jobs.ts': ['readRunRecord', 'parseRunEvent'],
  });
  const desktop = await app.notificationState(app.productionSeams.runTool, { ...process.env });
  if (['QUNS_NOT_PRESENT', 'unknown'].includes(desktop)) throw new Error(`the desktop is not known to be unlocked (${desktop})`);
  const running = hostProcesses();
  if (running.length > 0) throw new Error(`another host process runs: ${running.join(', ')}`);
  const busy = busyMachine();
  if (busy) throw new Error(`the machine is busy: ${busy}`);
  const tools = app.locateTools({ ...process.env }, fs.existsSync);
  if ('missing' in tools) throw new Error(`FFmpeg missing: ${tools.missing}`);
  return { b25, demos, signal, app };
}

// ---- the window cases -------------------------------------------------------------------------------------------------

/** The two real-host cases that open an editor window, as lane C12 ran them. */
export function windowCases({ hostExe, fixture, reportDir }) {
  const env = { KRATE_DEMO_HOST_EXE: hostExe, KRATE_DEMO_FIXTURE_VST3: fixture, KRATE_DEMO_PRESENTATION_EDITOR: '1' };
  return [
    ['window.presentation', 'presentation-fixture.test.ts'],
    ['window.b13', 'host-real.test.ts', '-t', 'spec B-13'],
  ].map(([id, file, ...filter]) => {
    const report = `${reportDir}/${file}.json`;
    return { id, env, report, args: ['node_modules/vitest/vitest.mjs', 'run', '--config', 'vitest.host.config.ts',
      `tests/host-real/${file}`, ...filter, '--reporter=default', '--reporter=json', `--outputFile.json=${report}`] };
  });
}

export function windowCaseProblems({ exitCode, timedOut, numPassedTests, numFailedTests }) {
  return exitCode === 0 && !timedOut && numPassedTests > 0 && numFailedTests === 0 ? []
    : [`exit ${exitCode}${timedOut ? ' by the hang guard' : ''}, ${numPassedTests} passed, ${numFailedTests} failed`];
}

// ---- judging the runs -------------------------------------------------------------------------------------------------
// A run is { label, exit: { code }, timedOut, record, logs, hostLines }: its run record, the execution log of each segment
// with its `segmentId`, and the parsed host log of its sessions. Each check gives its problems, none when it holds.

const NO_LOG = ['no execution log'];
const returnLines = ({ hostLines }) => hostLines.filter((l) => l.event === 'return_controller').length;

function kindProblems(demo, { logs }) {
  if (logs.length === 0) return NO_LOG;
  const actions = demo.segments.flatMap((s, i) => s.actions.map((action, j) => ({ path: `/segments/${i}/actions/${j}`, action })))
    .filter(({ action }) => action.type === 'midi');
  return Object.entries(KINDS).flatMap(([name, messageOf]) => {
    const own = actions.filter(({ action }) => action.action === name);
    if (own.length === 0) return [`no ${name} in the file`];
    return own.flatMap(({ path: at, action }) => {
      const { type, controller } = messageOf(action);
      const midi = logs.flatMap((l) => l.actions).find((a) => a.path === at)?.midi ?? [];
      return midi.some((m) => m.type === type && m.controller === controller) ? [] : [`${at} (${name}): no ${type} entry in the log`];
    });
  });
}

/** Run 1: the five actions, each controller returned by the file itself. */
export function judgeFiveActions(demo, run) {
  const { logs, hostLines } = run;
  const count = returnLines(run);
  return {
    'run1.completed': exitProblems(run, 0, 'completed'),
    'run1.actions': logs.length === 0 ? NO_LOG : logs.flatMap((l) => l.actions).filter((a) => a.status !== 'ok')
      .map((a) => `${a.path}: status ${a.status}`),
    'run1.kinds': kindProblems(demo, run),
    'run1.noReturn': hostLines.length === 0 ? ['the host log is empty'] : count === 0 ? [] : [`${count} return_controller line(s)`],
  };
}

/** Run 2: aborted while the pedal and the wheel are away from their defaults. */
export function judgeAbort(run) {
  const { logs } = run;
  const count = returnLines(run);
  // Each step's detail ends with how long it took (src/engine/cleanup.ts `step`).
  const released = logs[0]?.cleanup.notesReleased.detail?.replace(/ \(\d+ ms\)$/, '');
  return {
    'run2.aborted': exitProblems(run, 5, 'aborted'),
    'run2.cleanup': logs.length === 0 ? NO_LOG : logs.flatMap((l) => Object.entries(l.cleanup))
      .filter(([, step]) => step.result !== 'ok').map(([name, step]) => `${name}: ${JSON.stringify(step)}`),
    'run2.detail': logs.length === 0 ? NO_LOG : released === RELEASED ? [] : [`"${released}", required is "${RELEASED}"`],
    'run2.returns': count === RETURN_LINES ? [] : [`${count} return_controller line(s), required are ${RETURN_LINES}`],
  };
}

/** The host processes still there after `waitMs`. */
export async function leftoverProblems(list = hostProcesses, waitMs = HOST_GONE_MS) {
  const deadline = Date.now() + waitMs;
  let left = list();
  while (left.length > 0 && Date.now() < deadline) {
    await delay(500);
    left = list();
  }
  return left.length === 0 ? [] : [`krate_demo_host.exe left: ${left.join(', ')}`];
}

// ---- the runs ---------------------------------------------------------------------------------------------------------

export function newWorkFolder(root = SCRATCH_DIR) {
  fs.mkdirSync(root, { recursive: true });
  return fs.mkdtempSync(path.join(root, 'w25-'));
}

/**
 * Runs `node <args>` from the application's folder and follows the events of the one run in `projectDir`. The line `abort`
 * goes to its stdin at the action_started event of the action `signal`; its stdin ends with the run. Resolves
 * { label, exit: { code }, timedOut, runDir }, runDir null when no run was begun.
 */
export async function recordedRun(label, { args, projectDir, log, env = {}, signal, parseEvent }) {
  const runsDir = path.join(projectDir, 'execution', 'runs');
  const fd = fs.openSync(log, 'w');
  const child = spawn(process.execPath, args, {
    cwd: APP_DIR, env: { ...process.env, ...env }, windowsHide: true, stdio: ['pipe', fd, fd],
  });
  child.stdin.on('error', () => {}); // the child ended first
  let runDir = null;
  let seen = 0;
  let refused = null;
  const look = () => {
    if (refused !== null) return;
    try {
      const [name] = fs.existsSync(runsDir) ? fs.readdirSync(runsDir) : [];
      if (name === undefined) return;
      runDir = path.join(runsDir, name);
      const events = path.join(runDir, 'run-events.jsonl');
      if (!fs.existsSync(events)) return;
      // The last piece is empty, or a line still being written.
      for (const line of fs.readFileSync(events, 'utf8').split('\n').slice(0, -1).slice(seen)) {
        seen += 1;
        const event = parseEvent(line);
        if (signal !== null && event.type === 'action_started' && event.path === signal) child.stdin.write('abort\n');
        if (event.type === 'run_ended') child.stdin.end();
      }
    } catch (err) {
      refused = err;
      child.stdin.end();
    }
  };
  let timedOut = false;
  const timer = setInterval(look, POLL_MS);
  const guard = setTimeout(() => {
    timedOut = true;
    spawnSync('taskkill', ['/F', '/T', '/PID', String(child.pid)], { windowsHide: true, timeout: 60_000 });
  }, RUN_GUARD_MS);
  try {
    const code = await new Promise((resolve, reject) => {
      child.once('error', reject);
      child.once('exit', resolve);
    });
    look();
    if (refused !== null) throw new Error(`${label}: run-events.jsonl refused: ${errText(refused)}`);
    return { label, exit: { code }, timedOut, runDir };
  } finally {
    clearInterval(timer);
    clearTimeout(guard);
    fs.closeSync(fd);
  }
}

// What a run left, for the judging, with the record's copies in OUT.
function collect(run, projectDir, app) {
  const left = { ...run, record: null, logs: [], hostLines: [] };
  const recordFile = run.runDir === null ? null : path.join(run.runDir, 'run-record.json');
  if (recordFile === null || !fs.existsSync(recordFile)) return left;
  const out = abs(`${OUT}/runs/${run.label}`);
  fs.mkdirSync(out, { recursive: true });
  for (const name of ['run-record.json', 'run-events.jsonl']) fs.copyFileSync(path.join(run.runDir, name), path.join(out, name));

  left.record = app.readRunRecord(fs.readFileSync(recordFile, 'utf8'));
  for (const { id, attempts } of left.record.segments) {
    const attempt = attempts.findLast((a) => a.logPath !== null);
    if (attempt === undefined) continue;
    const file = path.resolve(projectDir, attempt.logPath);
    fs.copyFileSync(file, path.join(out, `execution-log-${id}.json`));
    left.logs.push({ ...app.readExecutionLog(fs.readFileSync(file, 'utf8')), segmentId: id });
  }
  left.hostLines = left.record.hostSessions.flatMap(({ record }) => (record === null ? [] : readLines(record.hostLog)));
  return left;
}

// ---- main -------------------------------------------------------------------------------------------------------------

async function lane({ b25, demos, signal, app }, projects, say) {
  const work = newWorkFolder();
  const temp = path.join(work, 'tmp');
  const logs = path.join(work, 'logs');
  for (const dir of [temp, logs]) fs.mkdirSync(dir);
  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });

  const env = { TEMP: temp, TMP: temp };
  const hostExe = abs(B25_BINARIES.krateDemoHost);
  const { check, finish } = checkList('lane-w25', PLANNED, say);
  const judge = (judged) => {
    for (const [id, problems] of Object.entries(judged)) check(id, problems.length === 0, problems);
  };
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head: b25.head, workFolder: work.replaceAll('\\', '/'),
    binaries: Object.fromEntries(Object.entries(B25_BINARIES).map(([key, file]) => [key, { path: file, sha256: sha256File(file) }])),
    abortSignal: signal, windowCases: [], runs: [],
  };

  const command = async (label, args) => {
    const r = await runApp(label, args, { env, log: path.join(logs, `${label}.log`), guardMs: COMMAND_GUARD_MS });
    if (r.exitCode !== 0) throw new Error(`${label}: exit ${r.exitCode}, required is 0 (${path.join(logs, `${label}.log`)})`);
  };
  const recorded = async (label, demoFile, abortAt) => {
    const projectDir = path.join(work, label);
    await command(`${label}-init`, ['init', projectDir, '--module', bundleOf(B25_BINARIES.profundum)]);
    // The sessions of `metadata` are seeded too, so the run configuration comes first.
    fs.copyFileSync(abs(demoFile), path.join(projectDir, 'demo.json'));
    fs.copyFileSync(abs(RUN_CONFIGURATION), path.join(projectDir, 'run-configuration.json'));
    await command(`${label}-metadata`, ['metadata', projectDir, '--host', hostExe, '--sidecar', abs(SIDECAR)]);
    const run = collect(await recordedRun(label, { args: [MAIN_TS, 'run', projectDir, '--host', hostExe], projectDir,
      log: path.join(logs, `${label}-run.log`), env, signal: abortAt, parseEvent: app.parseRunEvent }), projectDir, app);
    record.runs.push({ label, exitCode: run.exit.code, state: run.record?.state ?? null, returnControllerLines: returnLines(run),
      cleanup: run.logs.map((l) => l.cleanup) });
    return run;
  };

  let stopped = null;
  try {
    for (const c of windowCases({ hostExe, fixture: bundleOf(B25_BINARIES.fixture), reportDir: logs.replaceAll('\\', '/') })) {
      const r = await runChild(c.id, process.execPath, c.args,
        { cwd: APP_DIR, env: { ...env, ...c.env }, log: path.join(logs, `${c.id}.log`), guardMs: COMMAND_GUARD_MS });
      const { numPassedTests, numFailedTests } = fs.existsSync(c.report) ? readJson(c.report) : {};
      const result = { exitCode: r.exitCode, timedOut: r.timedOut, numPassedTests, numFailedTests };
      record.windowCases.push({ id: c.id, ...result });
      judge({ [c.id]: windowCaseProblems(result) });
    }
    judge(judgeFiveActions(demos.fiveActions, await recorded('five-actions', projects.fiveActions, null)));
    judge(judgeAbort(await recorded('abort', projects.abort, signal)));
  } catch (err) {
    stopped = errText(err);
    say(`stopped: ${stopped}`);
  }
  try {
    judge({ noHostLeft: await leftoverProblems() });
  } catch (err) {
    judge({ noHostLeft: [errText(err)] }); // an unreadable list never counts as "none left"
  }

  const { checks, pass, lastLine } = finish(stopped);
  writeJson(`${OUT}/result.json`, { ...record, stopped, checks, passed: pass, lastLine, finishedAt: new Date().toISOString() });
  say(`record ${OUT}/result.json`);
  say(lastLine);
  return pass ? 0 : 1;
}

/** The command line; returns the exit code. The seams are for the tests. */
export async function main(argv, { requireB25 = requireLaneB25, projects = PROJECTS, say = console.log } = {}) {
  if (argv.length !== 0) {
    console.error(`lane-w25: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }
  let pre;
  try {
    pre = await preconditions(requireB25, projects);
  } catch (err) {
    say(`lane-w25: refused: ${errText(err)}`);
    return 2;
  }
  try {
    return await lane(pre, projects, say);
  } catch (err) {
    say(`lane-w25: FAIL the lane did not end: ${errText(err)}`);
    return 1;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
