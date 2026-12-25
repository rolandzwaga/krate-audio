// The arguments of `krate-demo presentation` (specs/krate-demo-phase12/plan.md section 3.14; FR-054, FR-055). Signatures
// frozen by tasks.md T003. usage.ts and this module import each other: each reads the other's exports only when a
// function is called, never while it loads.

import { parseArgs } from 'node:util';

import type { PresentationActionType, PresentationStateProperty, StateChange } from '../host/presentation-types.ts';
import { parseProblem, PRESENTATION_USAGE, UsageError } from './usage.ts';

/** The eight operations in the order of the roadmap's table. */
export const PRESENTATION_OPERATIONS = [
  'get_presentation_schema',
  'get_presentation_state',
  'get_presentation_capabilities',
  'perform_presentation_action',
  'set_presentation_state',
  'wait_for_presentation_operation',
  'clear_all_highlights',
  'reset_presentation_state',
] as const;

export type PresentationOperation = (typeof PRESENTATION_OPERATIONS)[number];

/** One `--before`; `step` is its text as given. */
export type BeforeStep = { readonly step: string } & (
  | { readonly operation: 'perform_presentation_action'; readonly elementId: string; readonly action: PresentationActionType }
  | { readonly operation: 'clear_all_highlights' | 'reset_presentation_state' }
);

/** The parsed command. `timeoutMs` has its default; `holdMs` is there only when it was given. */
export type ParsedPresentationCommand = {
  readonly sub: 'presentation';
  readonly projectDir: string;
  readonly host: string;
  readonly timeoutMs: number;
  readonly before: readonly BeforeStep[];
} & (
  | { readonly operation: 'get_presentation_schema' | 'get_presentation_capabilities' }
  | { readonly operation: 'get_presentation_state'; readonly elementId?: string; readonly holdMs?: number }
  | { readonly operation: 'perform_presentation_action'; readonly elementId: string; readonly action: PresentationActionType;
      readonly style?: string; readonly durationMs?: number; readonly holdMs?: number }
  | { readonly operation: 'set_presentation_state'; readonly changes: readonly StateChange[]; readonly holdMs?: number }
  /** Without `operationId` it is the last `before` step's. */
  | { readonly operation: 'wait_for_presentation_operation'; readonly operationId?: number; readonly holdMs?: number }
  | { readonly operation: 'clear_all_highlights' | 'reset_presentation_state'; readonly holdMs?: number }
);

const ACTIONS: readonly PresentationActionType[] = ['select', 'open', 'close', 'expand', 'collapse', 'highlight',
  'clear_highlight', 'show_tooltip', 'hide_tooltip', 'scroll_to'];
const PROPERTIES: readonly PresentationStateProperty[] = ['selected', 'open', 'expanded', 'highlighted', 'tooltipVisible'];

const DEFAULT_TIMEOUT_MS = 5000;
/** The largest `--timeout-ms` and `--hold-ms`. */
const MAX_WAIT_MS = 60_000;
/** The contract's bounds (specs/krate-demo/contracts/presentation-api.md, "Security and bounds"). */
const MAX_DURATION_MS = 600_000;
const MAX_CHANGES = 64;

const OPTIONS = {
  host: { type: 'string' },
  element: { type: 'string' },
  action: { type: 'string' },
  style: { type: 'string' },
  'duration-ms': { type: 'string' },
  'timeout-ms': { type: 'string' },
  'hold-ms': { type: 'string' },
  change: { type: 'string', multiple: true },
  'operation-id': { type: 'string' },
  before: { type: 'string', multiple: true },
} as const;

/** The options that every operation takes; TAKES adds each operation's own. */
const COMMON: readonly string[] = ['host', 'timeout-ms', 'before'];
const TAKES: Readonly<Record<PresentationOperation, readonly string[]>> = {
  get_presentation_schema: [],
  get_presentation_state: ['element', 'hold-ms'],
  get_presentation_capabilities: [],
  perform_presentation_action: ['element', 'action', 'style', 'duration-ms', 'hold-ms'],
  set_presentation_state: ['change', 'hold-ms'],
  wait_for_presentation_operation: ['operation-id', 'hold-ms'],
  clear_all_highlights: ['hold-ms'],
  reset_presentation_state: ['hold-ms'],
};

function wrong(message: string): UsageError {
  return new UsageError(message, PRESENTATION_USAGE);
}

function oneOf<T extends string>(names: readonly T[], text: string | undefined): T | undefined {
  return names.find((name) => name === text);
}

/** The whole number an option gives, undefined when the option is absent. */
function integerOption(option: string, text: string | undefined, max: number): number | undefined {
  if (text === undefined) return undefined;
  const value = /^[0-9]+$/.test(text) ? Number(text) : 0;
  if (value < 1 || value > max) throw wrong(`--${option} '${text}' is not a whole number from 1 to ${String(max)}`);
  return value;
}

function parseAction(text: string): PresentationActionType {
  const action = oneOf(ACTIONS, text);
  if (action === undefined) throw wrong(`unknown action '${text}' (one of ${ACTIONS.join(', ')})`);
  return action;
}

