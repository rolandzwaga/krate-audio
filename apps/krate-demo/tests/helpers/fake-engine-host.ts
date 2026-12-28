// The fake engine host (specs/krate-demo-phase10/plan.md section 7.1 row PD9; tasks.md T018): the harness every engine
// test runs on. Each spawned session is a `FakeHostCore` (tests/helpers/fake-host-core.ts) behind `fakeLauncher`
// (tests/helpers/fake-host-process.ts:76), with the engine's behaviours added through `FakeHostCore.on(method, ...)`
// (fake-host-core.ts:199):
//
// - the sample clock: `process.stats` advances with the injected clock while a run processes (the core's own clock);
// - uploaded note and parameter entries apply by sample (when the block holding them has run), so `soundingNotes()`
//   counts the notes on; `transport.panic` and `process.stop` release them and drop every entry not yet applied
//   (Phase 5 FR-054), `schedule.clear` drops them;
// - `schedule.applied` lists `completedTransitions` once a transition's last point is passed (never a
//   `withholdTransitions` number), and `final` once every entry of the upload is applied or dropped;
// - a state model: one value per parameter, the last preset loaded and the session's baseline token, serialized as the
//   component state, so `param.set` / `preset.load` change the hash `state.capture` reports and `state.apply(baseline)`
//   restores it; `preset.load` sets the preset's `presetValues`; `param.get` answers a value or `paramGet`'s function;
// - `host.log` `start` with `fields.startSample` before the `process.start` reply, as the real host sends it
//   (apps/krate-demo/host/src/process_loop.cpp:792-794, PD15);
// - scripted failures: `presetLoadDelayMs`, `refusePresets`, `crashAtSample`, `hangAt`, `editorOpenError`,
//   `editorCloseError`, and per-session baselines (`baselineBySession`);
// - with the option `presentation`, a scripted plugin with the Presentation API per session (fake-presentation.ts,
//   specs/krate-demo-phase12/tasks.md T023): it sees the editor open and close, and `state.reset` and `state.apply` make
//   a new instance of it. Without the option a session's plugin has no such API (the core's default);
// - `frameSource` gives the frames of a take's video: what that plugin's measuring highlights filled while the loop ran
//   whose WAV lies in the video's folder (specs/krate-demo-phase23/plan.md section 7.1).
//
// The parameter dump comes from a snapshot's adapter maps (`adapterMaps`, src/metadata/views.ts:24) and its authoring
// facts, so the adapter's map check (src/host/adapter.ts:235-247) passes. No real process starts and nothing is written
// outside the caller's directories. Everything here speaks semantic IDs (parameter and preset IDs); no position.

import { createHash } from 'node:crypto';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import type { FrameSource } from '../../src/capture/seams.ts';
import { openHostSession } from '../../src/host/adapter.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { HostLauncher } from '../../src/host/launcher.ts';
import { METHODS } from '../../src/host/protocol.ts';
import type { WirePluginLoadResult } from '../../src/host/protocol.ts';
import type { HostSessionOptions, NoteRef, ParameterDumpEntry } from '../../src/host/types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { adapterMaps } from '../../src/metadata/views.ts';
import { FakeHostCore } from './fake-host-core.ts';
import type { FakeHostOptions, FakeUpload } from './fake-host-core.ts';
import { fakeLauncher } from './fake-host-process.ts';
import type { createFakeHostProcess } from './fake-host-process.ts';
import { FakePresentation } from './fake-presentation.ts';
import type { FakeFilm, FakePresentationOptions, FakeVideo } from './fake-presentation.ts';

/** The Profundum snapshot copy (tests/fixtures/demo-files/profundum/), the default snapshot. */
export const PROFUNDUM_SNAPSHOT_FILE = fileURLToPath(
  new URL('../fixtures/demo-files/profundum/plugin-metadata.json', import.meta.url),
);

/** The exit code of a crashed session: an access violation (0xC0000005), as Windows reports one. */
export const FAKE_CRASH_EXIT_CODE = 0xc0000005;

/** One value for every session, or one per spawned session by index (`null` or a missing index: none). */
export type PerSession<T extends number | boolean> = T | readonly (T | null)[];

