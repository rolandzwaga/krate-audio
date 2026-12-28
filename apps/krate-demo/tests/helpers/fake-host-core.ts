// The fake demo host's protocol behaviour (specs/krate-demo-phase5/plan.md section 7.3, last paragraph; FR-126;
// tasks.md T005 item 8, frozen API; T036 fills the bodies): answers every PD3 method with a schema-valid default
// result unless a handler overrides it, emits `host.ready` on attach and `host.heartbeat` every `heartbeatMs` on the
// injected clock. Every message it writes on its own validates against contracts/host-protocol/ (plan section 3.5);
// `notify` and `reply` write what the test gives them, so a test can send a message that breaks the contract.
//
// Phase 9 (specs/krate-demo-phase9/plan.md section 3.13, tasks.md T030): the slate capability, a sample clock that
// advances with the injected clock while processing (`process.stats`), one `slate.drawn` per accepted slate entry on
// that clock, and the real host's `schedule_in_past` refusal (apps/krate-demo/host/src/schedule.cpp:279-287).
//
// Phase 12 (specs/krate-demo-phase12/tasks.md T002): 34 methods and rung 2, or the answer of an older host (`rung: 1`).
// The fake's plugin has no Presentation API unless `onPresentation` answers for one.
//
// Phase 25 (specs/krate-demo-phase25/tasks.md T005): the six MIDI kinds, the plugin's mapping (`midi`) and the controllers
// a panic or a stop returns (`returnedControllers`), or the answers of a host built before it (`olderHost`).

import { createHash } from 'node:crypto';

import type { Clock } from '../../src/host/clock.ts';
import { METHODS } from '../../src/host/protocol.ts';

/** The answer to one `presentation.*` request: the method's `result`, one of the two host errors, or no answer at all. */
export type FakePresentationAnswer =
  | { readonly result: unknown }
  | { readonly error: 'presentation_not_supported' | 'presentation_transport_failed' }
  | 'none';

/** What the fake does with a slate: draw it (`ok`), report it not drawn (`editor_closed`), or send nothing (`none`). */
export type FakeSlateOutcome = 'ok' | 'editor_closed' | 'none';

/** What the fake's plugin listens to, as `plugin.listParameters` answers it. */
export interface FakeHostMidi {
  readonly controllers: readonly {
    readonly kind: 'controlChange' | 'pitchBend' | 'channelPressure'; readonly controller?: number; readonly channel: number;
    readonly id: number; readonly default: number;
  }[];
  readonly programs: readonly { readonly channel: number; readonly id: number; readonly count: number }[];
}

export interface FakeHostOptions {
  protocol?: number;
  heartbeatMs?: number | null;
  dump?: readonly unknown[];
  clock?: Clock;
  /** The `pid` of `host.ready` (default: an odd number, never a Windows process ID, so nothing can signal it). */
  pid?: number;
  /** The capabilities carry `slate: { version: 1 }` (default true); false is a host built before Phase 9. */
  slate?: boolean;
  /** Samples from a slate's scheduled sample to its `drawnSample` (default 480). */
  slateDrawDelaySamples?: number;
  /** Per `slateId` (default `'ok'`). An `ok: false` is sent when the slate would have been drawn. */
  slateOutcome?: (slateId: number) => FakeSlateOutcome;
  /** The `ok: false` reason of a slate whose outcome is `editor_closed` (default `editor_closed`). */
  slateReason?: (slateId: number) => string;
  /** Refuses the next n uploads that carry a slate entry with `schedule_in_past` (default 0). */
  forceScheduleInPast?: number;
  /** `presentation.rung` (default 2); 1 is a host built before Phase 12, without the `presentation.*` methods. */
  rung?: 1 | 2;
  /**
   * Answers every `presentation.*` request in place of the default (a plugin without the API). A promise answers when it
   * resolves, which is how a wait is held open; `notify('presentation.events', …)` sends the events.
   */
  onPresentation?: (method: string, params: unknown) => FakePresentationAnswer | Promise<FakePresentationAnswer>;
  /** The `midi` member of `plugin.listParameters` (default: two empty lists, a plugin that listens to nothing). */
  midi?: FakeHostMidi;
  /** `returnedControllers` of every `transport.panic` and `process.stop` reply (default: none). */
  returnedControllers?: readonly { readonly id: number; readonly value: number }[];
  /** A host built before Phase 25: the two note kinds, no `midi` member and no `returnedControllers` (default false). */
  olderHost?: boolean;
}

