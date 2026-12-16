// spike-headless.mjs -- SC-019's headless run of the Phase 1 host spike on the build-tree fixture bundle
// (specs/krate-demo-phase3 tasks.md T120 and T154; plan §1 stage 5, §3.6 "Why hold_ui" and "Teardown", §7.4 "SC-019";
// FR-027 to FR-029, DS12, FR-066). Probe code: never shipped. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase3/evidence/spike-headless.mjs --out <json> [--of-record]
//   --out <json>   the record; the spike log is copied next to it as <same name>.log
//   --of-record    T154's run of record: fails unless the header reads kApiVersion {1, 0} and the schema set in the tree
//                  has the $id prefix urn:krate-demo:presentation:v1:
//
// Version-neutral: the expected version is kApiVersion as presentation_contract.h defines it (readApiVersionFromHeader)
// and every answer is validated against the schema set in the tree (ajvForSchemasInTree); both are printed.
// The seven checks of plan §7.4, in order:
//   1. load, then presentation_supported answers true (before the UI thread is held: it is On::Ui).
//   2. The DS12 discriminator: hold_ui {ms: 3000}, then, without waiting, the six editor-independent presentation_call
//      requests; each answer arrives before hold_ui's (reply order and receive timestamps), is schema-valid, and
//      negotiate returns kApiVersion. An answer after hold_ui's, a hang (10 s guard per call) or a crash refutes DS12.
//   3. perform_presentation_action select answers the editor_unavailable error document (headless: no editor).
//   4. Every presentation_call_entered in the spike log is on the RPC (ipc) thread, which differs from the UI thread.
//   5. The window-free argument rows of popup_close_timer, editor_open {topmost} and hold_ui.
//   6. 50 presentation_call get_presentation_schema requests, then stop, without waiting: exit 0, no crash dump,
//      presentation_stopped before the first stop_step, no presentation_stop_timeout, every call answered (document or
//      kWrongState) or unanswered only because the stream closed after stop's reply, and no presentation_call_entered
//      after presentation_stopped beyond the kWrongState answers.
//   7. No crash, no forced kill, and a clean exit on stop.
// Containment: every call has a 10 s hang guard; a timeout kills the spike through makeSpikeKiller (launchSpike's
// onTimeout), and a spike still alive after stop is killed and the kill recorded.
//
// Exit codes: 0 every check passed; 1 a check failed (the last line names which, and whether DS12 is refuted); 2 usage,
// a missing input or a busy machine (nothing launched).

import fs from 'node:fs';
import path from 'node:path';

import { ajvForSchemasInTree, busyMachine, readApiVersionFromHeader, REPO_ROOT, writeJson } from './lane-common.mjs';
import { launchSpike, RpcError, TimeoutError } from '../../../apps/krate-demo/probes/driver/probe-driver.mjs';
import { checkRemoved } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';

const SPIKE_EXE = path.join(REPO_ROOT, 'build', 'krate-demo-probes', 'bin', 'Release', 'krate_demo_host_spike.exe');
const BUNDLE = 'build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3'; // explicit build-tree path, never a system folder
const SETTINGS_NAME = 'KrateDemoFixture'; // the redirected APPDATA's settings directory name (launch-env.mjs makeLaunchEnv)
const WORK_ROOT = 'F:/tmp/krate-demo-phase3/spike-headless';

const CALL_TIMEOUT_MS = 10_000; // the hang guard per call (plan §7.4 check 2)
const EXIT_WAIT_MS = 10_000;
const HOLD_MS = 3000;
const STOP_BURST = 50;

// Phase 1 plan §3.3 error codes (apps/krate-demo/probes/host-spike/src/presentation_methods.cpp:47-50).
const K_INVALID_PARAMS = -32602;
const K_WRONG_STATE = -32010;
const K_NEEDS_WINDOW = -32013;

const OF_RECORD_VERSION = { major: 1, minor: 0 };
const OF_RECORD_PREFIX = 'urn:krate-demo:presentation:v1:';

const USAGE = 'usage: node specs/krate-demo-phase3/evidence/spike-headless.mjs --out <json> [--of-record]';

const T0 = process.hrtime.bigint();
const nowMs = () => Number(process.hrtime.bigint() - T0) / 1e6;
const round = (ms) => Math.round(ms * 1000) / 1000;
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const within = (promise, ms, fallback = null) => Promise.race([promise, sleep(ms).then(() => fallback)]);
const sameVersion = (a, b) => a !== null && typeof a === 'object' && a.major === b.major && a.minor === b.minor;
const stemOf = (operation) => operation.replace(/_/g, '-');

