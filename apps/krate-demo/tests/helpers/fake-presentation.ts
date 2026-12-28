// The scripted plugin behind the fake engine host (specs/krate-demo-phase12/tasks.md T023, plan.md section 7.1): a small
// model of a plugin with the Presentation API, over a schema that the test gives. It answers the eight `presentation.*`
// requests as the demo host does and sends `presentation.events`, on the injected clock.
//
// It follows the contract (specs/krate-demo/contracts/presentation-api.md) where a test can see the difference: the order
// of the checks, one tab per group, at most one popup and one tooltip, highlights with a duration, what a tab switch
// hides, the events of every change, an editor that starts at the defaults. The order on the wire is the host's
// (plan.md PD3): an operation's events are sent before the answer to a wait for it.
//
// A test steers it with `script` (per request: delay, refusal, failed end, a state that disagrees, no end, a failed
// transport) and with `change`, `scroll`, `loseEvents`, `changeSchema`, `editorClosed` and `unsupported`. `calls` lists
// what arrived. Every document it sends passes the contract schemas as long as those a test gives it do.
//
// It also draws (specs/krate-demo-phase23/plan.md section 7.1): with `areas` it knows a rectangle for each element, and a
// film taken between `startFilm` and `stopFilm` has the rectangle filled while a highlight in the style `measure_dark` or
// `measure_light` is on. `measuringFault` plans what goes wrong. No rectangle is in any message.

import type { Area } from '../../src/capture/area.ts';
import type { Clock } from '../../src/host/clock.ts';
import type {
  ActionRequest,
  ContractError,
  ContractErrorDocument,
  OperationRecord,
  PresentationActionType,
  PresentationCapabilities,
  PresentationElement,
  PresentationElementState,
  PresentationEvent,
  PresentationSchemaDocument,
  PresentationStateDocument,
  PresentationStateProperty,
  StartedOperation,
  StateChange,
  StateChangeResult,
} from '../../src/host/presentation-types.ts';
import type { HostMethod, WireParams, WireResults } from '../../src/host/protocol.ts';
import type { FakePresentationAnswer } from './fake-host-core.ts';

type PresentationMethod = Extract<HostMethod, `presentation.${string}`>;

/** One request, as it arrived. A union over the methods: checking `method` gives `params` its type. */
export type FakePresentationCall = {
  [M in PresentationMethod]: {
    readonly method: M;
    readonly params: WireParams[M];
    /** The run's loop sample at the arrival; null while nothing is processed. */
    readonly sample: number | null;
    /** The clock's time at the arrival. */
    readonly ms: number;
  };
}[PresentationMethod];

/** A request that starts an operation. */
type StartingCall = Extract<FakePresentationCall, { method: keyof typeof OPERATION_OF }>;

/** What the plugin does with one request. The members after `transportFails` are for the four that start an operation. */
export interface FakePresentationScript {
  /** The answer is this contract error; for a request that starts an operation, its first answer is `failed` with it. */
  readonly refuse?: ContractError;
  /** The host answers `presentation_transport_failed`; nothing happens in the plugin. */
  readonly transportFails?: boolean;
  /** The operation ends this many ms after its request (default 0: it has ended in its first answer). */
  readonly delayMs?: number;
  /** How it ends (default `completed`); an error is a `failed` end that changed nothing. `never` ignores `timeoutMs`. */
  readonly end?: 'completed' | 'never' | ContractError;
  /** False: it ends `completed` and has changed nothing, so the state disagrees. */
  readonly applies?: boolean;
  /** The request's `timeoutMs` does not end it (by default it does, with `operation_timeout`, as the contract says). */
  readonly ignoresTimeout?: boolean;
}

export type FakePresentationUnsupported = 'no_interface' | 'unsupported_api_version';

export interface FakePresentationOptions {
  /** The schema of every new instance, its `schemaGeneration` included (a real plugin's first is 1). */
  readonly schema: PresentationSchemaDocument;
  /** `maxHighlights` of the capabilities (default 8); the other members follow from the schema. */
  readonly maxHighlights?: number;
  /** Asked once per request, after it was added to `calls`; undefined: the plugin does what it is asked at once. */
  readonly script?: (call: FakePresentationCall) => FakePresentationScript | undefined;
  /** The host finds no API, or none of major 1 (default: it finds it). */
  readonly unsupported?: FakePresentationUnsupported;
  /** Where each element is in the recorded picture, in its pixels: what a measuring highlight fills. */
  readonly areas?: Readonly<Record<string, Area>>;
  /** Asked once for every request of a measuring highlight, by element: what goes wrong with it. */
  readonly measuringFault?: (elementId: string) => FakeMeasuringFault | undefined;
}

/**
 * `refuse`: the plugin refuses the highlight. The others complete, and the picture is wrong: `smeared_edge`: the right
 * fifth of the rectangle is filled in every other row only; `second_spot`: a spot of 4 x 4 pixels in a corner of the
 * picture is filled too; `one_picture`: `measure_light` fills nothing.
 */
export type FakeMeasuringFault = 'refuse' | 'smeared_edge' | 'second_spot' | 'one_picture';