/** One `schedule.upload` the fake answered by default, as the adapter sent it. */
export interface FakeUpload {
  readonly baseSample: unknown;
  readonly entries: readonly Record<string, unknown>[];
  readonly refused: boolean;
}

/** A slate waiting for its `slate.drawn`: `drawMs` is the clock time the run reaches its `drawnSample`. */
interface PendingSlate {
  readonly slateId: number;
  readonly outcome: Exclude<FakeSlateOutcome, 'none'>;
  readonly scheduledSample: number;
  readonly holdMs: number;
  drawMs: number;
  timer: unknown;
}

/** Odd, so never a Windows process ID (those are multiples of 4): a stray `process.kill` on it fails harmlessly. */
export const FAKE_HOST_PID = 999_999_999;

/** The global timers and `performance.now()`, looked up at each call so vitest fake timers drive them. */
const globalClock: Clock = {
  now: () => performance.now(),
  setTimeout: (fn, ms) => setTimeout(fn, ms),
  clearTimeout: (h) => {
    clearTimeout(h as NodeJS.Timeout);
  },
  setInterval: (fn, ms) => setInterval(fn, ms),
  clearInterval: (h) => {
    clearInterval(h as NodeJS.Timeout);
  },
};

type Handler = Parameters<FakeHostCore['on']>[1];
type Json = Record<string, unknown>;

const RESERVED_CODES = new Set([-32700, -32600, -32601, -32602, -32603]);
const EDITOR = { width: 960, height: 600 };
const PRESENTATION_PREFIX = 'presentation.';
const PRESENTATION_ERROR_CODES = { presentation_not_supported: -32021, presentation_transport_failed: -32022 } as const;

/** A plugin without the Presentation API (specs/krate-demo-phase12/spec.md FR-010). */
function withoutPresentation(method: string): FakePresentationAnswer {
  return method === 'presentation.getCapabilities'
    ? { result: { supported: false, reason: 'no_interface' } }
    : { error: 'presentation_not_supported' };
}