export interface FakeEngineHostOptions {
  /** The plugin's snapshot: its adapter maps and parameter facts make the dump (default: the Profundum copy). */
  readonly snapshot?: Snapshot;
  /** The clock of every core and of `openHostSession` (default `systemClock`, driven by vitest fake timers). */
  readonly clock?: Clock;
  /** `plugin.load`'s `tailSamples` (default `'0'`). */
  readonly tailSamples?: string;
  /** `plugin.load`'s `buses` (default: one stereo output, one event input). */
  readonly buses?: WirePluginLoadResult['buses'];
  /** Per preset ID, the values (by semantic parameter ID) its `preset.load` sets; other parameters keep theirs. */
  readonly presetValues?: Readonly<Record<string, Readonly<Record<string, number>>>>;
  /** The `preset.load` reply comes this many ms later on the clock; the preset applies then (default 0). */
  readonly presetLoadDelayMs?: number;
  /** Preset IDs whose `preset.load` is refused `preset_refused` (-32017). */
  readonly refusePresets?: readonly string[];
  /** `param.get`'s value for a parameter from the per-parameter values; `undefined` answers the parameter's own value. */
  readonly paramGet?: (semanticId: string, values: ReadonlyMap<string, number>) => number | undefined;
  /** The process exits (`FAKE_CRASH_EXIT_CODE`) when a run's loop reaches this transport sample: outcome `crashed`. */
  readonly crashAtSample?: PerSession<number>;
  /** The host stops answering and stops its heartbeats when a run's loop reaches this sample: outcome `hung`. */
  readonly hangAt?: PerSession<number>;
  /** `editor.open` is refused `editor_unavailable` (-32018). */
  readonly editorOpenError?: PerSession<boolean>;
  /** `editor.close` is refused `editor_unavailable` (-32018). */
  readonly editorCloseError?: PerSession<boolean>;
  /** `editor.close` is never answered and the heartbeats stop: outcome `hung`. */
  readonly editorCloseHang?: PerSession<boolean>;
  /** A token per spawned session folded into its post-load state: two tokens give two baseline hashes. */
  readonly baselineBySession?: readonly string[];
  /** Transition numbers `schedule.applied` never lists in `completedTransitions` (default: none withheld). */
  readonly withholdTransitions?: readonly number[];
  /** The plugin's Presentation API, for every session or by session index (undefined: that session's plugin has none). */
  readonly presentation?: FakePresentationOptions | ((session: number) => FakePresentationOptions | undefined);
  /** `presentation.rung` of the capabilities (default 2); 1 is a host built before Phase 12. */
  readonly rung?: 1 | 2;
  /** What the plugin listens to (default: nothing), what a panic or a stop returns (default: none), a host before Phase 25. */
  readonly midi?: NonNullable<FakeHostOptions['midi']>;
  readonly returnedControllers?: NonNullable<FakeHostOptions['returnedControllers']>;
  readonly olderHost?: boolean;
}

export interface FakeEngineSession {
  /** The spawn order, from 0. */
  readonly index: number;
  readonly core: FakeHostCore;
  readonly process: ReturnType<typeof createFakeHostProcess>;
  /** Every request the session received, in order. */
  readonly received: FakeHostCore['received'];
  /** Every `schedule.upload` the session answered, refused or not. */
  readonly uploads: readonly FakeUpload[];
  /** The process has exited (any cause). */
  readonly exited: boolean;
  /** `hangAt` was reached: the session answers nothing. */
  readonly hung: boolean;
  /** The session's scripted Presentation API; null without one. */
  readonly presentation: FakePresentation | null;
  /** Every `setProgram` call on the session's adapter, in order, answered or refused. */
  readonly programs: readonly { readonly channel: number; readonly program: number }[];
  /** The notes sounding now. */
  soundingNotes(): readonly NoteRef[];
  /** The engine's state hash of the current state: SHA-256 of `<component sha256>\n<controller sha256>` (plan 3.5). */
  stateHash(): string;
  /** A parameter's current value, by semantic ID. */
  value(semanticId: string): number;
}