/** The frames of a video beside the samples of its loop: a sample is shown `offsetMs` (default 0) after its own time. */
export interface FakeVideo { readonly frameRate: number; readonly offsetMs?: number }

/** What the plugin needs of the fake host it sits in. */
export interface FakePresentationLink {
  readonly clock: Clock;
  /** The run's loop sample, null while nothing is processed. */
  sample(): number | null;
  /** Sends one `presentation.events` notification. */
  notify(params: { readonly events: readonly PresentationEvent[]; readonly dropped?: number }): void;
}

/** What the views of one element show; only the members of its type are reported. */
interface Shown {
  readonly selected: boolean;
  readonly open: boolean;
  readonly expanded: boolean;
  readonly tooltip: boolean;
  readonly highlight: { readonly style: string; readonly persistent: boolean } | null;
  readonly scroll: { readonly vertical: number; readonly horizontal: number };
}

interface Wait {
  readonly operationId: number;
  readonly timer: unknown;
  resolve(answer: FakePresentationAnswer): void;
}

/** What became of a request: without an error it was applied. */
interface Verdict { readonly error?: ContractError; readonly results?: readonly StateChangeResult[] }

type WaitResult = WireResults['presentation.waitForOperation'];
type Unnumbered<E> = E extends unknown ? Omit<E, 'sequence'> : never;

const API_VERSION = { major: 1, minor: 0 } as const;
const DEFAULT_STYLE = 'demo_focus';
/** The host's largest `presentation.events` batch. */
const MAX_EVENTS = 512;

const OPERATION_OF = {
  'presentation.performAction': 'perform_presentation_action',
  'presentation.setState': 'set_presentation_state',
  'presentation.clearAllHighlights': 'clear_all_highlights',
  'presentation.resetState': 'reset_presentation_state',
} as const;

/** The types a settable property belongs to; `highlighted` belongs to every element that offers `highlight`. */
const TYPES_OF: Readonly<Record<Exclude<PresentationStateProperty, 'highlighted'>, readonly PresentationElement['type'][]>> = {
  selected: ['tab'], open: ['popup'], expanded: ['panel', 'section'], tooltipVisible: ['tooltip'],
};

function contractError(
  code: ContractError['code'], message: string, more: Omit<ContractError, 'code' | 'message'> = {},
): ContractError {
  return { code, message, ...more };
}

function errorDocument(error: ContractError): ContractErrorDocument {
  return { apiVersion: API_VERSION, error };
}

function resultOf(change: StateChange, outcome: StateChangeResult['outcome'], error?: ContractError): StateChangeResult {
  return { elementId: change.elementId, property: change.property, outcome, ...(error === undefined ? {} : { error }) };
}

function defaultOf(element: PresentationElement): Shown {
  return {
    selected: element.default?.selected ?? false, open: false, expanded: element.default?.expanded ?? false, tooltip: false,
    highlight: null, scroll: { vertical: 0, horizontal: 0 },
  };
}

/** One element filled by a measuring highlight. */
interface Fill { readonly elementId: string; readonly luma: number; readonly fault: FakeMeasuringFault | undefined }

type Size = { readonly width: number; readonly height: number };

/** The luma of each measuring style: black and white in the recorder's limited range. */
const MEASURE_LUMA: ReadonlyMap<string, number> = new Map([['measure_dark', 16], ['measure_light', 235]]);
/** Everything else in the picture: neither dark nor light. */
const BACKGROUND_LUMA = 126;
const SPOT_SIZE = 4;

function fillRect(frame: Uint8Array, size: Size, { x, y, width, height }: Area, luma: number): void {
  for (let row = y; row < y + height; row += 1) frame.fill(luma, row * size.width + x, row * size.width + x + width);
}

function drawFill(frame: Uint8Array, size: Size, area: Area, { luma, fault }: Fill): void {
  if (fault === 'one_picture' && luma === MEASURE_LUMA.get('measure_light')) return;
  fillRect(frame, size, area, luma);
  if (fault === 'smeared_edge') {
    const width = Math.ceil(area.width / 5);
    for (let y = area.y + 1; y < area.y + area.height; y += 2) {
      fillRect(frame, size, { x: area.x + area.width - width, y, width, height: 1 }, BACKGROUND_LUMA);
    }
  } else if (fault === 'second_spot') { // in the corner that is farthest from the rectangle
    const x = area.x > size.width - area.x - area.width ? 0 : size.width - SPOT_SIZE;
    const y = area.y > size.height - area.y - area.height ? 0 : size.height - SPOT_SIZE;
    fillRect(frame, size, { x, y, width: SPOT_SIZE, height: SPOT_SIZE }, luma);
  }
}

/** What the plugin showed during one run of the loop, as the luma pictures of a video. */
export class FakeFilm {
  readonly #sampleRate: number;
  readonly #areas: Readonly<Record<string, Area>>;
  /** The sample of the film's end; until its stop, the loop's sample now. */
  #end: () => number | null;
  readonly #steps: { readonly sample: number; readonly fills: readonly Fill[] }[];

