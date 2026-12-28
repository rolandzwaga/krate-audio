// probe-driver.mjs -- the Node JSON-RPC driver of the Krate Demo Phase 1 spike (specs/krate-demo-phase1, plan 3.4,
// task T023; FR-005, FR-006, FR-007, FR-062, FR-063, SC-031). Probe code: never shipped.
//
// It reads a probe-step file, checks it (validateSteps) before anything is spawned or sent, and plays it on the spike:
// untimed steps as live calls in order, each timed series as ONE upload_schedule call (FR-007). The spike has no step
// interpreter; this file is its only driver.
//
// Step file (probe-local, not a versioned contract):
//   { probe: 1, module, uid?, plugin, mode: 'headless'|'window', seedUpdateCheck?, variants?: [..], steps: [..] }
// Step kinds (each may carry `variant` (string or list) and `comment`):
//   { call: <method>, params?, saveAs?, timeoutMs? }        a live call; saveAs stores the result as a {ref} variable
//   { pause: <text>, answerKey? }                           awaits the injected prompt(text) (window lanes only)
//   { schedule: { startDelaySamples | anchorSample, entries?, notes?, changes? }, saveAs? }
//                                                           compiled into one upload_schedule call; sets vars.schedule
//                                                           = { baseSample, count, end } (end = base + last offset)
//   { waitSamples: N | { ref, plus? } }                     N: N samples after the current sample; {ref}: an absolute
//                                                           sample. Polls process_stats.currentSample.
//   { snapshot: 'appdata', saveAs? }                        launch-env.mjs snapshotAppData in Node; sends nothing
// A value { ref: 'a.b', plus?: n } anywhere in params or a schedule is replaced by vars.a.b (+ n). The text
// `${variant}` in a string param is replaced by the run's variant. An element whose `variant` does not include the
// run's variant is dropped before compilation (selectVariant).
//
// CLI: node probe-driver.mjs --steps <file> --record <P1-NN> [--variant <v>] [--mode window --allow-pause]
//      [--out <dir>] [--transport stdio|socket] [--exe <spike exe>]

import { spawn } from 'node:child_process';
import fs from 'node:fs';
import net from 'node:net';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
export const REPO_ROOT = path.resolve(HERE, '..', '..', '..', '..');

// The 26 methods of plan 3.3's method table, in table order, then the four of specs/krate-demo-phase3 plan 3.6.
export const KNOWN_METHODS = Object.freeze([
  'load', 'param_info', 'process_start', 'process_stats', 'set_parameter', 'get_parameter', 'readback',
  'param_string', 'note', 'upload_schedule', 'get_tail_samples', 'get_state', 'reset', 'load_preset',
  'thread_check', 'editor_open', 'editor_close', 'window_info', 'capture', 'content_scale', 'clock_sync', 'echo',
  'echo_ui', 'simulate_hang', 'simulate_crash', 'stop',
  'presentation_supported', 'presentation_call', 'popup_close_timer', 'hold_ui',
]);

const SCHEDULE_GRID = 256;
const DEFAULT_SAMPLE_RATE = 48000;

export class ProbeVersionError extends Error {}
export class TimeoutError extends Error {}
export class RpcError extends Error {
  constructor(error) {
    super(`rpc error ${error?.code}: ${error?.message}`);
    this.code = error?.code;
    this.data = error?.data;
  }
}

