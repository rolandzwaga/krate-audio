// The host adapter (specs/krate-demo-phase5/plan.md section 3.21 `adapter.ts`; FR-100 to FR-112, FR-145 to FR-147, D-6):
// module path check before any spawn, the marked session directory, one host per session, `plugin.load`, the map check,
// the baseline capture, `setParameter` routing, panic-first ends, `abort`, the outcome decision and the record (T078).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';

import { checkModulePath } from '../project/module-path.ts';
import { DEFAULT_HOST_TIMEOUTS, HostClient, requestTimeoutMs } from './client.ts';
import type { HostClientEnd } from './client.ts';
import { systemClock } from './clock.ts';
import type { Clock } from './clock.ts';
import { HostAdapterError, olderHostError } from './errors.ts';
import type { HostAdapter } from './index.ts';
import { spawnHost } from './launcher.ts';
import type { HostProcessLike } from './launcher.ts';
import { expandMidi } from './midi.ts';
import type { MidiForm } from './midi.ts';
import { createPresentationApi } from './presentation-api.ts';
import type { HostPresentationApi } from './presentation-api.ts';
import { PROTOCOL_MAJOR } from './protocol.ts';
import type { HostMethod, WireParams, WireResults, WireReturnedController, WireSlateEntry } from './protocol.ts';
import { createSessionDir, removeSessionDir, seedHashes } from './session-dir.ts';
import type { SeedHash, SessionDir } from './session-dir.ts';
import { writeSessionRecord } from './session-record.ts';
import { CurrentValueCache, expandTransitions } from './transitions.ts';
import type { TransitionForm } from './transitions.ts';
import type {
  HostCapabilities,
  HostEvent,
  HostOutcome,
  HostPresentationPort,
  HostSessionOptions,
  HostSessionOutcome,
  HostSessionRecord,
  HostTimeouts,
  NoteRef,
  ParameterDisplay,
  ParameterDumpEntry,
  ParameterIdMap,
  PluginInfo,
  PluginMidi,
  ProcessConfiguration,
  ProcessStats,
  ReleaseSummary,
  ReturnedController,
  SampleCount,
  ScheduleItem,
  SeedFile,
  SlateForm,
  StateBlob,
  StopSummary,
  UploadSummary,
  VstParamId,
} from './types.ts';

const HOST_LOG_NAME = 'host-log.jsonl';

const MIDI_KINDS: ReadonlySet<string> = new Set(['note', 'chord', 'sequence', 'wait', 'control', 'program']);

// VST3 RestartFlags::kMidiCCAssignmentChanged (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:155).
const K_MIDI_CC_ASSIGNMENT_CHANGED = 1 << 5;

type FailureName = HostSessionRecord['failures'][number]['name'];
type MidiKind = HostCapabilities['midi']['supported'][number];

function sha256(bytes: Buffer | string): string {
  return createHash('sha256').update(bytes).digest('hex');
}

function isMidiForm(item: ScheduleItem): item is MidiForm {
  return MIDI_KINDS.has(item.kind);
}

function isSlateForm(item: ScheduleItem): item is SlateForm {
  return item.kind === 'slate';
}

function isTransitionForm(item: ScheduleItem): item is TransitionForm {
  return !isMidiForm(item) && !isSlateForm(item);
}

/** The entry kinds the forms need beyond the notes of `note` and `chord` forms, which every host takes. */
function neededMidiKinds(forms: readonly MidiForm[]): readonly MidiKind[] {
  return forms.flatMap((form): MidiKind[] => {
    switch (form.kind) {
      case 'control':
        return [form.type];
      case 'program':
        return ['programChange'];
      case 'sequence':
        return form.steps.flatMap((step) => (step.kind === 'event' ? [step.event.type] : []));
      default:
        return [];
    }
  });
}

/** A slate form as its `schedule.upload` entry: at the upload's `baseSample`, offset 0 (Phase 9 plan section 3.13). */
function slateEntry({ slateId, token, holdMs }: SlateForm): WireSlateEntry {
  return { sample: 0, kind: 'slate', slateId, token, holdMs };
}

/** `base + offset` in samples, exact beyond 2^53 (a sample position may be a decimal string, plan section 3.5). */
function addSamples(base: SampleCount, offset: number): SampleCount {
  const sum = BigInt(base) + BigInt(offset);
  return sum <= BigInt(Number.MAX_SAFE_INTEGER) ? Number(sum) : sum.toString();
}