function parseArgs(argv) {
  const opts = { ofRecord: false };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--of-record') opts.ofRecord = true;
    else if (a === '--out' && i + 1 < argv.length) opts.out = argv[++i];
    else throw new Error(`unknown or incomplete argument "${a}"`);
  }
  if (!opts.out) throw new Error('--out is required');
  if (!/\.json$/i.test(opts.out)) throw new Error('--out must name a .json file');
  return opts;
}

// Crash dump folders: the gate's (tools/test-crash-dumps.js) and WER LocalDumps' default (Phase 1 ipc-probe.mjs).
function dumpFolders() {
  const list = (dir) => {
    if (!dir) return { dir: null, state: 'variable not set', files: [] };
    if (!fs.existsSync(dir)) return { dir, state: 'absent', files: [] };
    const files = fs.readdirSync(dir, { withFileTypes: true }).filter((e) => e.isFile()).map((e) => {
      const st = fs.statSync(path.join(dir, e.name));
      return { name: e.name, size: st.size, mtimeMs: st.mtimeMs };
    });
    return { dir, state: 'present', files };
  };
  const local = process.env.LOCALAPPDATA;
  return [list('f:/tmp/crashdumps'), list(local ? path.join(local, 'CrashDumps') : null)];
}

function newDumpFiles(before, after) {
  const out = [];
  after.forEach((a, i) => {
    const seen = new Map((before[i].files ?? []).map((f) => [f.name, f.mtimeMs]));
    for (const f of a.files ?? []) if (seen.get(f.name) !== f.mtimeMs) out.push(path.join(a.dir, f.name));
  });
  return out;
}

function readLog(file) {
  if (!fs.existsSync(file)) return [];
  return fs.readFileSync(file, 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '').map((l, index) => {
    try {
      return { index, ...JSON.parse(l) };
    } catch {
      return { index, event: '(unparsed)', text: l };
    }
  });
}

const errInfo = (err) => ({ name: err?.name, message: err?.message, code: err?.code, data: err?.data });