// ---------------------------------------------------------------------------------------------------------------
// RpcClient: newline-delimited JSON-RPC 2.0 with the "probe" field (plan 3.3, FR-062).
// ---------------------------------------------------------------------------------------------------------------
export class RpcClient {
  constructor(readable, writable, { probe = 1, onStray = () => {}, onNotification = () => {}, onTimeout = () => {} } = {}) {
    this.readable = readable;
    this.writable = writable;
    this.probe = probe;
    this.onStray = onStray;
    this.onNotification = onNotification;
    this.onTimeout = onTimeout;
    this.nextId = 1;
    this.pending = new Map();
    this.rejectedMessages = []; // messages whose probe field was not ours (FR-062), raw text
    this.rejections = []; // the same messages, each with the client's error message: { error, raw } (FR-062)
    this.unmatched = []; // valid replies whose id has no pending call (e.g. after a timeout)
    this.closed = false;
    this.buffer = Buffer.alloc(0);
    this.onData = (chunk) => this.receive(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
    this.onEnd = () => this.close(new Error('channel closed'));
    readable.on('data', this.onData);
    readable.on('end', this.onEnd);
    readable.on('close', this.onEnd);
  }

  receive(chunk) {
    this.buffer = Buffer.concat([this.buffer, chunk]);
    let nl;
    while ((nl = this.buffer.indexOf(0x0a)) >= 0) {
      const raw = this.buffer.subarray(0, nl + 1);
      this.buffer = this.buffer.subarray(nl + 1);
      this.handleLine(raw);
    }
  }

  handleLine(raw) {
    const text = raw.toString('utf8').replace(/\r?\n$/, '');
    let msg;
    try {
      msg = JSON.parse(text);
    } catch {
      msg = undefined;
    }
    if (msg === null || typeof msg !== 'object' || Array.isArray(msg) || msg.jsonrpc !== '2.0') {
      this.onStray(Buffer.from(raw));
      return;
    }
    if (msg.probe !== this.probe) {
      this.rejectedMessages.push(text);
      this.rejections.push({ error: `probe version mismatch: expected ${this.probe}, got ${JSON.stringify(msg.probe)}`, raw: text });
      const call = msg.id !== undefined ? this.pending.get(msg.id) : undefined;
      if (call) this.settle(msg.id, call.reject, new ProbeVersionError(`probe version mismatch: expected ${this.probe}, got ${text}`));
      return;
    }
    if (msg.id === undefined || msg.id === null) {
      if (typeof msg.method === 'string') this.onNotification(msg);
      else this.unmatched.push(msg);
      return;
    }
    const call = this.pending.get(msg.id);
    if (!call) {
      this.unmatched.push(msg);
      return;
    }
    if (msg.error !== undefined) this.settle(msg.id, call.reject, new RpcError(msg.error));
    else this.settle(msg.id, call.resolve, msg.result);
  }

  settle(id, fn, value) {
    const call = this.pending.get(id);
    if (!call) return;
    clearTimeout(call.timer);
    this.pending.delete(id);
    fn(value);
  }

  call(method, params = {}, { timeoutMs = 10_000 } = {}) {
    if (this.closed) return Promise.reject(new Error(`channel closed before ${method}`));
    const id = this.nextId++;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.settle(id, reject, new TimeoutError(`timeout after ${timeoutMs} ms: ${method}`));
        this.onTimeout(method);
      }, timeoutMs);
      this.pending.set(id, { resolve, reject, timer, method });
      this.writable.write(`${JSON.stringify({ jsonrpc: '2.0', probe: this.probe, id, method, params })}\n`);
    });
  }

  close(reason = new Error('client closed')) {
    if (this.closed) return;
    this.closed = true;
    this.readable.off('data', this.onData);
    this.readable.off('end', this.onEnd);
    this.readable.off('close', this.onEnd);
    if (this.buffer.length > 0) this.onStray(Buffer.from(this.buffer));
    this.buffer = Buffer.alloc(0);
    for (const id of [...this.pending.keys()]) this.settle(id, this.pending.get(id).reject, reason);
  }
}

// ---------------------------------------------------------------------------------------------------------------
// Step validation (plan 3.4 "Headless runs take no user input"): throws before any call.
// ---------------------------------------------------------------------------------------------------------------
const STEP_KEYS = {
  call: ['call', 'params', 'saveAs', 'timeoutMs', 'variant', 'comment'],
  pause: ['pause', 'answerKey', 'variant', 'comment'],
  schedule: ['schedule', 'saveAs', 'timeoutMs', 'variant', 'comment'],
  waitSamples: ['waitSamples', 'variant', 'comment'],
  snapshot: ['snapshot', 'saveAs', 'variant', 'comment'],
};
const SCHEDULE_KEYS = ['startDelaySamples', 'anchorSample', 'entries', 'notes', 'changes', 'comment'];
const NOTES_KEYS = ['pitches', 'velocity', 'channel', 'durationSamples', 'gapSamples', 'offset', 'comment'];
const CHANGES_KEYS = ['id', 'values', 'everySamples', 'toController', 'offset', 'comment'];
const ENTRY_KEYS = {
  param: ['offset', 'op', 'id', 'value', 'toController', 'variant', 'comment'],
  note_on: ['offset', 'op', 'channel', 'pitch', 'velocity', 'variant', 'comment'],
  note_off: ['offset', 'op', 'channel', 'pitch', 'velocity', 'variant', 'comment'],
};