  constructor(sampleRate: number, areas: Readonly<Record<string, Area>>, now: () => number | null, fills: readonly Fill[]) {
    this.#sampleRate = sampleRate;
    this.#areas = areas;
    this.#end = now;
    this.#steps = [{ sample: Number.NEGATIVE_INFINITY, fills }];
  }

  show(sample: number, fills: readonly Fill[]): void {
    this.#steps.push({ sample, fills });
  }

  stop(sample: number): void {
    this.#end = () => sample;
  }

  /** Every frame to the film's end. Frames with the same picture share one buffer. */
  async *frames({ frameRate, offsetMs = 0 }: FakeVideo, size: Size): AsyncGenerator<Uint8Array> {
    await Promise.resolve();
    const end = this.#end();
    if (end === null) throw new Error('FakeFilm: the loop ended without a stop, so the film has no end');
    let shown: readonly Fill[] | undefined;
    let picture = new Uint8Array();
    for (let i = 0; ; i += 1) {
      const sample = (((i * 1000) / frameRate - offsetMs) * this.#sampleRate) / 1000;
      if (sample > end) return;
      const fills = this.#steps.findLast((s) => s.sample <= sample)?.fills ?? [];
      if (fills !== shown) {
        shown = fills;
        picture = this.#draw(fills, size);
      }
      yield picture;
    }
  }

  #draw(fills: readonly Fill[], size: Size): Uint8Array<ArrayBuffer> {
    const frame = new Uint8Array(size.width * size.height).fill(BACKGROUND_LUMA);
    for (const fill of fills) {
      const area = this.#areas[fill.elementId];
      if (area === undefined) throw new Error(`FakeFilm: the test gives no rectangle for ${fill.elementId}`);
      drawFill(frame, size, area, fill);
    }
    return frame;
  }
}

export class FakePresentation {
  /** Every request, in order, over all instances. */
  readonly calls: FakePresentationCall[] = [];
  /** As the option; a test may replace it at any time. */
  script: FakePresentationOptions['script'];
  /** As the option, null when the host finds the API; a test may change it at any time. */
  unsupported: FakePresentationUnsupported | null;

  readonly #options: FakePresentationOptions;
  readonly #link: FakePresentationLink;
  #schema: PresentationSchemaDocument;
  #byId: ReadonlyMap<string, PresentationElement>;
  #shown: Map<string, Shown>;
  #editorOpen = false;
  #nextOperationId = 1;
  #sequence = 0;
  readonly #records = new Map<number, OperationRecord>();
  /** The operations without an end, each with the timer that ends it. */
  readonly #running = new Map<number, unknown>();
  /** The timers of the highlights with a duration, by element. */
  readonly #expiries = new Map<string, unknown>();
  readonly #waits = new Set<Wait>();
  readonly #queue: PresentationEvent[] = [];
  #toLose = 0;
  #dropped = 0;
  #film: FakeFilm | null = null;
  /** The planned fault of each element's last measuring highlight. */
  readonly #faults = new Map<string, FakeMeasuringFault | undefined>();

  constructor(options: FakePresentationOptions, link: FakePresentationLink) {
    this.#options = options;
    this.#link = link;
    this.script = options.script;
    this.unsupported = options.unsupported ?? null;
    this.#schema = options.schema;
    this.#byId = new Map(options.schema.elements.map((e) => [e.id, e]));
    this.#shown = new Map(options.schema.elements.map((e) => [e.id, defaultOf(e)]));
  }

  // ---- The host's side ------------------------------------------------------------------------------------------------