async function main(argv) {
  let opts;
  try {
    opts = parseArgs(argv);
  } catch (err) {
    process.stderr.write(`${err.message}\n${USAGE}\n`);
    return 2;
  }
  const outFile = path.resolve(opts.out);
  const logOut = outFile.replace(/\.json$/i, '.log');

  // Inputs before anything is launched.
  let version;
  let schemas;
  try {
    version = readApiVersionFromHeader();
    schemas = ajvForSchemasInTree();
    for (const file of [SPIKE_EXE, path.join(REPO_ROOT, BUNDLE)]) {
      if (!fs.existsSync(file)) throw new Error(`${path.relative(REPO_ROOT, file)} missing (built by the phase gate)`);
    }
  } catch (err) {
    process.stderr.write(`spike-headless: ${err.message}\n`);
    return 2;
  }
  const versionText = `${version.major}.${version.minor}`;
  console.log(`apiVersion ${versionText} (kApiVersion, plugins/shared/src/presentation/presentation_contract.h)`);
  console.log(`schemas ${schemas.idPrefix}* (apps/krate-demo/contracts/presentation/*.schema.json)`);

  const record = {
    script: 'specs/krate-demo-phase3/evidence/spike-headless.mjs',
    command: ['node', path.relative(REPO_ROOT, process.argv[1]).split(path.sep).join('/'), ...process.argv.slice(2)].join(' '),
    task: opts.ofRecord ? 'T154 (SC-019 run of record)' : 'T120 (early DS12 check, not SC-019 evidence)',
    ofRecord: opts.ofRecord,
    startedAt: new Date().toISOString(),
    apiVersion: version,
    schemaIdPrefix: schemas.idPrefix,
    exe: path.relative(REPO_ROOT, SPIKE_EXE).split(path.sep).join('/'),
    bundle: BUNDLE,
    checks: [],
  };

  if (opts.ofRecord && (!sameVersion(version, OF_RECORD_VERSION) || schemas.idPrefix !== OF_RECORD_PREFIX)) {
    record.ofRecordRefused = `read apiVersion ${versionText} and prefix ${schemas.idPrefix}; the run of record needs `
      + `${OF_RECORD_VERSION.major}.${OF_RECORD_VERSION.minor} and ${OF_RECORD_PREFIX}`;
    record.lastLine = `spike-headless: FAIL (--of-record: ${record.ofRecordRefused}); nothing launched`;
    writeJson(outFile, record);
    console.log(record.lastLine);
    return 1;
  }

  let busy;
  try {
    busy = busyMachine();
  } catch (err) {
    process.stderr.write(`spike-headless: ${err.message}\n`);
    return 2;
  }
  if (busy) {
    console.log(`spike-headless: refused: the machine is busy: ${busy}`);
    return 2;
  }

  const workDir = path.join(WORK_ROOT, new Date().toISOString().replace(/[:.]/g, '-'));
  record.workDir = workDir;
  const dumpsBefore = dumpFolders();

  // ---- launch --------------------------------------------------------------------------------------------------
  const rx = [];          // every protocol line received after ready: { seq, tMs, id, method }
  const calls = [];       // every call: { label, method, params, id, sentMs, outcome }
  const notifications = [];
  const streamErrors = [];
  const stray = { bytes: 0, lines: 0 };
  let spawned;
  try {
    spawned = await launchSpike({
      exe: SPIKE_EXE,
      steps: { probe: 1, module: BUNDLE, plugin: SETTINGS_NAME, mode: 'headless' },
      mode: 'headless',
      transport: 'stdio',
      recordDir: workDir,
      onStray: (bytes) => { stray.bytes += bytes.length; stray.lines += 1; },
    });
  } catch (err) {
    record.launchError = errInfo(err);
    record.kills = err.kills ?? [];
    record.lastLine = `spike-headless: FAIL (the spike did not start: ${err.message}); DS12 not measured`;
    writeJson(outFile, record);
    console.log(record.lastLine);
    return 1;
  }
  const { client, child, launch, ready } = spawned;
  record.ready = ready;
  record.args = launch.args.map((a) => (a === launch.modulePath ? BUNDLE : a));
  const exited = new Promise((resolve) => {
    if (child.exitCode !== null || child.signalCode !== null) resolve({ code: child.exitCode, signal: child.signalCode });
    else child.once('exit', (code, signal) => resolve({ code, signal, tMs: round(nowMs()) }));
  });
  child.stdin.on('error', (err) => streamErrors.push({ where: 'stdin', ...errInfo(err) }));

  // Receive order and timestamps: every line, stamped as the client parses it, before it settles its call.
  let seq = 0;
  const handleLine = client.handleLine.bind(client);
  client.handleLine = (raw) => {
    let msg = null;
    try {
      msg = JSON.parse(raw.toString('utf8'));
    } catch {
      msg = null;
    }
    rx.push({ seq: seq++, tMs: round(nowMs()), id: msg?.id ?? null, method: msg?.method ?? null });
    handleLine(raw);
  };
  client.onNotification = (msg) => notifications.push({ tMs: round(nowMs()), method: msg.method, params: msg.params });

  // send: one call, never awaited here; the returned promise resolves to its record (never rejects).
  const send = (label, method, params = {}) => {
    const entry = { label, method, params, id: client.nextId, sentMs: round(nowMs()), outcome: null };
    calls.push(entry);
    return client.call(method, params, { timeoutMs: CALL_TIMEOUT_MS }).then(
      (result) => { entry.outcome = { kind: 'result', result }; return entry; },
      (err) => {
        let kind = 'closed';
        if (err instanceof TimeoutError) kind = 'timeout';
        else if (err instanceof RpcError) kind = 'error';
        entry.outcome = { kind, error: errInfo(err) };
        return entry;
      },
    );
  };
  const rxOf = (entry) => rx.find((r) => r.id === entry.id) ?? null;
  const logFile = path.join(workDir, 'spike-log.jsonl');
  const check = (n, title, pass, detail) => {
    record.checks.push({ check: n, title, pass, detail });
    console.log(`check ${n} ${pass ? 'PASS' : 'FAIL'}: ${title}`);
  };

  const ds12 = { refuted: false, reasons: [] };
  let schemaDocument = null;

  // ---- check 1 -------------------------------------------------------------------------------------------------
  {
    const load = await send('1.load', 'load', { modulePath: launch.modulePath });
    const supported = await send('1.presentation_supported', 'presentation_supported', {});
    const pass = load.outcome.kind === 'result' && supported.outcome.kind === 'result'
      && supported.outcome.result?.supported === true;
    check(1, 'load, then presentation_supported answers true', pass, {
      load: load.outcome.kind, supported: supported.outcome.kind === 'result' ? supported.outcome.result : supported.outcome.error,
    });
  }

  // ---- check 2: the DS12 discriminator -------------------------------------------------------------------------
  {
    const requests = [
      ['negotiate_presentation_version', { min: { major: version.major, minor: 0 }, max: { major: version.major, minor: version.minor } }],
      ['get_presentation_capabilities', {}],
      ['get_lifecycle_status', {}],
      ['get_presentation_schema', {}],
      ['get_operation_status', { operationId: 1 }],
      ['cancel_operation', { operationId: 1 }],
    ];
    const requestErrors = [];
    for (const [operation, request] of requests) {
      const validate = schemas.validator(stemOf(operation), 'request');
      if (!validate(request)) requestErrors.push({ operation, errors: validate.errors });
    }
    const hold = send('2.hold_ui', 'hold_ui', { ms: HOLD_MS });
    const six = requests.map(([operation, request]) => send(`2.${operation}`, 'presentation_call', { operation, request }));
    const holdEntry = await hold;
    const sixEntries = await Promise.all(six);
    const holdRx = rxOf(holdEntry);
    const rows = sixEntries.map((e) => {
      const r = rxOf(e);
      const operation = e.params.operation;
      const response = e.outcome.kind === 'result' ? e.outcome.result?.response : undefined;
      let valid = false;
      let errors = null;
      if (response !== undefined) {
        const validate = schemas.validator(stemOf(operation), 'response');
        valid = validate(response);
        errors = valid ? null : validate.errors;
      }
      const beforeHold = r !== null && holdRx !== null && r.seq < holdRx.seq && r.tMs <= holdRx.tMs;
      const row = {
        operation, outcome: e.outcome.kind, rxSeq: r?.seq ?? null, rxMs: r?.tMs ?? null,
        latencyMs: r ? round(r.tMs - e.sentMs) : null, beforeHold, schemaValid: valid,
        entryThread: e.outcome.result?.entryThread ?? null,
      };
      if (errors) row.schemaErrors = errors;
      if (e.outcome.kind !== 'result') row.error = e.outcome.error;
      else if (response === undefined) row.transportResult = e.outcome.result?.transportResult ?? null;
      if (operation === 'negotiate_presentation_version') {
        row.agreedVersion = response?.agreedVersion ?? null;
        row.negotiatedEqualsHeader = sameVersion(response?.agreedVersion, version) && sameVersion(response?.apiVersion, version);
      }
      if (operation === 'get_presentation_schema' && valid) schemaDocument = response;
      return row;
    });
    const holdOk = holdEntry.outcome.kind === 'result' && holdEntry.outcome.result?.held === HOLD_MS
      && holdEntry.outcome.result?.thread === 'ui';
    const after = rows.filter((r) => !r.beforeHold);
    const hung = [holdEntry, ...sixEntries].filter((e) => e.outcome.kind === 'timeout').map((e) => e.label);
    const died = child.exitCode !== null || child.signalCode !== null || client.closed;
    if (after.length > 0) ds12.reasons.push(`answered after hold_ui's: ${after.map((r) => r.operation).join(', ')}`);
    if (hung.length > 0) ds12.reasons.push(`hang (10 s guard): ${hung.join(', ')}`);
    if (died) ds12.reasons.push('the spike died during the discriminator');
    ds12.refuted = ds12.reasons.length > 0;
    const negotiate = rows.find((r) => r.operation === 'negotiate_presentation_version');
    const pass = !ds12.refuted && holdOk && requestErrors.length === 0 && rows.every((r) => r.schemaValid)
      && negotiate?.negotiatedEqualsHeader === true;
    check(2, `DS12 discriminator: six presentation_call answers before hold_ui {ms: ${HOLD_MS}}'s`, pass, {
      hold: { outcome: holdEntry.outcome.kind, result: holdEntry.outcome.result ?? holdEntry.outcome.error,
        rxSeq: holdRx?.seq ?? null, rxMs: holdRx?.tMs ?? null, latencyMs: holdRx ? round(holdRx.tMs - holdEntry.sentMs) : null },
      rows,
      lastOfSixBeforeHoldMs: holdRx && rows.every((r) => r.rxMs !== null)
        ? round(holdRx.tMs - Math.max(...rows.map((r) => r.rxMs))) : null,
      requestErrors,
      ds12,
    });
  }

  // ---- check 3: select without an editor -----------------------------------------------------------------------
  {
    const element = schemaDocument?.elements?.find((e) => Array.isArray(e.actions) && e.actions.includes('select')) ?? null;
    let detail;
    let pass = false;
    if (element === null) {
      detail = { reason: 'the schema answer of check 2 holds no element with the select action' };
    } else {
      const request = { elementId: element.id, action: 'select' };
      const entry = await send('3.select', 'presentation_call', { operation: 'perform_presentation_action', request });
      const response = entry.outcome.kind === 'result' ? entry.outcome.result?.response : undefined;
      const validate = schemas.validator('perform-presentation-action', 'response');
      const valid = response !== undefined && validate(response);
      pass = valid && response?.error?.code === 'editor_unavailable';
      detail = { request, outcome: entry.outcome.kind, response: response ?? entry.outcome.error ?? entry.outcome.result,
        schemaValid: valid, schemaErrors: valid ? null : validate.errors ?? null };
    }
    check(3, 'perform_presentation_action select answers editor_unavailable', pass, detail);
  }

  // ---- check 4: entry threads (the log is flushed per line, thread_log.cpp writeLocked) -------------------------
  const entryThreadRule = (lines) => {
    const entered = lines.filter((l) => l.event === 'presentation_call_entered');
    const offIpc = entered.filter((l) => l.thread !== 'ipc' || l.tid !== ready.threads?.ipc);
    return { entered: entered.length, offIpc: offIpc.map((l) => ({ index: l.index, thread: l.thread, tid: l.tid })) };
  };
  const threadsDiffer = Number.isInteger(ready.threads?.ipc) && Number.isInteger(ready.threads?.ui)
    && ready.threads.ipc !== ready.threads.ui;
  const check4At = entryThreadRule(readLog(logFile));
  const check4Index = record.checks.length;
  check(4, 'every presentation_call_entered on the RPC thread, which differs from the UI thread',
    threadsDiffer && check4At.entered >= 7 && check4At.offIpc.length === 0,
    { threads: ready.threads ?? null, threadsDiffer, atCheck4: check4At });

  // ---- check 5: window-free argument rows ----------------------------------------------------------------------
  {
    const rows = [
      ['popup_close_timer', { afterMs: 0, close: 'end_menu' }, K_INVALID_PARAMS],
      ['popup_close_timer', { afterMs: 60001, close: 'end_menu' }, K_INVALID_PARAMS],
      ['popup_close_timer', { afterMs: 1000, close: 'other' }, K_INVALID_PARAMS],
      ['popup_close_timer', { afterMs: 1000, close: 'end_menu' }, K_NEEDS_WINDOW],
      ['editor_open', { topmost: true }, K_NEEDS_WINDOW],
      ['editor_open', { topmost: 'yes' }, K_NEEDS_WINDOW],
      ['hold_ui', { ms: 0 }, K_INVALID_PARAMS],
    ];
    const results = [];
    for (const [method, params, expected] of rows) {
      const entry = await send(`5.${method}`, method, params);
      const code = entry.outcome.kind === 'error' ? entry.outcome.error.code : null;
      results.push({ method, params, expected, outcome: entry.outcome.kind, code, pass: code === expected });
    }
    check(5, 'argument rows of popup_close_timer, editor_open {topmost} and hold_ui', results.every((r) => r.pass), { rows: results });
  }

  // ---- check 6: stop during calls ------------------------------------------------------------------------------
  const burst = [];
  for (let i = 0; i < STOP_BURST; i++) {
    burst.push(send(`6.burst${i + 1}`, 'presentation_call', { operation: 'get_presentation_schema', request: {} }));
  }
  const stopPromise = send('6.stop', 'stop', {});
  const burstEntries = await Promise.all(burst);
  const stopEntry = await stopPromise;
  let exit = await within(exited, EXIT_WAIT_MS);
  if (exit === null) {
    spawned.kill('no exit within 10 s after stop');
    exit = await within(exited, EXIT_WAIT_MS, { code: null, signal: 'no exit event' });
  }
  client.close();
  const dumpsAfter = dumpFolders();
  const newDumps = newDumpFiles(dumpsBefore, dumpsAfter);
  const log = readLog(logFile);
  {
    const stopRx = rxOf(stopEntry);
    const validate = schemas.validator('get-presentation-schema', 'response');
    let documents = 0;
    let wrongState = 0;
    let closedAfterStop = 0;
    const bad = [];
    for (const e of burstEntries) {
      const r = rxOf(e);
      if (e.outcome.kind === 'result' && e.outcome.result?.response !== undefined && validate(e.outcome.result.response)) documents++;
      else if (e.outcome.kind === 'error' && e.outcome.error.code === K_WRONG_STATE) wrongState++;
      else if (e.outcome.kind === 'closed' && r === null && stopEntry.outcome.kind === 'result' && stopRx !== null) closedAfterStop++;
      else bad.push({ label: e.label, outcome: e.outcome.kind, error: e.outcome.error ?? null });
    }
    const stoppedAt = log.findIndex((l) => l.event === 'presentation_stopped');
    const firstStopStep = log.findIndex((l) => l.event === 'stop_step');
    const stopTimeouts = log.filter((l) => l.event === 'presentation_stop_timeout').length;
    const enteredAfterStopped = stoppedAt < 0 ? null
      : log.slice(stoppedAt + 1).filter((l) => l.event === 'presentation_call_entered').length;
    const pass = exit.code === 0 && newDumps.length === 0 && stopEntry.outcome.kind === 'result'
      && stoppedAt >= 0 && firstStopStep >= 0 && stoppedAt < firstStopStep && stopTimeouts === 0 && bad.length === 0
      && enteredAfterStopped !== null && enteredAfterStopped <= wrongState;
    check(6, `stop during ${STOP_BURST} presentation_call requests (plan §3.6 teardown)`, pass, {
      exit, newDumps, stop: { outcome: stopEntry.outcome.kind, rxSeq: stopRx?.seq ?? null, rxMs: stopRx?.tMs ?? null,
        error: stopEntry.outcome.error ?? null },
      answered: { documents, wrongState, closedAfterStop, bad },
      log: { presentationStoppedIndex: stoppedAt, firstStopStepIndex: firstStopStep, presentationStopTimeouts: stopTimeouts,
        presentationStopped: stoppedAt >= 0 ? log[stoppedAt] : null, enteredAfterStopped },
    });
  }

  // Check 4 again over the complete log (the burst's entries included).
  {
    const whole = entryThreadRule(log);
    const c4 = record.checks[check4Index];
    c4.detail.wholeLog = whole;
    if (whole.offIpc.length > 0 && c4.pass) {
      c4.pass = false;
      console.log('check 4 FAIL: an entry off the RPC thread in the complete log');
    }
  }

  // ---- check 7: no crash, clean exit ---------------------------------------------------------------------------
  {
    const kills = spawned.kills;
    const pass = exit.code === 0 && exit.signal === null && kills.length === 0 && newDumps.length === 0;
    check(7, 'no crash, and a clean exit on stop', pass, { exit, kills, newDumps });
  }

  // ---- record --------------------------------------------------------------------------------------------------
  fs.mkdirSync(path.dirname(logOut), { recursive: true });
  if (fs.existsSync(logFile)) fs.copyFileSync(logFile, logOut);
  const stderrFile = path.join(workDir, 'spike-stderr.txt');
  Object.assign(record, {
    finishedAt: new Date().toISOString(),
    spikeLog: path.relative(REPO_ROOT, logOut).split(path.sep).join('/'),
    spikeStderr: fs.existsSync(stderrFile) ? fs.readFileSync(stderrFile, 'utf8') : null,
    exit,
    kills: spawned.kills,
    dumpFolders: { before: dumpsBefore, after: dumpsAfter, newDumps },
    probeRootRemovedBySpike: checkRemoved(launch.probeRoot),
    strayStdout: stray,
    streamErrors,
    ds12,
    calls,
    received: rx,
    notifications,
  });
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.check);
  const tail = `apiVersion ${versionText}, schemas ${schemas.idPrefix}`;
  record.lastLine = failed.length === 0
    ? `spike-headless: PASS 7/7 checks (${tail}; DS12 holds)`
    : `spike-headless: FAIL checks ${failed.join(', ')} (${tail}; ${ds12.refuted ? `DS12 REFUTED: ${ds12.reasons.join('; ')}` : 'DS12 holds'})`;
  writeJson(outFile, record);
  console.log(`record ${path.relative(REPO_ROOT, outFile)}, spike log ${record.spikeLog}`);
  console.log(record.lastLine);
  return failed.length === 0 ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