function isRecord(value: unknown): value is Json {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function stateBytes(base64: string): Json {
  const bytes = Buffer.from(base64, 'base64');
  return { base64, sha256: createHash('sha256').update(bytes).digest('hex'), bytes: bytes.length };
}

const INITIAL_STATE = { component: Buffer.from('fake component').toString('base64'), controller: '' };

export class FakeHostCore {
  readonly received: { method: string; params: unknown; id: unknown }[] = [];
  /** Every `schedule.upload` the default answer handled, refused or not (plan 3.13). */
  readonly uploads: FakeUpload[] = [];

  private readonly protocol: number;
  private readonly rung: 1 | 2;
  /** The methods this host knows: all, or those of a host built before Phase 12. */
  private readonly methods: readonly string[];
  private readonly onPresentation: NonNullable<FakeHostOptions['onPresentation']>;
  private readonly midi: FakeHostMidi;
  private readonly returnedControllers: NonNullable<FakeHostOptions['returnedControllers']>;
  private readonly olderHost: boolean;
  private readonly slate: boolean;
  private readonly slateDrawDelaySamples: number;
  private readonly slateOutcome: (slateId: number) => FakeSlateOutcome;
  private readonly slateReason: (slateId: number) => string;
  private forceScheduleInPast: number;
  /** Slates accepted and not yet reported; armed on the clock while a run processes. */
  private readonly slates = new Set<PendingSlate>();
  /** The current or last run on the clock: its start time and sample, and its stop time once stopped. */
  private runClock: { startMs: number; startSample: number; stopMs: number | null } | null = null;
  private readonly heartbeatMs: number | null;
  private readonly dump: readonly unknown[];
  private readonly clock: Clock;
  private readonly pid: number;
  private readonly handlers = new Map<string, Handler>();
  private write: ((line: string) => void) | undefined;
  private exitListener: ((code: number) => void) | undefined;
  private heartbeat: unknown;
  private seq = 0;
  private uiPumpNs: string | undefined;
  private uiBusy: { method: string; id: unknown; startedNs: string } | null = null;
  private readonly values = new Map<number, { value: number; valueString: string }>();
  private configuration: Json = {
    sampleRate: 48000, blockSize: 256, channels: 'stereo', tempo: 120, timeSignature: { numerator: 4, denominator: 4 },
    pacing: 'realtime', wavRingBlocks: 375, mirrorCapacity: 4096, tailBlocks: 2, maxPointsPerBlock: 32,
    maxEventsPerBlock: 512,
  };
  private run = 0;
  private processing = false;
  private uploadId = 0;
  private state = INITIAL_STATE;
  private editor: { open: boolean; width: number; height: number; contentScale: number } = {
    open: false, ...EDITOR, contentScale: 1,
  };

  constructor(options?: FakeHostOptions) {
    this.protocol = options?.protocol ?? 1;
    this.heartbeatMs = options?.heartbeatMs === undefined ? 250 : options.heartbeatMs;
    this.dump = options?.dump ?? [];
    this.clock = options?.clock ?? globalClock;
    this.pid = options?.pid ?? FAKE_HOST_PID;
    this.rung = options?.rung ?? 2;
    this.methods = this.rung === 2 ? METHODS : METHODS.filter((m) => !m.startsWith(PRESENTATION_PREFIX));
    this.onPresentation = options?.onPresentation ?? withoutPresentation;
    this.midi = options?.midi ?? { controllers: [], programs: [] };
    this.returnedControllers = options?.returnedControllers ?? [];
    this.olderHost = options?.olderHost ?? false;
    this.slate = options?.slate ?? true;
    this.slateDrawDelaySamples = options?.slateDrawDelaySamples ?? 480;
    this.slateOutcome = options?.slateOutcome ?? ((): FakeSlateOutcome => 'ok');
    this.slateReason = options?.slateReason ?? ((): string => 'editor_closed');
    this.forceScheduleInPast = options?.forceScheduleInPast ?? 0;
    for (const entry of this.dump) {
      if (isRecord(entry) && typeof entry.id === 'number') {
        const value = typeof entry.value === 'number' ? entry.value : 0;
        const valueString = typeof entry.valueString === 'string' ? entry.valueString : String(value);
        this.values.set(entry.id, { value, valueString });
      }
    }
  }

  /** The process ID `host.ready` names. */
  get hostPid(): number {
    return this.pid;
  }

  /** Connects the fake's output and emits `host.ready`. `write` gets one message per call, without the newline. */
  attach(write: (line: string) => void): void {
    this.write = write;
    this.notify('host.ready', { hostVersion: '0.0.0', pid: this.pid, capabilities: this.capabilities() });
    if (this.heartbeatMs !== null) {
      this.heartbeat = this.clock.setInterval(() => {
        this.beat();
      }, this.heartbeatMs);
    }
  }

  /** Called with the exit code when the host would exit on its own (after its `host.shutdown` answer: 0). */
  onExitRequest(listener: (code: number) => void): void {
    this.exitListener = listener;
  }

  handleLine(line: string): void {
    let message: unknown;
    try {
      message = JSON.parse(line.endsWith('\r') ? line.slice(0, -1) : line);
    } catch {
      this.replyError(null, -32700, 'Parse error');
      return;
    }
    if (!isRecord(message) || !('id' in message)) return; // a notification gets no reply (JSON-RPC 2.0)
    const { id, params } = message;
    const method = typeof message.method === 'string' ? message.method : '';
    this.received.push({ method, params, id });
    if (message.protocol !== this.protocol) {
      const got = message.protocol;
      this.replyError(id, -32001, 'protocol_version_mismatch', {
        path: '/protocol', expected: this.protocol, got: ['number', 'string', 'boolean'].includes(typeof got) ? got : null,
      });
      return;
    }
    if (!this.methods.includes(method)) {
      this.replyError(id, -32601, 'Method not found', { path: '/method' });
      return;
    }
    const handler = this.handlers.get(method);
    const verdict = handler === undefined ? 'auto' : handler(params, id);
    if (verdict === 'auto') this.answer(method, isRecord(params) ? params : {}, id);
  }

  /** Overrides one method: `'auto'` answers the default result, `'none'` or nothing leaves the request unanswered. */
  // eslint-disable-next-line @typescript-eslint/no-invalid-void-type -- frozen T005 API: a handler may return nothing
  on(method: string, handler: (params: unknown, id: unknown) => 'auto' | 'none' | void): void {
    this.handlers.set(method, handler);
  }

  reply(id: unknown, result: unknown): void {
    this.send({ jsonrpc: '2.0', protocol: this.protocol, id, result });
  }

  /** An error response; a named host error gets `data.name` and `data.path` (default `""`), plus `extra`. */
  replyError(id: unknown, code: number, name: string, extra?: Record<string, unknown>): void {
    const data = RESERVED_CODES.has(code)
      ? extra === undefined ? undefined : { path: '', ...extra }
      : { name, path: '', ...extra };
    this.send({ jsonrpc: '2.0', protocol: this.protocol, id, error: { code, message: name, ...(data ? { data } : {}) } });
  }

  notify(method: string, params: unknown): void {
    this.send({ jsonrpc: '2.0', protocol: this.protocol, method, params });
  }

  /** Stops the heartbeats and every slate timer still armed: the host is ending and sends nothing more of its own. */
  stopHeartbeats(): void {
    if (this.heartbeat !== undefined) this.clock.clearInterval(this.heartbeat);
    this.heartbeat = undefined;
    for (const slate of this.slates) this.clock.clearTimeout(slate.timer);
    this.slates.clear();
  }

  freezeUiPump(): void {
    this.uiPumpNs ??= this.nowNs();
  }

  setUiBusy(busy: { method: string; id: unknown; startedNs: string } | null): void {
    this.uiBusy = busy;
  }

  /**
   * The run's sample clock, read by the fake engine host (specs/krate-demo-phase10/tasks.md T018, additive): whether a
   * run is processing, its loop sample now, and the clock time at which the loop reaches `sample` (whole blocks, as
   * `blocksDone` counts them; `Infinity` while no run processes).
   */
  sampleClock(): { readonly processing: boolean; readonly loopSample: number; msWhenLoopReaches(sample: number): number } {
    const run = this.runClock;
    const processing = this.processing && run !== null;
    return {
      processing,
      loopSample: this.loopSample(),
      msWhenLoopReaches: (sample) => {
        if (!processing) return Number.POSITIVE_INFINITY;
        const blockSize = this.configured('blockSize');
        const blocks = Math.max(0, Math.ceil((sample - run.startSample) / blockSize));
        return run.startMs + (blocks * blockSize * 1000) / this.configured('sampleRate');
      },
    };
  }

  /** The member a panic's and a stop's reply gain with Phase 25; the fake engine host's own panic reply uses it too. */
  returned(): { returnedControllers?: NonNullable<FakeHostOptions['returnedControllers']> } {
    return this.olderHost ? {} : { returnedControllers: this.returnedControllers };
  }

  private send(message: Json): void {
    if (this.write === undefined) throw new Error('FakeHostCore: attach() before writing');
    this.write(JSON.stringify(message));
  }

  private nowNs(): string {
    return BigInt(Math.max(0, Math.round(this.clock.now() * 1e6))).toString();
  }

  /** One clock reading: `nowNs`, and `uiPumpNs` equal to it unless the pump is frozen. */
  private times(): { nowNs: string; uiPumpNs: string } {
    const nowNs = this.nowNs();
    return { nowNs, uiPumpNs: this.uiPumpNs ?? nowNs };
  }

  private beat(): void {
    const { nowNs, uiPumpNs } = this.times();
    this.notify('host.heartbeat', { seq: this.seq++, nowNs, audioBlock: '0', uiPumpNs, uiBusyWith: this.uiBusy });
  }

  private capabilities(): Json {
    return {
      hostVersion: '0.0.0',
      methods: [...this.methods],
      midi: this.olderHost
        ? { supported: ['noteOn', 'noteOff'], unsupported: ['controlChange', 'pitchBend'] }
        : { supported: ['noteOn', 'noteOff', 'controlChange', 'pitchBend', 'channelPressure', 'programChange'], unsupported: [] },
      sampleRates: [44100, 48000, 88200, 96000, 176400, 192000],
      blockSize: { min: 32, max: 4096 },
      pacing: ['realtime', 'unpaced'],
      presentation: { rung: this.rung },
      ...(this.slate ? { slate: { version: 1 } } : {}),
    };
  }

  private configured(key: 'sampleRate' | 'blockSize'): number {
    const value = this.configuration[key];
    return typeof value === 'number' ? value : 0;
  }

  /** Whole blocks the current or last run processed by now (or by its stop), from the elapsed clock time. */
  private blocksDone(): number {
    const run = this.runClock;
    if (run === null) return 0;
    const elapsedMs = (run.stopMs ?? this.clock.now()) - run.startMs;
    return Math.floor(Math.floor((elapsedMs * this.configured('sampleRate')) / 1000) / this.configured('blockSize'));
  }

  /** The loop's transport sample: the start of the block after the last one processed. */
  private loopSample(): number {
    return (this.runClock?.startSample ?? 0) + this.blocksDone() * this.configured('blockSize');
  }

  /** The default `schedule.upload` answer, with the real host's `schedule_in_past` rule while processing. */
  private upload(params: Json, id: unknown): void {
    const entries = Array.isArray(params.entries) ? params.entries.filter(isRecord) : [];
    const slates = entries.filter((e) => e.kind === 'slate');
    const baseSample = Number(params.baseSample);
    const loopSample = this.loopSample();
    const forced = slates.length > 0 && this.forceScheduleInPast > 0;
    const behind = this.processing && baseSample < loopSample + this.configured('blockSize');
    this.uploads.push({ baseSample: params.baseSample, entries, refused: forced || behind });
    if (forced || behind) {
      if (forced) this.forceScheduleInPast -= 1;
      this.replyError(id, -32013, 'schedule_in_past', {
        path: '/params/baseSample', index: 0, sample: params.baseSample, loopSample,
      });
      return;
    }
    this.reply(id, this.result('schedule.upload', params));
    for (const entry of slates) {
      const slateId = Number(entry.slateId);
      const outcome = this.slateOutcome(slateId);
      if (outcome === 'none') continue;
      const slate: PendingSlate = {
        slateId, outcome, scheduledSample: baseSample + Number(entry.sample), holdMs: Number(entry.holdMs),
        drawMs: Number.POSITIVE_INFINITY, timer: undefined,
      };
      this.slates.add(slate);
      if (this.processing) this.arm(slate);
    }
  }

  /** Arms the slate's `slate.drawn` on the run's clock: at its removal when drawn, at its draw time otherwise. */
  private arm(slate: PendingSlate): void {
    const run = this.runClock;
    if (run === null) return;
    const rate = this.configured('sampleRate');
    const msAt = (sample: number): number => run.startMs + ((sample - run.startSample) * 1000) / rate;
    const drawnSample = slate.scheduledSample + this.slateDrawDelaySamples;
    const removedSample = drawnSample + Math.round((slate.holdMs * rate) / 1000);
    slate.drawMs = msAt(drawnSample);
    const atMs = slate.outcome === 'ok' ? msAt(removedSample) : slate.drawMs;
    slate.timer = this.clock.setTimeout(() => {
      this.slates.delete(slate);
      if (slate.outcome === 'ok') this.slateDrawn(slate, true, drawnSample, removedSample, null);
      else this.slateDrawn(slate, false, null, null, this.slateReason(slate.slateId));
    }, Math.max(0, atMs - this.clock.now()));
  }

  /** The run stopped: every slate it never reached is reported `not_reached`, as the real host's run end does. */
  private stopRun(): void {
    const run = this.runClock;
    if (run === null || run.stopMs !== null) return;
    run.stopMs = this.clock.now();
    for (const slate of this.slates) {
      if (slate.drawMs <= run.stopMs) continue;
      this.clock.clearTimeout(slate.timer);
      this.slates.delete(slate);
      this.slateDrawn(slate, false, null, null, 'not_reached');
    }
  }

  private slateDrawn(slate: PendingSlate, ok: boolean, drawnSample: number | null, removedSample: number | null, reason: string | null): void {
    this.notify('slate.drawn', {
      slateId: slate.slateId, run: this.run, scheduledSample: slate.scheduledSample, drawnSample, removedSample,
      paced: this.configuration.pacing === 'realtime', ok, reason,
    });
  }

  private editorSize(): Json {
    return { width: this.editor.width, height: this.editor.height, contentScale: this.editor.contentScale };
  }

  private replyPresentation(id: unknown, answer: FakePresentationAnswer): void {
    if (answer === 'none') return;
    if ('result' in answer) this.reply(id, answer.result);
    else this.replyError(id, PRESENTATION_ERROR_CODES[answer.error], answer.error, { path: '/method' });
  }

  /** The default answer of plan section 3.5, from the fake's small state. */
  private answer(method: string, params: Json, id: unknown): void {
    if (method.startsWith(PRESENTATION_PREFIX)) {
      const answer = this.onPresentation(method, params);
      if (answer instanceof Promise) {
        void answer.then((late) => {
          this.replyPresentation(id, late);
        });
      } else {
        this.replyPresentation(id, answer);
      }
      return;
    }
    switch (method) {
      case 'window.setTheme':
        this.replyError(id, -32019, 'unsupported', { path: '/params/theme' });
        return;
      case 'host.shutdown':
        this.reply(id, { exiting: true });
        this.stopHeartbeats();
        this.notify('host.exiting', { reason: 'shutdown' });
        this.exitListener?.(0);
        return;
      case 'schedule.upload':
        this.upload(params, id);
        return;
      case 'process.start':
        this.reply(id, this.result(method, params));
        for (const slate of this.slates) this.arm(slate); // the start queue's slates
        return;
      case 'process.stop':
        this.stopRun();
        this.reply(id, this.result(method, params));
        return;
      default:
        this.reply(id, this.result(method, params));
    }
  }

  private result(method: string, params: Json): Json {
    switch (method) {
      case 'host.capabilities':
        return this.capabilities();
      case 'host.ping':
        return { ...this.times(), audioBlock: '0' };
      case 'plugin.load':
        return {
          classInfo: {
            name: 'Fake', vendor: 'Krate Audio', version: '0.0.0', sdkVersion: 'VST 3.8.0', category: 'Audio Module Class',
            classId: '0'.repeat(32), controllerClassId: '1'.repeat(32),
          },
          parameterCount: this.dump.length,
          tailSamples: '0',
          latencySamples: 0,
          buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
          setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
        };
      case 'plugin.unload':
        return { steps: [{ step: 'terminate(component)', thread: 'ui' }] };
      case 'plugin.listParameters':
        return { parameters: [...this.dump], ...(this.olderHost ? {} : { midi: this.midi }) };
      case 'process.configure':
        this.configuration = { ...this.configuration, ...params };
        return this.configuration;
      case 'process.start': {
        this.run += 1;
        this.processing = true;
        const startSample = typeof params.startSample === 'number' ? params.startSample : 0;
        this.runClock = { startMs: this.clock.now(), startSample, stopMs: null };
        return { run: this.run, startSample, queuedEntries: 0 };
      }
      case 'process.stop':
        this.processing = false;
        return {
          steps: [
            { step: 'note_offs', thread: 'audio' }, { step: 'tail_blocks', thread: 'audio' },
            { step: 'wav_closed', thread: 'writer' }, { step: 'setProcessing(false)', thread: 'ui' },
            { step: 'setActive(false)', thread: 'ui' },
          ],
          tailBlocks: 0, blocks: 0, frames: 0, wavFrames: 0, wavRingOverflows: 0, mirrorOverflows: 0, releasedNotes: [],
          ...this.returned(),
        };
      case 'process.stats': {
        const blockSize = this.configured('blockSize');
        const blocks = this.blocksDone();
        const lastBlock = blocks === 0
          ? null
          : { index: blocks - 1, projectTimeSamples: (this.runClock?.startSample ?? 0) + (blocks - 1) * blockSize };
        return {
          run: this.run, processing: this.processing, blocks, samples: blocks * blockSize, wavFrames: 0, lateBlocks: 0,
          lastLatenessNs: '0', maxLatenessNs: '0', wavRingOverflows: 0, mirrorOverflows: 0, droppedLogRecords: 0,
          latencySamples: 0, lastBlock,
        };
      }
      case 'param.set': {
        const value = typeof params.value === 'number' ? params.value : 0;
        if (typeof params.id === 'number') this.values.set(params.id, { value, valueString: String(value) });
        return { id: params.id, value, block: null, sample: null };
      }
      case 'param.get': {
        const entry = typeof params.id === 'number' ? this.values.get(params.id) : undefined;
        return { id: params.id, value: entry?.value ?? 0, valueString: entry?.valueString ?? '0' };
      }
      case 'schedule.upload': {
        const entries = Array.isArray(params.entries) ? params.entries.filter(isRecord) : [];
        const transitions = entries.filter((e) => e.kind === 'param').map((e) => e.transition);
        this.uploadId += 1;
        return {
          uploadId: this.uploadId,
          accepted: entries.length,
          firstSample: entries[0]?.sample ?? params.baseSample,
          lastSample: entries.at(-1)?.sample ?? params.baseSample,
          transitions: [...new Set(transitions)],
        };
      }
      case 'schedule.clear':
        return { dropped: 0 };
      case 'transport.panic':
        return { released: [], ...this.returned() };
      case 'preset.load':
        return { loaded: true };
      case 'state.capture':
        return {
          component: stateBytes(this.state.component), controller: stateBytes(this.state.controller), lastBlock: null,
        };
      case 'state.apply':
      case 'state.reset':
        this.state = method === 'state.reset'
          ? INITIAL_STATE
          : { component: String(params.component), controller: String(params.controller) };
        return {
          component: stateBytes(this.state.component), controller: stateBytes(this.state.controller),
          editorReopened: false,
        };
      case 'editor.open':
        this.editor = { open: true, ...EDITOR, contentScale: 1 };
        return this.editorSize();
      case 'editor.close':
        this.editor.open = false;
        return { closed: true };
      case 'window.focus':
        return { visible: this.editor.open, foreground: this.editor.open };
      case 'window.setContentScale': {
        const factor = typeof params.factor === 'number' ? params.factor : 1;
        this.editor = {
          ...this.editor, width: Math.round(EDITOR.width * factor), height: Math.round(EDITOR.height * factor),
          contentScale: factor,
        };
        return this.editorSize();
      }
      case 'window.setSize':
        return { width: this.editor.width, height: this.editor.height, accepted: false };
      case 'window.info':
        return {
          open: this.editor.open, visible: this.editor.open, ...this.editorSize(), contentScaleSupported: false,
          canResize: false, offeredMonitorScale: null,
        };
      default:
        throw new Error(`FakeHostCore: no default answer for ${method}`);
    }
  }
}