function parseChange(text: string): StateChange {
  const [, elementId, name, value] = /^([^:=]+):([^:=]+)=(true|false)$/.exec(text) ?? [];
  const property = oneOf(PROPERTIES, name);
  if (elementId === undefined || property === undefined) {
    throw wrong(`--change '${text}' is not <element>:<property>=<true|false> with one of ${PROPERTIES.join(', ')}`);
  }
  if (property === 'selected' && value === 'false') {
    throw wrong(`--change '${text}': selected takes only true; select another tab instead`);
  }
  return { elementId, property, value: value === 'true' };
}

function parseStep(step: string): BeforeStep {
  if (step === 'clear_all_highlights' || step === 'reset_presentation_state') return { step, operation: step };
  const [, elementId, name] = /^perform_presentation_action:([^:]+):([^:]+)$/.exec(step) ?? [];
  const action = oneOf(ACTIONS, name);
  if (elementId === undefined || action === undefined) {
    throw wrong(`--before '${step}' is not perform_presentation_action:<element>:<action>, clear_all_highlights or ` +
      'reset_presentation_state');
  }
  return { step, operation: 'perform_presentation_action', elementId, action };
}

function strictParse(args: readonly string[]) {
  try {
    return parseArgs({ args: [...args], options: OPTIONS, strict: true, allowPositionals: true });
  } catch (error) {
    throw wrong(parseProblem(error));
  }
}

/**
 * Parses the arguments after `presentation`; throws UsageError for wrong usage. Whether an element or a style is known is
 * the plugin's to say.
 */
export function parsePresentationArgs(args: readonly string[]): ParsedPresentationCommand {
  const { values, positionals } = strictParse(args);
  const [name, projectDir, extra] = positionals;
  if (name === undefined) throw wrong('missing <operation>');
  const operation = oneOf(PRESENTATION_OPERATIONS, name);
  if (operation === undefined) throw wrong(`unknown operation '${name}' (one of ${PRESENTATION_OPERATIONS.join(', ')})`);
  if (projectDir === undefined) throw wrong('missing <projectDir>');
  if (extra !== undefined) throw wrong(`unexpected argument '${extra}'`);
  if (values.host === undefined) throw wrong('missing --host <exe>');
  const misfit = Object.keys(values).find((option) => ![...COMMON, ...TAKES[operation]].includes(option));
  if (misfit !== undefined) throw wrong(`option '--${misfit}' does not fit ${operation}`);

  const before = (values.before ?? []).map(parseStep);
  const timeoutMs = integerOption('timeout-ms', values['timeout-ms'], MAX_WAIT_MS) ?? DEFAULT_TIMEOUT_MS;
  const base = { sub: 'presentation', projectDir, host: values.host, timeoutMs, before } as const;
  const holdMs = integerOption('hold-ms', values['hold-ms'], MAX_WAIT_MS);
  const hold = holdMs === undefined ? {} : { holdMs };
  const elementId = values.element;
  if (elementId === '') throw wrong('--element is empty');

  switch (operation) {
    case 'get_presentation_schema':
    case 'get_presentation_capabilities':
      return { ...base, operation };
    case 'clear_all_highlights':
    case 'reset_presentation_state':
      return { ...base, operation, ...hold };
    case 'get_presentation_state':
      return { ...base, operation, ...(elementId === undefined ? {} : { elementId }), ...hold };
    case 'perform_presentation_action': {
      if (elementId === undefined) throw wrong('missing --element <id>');
      if (values.action === undefined) throw wrong('missing --action <action>');
      const action = parseAction(values.action);
      const { style } = values;
      const durationMs = integerOption('duration-ms', values['duration-ms'], MAX_DURATION_MS);
      if (action !== 'highlight' && (style !== undefined || durationMs !== undefined)) {
        throw wrong(`option '--${style === undefined ? 'duration-ms' : 'style'}' fits only the action highlight`);
      }
      return { ...base, operation, elementId, action, ...(style === undefined ? {} : { style }),
        ...(durationMs === undefined ? {} : { durationMs }), ...hold };
    }
    case 'set_presentation_state': {
      const changes = (values.change ?? []).map(parseChange);
      if (changes.length === 0) throw wrong('missing --change <element>:<property>=<true|false>');
      if (changes.length > MAX_CHANGES) {
        throw wrong(`--change is given ${String(changes.length)} times, one request takes at most ${String(MAX_CHANGES)}`);
      }
      return { ...base, operation, changes, ...hold };
    }
    case 'wait_for_presentation_operation': {
      const operationId = integerOption('operation-id', values['operation-id'], Number.MAX_SAFE_INTEGER);
      if (before.length === 0) {
        if (operationId === undefined) throw wrong('missing --operation-id <id>, or a --before step to wait for');
        if (holdMs !== undefined) throw wrong(`option '--hold-ms' fits ${operation} only with a --before step`);
      }
      return { ...base, operation, ...(operationId === undefined ? {} : { operationId }), ...hold };
    }
  }
}