/** The transitions the forms number (DS3): one per immediate, ramp and sweep, one per member of a `together`. */
function transitionCount(forms: readonly TransitionForm[]): number {
  let count = 0;
  for (const form of forms) {
    if (form.kind === 'together') count += form.items.length;
    else if (form.kind !== 'hold') count += 1;
  }
  return count;
}

/**
 * The host's environment (FR-100, DS8): the base environment with `APPDATA` and `USERPROFILE` (each under any letter
 * case, so the child sees exactly one of each) replaced by the session's marked directory; `PROGRAMDATA` as it is.
 */
function sessionEnv(base: NodeJS.ProcessEnv, dir: string): NodeJS.ProcessEnv {
  const env: NodeJS.ProcessEnv = {};
  for (const [key, value] of Object.entries(base)) {
    const upper = key.toUpperCase();
    if (upper !== 'APPDATA' && upper !== 'USERPROFILE') env[key] = value;
  }
  env.APPDATA = dir;
  env.USERPROFILE = dir;
  return env;
}

/** The error every call gets once the session has ended (FR-091, FR-109), named as the client rejects pending calls. */
function endErrorOf(outcome: HostSessionOutcome, endReason: string | undefined): HostAdapterError {
  const why = endReason === undefined ? '' : ` (${endReason})`;
  switch (outcome) {
    case 'hung':
      return new HostAdapterError('host_hung', `the host was killed as hung${why}`, { outcome, endReason });
    case 'killed':
      return new HostAdapterError('host_aborted', `the host was killed on abort${why}`, { outcome, endReason });
    case 'version_mismatch':
      return new HostAdapterError('host_protocol_violation', `the host broke the protocol contract and was killed${why}`, {
        outcome,
        endReason,
      });
    case 'stopped':
      return new HostAdapterError('no_plugin_loaded', 'the host session has ended (stopped): it takes no further call', {
        outcome,
      });
    case 'crashed':
    case 'refused':
      return new HostAdapterError('host_crashed', `the host ended without the adapter asking (${outcome})`, { outcome });
  }
}

interface PendingRamp {
  readonly transition: number;
  uploadId: number | undefined;
  readonly resolve: (value: undefined) => void;
  readonly reject: (error: unknown) => void;
}

interface RunRecord {
  readonly run: number;
  readonly wavPath: string;
  frames: number;
}

interface SessionContext {
  readonly client: HostClient;
  readonly clock: Clock;
  readonly timeouts: HostTimeouts;
  readonly hostExe: string;
  readonly hostSha256: string;
  readonly modulePath: string;
  readonly classId: string | undefined;
  readonly parameterMap: ParameterIdMap;
  readonly presets: ReadonlyMap<string, string>;
  readonly seeds: readonly SeedFile[];
  readonly seedsBefore: readonly SeedHash[];
  readonly sessionDir: SessionDir;
  readonly recordDir: string;
  readonly hostLog: string;
  readonly protocolLog: string;
  readonly startedAt: string;
}

/** One host process and everything the adapter knows about it (FR-109: never a second one). */
class HostSession implements HostAdapter {
  readonly component = 'host' as const;
  readonly presentation: HostPresentationPort;

  readonly #ctx: SessionContext;
  readonly #client: HostClient;
  readonly #parameters = new Map<string, VstParamId>();
  readonly #cache: CurrentValueCache;
  readonly #dump = new Map<number, ParameterDumpEntry>();
  readonly #ramps = new Set<PendingRamp>();
  readonly #runs: RunRecord[] = [];
  readonly #failures = new Map<FailureName, number>();
  readonly #outcome: Promise<HostOutcome>;

  #readyCapabilities: HostCapabilities | undefined;
  #presentationApi: HostPresentationApi | undefined;
  #baseline: StateBlob | undefined;
  #pluginInfo: PluginInfo | undefined;
  /** The last `midi` answer of `plugin.listParameters`; undefined until it is read, and after the mapping changed. */
  #midi: { readonly answer: PluginMidi | undefined } | undefined;
  #pluginLoaded = false;
  #config: Required<ProcessConfiguration> | undefined;
  #processing = false;
  #currentRun: number | undefined;
  #runStartSample: SampleCount = 0;
  #nextTransition = 0;
  #lastStats: ProcessStats | null = null;
  #lastPanicReleased: readonly NoteRef[] = [];
  #closing = false;
  #shutdownRequested = false;
  #abortReason: string | undefined;
  #exitingReason: string | undefined;
  #endError: HostAdapterError | undefined;