const isObject = (v) => v !== null && typeof v === 'object' && !Array.isArray(v);
const isRef = (v) => isObject(v) && typeof v.ref === 'string' && Object.keys(v).every((k) => k === 'ref' || k === 'plus')
  && (v.plus === undefined || Number.isInteger(v.plus));
const isCount = (v) => Number.isInteger(v) && v >= 0;
const isUnit = (v) => typeof v === 'number' && v >= 0 && v <= 1;

function fail(where, what) {
  throw new Error(`step file: ${where}: ${what}`);
}

function checkKeys(where, obj, allowed) {
  for (const k of Object.keys(obj)) if (!allowed.includes(k)) fail(where, `unknown key "${k}"`);
}

function checkCount(where, name, v, { ref = false, positive = false } = {}) {
  if (ref && isRef(v)) return;
  if (!isCount(v) || (positive && v === 0)) fail(where, `${name} must be a ${positive ? 'positive' : 'non-negative'} integer${ref ? ' or a {ref}' : ''}`);
}

function checkVariantTag(where, tag, declared) {
  if (tag === undefined) return;
  const list = Array.isArray(tag) ? tag : [tag];
  if (list.length === 0 || !list.every((t) => typeof t === 'string')) fail(where, 'variant must be a string or a list of strings');
  for (const t of list) if (!declared.includes(t)) fail(where, `variant "${t}" is not declared in "variants"`);
}

function checkGrid(where, name, v) {
  if (!isCount(v) || v % SCHEDULE_GRID !== 0) fail(where, `${name} ${v} is not a non-negative multiple of ${SCHEDULE_GRID}`);
}

function checkSchedule(where, s, declared) {
  if (!isObject(s)) fail(where, 'schedule must be an object');
  checkKeys(where, s, SCHEDULE_KEYS);
  const hasDelay = s.startDelaySamples !== undefined;
  const hasAnchor = s.anchorSample !== undefined;
  if (hasDelay === hasAnchor) fail(where, 'schedule needs exactly one of startDelaySamples and anchorSample');
  if (hasDelay) checkGrid(where, 'startDelaySamples', s.startDelaySamples);
  if (hasAnchor) checkGrid(where, 'anchorSample', s.anchorSample);
  if (s.entries === undefined && s.notes === undefined && s.changes === undefined) fail(where, 'schedule has no entries, notes or changes');
  if (s.entries !== undefined) {
    if (!Array.isArray(s.entries)) fail(where, 'entries must be a list');
    s.entries.forEach((e, i) => {
      const w = `${where}.entries[${i}]`;
      if (!isObject(e)) fail(w, 'entry must be an object');
      if (!ENTRY_KEYS[e.op]) fail(w, `op must be param, note_on or note_off, got ${JSON.stringify(e.op)}`);
      checkKeys(w, e, ENTRY_KEYS[e.op]);
      checkCount(w, 'offset', e.offset);
      checkVariantTag(w, e.variant, declared);
      if (e.op === 'param') {
        if (!isCount(e.id)) fail(w, 'id must be a non-negative integer');
        if (!isUnit(e.value)) fail(w, 'value must be a normalized number in [0, 1]');
        if (e.toController !== undefined && typeof e.toController !== 'boolean') fail(w, 'toController must be a boolean');
      } else {
        if (!Number.isInteger(e.pitch) || e.pitch < 0 || e.pitch > 127) fail(w, 'pitch must be 0..127');
        if (e.channel !== undefined && (!Number.isInteger(e.channel) || e.channel < 0 || e.channel > 15)) fail(w, 'channel must be 0..15');
        if (e.velocity !== undefined && !isUnit(e.velocity)) fail(w, 'velocity must be normalized, in [0, 1]');
      }
    });
  }
  for (const n of [s.notes].flat().filter((x) => x !== undefined)) {
    const w = `${where}.notes`;
    if (!isObject(n)) fail(w, 'notes must be an object');
    checkKeys(w, n, NOTES_KEYS);
    if (!Array.isArray(n.pitches) || n.pitches.length === 0
      || !n.pitches.every((p) => Number.isInteger(p) && p >= 0 && p <= 127)) fail(w, 'pitches must be a non-empty list of 0..127');
    if (!isUnit(n.velocity)) fail(w, 'velocity must be normalized, in [0, 1]');
    if (n.channel !== undefined && (!Number.isInteger(n.channel) || n.channel < 0 || n.channel > 15)) fail(w, 'channel must be 0..15');
    checkCount(w, 'durationSamples', n.durationSamples, { ref: true, positive: true });
    checkCount(w, 'gapSamples', n.gapSamples, { ref: true });
    if (n.offset !== undefined) checkCount(w, 'offset', n.offset, { ref: true });
  }
  for (const c of [s.changes].flat().filter((x) => x !== undefined)) {
    const w = `${where}.changes`;
    if (!isObject(c)) fail(w, 'changes must be an object');
    checkKeys(w, c, CHANGES_KEYS);
    if (!isCount(c.id)) fail(w, 'id must be a non-negative integer');
    if (!Array.isArray(c.values) || c.values.length === 0 || !c.values.every(isUnit)) fail(w, 'values must be a non-empty list of normalized numbers');
    checkCount(w, 'everySamples', c.everySamples, { positive: true });
    if (c.toController !== undefined && typeof c.toController !== 'boolean') fail(w, 'toController must be a boolean');
    if (c.offset !== undefined) checkCount(w, 'offset', c.offset);
  }
}