  /** The answer to one `presentation.*` request (`FakeHostOptions.onPresentation`). */
  handle(method: string, params: unknown): FakePresentationAnswer | Promise<FakePresentationAnswer> {
    this.#report();
    // The fake host passes on the methods of METHODS only, with params that the request schemas describe.
    const call = { method, params, sample: this.#link.sample(), ms: this.#link.clock.now() } as FakePresentationCall;
    this.calls.push(call);
    if (this.unsupported !== null) {
      return call.method === 'presentation.getCapabilities'
        ? { result: { supported: false, reason: this.unsupported } }
        : { error: 'presentation_not_supported' };
    }
    const script = { ...this.#planned(call), ...this.script?.(call) };
    if (script.transportFails === true) return { error: 'presentation_transport_failed' };
    const refused = script.refuse === undefined ? undefined : errorDocument(script.refuse);
    switch (call.method) {
      case 'presentation.getCapabilities':
        return { result: { supported: true, response: refused ?? this.#capabilities() } };
      case 'presentation.getSchema':
        return { result: { response: refused ?? this.#schema } };
      case 'presentation.getState':
        return { result: { response: refused ?? this.#stateDocument(call.params.request.elementIds) } };
      case 'presentation.waitForOperation':
        return refused === undefined
          ? this.#wait(call.params.operationId, call.params.timeoutMs)
          : { result: { outcome: 'refused', response: refused } satisfies WaitResult };
      default:
        return { result: { response: this.#start(call, script) } };
    }
  }

  /** `editor.open`: a new editor shows the defaults. */
  editorOpened(): void {
    this.#editorOpen = true;
    this.#clearExpiries();
    this.#shown = new Map(this.#schema.elements.map((e) => [e.id, defaultOf(e)]));
    this.#expose();
  }

  /**
   * `editor.close`, or the user closed the window: what runs ends `cancelled` with the reason `editor_closed`, without an
   * event, and the waits for it are answered. For a user's close the test sends the host's `editor.closed` itself.
   */
  editorClosed(): void {
    this.#editorOpen = false;
    this.#clearExpiries();
    const error = contractError('operation_cancelled', 'The editor closed.', { reason: 'editor_closed' });
    for (const id of [...this.#running.keys()]) this.#end(id, 'cancelled', { error });
    this.#expose();
    this.#report();
  }

  /**
   * `state.reset` and `state.apply` make a new plugin instance: the given schema, no operation, identifiers from 1. The
   * host closes an open editor before it and opens one after it.
   */
  newInstance(): void {
    const wasOpen = this.#editorOpen;
    this.editorClosed();
    this.#records.clear();
    this.#nextOperationId = 1;
    this.#sequence = 0;
    this.#toLose = 0;
    this.#useSchema(this.#options.schema);
    if (wasOpen) this.editorOpened();
  }

  /** The host is gone: no timer of the plugin fires any more and no wait is answered. */
  stop(): void {
    const { clock } = this.#link;
    this.#clearExpiries();
    for (const timer of this.#running.values()) clock.clearTimeout(timer);
    this.#running.clear();
    for (const wait of this.#waits) clock.clearTimeout(wait.timer);
    this.#waits.clear();
  }

  /** `process.start`: what the editor shows from now on is in the film, until `stopFilm` or the next film. */
  startFilm(sampleRate: number): FakeFilm {
    this.#film = new FakeFilm(sampleRate, this.#options.areas ?? {}, () => this.#link.sample(), this.#fills());
    return this.#film;
  }

  /** `process.stop`, while the loop still has its sample. */
  stopFilm(): void {
    const sample = this.#link.sample();
    if (sample !== null) this.#film?.stop(sample);
    this.#film = null;
  }

  // ---- The test's side ------------------------------------------------------------------------------------------------

  /** A change in the open editor that no operation asked for, such as the user's own. */
  change(elementId: string, property: PresentationStateProperty, value: boolean): void {
    this.#set(elementId, property, value, undefined);
    this.#report();
  }

  /** The user scrolls a container. */
  scroll(elementId: string, fraction: { readonly vertical: number; readonly horizontal: number }): void {
    this.#put(elementId, { scroll: fraction }, undefined);
    this.#report();
  }

  /** The next `count` events never arrive; the notification after them carries their number as `dropped`. */
  loseEvents(count: number): void {
    this.#toLose += count;
  }

  /** The schema changes while the plugin runs: the next generation, and a `schema_changed`. New elements get their defaults. */
  changeSchema(schema: PresentationSchemaDocument): void {
    this.#useSchema({ ...schema, schemaGeneration: this.#schema.schemaGeneration + 1 });
    const { schemaRevision, schemaGeneration } = this.#schema;
    this.#emit({ type: 'schema_changed', schemaRevision, schemaGeneration });
    this.#report();
  }

  // ---- The picture ----------------------------------------------------------------------------------------------------

  /** What `measuringFault` plans for a request; its answer is kept for the picture. */
  #planned(call: FakePresentationCall): FakePresentationScript {
    if (call.method !== 'presentation.performAction') return {};
    const { elementId, action, arguments: args } = call.params.request;
    if (action !== 'highlight' || !MEASURE_LUMA.has(args?.style ?? DEFAULT_STYLE)) return {};
    const fault = this.#options.measuringFault?.(elementId);
    this.#faults.set(elementId, fault);
    if (fault !== 'refuse') return {};
    return { refuse: contractError('action_execution_failed', 'The highlight cannot be shown.', { elementId, action }) };
  }

  #fills(): readonly Fill[] {
    if (!this.#editorOpen) return [];
    return [...this.#shown].flatMap(([elementId, { highlight }]) => {
      const luma = highlight === null ? undefined : MEASURE_LUMA.get(highlight.style);
      return luma === undefined ? [] : [{ elementId, luma, fault: this.#faults.get(elementId) }];
    });
  }

  /** The film sees what the editor shows now. */
  #expose(): void {
    const sample = this.#link.sample();
    if (sample !== null) this.#film?.show(sample, this.#fills());
  }

  // ---- Documents ------------------------------------------------------------------------------------------------------

  #capabilities(): PresentationCapabilities {
    return {
      apiVersion: API_VERSION,
      pluginId: this.#schema.pluginId,
      capabilities: this.#schema.capabilities,
      highlightStyles: this.#schema.highlightStyles,
      maxHighlights: this.#maxHighlights(),
      editorIndependentOperations: ['negotiate_presentation_version', 'get_presentation_capabilities',
        'get_lifecycle_status', 'get_presentation_schema', 'get_operation_status', 'cancel_operation'],
    };
  }

  #stateDocument(elementIds: readonly string[] | undefined): PresentationStateDocument | ContractErrorDocument {
    if (!this.#editorOpen) return errorDocument(contractError('editor_unavailable', 'No editor is open.'));
    const unknown = elementIds?.find((id) => !this.#byId.has(id));
    if (unknown !== undefined) return errorDocument(this.#unknownElement(unknown));
    const selected = this.#schema.elements.find((e) => e.type === 'tab' && e.parent === undefined && this.#of(e.id).selected);
    const ids = elementIds ?? [...this.#byId.keys()];
    return {
      apiVersion: API_VERSION,
      schemaRevision: this.#schema.schemaRevision,
      schemaGeneration: this.#schema.schemaGeneration,
      state: {
        ...(selected === undefined ? {} : { selectedTab: selected.id }),
        elements: Object.fromEntries(ids.map((id) => [id, this.#stateOf(this.#element(id))])),
      },
    };
  }

  #stateOf(element: PresentationElement): PresentationElementState {
    const shown = this.#of(element.id);
    const visible = this.#isVisible(element);
    return {
      visible,
      available: visible,
      ...(element.type === 'tab' ? { selected: shown.selected } : {}),
      ...(element.type === 'popup' ? { open: shown.open } : {}),
      ...(element.type === 'panel' || element.type === 'section' ? { expanded: shown.expanded } : {}),
      ...(element.type === 'tooltip' ? { tooltipVisible: shown.tooltip } : {}),
      ...(element.type === 'scroll_container' ? { scrollFraction: shown.scroll } : {}),
      ...(shown.highlight === null ? {} : { highlighted: shown.highlight }),
    };
  }

  // ---- Elements -------------------------------------------------------------------------------------------------------

  /** Replaces the schema; an element that was there before keeps what it shows. */
  #useSchema(schema: PresentationSchemaDocument): void {
    this.#schema = schema;
    this.#byId = new Map(schema.elements.map((e) => [e.id, e]));
    this.#shown = new Map(schema.elements.map((e) => [e.id, this.#shown.get(e.id) ?? defaultOf(e)]));
  }

  #element(id: string): PresentationElement {
    const element = this.#byId.get(id);
    if (element === undefined) throw new Error(`FakePresentation: ${id} is not in the schema`);
    return element;
  }

  #of(id: string): Shown {
    const shown = this.#shown.get(id);
    if (shown === undefined) throw new Error(`FakePresentation: ${id} is not in the schema`);
    return shown;
  }

  #parentOf(element: PresentationElement): PresentationElement | undefined {
    return element.parent === undefined ? undefined : this.#element(element.parent);
  }

  /** The elements under `ancestorId`, in the schema's order. */
  #below(ancestorId: string): readonly PresentationElement[] {
    const isBelow = (e: PresentationElement): boolean => {
      const parent = this.#parentOf(e);
      return parent !== undefined && (parent.id === ancestorId || isBelow(parent));
    };
    return this.#schema.elements.filter(isBelow);
  }

  #isVisible(element: PresentationElement): boolean {
    const parent = this.#parentOf(element);
    return parent === undefined || (this.#isVisible(parent) && (parent.type !== 'tab' || this.#of(parent.id).selected));
  }

  /** A tab can be selected when its group's parent is visible, also while the parent's page is hidden. */
  #isAvailableFor(element: PresentationElement, wanted: PresentationActionType | PresentationStateProperty): boolean {
    if (wanted !== 'select' && wanted !== 'selected') return this.#isVisible(element);
    const parent = this.#parentOf(element);
    return parent === undefined || this.#isVisible(parent);
  }

  #maxHighlights(): number {
    return this.#options.maxHighlights ?? 8;
  }

  // ---- Checks ---------------------------------------------------------------------------------------------------------

  #unknownElement(elementId: string): ContractError {
    return contractError('unknown_element', 'The element is not in the schema.', { elementId });
  }

  #unavailable(elementId: string): ContractError {
    return contractError('element_unavailable', 'The element is not available.', { elementId });
  }

  #tooManyHighlights(elementId: string): ContractError | undefined {
    const others = [...this.#shown].filter(([id, shown]) => shown.highlight !== null && id !== elementId).length;
    if (others < this.#maxHighlights()) return undefined;
    return contractError('action_execution_failed', 'No further highlight can be shown.', { elementId, reason: 'too_many_highlights' });
  }

  /** The contract's checks before anything is applied, in its order: the editor, the guards, then the element's. */
  #check(call: StartingCall): Verdict {
    if (!this.#editorOpen) return this.#refusal(call, contractError('editor_unavailable', 'No editor is open.'));
    if (call.method !== 'presentation.performAction' && call.method !== 'presentation.setState') return {};
    const { schemaRevision, schemaGeneration } = call.params.request;
    const actual = this.#schema;
    const otherRevision = schemaRevision !== undefined && schemaRevision !== actual.schemaRevision;
    const otherGeneration = schemaGeneration !== undefined && schemaGeneration !== actual.schemaGeneration;
    if (otherRevision || otherGeneration) {
      return this.#refusal(call, contractError('schema_revision_mismatch', 'The plugin has another schema.', {
        ...(otherRevision ? { expectedSchemaRevision: schemaRevision, actualSchemaRevision: actual.schemaRevision } : {}),
        ...(otherGeneration
          ? { expectedSchemaGeneration: schemaGeneration, actualSchemaGeneration: actual.schemaGeneration }
          : {}),
      }));
    }
    if (call.method === 'presentation.performAction') {
      const error = this.#checkAction(call.params.request);
      return error === undefined ? {} : { error };
    }
    const results = call.params.request.changes.map((change) => {
      const error = this.#checkChange(change);
      return resultOf(change, error === undefined ? 'not_applied' : 'failed', error);
    });
    const error = results.find((r) => r.error !== undefined)?.error;
    return error === undefined ? {} : { error, results };
  }

  /** The request fails as a whole: none of its changes was applied. */
  #refusal(call: StartingCall, error: ContractError): Verdict {
    if (call.method !== 'presentation.setState') return { error };
    return { error, results: call.params.request.changes.map((c) => resultOf(c, 'not_applied')) };
  }

  #checkAction({ elementId, action, arguments: args }: ActionRequest): ContractError | undefined {
    const element = this.#byId.get(elementId);
    if (element === undefined) return this.#unknownElement(elementId);
    if (!element.actions.includes(action)) {
      return contractError('unsupported_action', 'The element does not offer the action.', { elementId, action });
    }
    if (args?.style !== undefined && !this.#schema.highlightStyles.includes(args.style)) {
      return contractError('invalid_action_arguments', 'The highlight style is not declared.',
        { elementId, action, reason: 'undeclared_style' });
    }
    if (!this.#isAvailableFor(element, action)) return { ...this.#unavailable(elementId), action };
    return action === 'highlight' ? this.#tooManyHighlights(elementId) : undefined;
  }

  /** The checks of one change that do not depend on the changes before it. */
  #checkChange({ elementId, property }: StateChange): ContractError | undefined {
    const element = this.#byId.get(elementId);
    if (element === undefined) return this.#unknownElement(elementId);
    const applies = property === 'highlighted' ? element.actions.includes('highlight') : TYPES_OF[property].includes(element.type);
    if (applies) return undefined;
    return contractError('invalid_action_arguments', 'The property does not apply to the element.',
      { elementId, reason: 'property_not_applicable' });
  }

  // ---- Operations -----------------------------------------------------------------------------------------------------

  #start(call: StartingCall, script: FakePresentationScript): StartedOperation {
    if (call.method === 'presentation.resetState') { // the host first cancels what still runs (plan.md section 3.1)
      const error = contractError('operation_cancelled', 'The operation was cancelled.');
      for (const running of [...this.#running.keys()]) this.#conclude(running, 'cancelled', { error });
      this.#report();
    }
    const id = this.#nextOperationId;
    this.#nextOperationId += 1;
    const action = call.method === 'presentation.performAction' ? call.params.request : undefined;
    this.#records.set(id, {
      apiVersion: API_VERSION, operationId: id, operation: OPERATION_OF[call.method], status: 'accepted',
      ...(action === undefined ? {} : { elementId: action.elementId, action: action.action }),
    });

    const refusal = script.refuse === undefined ? this.#check(call) : this.#refusal(call, script.refuse);
    const delayMs = script.delayMs ?? 0;
    const timeoutMs = script.ignoresTimeout === true ? undefined : call.params.request.timeoutMs;
    if (refusal.error !== undefined) {
      this.#conclude(id, 'failed', refusal);
    } else if (script.end === 'never') {
      this.#running.set(id, undefined);
    } else if (timeoutMs !== undefined && delayMs > timeoutMs) {
      this.#later(id, timeoutMs, () => {
        this.#conclude(id, 'failed', this.#refusal(call, contractError('operation_timeout', 'The operation took too long.')));
      });
    } else if (delayMs > 0) {
      this.#later(id, delayMs, () => {
        this.#finish(id, call, script);
      });
    } else {
      this.#finish(id, call, script);
    }