  constructor(ctx: SessionContext) {
    this.#ctx = ctx;
    this.#client = ctx.client;
    for (const { semanticId, vstId } of ctx.parameterMap.entries) this.#parameters.set(semanticId, vstId);
    this.#cache = new CurrentValueCache(ctx.parameterMap);

    this.#client.onEvent((event) => {
      this.#onEvent(event);
    });
    this.#outcome = this.#client.ended().then((end) => this.#finish(end));
    // A caller that never awaits the outcome must not see an unhandled rejection; every awaiter still gets it.
    this.#outcome.catch(() => undefined);

    this.presentation = {
      sessionDir: ctx.sessionDir.dir,
      openEditor: (title) => this.#call('editor.open', { title }),
      closeEditor: async () => {
        await this.#call('editor.close', {});
      },
      focus: () => this.#call('window.focus', {}),
      setContentScale: (factor) => this.#call('window.setContentScale', { factor }),
      setSize: (width, height) => this.#call('window.setSize', { width, height }),
      info: () => this.#call('window.info', {}),
      setTheme: (theme) => this.#call('window.setTheme', { theme }),
    };
  }

  // ---- The open sequence (FR-100, FR-102, FR-145) ------------------------------------------------------------------

  /** `host.ready` (version checked by the client, FR-082), `plugin.load`, the map check, the baseline. */
  async open(): Promise<void> {
    this.#readyCapabilities = (await this.#client.ready()).capabilities;
    const { modulePath, classId } = this.#ctx;
    const loaded = await this.#call('plugin.load', classId === undefined ? { path: modulePath } : { path: modulePath, classId });
    this.#pluginLoaded = true;
    this.#pluginInfo = {
      classInfo: loaded.classInfo, parameterCount: loaded.parameterCount, buses: loaded.buses, tailSamples: loaded.tailSamples,
    };

    await this.listParameters();
    const missing = this.#ctx.parameterMap.entries
      .filter(({ vstId }) => !this.#dump.has(vstId))
      .map(({ semanticId, vstId }) => ({ semanticId, vstId }));
    if (missing.length > 0) {
      await this.#call('plugin.unload', {});
      this.#pluginLoaded = false;
      const listed = missing.map((m) => `${m.semanticId} (ParamID ${String(m.vstId)})`).join(', ');
      throw new HostAdapterError(
        'ParameterMapMismatch',
        `the ParameterIdMap names parameters the plugin does not report: ${listed}`,
        { missing },
      );
    }
    this.#baseline = await this.captureState();
  }

  /** Built at its first use, from the capabilities `host.ready` carried. */
  get presentationApi(): HostPresentationApi {
    if (this.#readyCapabilities === undefined) throw new Error('presentationApi: the session is not open');
    this.#presentationApi ??= createPresentationApi({
      capabilities: this.#readyCapabilities,
      call: (method, params) => this.#call(method, params),
    });
    return this.#presentationApi;
  }

  /** The caller of a failed open holds no adapter: end the host here, then report why the open failed. */
  async failOpen(error: unknown): Promise<unknown> {
    if (this.#endError === undefined && this.#client.isAlive()) await this.shutdown();
    else await this.#outcome;
    return this.#endError !== undefined && !(error instanceof HostAdapterError) ? this.#endError : error;
  }

  // ---- PluginControl (FR-101, FR-145 to FR-147) ----------------------------------------------------------------------

  async setParameter(semanticParameterId: string, normalizedValue: number, options?: { readonly rampDurationMs?: number }): Promise<void> {
    const id = this.#vstId(semanticParameterId);
    const rampDurationMs = options?.rampDurationMs;
    if (rampDurationMs !== undefined) {
      await this.#ramp(semanticParameterId, normalizedValue, rampDurationMs);
      return;
    }
    await this.#call('param.set', { id, value: normalizedValue });
    this.#cache.set(semanticParameterId, normalizedValue);
  }

  async getParameter(semanticParameterId: string): Promise<number> {
    const id = this.#vstId(semanticParameterId);
    const { value } = await this.#call('param.get', { id });
    return value;
  }

  async loadPreset(presetId: string): Promise<void> {
    const presetPath = this.#ctx.presets.get(presetId);
    if (presetPath === undefined) {
      throw new HostAdapterError('UnknownPreset', `unknown preset ID ${JSON.stringify(presetId)}: it is not in the PresetPathMap`, {
        presetId,
      });
    }
    await this.#call('preset.load', { path: presetPath });
    this.#cache.dropAll();
  }

  async resetToKnownState(): Promise<void> {
    const baseline = this.#baseline;
    if (baseline === undefined) throw new Error('the session holds no baseline: it did not finish opening');
    await this.applyState(baseline);
  }

  // ---- Process control (FR-106, FR-111) ------------------------------------------------------------------------------

  async configure(config: ProcessConfiguration): Promise<ProcessConfiguration> {
    const effective = await this.#call('process.configure', config);
    this.#config = effective;
    return effective;
  }

  async start(wavPath: string, options?: { readonly startSample?: number }): Promise<void> {
    await this.#effectiveConfig();
    const startSample = options?.startSample;
    const reply = await this.#call('process.start', startSample === undefined ? { wavPath } : { wavPath, startSample });
    this.#runs.push({ run: reply.run, wavPath, frames: 0 });
    this.#currentRun = reply.run;
    this.#runStartSample = reply.startSample;
    this.#processing = true;
  }

  async stop(): Promise<StopSummary> {
    await this.#panicFirst();
    const summary = await this.#call('process.stop', {});
    this.#countFailure('wav_ring_overflow', summary.wavRingOverflows);
    this.#countFailure('mirror_overflow', summary.mirrorOverflows);
    this.#runEnded(this.#currentRun, summary.frames);
    return { ...summary, returnedControllers: await this.#returned(summary.returnedControllers) };
  }

  async stats(): Promise<ProcessStats> {
    const stats = await this.#call('process.stats', {});
    this.#lastStats = stats;
    return stats;
  }

  async uploadSchedule(items: readonly ScheduleItem[], options: { readonly atSample: number }): Promise<UploadSummary> {
    return this.#upload(items, options.atSample, this.#reserveTransitions(items.filter(isTransitionForm)));
  }

  async clearSchedule(): Promise<number> {
    const { dropped } = await this.#call('schedule.clear', {});
    return dropped;
  }

  async panic(): Promise<ReleaseSummary> {
    const { released, returnedControllers } = await this.#call('transport.panic', {});
    this.#lastPanicReleased = released;
    return { notes: released, controllers: await this.#returned(returnedControllers) };
  }

  async captureState(): Promise<StateBlob> {
    const { component, controller } = await this.#call('state.capture', {});
    return { component, controller };
  }

  async applyState(state: StateBlob): Promise<void> {
    await this.#call('state.apply', { component: state.component.base64, controller: state.controller.base64 });
    this.#cache.dropAll();
  }

  registerBaseline(state: StateBlob): void {
    this.#baseline = state;
  }

  async listParameters(): Promise<readonly ParameterDumpEntry[]> {
    const { parameters, midi } = await this.#call('plugin.listParameters', {});
    this.#midi = { answer: midi };
    this.#dump.clear();
    for (const entry of parameters) this.#dump.set(entry.id, entry);
    return parameters;
  }

  /** `undefined` when the host did not say: two empty lists would mean that the plugin listens to nothing (PD17). */
  async pluginMidi(): Promise<PluginMidi | undefined> {
    if (this.#midi === undefined) await this.listParameters();
    return this.#midi?.answer;
  }

  /**
   * Phase 25 FR-014. The capture before the program delivers every value set before it, the one after it delivers the
   * program, so a value set next comes after both (its plan section 3.8). For a stopped plugin only.
   */
  async setProgram(channel: number, program: number): Promise<void> {
    this.#refuseOlderHost(['programChange']);
    if (this.#processing) throw new RangeError('setProgram is for a stopped plugin: a run gets its programs by upload');
    const programs = (await this.pluginMidi())?.programs.find((p) => p.channel === channel);
    if (programs === undefined) {
      throw new HostAdapterError('controller_not_mapped', `the plugin has no programs on channel ${String(channel)}`, {
        kind: 'programChange', channel,
      });
    }
    const last = programs.count - 1;
    if (!Number.isInteger(program) || program < 0 || program > last) {
      throw new HostAdapterError('value_out_of_range', `program ${String(program)} is outside 0..${String(last)}`, {
        field: 'program', value: program, min: 0, max: last,
      });
    }
    await this.captureState();
    // The ends are exact by a branch, not by the division.
    const value = program === 0 ? 0 : program === last ? 1 : program / last;
    await this.#call('param.set', { id: programs.id, value });
    this.#cache.dropAll();
    await this.captureState();
  }

  /** The `plugin.load` facts kept by `open()` (phase 6 plan section 3.18, FR-021). */
  pluginInfo(): PluginInfo {
    const info = this.#pluginInfo;
    if (info === undefined) throw new Error('the session holds no plugin: it did not finish opening');
    return info;
  }

  /** One `param.get` reading with the plugin's display string; an unknown ID is refused before any request (FR-021). */
  async getParameterDisplay(semanticParameterId: string): Promise<ParameterDisplay> {
    const id = this.#vstId(semanticParameterId);
    const { value, valueString } = await this.#call('param.get', { id });
    return { value, valueString };
  }

  capabilities(): Promise<HostCapabilities> {
    return this.#call('host.capabilities', {});
  }

  /**
   * Panic first (FR-111), then `host.shutdown`; resolves with the outcome once the host has exited and the record is
   * written. A run still processing is stopped through `stop()` first (which panics first), so its stop reply's
   * overflow counts reach the record (FR-025, FR-039): the host's own stop at shutdown reports none.
   */
  async shutdown(): Promise<HostOutcome> {
    if (this.#endError === undefined && !this.#closing && this.#client.isAlive()) {
      this.#closing = true;
      // A refusal or a host that ends meanwhile is reported by the outcome, which is what this call returns.
      if (this.#processing) await this.stop().catch(() => undefined);
      else await this.#panicFirst();
      this.#shutdownRequested = true;
      // A refusal or a host that ends meanwhile is reported by the outcome, which is what this call returns.
      await this.#call('host.shutdown', {}).catch(() => undefined);
    }
    return this.#outcome;
  }

  /** FR-106: the panic path when the host answers within `abortPanicMs`, then the kill; outcome `killed`. */
  async abort(reason: string): Promise<HostOutcome> {
    if (this.#endError === undefined && this.#abortReason === undefined && this.#client.isAlive()) {
      this.#abortReason = reason;
      await this.#withinMs(this.#panicFirst(), this.#ctx.timeouts.abortPanicMs);
      if (this.#client.isAlive()) this.#client.kill(reason);
    }
    return this.#outcome;
  }

  onEvent(listener: (event: HostEvent) => void): () => void {
    return this.#client.onEvent(listener);
  }

  // ---- Internals --------------------------------------------------------------------------------------------------------

  /** Every request goes here, so nothing reaches an ended host (FR-109); the client types host errors (FR-106). */
  async #call<M extends HostMethod>(method: M, params: WireParams[M]): Promise<WireResults[M]> {
    if (this.#endError !== undefined) throw this.#endError;
    if (!this.#client.isAlive()) {
      const { record } = await this.#outcome;
      throw endErrorOf(record.outcome, record.endReason);
    }
    return this.#client.request(method, params, requestTimeoutMs(method, this.#ctx.timeouts, params));
  }

  #vstId(semanticId: string): VstParamId {
    const id = this.#parameters.get(semanticId);
    if (id === undefined) {
      throw new HostAdapterError(
        'UnknownParameter',
        `unknown semantic parameter ID ${JSON.stringify(semanticId)}: it is not in the ParameterIdMap`,
        { semanticId },
      );
    }
    return id;
  }

  /** Phase 25 FR-013: refuses a kind the running host did not declare at `host.ready`, before anything is sent. */
  #refuseOlderHost(kinds: readonly MidiKind[]): void {
    const ready = this.#readyCapabilities;
    if (ready === undefined) throw new Error('the session is not open');
    const missing = kinds.find((kind) => !ready.midi.supported.includes(kind));
    if (missing !== undefined) throw olderHostError(ready.hostVersion, `send ${missing}`);
  }

  /** The controllers a panic or a stop returned, without their ParamIDs (phase 25 FR-015); an older host lists none. */
  async #returned(list: readonly WireReturnedController[] = []): Promise<readonly ReturnedController[]> {
    if (list.length === 0) return [];
    const midi = await this.pluginMidi();
    return list.map(({ id }) => {
      const mapped = midi?.controllers.find((c) => c.id === id);
      if (mapped === undefined) return { type: 'unmapped' };
      const { kind, controller, default: value } = mapped;
      return controller === undefined ? { type: kind, value } : { type: kind, controller, value };
    });
  }

  /** The configuration the host runs with; `process.configure {}` reads it without changing it (refused while processing). */
  async #effectiveConfig(): Promise<Required<ProcessConfiguration>> {
    this.#config ??= await this.#call('process.configure', {});
    return this.#config;
  }

  /** Panics when a plugin is loaded and the host is alive (FR-111). A refused panic does not hold up the end it precedes. */
  async #panicFirst(): Promise<void> {
    if (!this.#pluginLoaded || this.#endError !== undefined || !this.#client.isAlive()) return;
    try {
      await this.panic();
    } catch {
      // The request that follows reports a host that ended; any other refusal leaves nothing to release.
    }
  }

  /** Resolves when `work` settles or after `ms` on the session's clock, whichever is first. `work` never rejects. */
  #withinMs(work: Promise<void>, ms: number): Promise<void> {
    return new Promise((resolve) => {
      const timer = this.#ctx.clock.setTimeout(() => {
        resolve();
      }, ms);
      void work.then(() => {
        this.#ctx.clock.clearTimeout(timer);
        resolve();
      });
    });
  }

  /** Numbers the forms' transitions session-wide before anything awaits, so concurrent uploads never share one. */
  #reserveTransitions(forms: readonly TransitionForm[]): number {
    const first = this.#nextTransition;
    this.#nextTransition += transitionCount(forms);
    return first;
  }

  /** Expands the items (DS3, DS10) and sends one `schedule.upload` at `baseSample`; entries are relative to it (FR-033). */
  async #upload(items: readonly ScheduleItem[], baseSample: SampleCount, firstTransition: number): Promise<UploadSummary> {
    const midiForms = items.filter(isMidiForm);
    const midiKinds = neededMidiKinds(midiForms);
    this.#refuseOlderHost(midiKinds);
    const { sampleRate, blockSize } = await this.#effectiveConfig();
    const transitionForms = items.filter(isTransitionForm);
    const params = await expandTransitions(transitionForms, {
      sampleRate,
      blockSize,
      firstTransition,
      resolve: (semanticId) => {
        const vstId = this.#vstId(semanticId);
        return { vstId, canAutomate: this.#dump.get(vstId)?.canAutomate === true };
      },
      current: async (semanticId) => this.#cache.get(semanticId) ?? (await this.getParameter(semanticId)),
    });
    const midi = expandMidi(midiForms, { sampleRate, blockSize });
    const slates = items.filter(isSlateForm).map(slateEntry);
    const summary = await this.#call('schedule.upload', { baseSample, entries: [...params, ...midi, ...slates] });
    // Phase 25 DS7: a program may change any parameter, so no target of this upload is remembered over it either.
    if (midiKinds.includes('programChange')) this.#cache.dropAll();
    else this.#rememberTargets(transitionForms);
    return summary;
  }

  /** FR-103: the cached current value is the target of the last transition the adapter gave the parameter. */
  #rememberTargets(forms: readonly TransitionForm[]): void {
    const remember = (form: TransitionForm): void => {
      switch (form.kind) {
        case 'immediate':
          this.#cache.set(form.parameter, form.value);
          break;
        case 'ramp':
          this.#cache.set(form.parameter, form.to);
          break;
        case 'sweep':
          this.#cache.set(form.parameter, form.halfCycles % 2 === 1 ? form.to : form.from);
          break;
        case 'together':
          form.items.forEach(remember);
          break;
        case 'hold':
          break;
      }
    };
    forms.forEach(remember);
  }

  /**
   * FR-147: one `schedule.upload` at the loop sample plus 1 s (realtime) or plus one block (unpaced), resolved when
   * `schedule.applied` names its transition; refused `not_processing` with no message when no run is processing.
   */
  async #ramp(semanticId: string, value: number, durationMs: number): Promise<void> {
    if (this.#endError !== undefined) throw this.#endError;
    if (!this.#processing) {
      throw new HostAdapterError('not_processing', `a ramp of ${semanticId} needs a processing run (FR-147)`, {
        semanticId,
      });
    }
    const config = await this.#effectiveConfig();
    const stats = await this.stats();
    if (!stats.processing) {
      throw new HostAdapterError('not_processing', `the run ended before the ramp of ${semanticId} was sent (FR-147)`, {
        semanticId,
      });
    }
    const loopSample = stats.lastBlock === null
      ? this.#runStartSample
      : addSamples(stats.lastBlock.projectTimeSamples, config.blockSize);
    const baseSample = addSamples(loopSample, config.pacing === 'realtime' ? config.sampleRate : config.blockSize);

    const form: TransitionForm = { kind: 'ramp', parameter: semanticId, to: value, durationMs, atMs: 0 };
    const transition = this.#reserveTransitions([form]);
    // Registered before the upload is sent: its `schedule.applied` may be read right behind the upload's reply.
    const { promise: completed, resolve, reject } = Promise.withResolvers<undefined>();
    completed.catch(() => undefined); // awaited below; a rejection while the upload is pending is not unhandled
    const ramp: PendingRamp = { transition, uploadId: undefined, resolve, reject };
    this.#ramps.add(ramp);
    try {
      ramp.uploadId = (await this.#upload([form], baseSample, transition)).uploadId;
    } catch (error: unknown) {
      this.#ramps.delete(ramp);
      throw error;
    }
    await completed;
  }

  #rejectRamps(error: unknown): void {
    for (const ramp of this.#ramps) ramp.reject(error);
    this.#ramps.clear();
  }

  #onEvent(event: HostEvent): void {
    this.#cache.onHostEvent(event);
    switch (event.method) {
      case 'plugin.restart':
        if ((event.params.flags & K_MIDI_CC_ASSIGNMENT_CHANGED) !== 0) this.#midi = undefined;
        break;
      case 'schedule.applied': {
        const { uploadId, completedTransitions, final } = event.params;
        for (const ramp of this.#ramps) {
          if (completedTransitions.includes(ramp.transition)) {
            this.#ramps.delete(ramp);
            ramp.resolve(undefined);
          } else if (final && ramp.uploadId === uploadId) {
            this.#ramps.delete(ramp);
            ramp.reject(new HostAdapterError(
              'not_processing',
              `transition ${String(ramp.transition)} of upload ${String(uploadId)} was dropped before it completed (FR-147)`,
              { uploadId, transition: ramp.transition },
            ));
          }
        }
        break;
      }
      case 'host.log':
        // A run the host ended by itself (its shutdown chain, FR-087) still records its frames (FR-141).
        if (event.params.event === 'stop') this.#runEnded(event.params.fields.run, event.params.fields.frames);
        break;
      case 'host.exiting':
        this.#exitingReason = event.params.reason;
        break;
      default:
        break;
    }
  }

  /** A run ended: its frame count (FR-141), and every ramp still pending is rejected `not_processing` (FR-147). */
  #runEnded(run: number | undefined, frames: number): void {
    const entry = this.#runs.find((r) => r.run === run);
    if (entry !== undefined) entry.frames = frames;
    if (run !== this.#currentRun) return;
    this.#processing = false;
    this.#rejectRamps(new HostAdapterError('not_processing', `run ${String(run)} stopped before the transition completed (FR-147)`));
  }

  #countFailure(name: FailureName, count: number): void {
    if (count > 0) this.#failures.set(name, (this.#failures.get(name) ?? 0) + count);
  }

  /** FR-091: who ended the process decides the outcome; the adapter's own kills carry their `endReason` (PD14). */
  #decide(end: HostClientEnd): { readonly outcome: HostSessionOutcome; readonly endReason?: string } {
    switch (end.cause) {
      case 'hung':
        return { outcome: 'hung', endReason: end.endReason ?? 'hung' };
      case 'version_mismatch':
        return { outcome: 'version_mismatch', endReason: end.endReason ?? 'protocol_violation' };
      case 'killed':
        return { outcome: 'killed', endReason: end.endReason ?? `abort: ${this.#abortReason ?? ''}` };
      case 'exited': {
        // FR-087: a `host.shutdown` the adapter sent, or the host's own end of stdin, that exited 0.
        const graceful = this.#shutdownRequested || this.#exitingReason === 'shutdown' || this.#exitingReason === 'stdin_closed';
        if (end.code === 0 && graceful) return { outcome: 'stopped' };
        // FR-083: a non-zero exit before `host.ready` with its stderr refusal line (the client's capture, closed by now).
        const refusal = !end.readySeen && end.code !== null && end.code !== 0;
        if (refusal && fs.statSync(this.#client.stderrPath).size > 0) return { outcome: 'refused' };
        return { outcome: 'crashed' };
      }
    }
  }

  /** Each seed's SHA-256 after the host exited (FR-108); a seed the session deleted hashes as zero bytes. */
  #seedsAfter(): readonly string[] {
    return this.#ctx.seeds.map((seed) => {
      try {
        return seedHashes(this.#ctx.sessionDir.dir, [seed])[0]?.sha256 ?? sha256('');
      } catch {
        return sha256('');
      }
    });
  }

  /** The session end, whatever the cause (FR-090): reject what is pending, remove the directory, write the record. */
  #finish(end: HostClientEnd): HostOutcome {
    const { outcome, endReason } = this.#decide(end);
    this.#endError = endErrorOf(outcome, endReason);
    this.#rejectRamps(this.#endError);

    const after = this.#seedsAfter();
    removeSessionDir(this.#ctx.sessionDir.dir);

    const failures = [...this.#failures].map(([name, count]) => ({ name, count }));
    const record: HostSessionRecord = {
      schemaVersion: 1,
      hostExe: this.#ctx.hostExe,
      hostSha256: this.#ctx.hostSha256,
      modulePath: this.#ctx.modulePath,
      protocol: PROTOCOL_MAJOR,
      startedAt: this.#ctx.startedAt,
      endedAt: new Date().toISOString(),
      outcome,
      exit: { code: end.code, signal: end.signal },
      ok: outcome === 'stopped' && failures.length === 0,
      failures,
      hostLog: this.#ctx.hostLog,
      protocolLog: this.#ctx.protocolLog,
      runs: this.#runs.map(({ wavPath, frames }) => ({ wavPath, frames })),
      lastStats: this.#lastStats,
      lastPanicReleased: this.#lastPanicReleased,
      seeds: this.#ctx.seedsBefore.map((before, i) => ({
        relativePath: before.relativePath,
        sha256Before: before.sha256,
        sha256After: after[i] ?? sha256(''),
      })),
      // FR-092: a run the host was still writing when it was killed or crashed.
      wavMayBeTruncated: outcome !== 'stopped' && outcome !== 'refused' && this.#processing,
      sessionStartEpochSeconds: this.#ctx.sessionDir.sessionStartEpochSeconds,
      ...(endReason === undefined ? {} : { endReason }),
    };
    const recordPath = writeSessionRecord(this.#ctx.recordDir, record);
    return { outcome, recordPath, record };
  }
}