export function validateSteps(stepsJson, { allowPause } = {}) {
  if (!isObject(stepsJson)) fail('file', 'must be a JSON object');
  if (stepsJson.probe !== 1) fail('file', `probe must be 1, got ${JSON.stringify(stepsJson.probe)}`);
  const mode = stepsJson.mode ?? 'headless';
  if (mode !== 'headless' && mode !== 'window') fail('file', `mode must be headless or window, got ${JSON.stringify(mode)}`);
  if (mode === 'window' && !allowPause) fail('file', 'mode "window" is refused in a headless run (allowPause is false)');
  for (const k of ['module', 'uid', 'plugin']) {
    if (stepsJson[k] !== undefined && typeof stepsJson[k] !== 'string') fail('file', `${k} must be a string`);
  }
  let declared = [];
  if (stepsJson.variants !== undefined) {
    const v = stepsJson.variants;
    if (!Array.isArray(v) || v.length === 0 || !v.every((x) => typeof x === 'string') || new Set(v).size !== v.length) {
      fail('file', 'variants must be a non-empty list of distinct strings');
    }
    declared = v;
  }
  if (!Array.isArray(stepsJson.steps) || stepsJson.steps.length === 0) fail('file', 'steps must be a non-empty list');
  stepsJson.steps.forEach((step, i) => {
    const where = `steps[${i}]`;
    if (!isObject(step)) fail(where, 'step must be an object');
    const kinds = Object.keys(STEP_KEYS).filter((k) => step[k] !== undefined);
    if (kinds.length !== 1) fail(where, `a step has exactly one of ${Object.keys(STEP_KEYS).join(', ')}`);
    const kind = kinds[0];
    checkKeys(where, step, STEP_KEYS[kind]);
    checkVariantTag(where, step.variant, declared);
    if (step.saveAs !== undefined && (typeof step.saveAs !== 'string' || step.saveAs === 'schedule')) fail(where, 'saveAs must be a string other than "schedule"');
    if (step.timeoutMs !== undefined && !(Number.isInteger(step.timeoutMs) && step.timeoutMs > 0)) fail(where, 'timeoutMs must be a positive integer');
    switch (kind) {
      case 'call': {
        if (!KNOWN_METHODS.includes(step.call)) fail(where, `unknown method "${step.call}"`);
        if (step.params !== undefined && !isObject(step.params)) fail(where, 'params must be an object');
        if (step.call === 'upload_schedule') fail(where, 'use a schedule step, not a raw upload_schedule call');
        break;
      }
      case 'pause':
        if (!allowPause) fail(where, 'a pause step is refused in a headless run (allowPause is false)');
        if (typeof step.pause !== 'string' || step.pause.length === 0) fail(where, 'pause must be the prompt text');
        if (step.answerKey !== undefined && typeof step.answerKey !== 'string') fail(where, 'answerKey must be a string');
        break;
      case 'schedule':
        checkSchedule(`${where}.schedule`, step.schedule, declared);
        break;
      case 'waitSamples':
        checkCount(where, 'waitSamples', step.waitSamples, { ref: true });
        break;
      case 'snapshot':
        if (step.snapshot !== 'appdata') fail(where, 'snapshot must be "appdata"');
        break;
      default:
        break;
    }
  });
  return stepsJson;
}

// ---------------------------------------------------------------------------------------------------------------
// Variants, references and schedule compilation (pure).
// ---------------------------------------------------------------------------------------------------------------
const keeps = (tag, variant) => tag === undefined || (Array.isArray(tag) ? tag : [tag]).includes(variant);