export interface FakeEngineHost {
  /** `openHostSession` with the helper's launcher and clock in place of the caller's. */
  readonly openHost: (options: HostSessionOptions) => Promise<HostAdapter>;
  /** The launcher `openHost` uses, for a test that talks to a session without the adapter. */
  readonly launcher: HostLauncher;
  /** One per spawn, in spawn order. */
  readonly sessions: readonly FakeEngineSession[];
  /** The launcher's spawn records. */
  readonly spawns: readonly { readonly exe: string; readonly args: readonly string[]; readonly env: NodeJS.ProcessEnv }[];
  /** The frames of the takes' videos. A video in whose folder no loop of a scripted plugin wrote its WAV has none: an error. */
  readonly frameSource: (video: FakeVideo) => FrameSource;
}

type Json = Record<string, unknown>;

function isRecord(value: unknown): value is Json {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function sha256(bytes: Buffer | string): string {
  return createHash('sha256').update(bytes).digest('hex');
}

function stateBytes(base64: string): { base64: string; sha256: string; bytes: number } {
  const bytes = Buffer.from(base64, 'base64');
  return { base64, sha256: sha256(bytes), bytes: bytes.length };
}

function forSession<T extends number | boolean>(option: PerSession<T> | undefined, k: number): T | undefined {
  if (option === undefined) return undefined;
  if (typeof option === 'object') return option[k] ?? undefined;
  return option;
}

// VST3 ParameterInfo flags (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:75, :80).
const K_CAN_AUTOMATE = 1 << 0;
const K_IS_READ_ONLY = 1 << 1;

/** The dump the snapshot's adapter map names, with each parameter's authoring facts and default as its value. */
function dumpOf(snapshot: Snapshot): ParameterDumpEntry[] {
  const facts = new Map(snapshot.authoring.parameters.map((p) => [p.id, p]));
  return adapterMaps(snapshot).parameterMap.entries.map(({ semanticId, vstId }, index) => {
    const p = facts.get(semanticId);
    const value = p?.defaultNormalizedValue ?? 0;
    const canAutomate = p?.isAutomatable ?? true;
    const isReadOnly = p?.isReadOnly ?? false;
    return {
      index, id: vstId, title: p?.name ?? semanticId, shortTitle: p?.name ?? semanticId, units: p?.displayUnit ?? '',
      stepCount: p?.stepCount ?? 0, defaultNormalizedValue: value, unitId: 0,
      flags: (canAutomate ? K_CAN_AUTOMATE : 0) | (isReadOnly ? K_IS_READ_ONLY : 0), canAutomate, isReadOnly,
      isWrapAround: false, isList: false, isHidden: false, isProgramChange: false, isBypass: false, value,
      valueString: String(value),
    };
  });
}

/** What the scripted behaviours need from the snapshot, resolved once. */
interface Plan {
  readonly clock: Clock;
  readonly snapshot: Snapshot;
  readonly dump: readonly ParameterDumpEntry[];
  readonly vstIdOf: ReadonlyMap<string, number>;
  readonly semanticOf: ReadonlyMap<number, string>;
  /** Preset path (as the adapter sends it) to preset ID. */
  readonly presetIdOf: ReadonlyMap<string, string>;
  /** Per preset ID, its values by VST ID. */
  readonly presetValues: ReadonlyMap<string, ReadonlyMap<number, number>>;
  readonly options: FakeEngineHostOptions;
}

function planOf(options: FakeEngineHostOptions): Plan {
  const snapshot = options.snapshot ?? readSnapshot(PROFUNDUM_SNAPSHOT_FILE);
  const maps = adapterMaps(snapshot);
  const vstIdOf = new Map<string, number>(maps.parameterMap.entries.map((e) => [e.semanticId, e.vstId]));
  const semanticOf = new Map<number, string>(maps.parameterMap.entries.map((e) => [e.vstId, e.semanticId]));
  const presetIds = new Set(maps.presetMap.entries.map((e) => e.presetId));
  const known = (presetId: string): string => {
    if (!presetIds.has(presetId)) throw new Error(`fakeEngineHost: preset ${presetId} is not in the snapshot`);
    return presetId;
  };
  const presetValues = new Map<string, ReadonlyMap<number, number>>();
  for (const [presetId, values] of Object.entries(options.presetValues ?? {})) {
    const byVstId = new Map<number, number>();
    for (const [semanticId, value] of Object.entries(values)) {
      const id = vstIdOf.get(semanticId);
      if (id === undefined) throw new Error(`fakeEngineHost: parameter ${semanticId} is not in the snapshot`);
      byVstId.set(id, value);
    }
    presetValues.set(known(presetId), byVstId);
  }
  for (const presetId of options.refusePresets ?? []) known(presetId);
  return {
    clock: options.clock ?? systemClock,
    snapshot,
    dump: dumpOf(snapshot),
    vstIdOf,
    semanticOf,
    presetIdOf: new Map(maps.presetMap.entries.map((e) => [e.path, e.presetId])),
    presetValues,
    options,
  };
}

/** One entry of an accepted upload not yet applied, at its absolute transport sample. */
interface PendingEntry {
  readonly sample: number;
  readonly upload: UploadTrack;
  readonly entry: Json;
}

/** An accepted upload until its `final` `schedule.applied`. */
interface UploadTrack {
  readonly uploadId: number;
  readonly total: number;
  /** Each transition's last point (absolute sample). */
  readonly transitions: ReadonlyMap<number, number>;
  readonly reported: Set<number>;
  /** The samples a `schedule.applied` may fall due at: each transition's last point and the last entry. */
  readonly dueSamples: readonly number[];
  applied: number;
  firstApplied: number | null;
  lastApplied: number | null;
  armed: boolean;
}

/** The state a `state.capture` serializes into the component bytes (the controller part stays empty). */
interface StateModel {
  readonly baseline: string;
  readonly preset: string | null;
  readonly values: readonly (readonly [number, number])[];
}

class EngineSession implements FakeEngineSession {
  readonly index: number;
  readonly core: FakeHostCore;
  process!: ReturnType<typeof createFakeHostProcess>;
  exited = false;
  hung = false;
  readonly presentation: FakePresentation | null;
  readonly programs: { readonly channel: number; readonly program: number }[] = [];

  readonly #plan: Plan;
  readonly #initial: StateModel;
  readonly #values = new Map<number, number>();
  #preset: string | null = null;
  #pending: PendingEntry[] = [];
  readonly #open = new Set<UploadTrack>();
  readonly #sounding = new Map<string, NoteRef>();
  readonly #timers = new Set<unknown>();
  /** Timers of the current run only (crash, hang): cleared when the run stops. */
  readonly #runTimers = new Set<unknown>();
  #run = 0;
  #accepted = 0;
  #sampleRate = 48000;
  /** One film per run of the loop, under the folder of its WAV. */
  readonly #films: { readonly folder: string; readonly film: FakeFilm }[] = [];

  constructor(plan: Plan, index: number) {
    this.#plan = plan;
    this.index = index;
    const { rung, presentation, midi, returnedControllers, olderHost } = plan.options;
    const plugin = typeof presentation === 'function' ? presentation(index) : presentation;
    const scripted = plugin === undefined ? null : new FakePresentation(plugin, {
      clock: plan.clock,
      sample: () => {
        const { processing, loopSample } = this.core.sampleClock();
        return processing ? loopSample : null;
      },
      notify: (params) => {
        this.core.notify('presentation.events', params);
      },
    });
    this.presentation = scripted;
    this.core = new FakeHostCore({
      dump: plan.dump, clock: plan.clock, ...(rung === undefined ? {} : { rung }),
      ...(midi === undefined ? {} : { midi }), ...(returnedControllers === undefined ? {} : { returnedControllers }),
      ...(olderHost === undefined ? {} : { olderHost }),
      ...(scripted === null ? {} : { onPresentation: (method, params) => scripted.handle(method, params) }),
    });
    for (const entry of plan.dump) this.#values.set(entry.id, entry.value);
    this.#initial = { baseline: plan.options.baselineBySession?.[index] ?? '', preset: null, values: this.#sortedValues() };
    for (const method of METHODS) {
      this.core.on(method, (params, id) => {
        if (this.hung) return 'none';
        return this.#handle(method, isRecord(params) ? params : {}, id);
      });
    }
  }

  get received(): FakeHostCore['received'] {
    return this.core.received;
  }

  get uploads(): readonly FakeUpload[] {
    return this.core.uploads;
  }

  /** Called once the launcher made the process: its exit ends every timer. */
  attach(child: ReturnType<typeof createFakeHostProcess>): void {
    this.process = child;
    child.once('exit', () => {
      this.exited = true;
      this.#clearTimers();
    });
  }

  soundingNotes(): readonly NoteRef[] {
    this.#sync();
    return [...this.#sounding.values()];
  }

  stateHash(): string {
    this.#sync();
    return sha256(`${stateBytes(this.#componentBase64()).sha256}\n${stateBytes('').sha256}`);
  }

  value(semanticId: string): number {
    this.#sync();
    const id = this.#plan.vstIdOf.get(semanticId);
    if (id === undefined) throw new Error(`fakeEngineHost: parameter ${semanticId} is not in the snapshot`);
    return this.#values.get(id) ?? 0;
  }

  /** The film of the last loop that wrote its WAV into the folder of `video`. */
  filmOf(video: string): FakeFilm | undefined {
    const folder = path.dirname(path.resolve(video));
    return this.#films.findLast((f) => f.folder === folder)?.film;
  }

  // ---- Dispatch -------------------------------------------------------------------------------------------------------

  #handle(method: string, params: Json, id: unknown): 'auto' | 'none' {
    const { options } = this.#plan;
    switch (method) {
      case 'plugin.load':
        this.core.reply(id, this.#loadResult());
        return 'none';
      case 'process.configure':
        if (typeof params.sampleRate === 'number') this.#sampleRate = params.sampleRate;
        return 'auto';
      case 'process.start': {
        this.#run += 1;
        if (this.presentation !== null) {
          this.#films.push({ folder: path.dirname(path.resolve(String(params.wavPath))),
            film: this.presentation.startFilm(this.#sampleRate) });
        }
        const startSample = typeof params.startSample === 'number' ? params.startSample : 0;
        this.core.notify('host.log', {
          event: 'start', thread: 'ui', fields: { run: this.#run, startSample, wavPath: params.wavPath },
        });
        queueMicrotask(() => {
          this.#afterStart();
        });
        return 'auto';
      }
      case 'process.stop':
        this.#sync();
        this.#releaseAndDrop();
        this.#clearRunTimers();
        this.presentation?.stopFilm();
        return 'auto';
      case 'schedule.upload': {
        const at = this.core.uploads.length; // the core's default answer records this upload at that index
        queueMicrotask(() => {
          this.#afterUpload(at, params);
        });
        return 'auto';
      }
      case 'schedule.clear': {
        this.#sync();
        const dropped = this.#pending.length;
        this.#drop();
        this.core.reply(id, { dropped });
        return 'none';
      }
      case 'transport.panic':
        this.#sync();
        this.core.reply(id, { released: this.#releaseAndDrop(), ...this.core.returned() });
        return 'none';
      case 'param.set': {
        const value = typeof params.value === 'number' ? params.value : 0;
        if (typeof params.id === 'number') this.#values.set(params.id, value);
        this.core.reply(id, { id: params.id, value, block: null, sample: null });
        return 'none';
      }
      case 'param.get': {
        this.#sync();
        const value = this.#paramGet(typeof params.id === 'number' ? params.id : -1);
        this.core.reply(id, { id: params.id, value, valueString: String(value) });
        return 'none';
      }
      case 'preset.load':
        this.#presetLoad(String(params.path), id);
        return 'none';
      case 'state.capture':
        this.#sync();
        this.core.reply(id, { ...this.#stateResult(), lastBlock: null });
        return 'none';
      case 'state.apply':
        if (!this.#restore(String(params.component))) {
          this.core.replyError(id, -32602, 'Invalid params', { path: '/params/component' });
          return 'none';
        }
        this.#replyNewInstance(id);
        return 'none';
      case 'state.reset':
        this.#apply(this.#initial);
        this.#replyNewInstance(id);
        return 'none';
      case 'editor.open':
        if (forSession(options.editorOpenError, this.index) !== true) {
          this.presentation?.editorOpened();
          return 'auto';
        }
        this.core.replyError(id, -32018, 'editor_unavailable');
        return 'none';
      case 'editor.close':
        if (forSession(options.editorCloseHang, this.index) === true) {
          this.hung = true;
          this.#clearTimers();
          this.core.stopHeartbeats();
          return 'none';
        }
        if (forSession(options.editorCloseError, this.index) !== true) {
          this.presentation?.editorClosed();
          return 'auto';
        }
        this.core.replyError(id, -32018, 'editor_unavailable');
        return 'none';
      default:
        return 'auto';
    }
  }

  #loadResult(): WirePluginLoadResult {
    const { snapshot, options, dump } = this.#plan;
    return {
      classInfo: {
        name: snapshot.plugin.name, vendor: snapshot.plugin.vendor, version: snapshot.plugin.version,
        sdkVersion: 'VST 3.8.0', category: snapshot.plugin.category, classId: snapshot.plugin.classId,
        controllerClassId: '1'.repeat(32),
      },
      parameterCount: dump.length,
      tailSamples: options.tailSamples ?? '0',
      latencySamples: 0,
      buses: options.buses ?? { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
      setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
    };
  }

  // ---- Parameters, presets, state -------------------------------------------------------------------------------------

  #paramGet(vstId: number): number {
    const own = this.#values.get(vstId) ?? 0;
    const semanticId = this.#plan.semanticOf.get(vstId);
    const fn = this.#plan.options.paramGet;
    if (fn === undefined || semanticId === undefined) return own;
    const values = new Map<string, number>();
    for (const [id, value] of this.#values) {
      const name = this.#plan.semanticOf.get(id);
      if (name !== undefined) values.set(name, value);
    }
    return fn(semanticId, values) ?? own;
  }

  #presetLoad(presetPath: string, id: unknown): void {
    const { options, presetIdOf, presetValues, clock } = this.#plan;
    const presetId = presetIdOf.get(presetPath);
    if (presetId !== undefined && options.refusePresets?.includes(presetId) === true) {
      this.core.replyError(id, -32017, 'preset_refused', { path: '/params/path', reason: 'load_failed' });
      return;
    }
    const load = (): void => {
      this.#preset = presetPath;
      for (const [vstId, value] of presetValues.get(presetId ?? '') ?? []) this.#values.set(vstId, value);
      this.core.reply(id, { loaded: true });
    };
    const delayMs = options.presetLoadDelayMs ?? 0;
    if (delayMs <= 0) {
      load();
      return;
    }
    const timer = clock.setTimeout(() => {
      this.#timers.delete(timer);
      if (!this.exited && !this.hung) load();
    }, delayMs);
    this.#timers.add(timer);
  }

  #sortedValues(): readonly (readonly [number, number])[] {
    return [...this.#values].sort((a, b) => a[0] - b[0]);
  }

  #componentBase64(): string {
    const model: StateModel = { baseline: this.#initial.baseline, preset: this.#preset, values: this.#sortedValues() };
    return Buffer.from(JSON.stringify(model)).toString('base64');
  }

  #stateResult(): { component: ReturnType<typeof stateBytes>; controller: ReturnType<typeof stateBytes> } {
    return { component: stateBytes(this.#componentBase64()), controller: stateBytes('') };
  }

  /** The answer of `state.reset` and `state.apply`. What the old plugin instance still had to say is written before it. */
  #replyNewInstance(id: unknown): void {
    const result = { ...this.#stateResult(), editorReopened: false };
    if (this.presentation === null) {
      this.core.reply(id, result);
      return;
    }
    this.presentation.newInstance();
    queueMicrotask(() => { // after the waits that newInstance() answered, whose promises settle in the same turn
      this.core.reply(id, result);
    });
  }

  #apply(model: StateModel): void {
    this.#preset = model.preset;
    this.#values.clear();
    for (const [id, value] of model.values) this.#values.set(id, value);
  }

  /** `state.apply` of bytes this fake serialized; false for any other bytes. The baseline token is the bytes'. */
  #restore(base64: string): boolean {
    let parsed: unknown;
    try {
      parsed = JSON.parse(Buffer.from(base64, 'base64').toString('utf8'));
    } catch {
      return false;
    }
    if (!isRecord(parsed) || parsed.baseline !== this.#initial.baseline || !Array.isArray(parsed.values)) return false;
    const preset = typeof parsed.preset === 'string' ? parsed.preset : null;
    const values = (parsed.values as unknown[]).filter(
      (pair): pair is [number, number] => Array.isArray(pair) && typeof pair[0] === 'number' && typeof pair[1] === 'number',
    );
    this.#apply({ baseline: this.#initial.baseline, preset, values });
    return true;
  }

  // ---- The schedule ---------------------------------------------------------------------------------------------------

  /** After the core's default answer: an accepted upload's entries become pending, and its due samples are armed. */
  #afterUpload(at: number, params: Json): void {
    const recorded = this.core.uploads[at];
    if (recorded === undefined || recorded.refused) return;
    this.#accepted += 1;
    const base = Number(params.baseSample);
    const entries = Array.isArray(params.entries) ? params.entries.filter(isRecord) : [];
    const transitions = new Map<number, number>();
    let last = base;
    const pending: Omit<PendingEntry, 'upload'>[] = [];
    for (const entry of entries) {
      const sample = base + Number(entry.sample);
      last = Math.max(last, sample);
      if (entry.kind === 'param' && typeof entry.transition === 'number') {
        transitions.set(entry.transition, Math.max(transitions.get(entry.transition) ?? sample, sample));
      }
      pending.push({ sample, entry });
    }
    const upload: UploadTrack = {
      uploadId: this.#accepted, total: entries.length, transitions, reported: new Set(),
      dueSamples: [...new Set([...transitions.values(), last])], applied: 0, firstApplied: null, lastApplied: null,
      armed: false,
    };
    for (const p of pending) this.#pending.push({ ...p, upload });
    this.#pending.sort((a, b) => a.sample - b.sample);
    this.#open.add(upload);
    if (this.core.sampleClock().processing) this.#arm(upload);
  }

  #afterStart(): void {
    for (const upload of this.#open) this.#arm(upload);
    const { crashAtSample, hangAt } = this.#plan.options;
    const crash = forSession(crashAtSample, this.index);
    if (crash !== undefined) {
      this.#at(crash, this.#runTimers, () => {
        this.#clearTimers();
        this.process.exitWith(FAKE_CRASH_EXIT_CODE);
      });
    }
    const hang = forSession(hangAt, this.index);
    if (hang !== undefined) {
      this.#at(hang, this.#runTimers, () => {
        this.hung = true;
        this.#clearTimers();
        this.core.stopHeartbeats();
      });
    }
  }

  /** A `schedule.applied` may fall due once the block after each due sample has run. */
  #arm(upload: UploadTrack): void {
    if (upload.armed) return;
    upload.armed = true;
    for (const sample of upload.dueSamples) {
      this.#at(sample + 1, this.#timers, () => {
        this.#sync();
      });
    }
  }

  /** Runs `fn` on the clock once the loop reaches `sample` (re-armed if the clock's rounding fires it early). */
  #at(sample: number, timers: Set<unknown>, fn: () => void): void {
    const { clock } = this.#plan;
    const atMs = this.core.sampleClock().msWhenLoopReaches(sample);
    if (!Number.isFinite(atMs)) return;
    const timer = clock.setTimeout(() => {
      timers.delete(timer);
      const now = this.core.sampleClock();
      if (!now.processing || this.exited || this.hung) return;
      if (now.loopSample < sample) this.#at(sample, timers, fn);
      else fn();
    }, Math.max(0, Math.ceil(atMs - clock.now())));
    timers.add(timer);
  }

  /** Applies every pending entry the loop has passed, then reports what fell due. */
  #sync(): void {
    const clock = this.core.sampleClock();
    if (!clock.processing) return;
    let applied = 0;
    for (const { sample, upload, entry } of this.#pending) {
      if (sample >= clock.loopSample) break;
      applied += 1;
      upload.applied += 1;
      upload.firstApplied ??= sample;
      upload.lastApplied = sample;
      this.#applyEntry(entry);
    }
    this.#pending = this.#pending.slice(applied);
    for (const upload of [...this.#open]) {
      const completed = [...upload.transitions]
        .filter(([transition, lastSample]) => lastSample < clock.loopSample && !upload.reported.has(transition)
          && !(this.#plan.options.withholdTransitions ?? []).includes(transition))
        .map(([transition]) => transition);
      const final = upload.applied === upload.total;
      if (completed.length > 0 || final) this.#report(upload, completed, 0, final);
    }
  }

  #applyEntry(entry: Json): void {
    const channel = Number(entry.channel);
    const note = Number(entry.note);
    switch (entry.kind) {
      case 'noteOn':
        this.#sounding.set(`${String(channel)}:${String(note)}`, { channel, note });
        break;
      case 'noteOff':
        this.#sounding.delete(`${String(channel)}:${String(note)}`);
        break;
      case 'param':
        this.#values.set(Number(entry.id), Number(entry.value));
        break;
      default:
        break;
    }
  }

  #report(upload: UploadTrack, completed: readonly number[], dropped: number, final: boolean): void {
    for (const transition of completed) upload.reported.add(transition);
    if (final) this.#open.delete(upload);
    this.core.notify('schedule.applied', {
      uploadId: upload.uploadId, applied: upload.applied, dropped, firstAppliedSample: upload.firstApplied,
      lastAppliedSample: upload.lastApplied, mismatches: 0, completedTransitions: completed, final,
    });
  }

  /** Every entry not yet applied is dropped; each open upload reports `final` with its dropped count. */
  #drop(): void {
    const dropped = new Map<UploadTrack, number>();
    for (const { upload } of this.#pending) dropped.set(upload, (dropped.get(upload) ?? 0) + 1);
    this.#pending = [];
    for (const upload of [...this.#open]) this.#report(upload, [], dropped.get(upload) ?? 0, true);
  }

  /** The panic path (Phase 5 FR-054): every sounding note released, every entry not yet applied dropped. */
  #releaseAndDrop(): NoteRef[] {
    const released = [...this.#sounding.values()];
    this.#sounding.clear();
    this.#drop();
    return released;
  }

  #clearRunTimers(): void {
    for (const timer of this.#runTimers) this.#plan.clock.clearTimeout(timer);
    this.#runTimers.clear();
  }

  #clearTimers(): void {
    this.#clearRunTimers();
    for (const timer of this.#timers) this.#plan.clock.clearTimeout(timer);
    this.#timers.clear();
    this.presentation?.stop();
  }
}

/** The fake engine host: `openHost` opens a session on a new fake process each call (plan section 7.1 PD9). */
export function fakeEngineHost(options: FakeEngineHostOptions = {}): FakeEngineHost {
  const plan = planOf(options);
  const sessions: EngineSession[] = [];
  const fake = fakeLauncher(() => {
    const session = new EngineSession(plan, sessions.length);
    sessions.push(session);
    return session.core;
  });
  const launcher: HostLauncher = (exe, args, env) => {
    const child = fake.launcher(exe, args, env);
    const session = sessions.at(-1);
    if (session === undefined) throw new Error('fakeEngineHost: the launcher made no session');
    session.attach(fake.last());
    return child;
  };
  const openHost = async (sessionOptions: HostSessionOptions): Promise<HostAdapter> => {
    let opened: EngineSession | undefined;
    const adapter = await openHostSession({
      ...sessionOptions,
      clock: plan.clock,
      launcher: (exe, args, env) => {
        const child = launcher(exe, args, env);
        opened = sessions.at(-1);
        return child;
      },
    });
    const setProgram = adapter.setProgram.bind(adapter);
    adapter.setProgram = async (channel, program) => {
      opened?.programs.push({ channel, program });
      await setProgram(channel, program);
    };
    return adapter;
  };
  return {
    openHost,
    launcher,
    sessions,
    spawns: fake.spawns,
    frameSource: (rates) => ({
      async *frames(video, size) {
        const film = sessions.map((s) => s.filmOf(video)).findLast((f) => f !== undefined);
        if (film === undefined) throw new Error(`fakeEngineHost: no loop wrote a WAV beside ${video}`);
        yield* film.frames(rates, size);
      },
    }),
  };
}
