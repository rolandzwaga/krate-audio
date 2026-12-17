// The fake demo host's protocol behaviour (specs/krate-demo-phase5/plan.md section 7.3, last paragraph; FR-126;
// tasks.md T005 item 8, frozen API; T036 fills the bodies): answers every PD3 method with a schema-valid default
// result unless a handler overrides it, emits `host.ready` on attach and `host.heartbeat` every `heartbeatMs` on the
// injected clock. Every message it writes on its own validates against contracts/host-protocol/ (plan section 3.5);
// `notify` and `reply` write what the test gives them, so a test can send a message that breaks the contract.

import { createHash } from 'node:crypto';

import type { Clock } from '../../src/host/clock.ts';
import { METHODS } from '../../src/host/protocol.ts';

export interface FakeHostOptions {
  protocol?: number;
  heartbeatMs?: number | null;
  dump?: readonly unknown[];
  clock?: Clock;
  /** The `pid` of `host.ready` (default: an odd number, never a Windows process ID, so nothing can signal it). */
  pid?: number;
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

  private readonly protocol: number;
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
    if (!(METHODS as readonly string[]).includes(method)) {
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

  stopHeartbeats(): void {
    if (this.heartbeat !== undefined) this.clock.clearInterval(this.heartbeat);
    this.heartbeat = undefined;
  }

  freezeUiPump(): void {
    this.uiPumpNs ??= this.nowNs();
  }

  setUiBusy(busy: { method: string; id: unknown; startedNs: string } | null): void {
    this.uiBusy = busy;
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
      methods: [...METHODS],
      midi: { supported: ['noteOn', 'noteOff'], unsupported: ['controlChange', 'pitchBend'] },
      sampleRates: [44100, 48000, 88200, 96000, 176400, 192000],
      blockSize: { min: 32, max: 4096 },
      pacing: ['realtime', 'unpaced'],
      presentation: { rung: 1 },
    };
  }

  private editorSize(): Json {
    return { width: this.editor.width, height: this.editor.height, contentScale: this.editor.contentScale };
  }

  /** The default answer of plan section 3.5, from the fake's small state. */
  private answer(method: string, params: Json, id: unknown): void {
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
        return { parameters: [...this.dump] };
      case 'process.configure':
        this.configuration = { ...this.configuration, ...params };
        return this.configuration;
      case 'process.start':
        this.run += 1;
        this.processing = true;
        return { run: this.run, startSample: params.startSample ?? 0, queuedEntries: 0 };
      case 'process.stop':
        this.processing = false;
        return {
          steps: [
            { step: 'note_offs', thread: 'audio' }, { step: 'tail_blocks', thread: 'audio' },
            { step: 'wav_closed', thread: 'writer' }, { step: 'setProcessing(false)', thread: 'ui' },
            { step: 'setActive(false)', thread: 'ui' },
          ],
          tailBlocks: 0, blocks: 0, frames: 0, wavFrames: 0, wavRingOverflows: 0, mirrorOverflows: 0, releasedNotes: [],
        };
      case 'process.stats':
        return {
          run: this.run, processing: this.processing, blocks: 0, samples: 0, wavFrames: 0, lateBlocks: 0,
          lastLatenessNs: '0', maxLatenessNs: '0', wavRingOverflows: 0, mirrorOverflows: 0, droppedLogRecords: 0,
          latencySamples: 0, lastBlock: null,
        };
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
        return { released: [] };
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