export function selectVariant(stepsJson, variant) {
  const declared = stepsJson.variants;
  if (declared === undefined) {
    if (variant !== undefined) throw new Error(`variant "${variant}" given, but the step file declares no variants`);
    return stepsJson;
  }
  if (variant === undefined) throw new Error(`the step file declares variants ${JSON.stringify(declared)}; a run needs one (--variant)`);
  if (!declared.includes(variant)) throw new Error(`variant "${variant}" is not one of ${JSON.stringify(declared)}`);
  const steps = stepsJson.steps.filter((s) => keeps(s.variant, variant)).map((s) => {
    const { variant: _tag, ...rest } = s;
    if (rest.schedule?.entries) {
      rest.schedule = {
        ...rest.schedule,
        entries: rest.schedule.entries.filter((e) => keeps(e.variant, variant)).map(({ variant: _v, ...e }) => e),
      };
    }
    return rest;
  });
  return { ...stepsJson, steps, variant };
}

function lookup(vars, ref) {
  let v = vars;
  for (const part of ref.split('.')) {
    if (v === null || typeof v !== 'object' || !(part in v)) throw new Error(`unresolved ref "${ref}"`);
    v = v[part];
  }
  return v;
}

export function resolveRefs(value, vars, variant) {
  if (isRef(value)) {
    const v = lookup(vars, value.ref);
    if (value.plus === undefined) return v;
    if (typeof v !== 'number') throw new Error(`ref "${value.ref}" is not a number, cannot add plus`);
    return v + value.plus;
  }
  if (Array.isArray(value)) return value.map((x) => resolveRefs(x, vars, variant));
  if (isObject(value)) return Object.fromEntries(Object.entries(value).map(([k, x]) => [k, resolveRefs(x, vars, variant)]));
  if (typeof value === 'string' && value.includes('${variant}')) {
    if (variant === undefined) throw new Error(`"${value}" names \${variant}, but the run has no variant`);
    return value.split('${variant}').join(variant);
  }
  return value;
}

