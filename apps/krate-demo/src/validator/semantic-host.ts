// Host support, presentation and audio conditions (spec FR-028, FR-029; plan section 3.10, PD19).
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1). Report
// paths of the findings without a natural member follow tasks.md correction 13.

import { finding, nearestIds } from './findings.ts';
import type { Finding } from './findings.ts';
import { pointer, resolvePointer } from './pointer.ts';
import type { AcceptedPresentationSchema } from './presentation-intake.ts';
import type { FamilyInput } from './semantic-input.ts';
import type { DemoFileAction } from './types.ts';

/** contracts/presentation/perform-presentation-action.schema.json:17 (`durationMs` 1 to 600000; only `highlight`
 *  takes `arguments`, :25-28), the range DS13 checks. */
const HIGHLIGHT_DURATION = { min: 1, max: 600_000 } as const;

function isObject(value: unknown): value is Readonly<Record<string, unknown>> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/**
 * Every action the schema phase left valid, in file order, with its pointer (PD8: element rules run on every element
 * `valid` admits). A segment or an `actions` member of the wrong shape has its own schema finding and yields nothing.
 */
function validActions(input: FamilyInput): { readonly path: string; readonly action: DemoFileAction }[] {
  const out: { path: string; action: DemoFileAction }[] = [];
  const segments: unknown = input.doc.segments;
  if (!Array.isArray(segments)) return out;
  segments.forEach((segment: unknown, i) => {
    if (!isObject(segment) || !Array.isArray(segment.actions)) return;
    segment.actions.forEach((action: unknown, j) => {
      const path = pointer('segments', i, 'actions', j);
      if (input.valid(path)) out.push({ path, action: action as DemoFileAction });
    });
  });
  return out;
}

/** The three rules an accepted schema feeds (DS13): the element, its allowed actions, and `arguments`. */
function elementFindings(
  schema: AcceptedPresentationSchema, path: string, action: Extract<DemoFileAction, { type: 'presentation'; elementId: string }>,
): Finding[] {
  const out: Finding[] = [];
  const element = schema.elements.find((e) => e.id === action.elementId);
  if (element === undefined) {
    out.push(finding('unknown_element', `${path}/elementId`, {
      value: action.elementId,
      allowed: nearestIds(schema.elements.map((e) => e.id), action.elementId),
      message: `the ${action.action} names the element ${action.elementId}, which the presentation schema of `
        + `${schema.pluginId} does not declare`,
    }));
  } else if (!element.actions.includes(action.action)) {
    out.push(finding('unsupported_action', `${path}/action`, {
      value: action.action,
      allowed: { values: [...element.actions] },
      message: `the element ${element.id} allows ${element.actions.join(', ')}, not ${action.action}`,
    }));
  }

  const args = action.arguments;
  if (args === undefined) return out;
  if (action.action !== 'highlight') {
    out.push(finding('invalid_action_arguments', `${path}/arguments`, {
      value: args,
      allowed: { description: 'no arguments: only highlight takes arguments' },
      message: `the ${action.action} carries arguments, but only highlight takes them`,
    }));
    return out;
  }
  if (args.style !== undefined && !schema.highlightStyles.includes(args.style)) {
    out.push(finding('invalid_action_arguments', `${path}/arguments/style`, {
      value: args.style,
      allowed: { values: [...schema.highlightStyles] },
      message: `the highlight style ${args.style} is not one of the schema's highlight styles `
        + `(${schema.highlightStyles.join(', ')})`,
    }));
  }
  if (args.durationMs !== undefined
    && (args.durationMs < HIGHLIGHT_DURATION.min || args.durationMs > HIGHLIGHT_DURATION.max)) {
    out.push(finding('invalid_action_arguments', `${path}/arguments/durationMs`, {
      value: args.durationMs,
      allowed: { min: HIGHLIGHT_DURATION.min, max: HIGHLIGHT_DURATION.max },
      message: `the highlight lasts ${String(args.durationMs)} ms; it may last ${String(HIGHLIGHT_DURATION.min)} to `
        + `${String(HIGHLIGHT_DURATION.max)} ms`,
    }));
  }
  return out;
}