/**
 * Opens one host session (FR-100): refuses a module under a system VST3 folder before any spawn (Phase 4's
 * `checkModulePath`, SC-002), creates the marked settings directory with its seeds (DS8, FR-108), starts the host with
 * `APPDATA` and `USERPROFILE` set to it and its log path on the command line, waits for `host.ready`, loads the plugin,
 * checks the map (FR-102) and captures the baseline (FR-145). A failed open ends the host it started and writes the record.
 */
export async function openHostSession(options: HostSessionOptions): Promise<HostAdapter> {
  const env = options.env ?? process.env;
  checkModulePath(options.modulePath, process.cwd(), env);

  const timeouts: HostTimeouts = { ...DEFAULT_HOST_TIMEOUTS, ...options.timeouts };
  const clock = options.clock ?? systemClock;
  const launcher = options.launcher ?? spawnHost;
  const hostExe = path.resolve(options.hostExe);
  const hostSha256 = sha256(fs.readFileSync(hostExe));
  const workDir = path.resolve(options.workDir);
  const hostLog = path.join(workDir, HOST_LOG_NAME);
  const seeds = options.seeds ?? [];

  const sessionDir = createSessionDir(seeds, Date.now());
  let child: HostProcessLike | undefined;
  let ctx: SessionContext;
  try {
    const seedsBefore = seedHashes(sessionDir.dir, seeds);
    const startedAt = new Date().toISOString();
    child = launcher(hostExe, ['--log', hostLog], sessionEnv(env, sessionDir.dir));
    const client = new HostClient({ process: child, clock, timeouts, workDir });
    ctx = {
      client,
      clock,
      timeouts,
      hostExe,
      hostSha256,
      modulePath: path.resolve(options.modulePath),
      classId: options.classId,
      parameterMap: options.parameterMap,
      presets: new Map(options.presetMap.entries.map(({ presetId, path: presetPath }) => [presetId, presetPath])),
      seeds,
      seedsBefore,
      sessionDir,
      recordDir: path.resolve(options.recordDir),
      hostLog,
      protocolLog: client.protocolLogPath,
      startedAt,
    };
  } catch (error: unknown) {
    // Nothing watches a host whose client could not be built: stop it, then remove the directory it was given.
    child?.kill();
    removeSessionDir(sessionDir.dir);
    throw error;
  }

  const session = new HostSession(ctx);
  // PD3 (specs/krate-demo-phase10/plan.md section 3.12): registered before `open()` awaits `ready()`, so the caller's
  // listener sees `host.ready`. Its throw is dropped here: it must not escape the client's stdout dispatch.
  const listener = options.onEvent;
  if (listener !== undefined) {
    session.onEvent((event) => {
      try {
        listener(event);
      } catch {
        // The caller's listener failed; the session goes on (the caller records its own failure).
      }
    });
  }
  try {
    await session.open();
  } catch (error: unknown) {
    throw await session.failOpen(error);
  }
  return session;
}