export function compileSchedule(spec, vars = {}) {
  const s = resolveRefs(spec, vars);
  const entries = [];
  for (const e of s.entries ?? []) {
    const { variant: _v, comment: _c, ...entry } = e;
    entries.push(entry);
  }
  for (const n of [s.notes].flat().filter((x) => x !== undefined)) {
    const channel = n.channel ?? 0;
    let t = n.offset ?? 0;
    n.pitches.forEach((pitch, i) => {
      if (i > 0) t += n.gapSamples;
      entries.push({ offset: t, op: 'note_on', channel, pitch, velocity: n.velocity });
      t += n.durationSamples;
      entries.push({ offset: t, op: 'note_off', channel, pitch, velocity: 0 });
    });
  }
  for (const c of [s.changes].flat().filter((x) => x !== undefined)) {
    const start = c.offset ?? 0;
    c.values.forEach((value, i) => {
      const entry = { offset: start + i * c.everySamples, op: 'param', id: c.id, value };
      if (c.toController !== undefined) entry.toController = c.toController;
      entries.push(entry);
    });
  }
  entries.sort((a, b) => a.offset - b.offset); // stable: equal offsets keep their written order
  const out = s.anchorSample !== undefined ? { anchorSample: s.anchorSample } : { startDelaySamples: s.startDelaySamples };
  out.entries = entries;
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// runSteps: live calls in order, each schedule as one upload_schedule call (FR-007).
// ---------------------------------------------------------------------------------------------------------------
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

export async function runSteps(stepsJson, {
  client,
  prompt,
  vars = {},
  log = () => {},
  variant,
  modulePath,
  appData,
  snapshotAppData,
  timeoutMs = 10_000,
  pollMs = 100,
} = {}) {
  // An unvalidated file is never replayed. A pause is allowed only when the caller supplied a prompt.
  validateSteps(stepsJson, { allowPause: typeof prompt === 'function' });
  const file = selectVariant(stepsJson, variant);
  const records = [];
  let sampleRate = DEFAULT_SAMPLE_RATE;

  const call = async (method, params, ms) => {
    const t0 = process.hrtime.bigint();
    log({ event: 'call', method, params });
    try {
      const result = await client.call(method, params, { timeoutMs: ms ?? timeoutMs });
      const ns = String(process.hrtime.bigint() - t0);
      log({ event: 'result', method, ns, result });
      return result;
    } catch (err) {
      log({ event: 'error', method, message: err.message, code: err.code, data: err.data });
      throw err;
    }
  };

  for (const [index, step] of file.steps.entries()) {
    if (step.call !== undefined) {
      const params = resolveRefs(step.params ?? {}, vars, variant);
      if (step.call === 'load') {
        if (params.modulePath === undefined && modulePath !== undefined) params.modulePath = modulePath;
        if (typeof params.sampleRate === 'number') sampleRate = params.sampleRate;
      }
      const result = await call(step.call, params, step.timeoutMs);
      if (step.saveAs) vars[step.saveAs] = result;
      records.push({ index, kind: 'call', method: step.call, params, result });
    } else if (step.pause !== undefined) {
      log({ event: 'pause', text: step.pause });
      const answer = await prompt(step.pause);
      if (step.answerKey) vars[step.answerKey] = answer;
      log({ event: 'resume', answer });
      records.push({ index, kind: 'pause', text: step.pause, answer });
    } else if (step.schedule !== undefined) {
      const compiled = compileSchedule(step.schedule, vars);
      const result = await call('upload_schedule', compiled, step.timeoutMs);
      const baseSample = result?.baseSample ?? compiled.anchorSample;
      const last = compiled.entries.length > 0 ? compiled.entries[compiled.entries.length - 1].offset : 0;
      vars.schedule = { baseSample, count: result?.count, end: baseSample + last };
      if (step.saveAs) vars[step.saveAs] = vars.schedule;
      records.push({ index, kind: 'schedule', params: compiled, result });
    } else if (step.waitSamples !== undefined) {
      const first = await call('process_stats', {});
      const target = typeof step.waitSamples === 'number'
        ? first.currentSample + step.waitSamples
        : resolveRefs(step.waitSamples, vars);
      // Real-time pacing: allow 1.5x the audio time left plus 10 s before calling it a hang.
      const deadline = Date.now() + Math.max(0, target - first.currentSample) / sampleRate * 1500 + 10_000;
      let current = first.currentSample;
      while (current < target) {
        if (Date.now() > deadline) throw new TimeoutError(`timeout waiting for sample ${target} (at ${current})`);
        await sleep(pollMs);
        current = (await call('process_stats', {})).currentSample;
      }
      records.push({ index, kind: 'waitSamples', target, reached: current });
    } else if (step.snapshot !== undefined) {
      const snap = snapshotAppData ?? (await import('./launch-env.mjs')).snapshotAppData;
      if (appData === undefined) throw new Error(`steps[${index}]: a snapshot step needs the run's appData`);
      const result = snap(appData, file.plugin);
      if (step.saveAs) vars[step.saveAs] = result;
      log({ event: 'snapshot', result });
      records.push({ index, kind: 'snapshot', result });
    }
  }
  return { vars, records };
}

// ---------------------------------------------------------------------------------------------------------------
// makeSpikeKiller: every forceful kill of a live spike is recorded with its reason and wavMayBeTruncated: true
// (FR-015: a killed spike never ran its graceful stop, so its WAV may lack the patched header; never a result).
// ---------------------------------------------------------------------------------------------------------------
export function makeSpikeKiller(child) {
  const kills = [];
  const kill = (reason) => {
    if (child.exitCode !== null || child.signalCode !== null) return;
    kills.push({ reason, t: Date.now(), wavMayBeTruncated: true });
    child.kill();
  };
  return { kill, kills };
}

// ---------------------------------------------------------------------------------------------------------------
// launchSpike: spawn the spike with a redirected APPDATA and connect an RpcClient (T040's smoke; launch-env.test.mjs
// covers only that seedFiles reach the APPDATA).
// ---------------------------------------------------------------------------------------------------------------
export async function launchSpike({
  exe,
  steps,
  mode = steps?.mode ?? 'headless',
  transport = 'stdio',
  stdoutGuard = true,
  probeVersion = 1,
  recordDir,
  seed = steps?.seedUpdateCheck ?? false,
  seedFiles,
  baseEnv,
  onStray = () => {},
  readyTimeoutMs = 10_000,
}) {
  // Imported here, so this module and its test load without launch-env.mjs.
  const { makeLaunchEnv, snapshotAppData } = await import('./launch-env.mjs');
  const launch = makeLaunchEnv({ plugin: steps.plugin, seed, seedFiles, ...(baseEnv ? { baseEnv } : {}) });
  launch.snapshotBefore = snapshotAppData(launch.appData, steps.plugin); // reading 1 (plan 3.4, PD16)
  launch.modulePath = path.resolve(REPO_ROOT, steps.module);
  fs.mkdirSync(recordDir, { recursive: true });
  launch.logPath = path.join(recordDir, 'spike-log.jsonl');

  const args = ['--module', launch.modulePath];
  if (steps.uid) args.push('--uid', steps.uid);
  args.push('--mode', mode, '--transport', transport, '--log', launch.logPath,
    '--stdout-guard', stdoutGuard ? 'on' : 'off', '--probe-version', String(probeVersion));
  launch.args = args;

  const child = spawn(exe, args, { stdio: 'pipe', windowsHide: true, env: launch.env });
  child.stderr.pipe(fs.createWriteStream(path.join(recordDir, 'spike-stderr.txt')));
  const killer = makeSpikeKiller(child);
  const { kill } = killer;

  let resolveReady;
  let rejectReady;
  const readyPromise = new Promise((resolve, reject) => { resolveReady = resolve; rejectReady = reject; });
  const stdioClient = new RpcClient(child.stdout, child.stdin, {
    onStray,
    onTimeout: () => kill('call timeout (stdio)'),
    onNotification: (msg) => { if (msg.method === 'ready') resolveReady(msg.params); },
  });
  const onExit = (code) => rejectReady(new Error(`spike exited with code ${code} before ready`));
  child.once('exit', onExit);
  child.once('error', rejectReady);
  const timer = setTimeout(() => { kill('ready timeout'); rejectReady(new TimeoutError(`timeout after ${readyTimeoutMs} ms waiting for ready`)); }, readyTimeoutMs);
  let ready;
  try {
    ready = await readyPromise;
  } catch (err) {
    err.kills = killer.kills; // a ready timeout killed the spike before any WAV was opened
    err.clientRejections = stdioClient.rejections; // FR-062: e.g. a refused probe-2 ready
    err.launch = { probeRoot: launch.probeRoot, appData: launch.appData }; // SC-017: the APPDATA it redirected to
    throw err;
  } finally {
    clearTimeout(timer);
    child.off('exit', onExit);
  }

  let client = stdioClient;
  if (transport === 'socket') {
    const socket = net.connect({ host: '127.0.0.1', port: ready.port });
    await new Promise((resolve, reject) => {
      socket.once('connect', resolve);
      socket.once('error', reject);
    });
    // stdout stays read by stdioClient, which counts its stray bytes; the protocol moves to the socket.
    client = new RpcClient(socket, socket, { onStray, onTimeout: () => kill('call timeout (socket)') });
  }
  return { client, child, launch, ready, kill, kills: killer.kills };
}

// The spike exe: KRATE_DEMO_SPIKE_EXE, else the path the build log names, else the expected default (plan 3.1).
export function resolveSpikeExe({ env = process.env, buildLog = 'F:/tmp/krate-demo-probes/build-spike.log' } = {}) {
  if (env.KRATE_DEMO_SPIKE_EXE) return env.KRATE_DEMO_SPIKE_EXE;
  if (fs.existsSync(buildLog)) {
    const m = /krate_demo_host_spike\.vcxproj -> (.+krate_demo_host_spike\.exe)/.exec(fs.readFileSync(buildLog, 'utf8'));
    if (m) return m[1].trim();
  }
  return path.join(REPO_ROOT, 'build', 'krate-demo-probes', 'bin', 'Release', 'krate_demo_host_spike.exe');
}

// ---------------------------------------------------------------------------------------------------------------
// CLI (FR-006: one command line per run, recorded verbatim).
// ---------------------------------------------------------------------------------------------------------------
const USAGE = 'usage: node probe-driver.mjs --steps <file> --record <P1-NN> [--variant <v>] [--mode window --allow-pause] '
  + '[--out <dir>] [--transport stdio|socket] [--exe <spike exe>]';

function parseCli(argv) {
  const opts = { mode: 'headless', transport: 'stdio', allowPause: false };
  const valued = { '--steps': 'steps', '--record': 'record', '--variant': 'variant', '--mode': 'mode', '--out': 'out', '--transport': 'transport', '--exe': 'exe' };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--allow-pause') opts.allowPause = true;
    else if (valued[a] && i + 1 < argv.length) opts[valued[a]] = argv[++i];
    else throw new Error(`unknown or incomplete argument "${a}"`);
  }
  if (!opts.steps || !opts.record) throw new Error('--steps and --record are required');
  if (opts.mode !== 'headless' && opts.mode !== 'window') throw new Error('--mode must be headless or window');
  if (opts.allowPause && opts.mode !== 'window') throw new Error('--allow-pause is accepted only with --mode window');
  if (opts.transport !== 'stdio' && opts.transport !== 'socket') throw new Error('--transport must be stdio or socket');
  return opts;
}