    queueMicrotask(() => { // the fake host writes the first answer before this runs
      this.#report();
    });
    const { apiVersion, operationId, status, results, error } = this.#recordOf(id);
    return {
      apiVersion, operationId, status: status as StartedOperation['status'], // nothing above cancels the new operation
      ...(results === undefined ? {} : { results }), ...(error === undefined ? {} : { error }),
    };
  }

  #later(id: number, ms: number, end: () => void): void {
    this.#running.set(id, this.#link.clock.setTimeout(() => {
      end();
      this.#report();
    }, ms));
  }

  /** The end the script asks for. */
  #finish(id: number, call: StartingCall, script: FakePresentationScript): void {
    let verdict: Verdict;
    if (typeof script.end === 'object') {
      verdict = this.#refusal(call, script.end);
    } else if (script.applies === false) {
      verdict = call.method === 'presentation.setState'
        ? { results: call.params.request.changes.map((c) => resultOf(c, 'applied')) }
        : {};
    } else {
      verdict = this.#apply(id, call);
    }
    this.#conclude(id, verdict.error === undefined ? 'completed' : 'failed', verdict);
  }

  #recordOf(id: number): OperationRecord {
    const record = this.#records.get(id);
    if (record === undefined) throw new Error(`FakePresentation: no operation ${String(id)}`);
    return record;
  }

  /** Writes the operation's last record. Alone it is the end without an event, for a closed editor. */
  #end(id: number, status: 'completed' | 'failed' | 'cancelled', verdict: Verdict): void {
    this.#link.clock.clearTimeout(this.#running.get(id));
    this.#running.delete(id);
    this.#records.set(id, { ...this.#recordOf(id), status, ...verdict });
  }

  #conclude(id: number, status: 'completed' | 'failed' | 'cancelled', verdict: Verdict): void {
    this.#end(id, status, verdict);
    if (status === 'completed') this.#emit({ type: 'action_completed', operationId: id, status });
    else if (verdict.error !== undefined) this.#emit({ type: 'action_failed', operationId: id, status, error: verdict.error });
  }

  #wait(operationId: number, timeoutMs: number): FakePresentationAnswer | Promise<FakePresentationAnswer> {
    const record = this.#records.get(operationId);
    if (record === undefined) {
      const response = errorDocument(contractError('invalid_action_arguments', 'No operation with this identifier is kept.'));
      return { result: { outcome: 'refused', response } satisfies WaitResult };
    }
    if (!this.#running.has(operationId)) return { result: { outcome: 'ended', record } satisfies WaitResult };
    return new Promise((resolve) => {
      const timer = this.#link.clock.setTimeout(() => {
        this.#waits.delete(wait);
        resolve({ result: { outcome: 'timed_out', record: this.#recordOf(operationId) } satisfies WaitResult });
      }, timeoutMs);
      const wait: Wait = { operationId, timer, resolve };
      this.#waits.add(wait);
    });
  }

  // ---- Changes --------------------------------------------------------------------------------------------------------

  #apply(id: number, call: StartingCall): Verdict {
    switch (call.method) {
      case 'presentation.performAction': {
        const error = this.#checkAction(call.params.request); // again: the editor may show something else by now
        if (error !== undefined) return { error };
        this.#act(call.params.request, id);
        return {};
      }
      case 'presentation.setState':
        return this.#applyChanges(call.params.request.changes, id);
      case 'presentation.clearAllHighlights':
        for (const elementId of this.#byId.keys()) this.#set(elementId, 'highlighted', false, id);
        return {};
      case 'presentation.resetState':
        this.#hideTransient([...this.#schema.elements], id);
        for (const element of this.#schema.elements) {
          const { selected, expanded, scroll } = defaultOf(element);
          if (selected) this.#set(element.id, 'selected', true, id);
          this.#put(element.id, { expanded, scroll }, id);
        }
        return {};
    }
  }

  /** Each change against the state the earlier ones left. The first that fails ends the request; what was applied stays. */
  #applyChanges(changes: readonly StateChange[], id: number): Verdict {
    const results: StateChangeResult[] = [];
    let failed: ContractError | undefined;
    for (const change of changes) {
      const { elementId, property, value } = change;
      if (failed !== undefined) {
        results.push(resultOf(change, 'not_applied'));
        continue;
      }
      if (!this.#isAvailableFor(this.#element(elementId), property)) failed = this.#unavailable(elementId);
      else if (property === 'highlighted' && value) failed = this.#tooManyHighlights(elementId);
      if (failed === undefined) this.#set(elementId, property, value, id);
      results.push(resultOf(change, failed === undefined ? 'applied' : 'failed', failed));
    }
    return failed === undefined ? { results } : { error: failed, results };
  }

  #act({ elementId, action, arguments: args }: ActionRequest, id: number): void {
    // A panel's `open` and `close` are its `expand` and `collapse`.
    const openProperty = this.#element(elementId).type === 'popup' ? 'open' : 'expanded';
    switch (action) {
      case 'select': this.#set(elementId, 'selected', true, id); break;
      case 'open': this.#set(elementId, openProperty, true, id); break;
      case 'close': this.#set(elementId, openProperty, false, id); break;
      case 'expand': this.#set(elementId, 'expanded', true, id); break;
      case 'collapse': this.#set(elementId, 'expanded', false, id); break;
      case 'highlight': this.#highlight(elementId, args?.style ?? DEFAULT_STYLE, args?.durationMs, id); break;
      case 'clear_highlight': this.#set(elementId, 'highlighted', false, id); break;
      case 'show_tooltip': this.#set(elementId, 'tooltipVisible', true, id); break;
      case 'hide_tooltip': this.#set(elementId, 'tooltipVisible', false, id); break;
      case 'scroll_to': this.#scrollTo(elementId, id); break;
    }
  }

  /** One property of one element, with what the change brings about. `id`: the operation, if one asked for it. */
  #set(elementId: string, property: PresentationStateProperty, value: boolean, id: number | undefined): void {
    switch (property) {
      case 'selected':
        this.#selectTab(elementId, id);
        break;
      case 'open':
      case 'tooltipVisible': {
        const patch = (on: boolean): Partial<Shown> => (property === 'open' ? { open: on } : { tooltip: on });
        if (value) { // at most one popup and at most one tooltip: the other goes first
          for (const other of this.#byId.keys()) if (other !== elementId) this.#put(other, patch(false), id);
        }
        this.#put(elementId, patch(value), id);
        break;
      }
      case 'expanded':
        this.#put(elementId, { expanded: value }, id);
        break;
      case 'highlighted':
        if (value) {
          this.#highlight(elementId, DEFAULT_STYLE, undefined, id);
        } else {
          this.#clearExpiry(elementId);
          this.#put(elementId, { highlight: null }, id);
        }
        break;
    }
  }

  #highlight(elementId: string, style: string, durationMs: number | undefined, id: number | undefined): void {
    this.#clearExpiry(elementId);
    this.#put(elementId, { highlight: { style, persistent: durationMs === undefined } }, id);
    if (durationMs === undefined) return;
    this.#expiries.set(elementId, this.#link.clock.setTimeout(() => {
      this.#set(elementId, 'highlighted', false, undefined);
      this.#report();
    }, durationMs));
  }

  #hideTransient(elements: readonly PresentationElement[], id: number | undefined): void {
    for (const element of elements) {
      this.#put(element.id, { open: false }, id);
      this.#put(element.id, { tooltip: false }, id);
      this.#set(element.id, 'highlighted', false, id);
    }
  }

  /** What the switch hides loses its popups, tooltips and highlights first; then the selection moves, as one change. */
  #selectTab(elementId: string, id: number | undefined): void {
    if (this.#of(elementId).selected) return;
    const { parent } = this.#element(elementId);
    const others = this.#schema.elements.filter((e) => e.type === 'tab' && e.parent === parent && e.id !== elementId);
    for (const other of others) this.#hideTransient(this.#below(other.id), id);
    this.#mutate(id, () => {
      for (const { id: tab } of others) this.#shown.set(tab, { ...this.#of(tab), selected: false });
      this.#shown.set(elementId, { ...this.#of(elementId), selected: true });
    });
  }

  /** The nearest container scrolls to the element's place among what the container holds: the first at 0, the last at 1. */
  #scrollTo(elementId: string, id: number): void {
    let container = this.#parentOf(this.#element(elementId));
    while (container !== undefined && container.type !== 'scroll_container') container = this.#parentOf(container);
    if (container === undefined) return;
    const held = this.#below(container.id).map((e) => e.id);
    const vertical = held.length < 2 ? 0 : held.indexOf(elementId) / (held.length - 1);
    this.#put(container.id, { scroll: { vertical, horizontal: 0 } }, id);
  }

  // ---- Events ---------------------------------------------------------------------------------------------------------

  /** Changes what one element shows; what it shows already is no change. */
  #put(elementId: string, patch: Partial<Shown>, id: number | undefined): void {
    const shown = this.#of(elementId);
    const next = { ...shown, ...patch };
    if (JSON.stringify(next) === JSON.stringify(shown)) return;
    this.#mutate(id, () => {
      this.#shown.set(elementId, next);
    });
  }

  /** Runs one change and emits the state events of every element it left in another state. */
  #mutate(id: number | undefined, change: () => void): void {
    const before = new Map(this.#schema.elements.map((e) => [e.id, this.#stateOf(e)]));
    change();
    this.#expose();
    for (const element of this.#schema.elements) {
      const was = before.get(element.id);
      const state = this.#stateOf(element);
      if (JSON.stringify(was) === JSON.stringify(state)) continue;
      const members = { elementId: element.id, state, ...(id === undefined ? {} : { operationId: id }) };
      this.#emit({ type: 'presentation_state_changed', ...members });
      if (state.selected === true && was?.selected !== true) this.#emit({ type: 'selected_tab_changed', ...members });
      if (state.visible !== was?.visible) this.#emit({ type: 'element_visibility_changed', ...members });
    }
  }

  #emit(event: Unnumbered<PresentationEvent>): void {
    this.#sequence += 1;
    if (this.#toLose > 0) {
      this.#toLose -= 1;
      this.#dropped += 1;
    } else {
      this.#queue.push({ ...event, sequence: this.#sequence });
    }
  }

  /** Sends the events, and only then answers the waits whose operation has ended. */
  #report(): void {
    while (this.#queue.length > 0 || this.#dropped > 0) {
      const events = this.#queue.splice(0, MAX_EVENTS);
      const dropped = this.#dropped;
      this.#dropped = 0;
      this.#link.notify({ events, ...(dropped > 0 ? { dropped } : {}) });
    }
    for (const wait of [...this.#waits]) {
      if (this.#running.has(wait.operationId)) continue;
      this.#waits.delete(wait);
      this.#link.clock.clearTimeout(wait.timer);
      wait.resolve({ result: { outcome: 'ended', record: this.#recordOf(wait.operationId) } satisfies WaitResult });
    }
  }

  #clearExpiry(elementId: string): void {
    this.#link.clock.clearTimeout(this.#expiries.get(elementId));
    this.#expiries.delete(elementId);
  }

  #clearExpiries(): void {
    for (const elementId of [...this.#expiries.keys()]) this.#clearExpiry(elementId);
  }
}