/** FR-029: the run's sample rate among the host's rates and its block size within the host's range, at `/pluginId`. */
function runConfigurationFindings(input: FamilyInput): Finding[] {
  const { hostProfile, runConfiguration: run } = input.context;
  const rateOk = hostProfile.sampleRates.includes(run.sampleRate);
  const blockOk = run.blockSize >= hostProfile.blockSize.min && run.blockSize <= hostProfile.blockSize.max;
  if (rateOk && blockOk) return [];

  const rates = hostProfile.sampleRates.join(', ');
  const block = `${String(hostProfile.blockSize.min)} to ${String(hostProfile.blockSize.max)}`;
  const problems: string[] = [];
  if (!rateOk) problems.push(`the sample rate ${String(run.sampleRate)} Hz is not one of the host's rates (${rates} Hz)`);
  if (!blockOk) problems.push(`the block size ${String(run.blockSize)} is outside the host's range, ${block}`);
  return [finding('run_configuration_unsupported', '/pluginId', {
    value: resolvePointer(input.doc, '/pluginId').value,
    allowed: !blockOk && !rateOk
      ? { description: `a sample rate of ${rates} Hz and a block size of ${block}` }
      : !rateOk ? { values: [...hostProfile.sampleRates] } : { min: hostProfile.blockSize.min, max: hostProfile.blockSize.max },
    message: problems.join('; '),
  })];
}

export function hostFindings(input: FamilyInput): readonly Finding[] {
  const out: Finding[] = [];
  const { presentation, pluginFacts } = input.context;
  const actions = validActions(input);

  for (const { path, action } of actions) {
    if (action.type === 'select_page') {
      // Host protocol v1 has no page method (host-profile.ts `pageSelection: false`); `unknown_page` is the references
      // family's.
      out.push(finding('action_not_supported', `${path}/type`, {
        value: action.type,
        allowed: { description: 'an action type the host performs; select_page waits for page selection (Phase 12)' },
        message: `the host cannot select page ${action.pageId}: host protocol v1 has no page selection`,
      }));
    } else if (action.type === 'presentation') {
      if (presentation.status !== 'accepted') {
        // PD19: without an accepted schema no element, action or argument is checked.
        const why = presentation.status === 'absent'
          ? 'no presentation schema was supplied'
          : presentation.reason;
        out.push(finding('presentation_unavailable', `${path}/action`, {
          value: action.action,
          allowed: { description: `a presentation schema of API version 1 for plugin ${input.catalog.pluginId}` },
          message: `the ${action.action} cannot be checked or performed: ${why}`,
        }));
      } else if ('elementId' in action) {
        out.push(...elementFindings(presentation.schema, path, action));
      }
    }
  }

  out.push(...runConfigurationFindings(input));

  if (pluginFacts !== undefined) {
    const note = actions.find(({ action }) => action.type === 'midi');
    if (note !== undefined && pluginFacts.buses.eventInputs === 0) {
      out.push(finding('plugin_has_no_event_input', note.path, {
        value: note.action,
        allowed: { description: 'no note, chord, events or pattern: the plugin has no event input' },
        message: `the file plays notes from ${note.path} on, but the plugin has 0 event inputs`,
      }));
    }
    if (pluginFacts.buses.audioOutputs.length === 0) {
      out.push(finding('plugin_has_no_audio_output', '/pluginId', {
        value: resolvePointer(input.doc, '/pluginId').value,
        allowed: { description: 'a plugin with at least one audio output bus' },
        message: `the plugin ${input.catalog.pluginId} has 0 audio output buses, so its sound cannot be recorded`,
      }));
    }
  }
  return out;
}