const quoteArg = (a) => (/[\s"]/.test(a) ? `"${a.replace(/"/g, '\\"')}"` : a);

async function main(argv) {
  let opts;
  let stepsJson;
  try {
    opts = parseCli(argv);
    stepsJson = JSON.parse(fs.readFileSync(opts.steps, 'utf8'));
    if ((stepsJson.mode ?? 'headless') !== opts.mode) throw new Error(`the step file's mode is ${stepsJson.mode ?? 'headless'}, --mode is ${opts.mode}`);
    validateSteps(stepsJson, { allowPause: opts.allowPause });
    selectVariant(stepsJson, opts.variant);
  } catch (err) {
    process.stderr.write(`${err.message}\n${USAGE}\n`);
    return 2;
  }
  const out = path.resolve(opts.out ?? path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'records', opts.record));
  fs.mkdirSync(out, { recursive: true });
  const command = ['node', ...process.argv.slice(1)].map(quoteArg).join(' ');
  fs.writeFileSync(path.join(out, 'command.txt'), `${command}\n`);
  const driverLog = fs.createWriteStream(path.join(out, 'driver-log.jsonl'));
  const log = (entry) => driverLog.write(`${JSON.stringify({ t: Date.now(), ...entry })}\n`);

  let rl;
  let prompt;
  if (opts.allowPause) {
    const readline = await import('node:readline/promises');
    rl = readline.createInterface({ input: process.stdin, output: process.stdout });
    prompt = (text) => rl.question(`${text} `);
  }

  const run = { command, record: opts.record, variant: opts.variant ?? null, ok: false };
  let spawned;
  let stray = 0;
  try {
    spawned = await launchSpike({
      exe: opts.exe ?? resolveSpikeExe(),
      steps: stepsJson,
      transport: opts.transport,
      recordDir: out,
      onStray: (bytes) => { stray += bytes.length; },
    });
    run.ready = spawned.ready;
    run.args = spawned.launch.args;
    run.snapshotBefore = spawned.launch.snapshotBefore;
    const exited = new Promise((resolve) => spawned.child.once('exit', (code, signal) => resolve({ code, signal })));
    const { vars, records } = await runSteps(stepsJson, {
      client: spawned.client,
      prompt,
      log,
      variant: opts.variant,
      modulePath: spawned.launch.modulePath,
      appData: spawned.launch.appData,
    });
    run.vars = vars;
    run.records = records;
    const exit = await Promise.race([exited, sleep(30_000).then(() => null)]);
    if (exit === null) throw new TimeoutError('timeout: the spike did not exit within 30 s after the last step');
    run.exitCode = exit.code;
    run.ok = exit.code === 0;
  } catch (err) {
    run.error = { name: err.name, message: err.message, code: err.code, data: err.data };
    if (!spawned && err.kills?.length) {
      run.kills = err.kills;
      run.wavMayBeTruncated = true;
    }
    spawned?.kill(`driver error: ${err.message}`);
  } finally {
    rl?.close();
    spawned?.client.close();
    if (spawned) {
      run.exitCode ??= spawned.child.exitCode;
      run.strayStdoutBytes = stray;
      run.kills = spawned.kills; // FR-015: each forceful kill, with wavMayBeTruncated: true
      run.wavMayBeTruncated = spawned.kills.length > 0;
      const { checkRemoved } = await import('./launch-env.mjs');
      run.probeRootRemoved = checkRemoved(spawned.launch.probeRoot);
    }
    fs.writeFileSync(path.join(out, 'run.json'), `${JSON.stringify(run, null, 2)}\n`);
    await new Promise((resolve) => driverLog.end(resolve));
  }
  process.stdout.write(`${opts.record}: ${run.ok ? 'ok' : 'FAILED'} (exit ${run.exitCode ?? 'none'})${run.error ? ` ${run.error.message}` : ''}\n`);
  return run.ok ? 0 : 1;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = await main(process.argv.slice(2));
}
