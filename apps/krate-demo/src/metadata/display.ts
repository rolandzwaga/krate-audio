// Display-table sampling (specs/krate-demo-phase6/plan.md section 3.12; DS3, FR-027, FR-028): in the discarded
// sampling session, each parameter that needs a table is set to the eleven points and its default, one at a time in
// VST-ID order, and the plugin's display string is read back. The session's baseline is restored after each parameter,
// and the final dump proves it.

import type { HostAdapter, ParameterDumpEntry } from '../host/index.ts';
import { MetadataError } from './errors.ts';
import type { JoinedParameter } from './join.ts';
import type { DisplayFormat, DisplayPoint } from './types.ts';

/** `[0, 0.1, ..., 1]`, each computed as `i / 10`. */
export const TABLE_POINTS: readonly number[] = Array.from({ length: 11 }, (_, i) => i / 10);

export interface SamplingResult {
  /** Keyed by VST ID. */
  readonly tables: ReadonlyMap<number, Extract<DisplayFormat, { kind: 'table' }>>;
  readonly resets: number;
}

/** FR-028: the final dump against D0 (no reset) or against D1 (after a reset). */
const FINAL_TOLERANCE = 1e-9;
/** FR-028: D1 against D0, the float32 rounding of a restored state with margin. */
const RESET_TOLERANCE = 1e-6;

/**
 * Reads the display tables of the `needs === 'table'` parameters (plan section 3.12). A read-only parameter
 * (`needs === 'current'`) is never set. Refuses `baseline_not_restored` when the dumps fail FR-028's check.
 */
export async function sampleDisplayTables(
  session: HostAdapter,
  parameters: readonly JoinedParameter[],
  d0: readonly ParameterDumpEntry[],
): Promise<SamplingResult> {
  const tables = new Map<number, Extract<DisplayFormat, { kind: 'table' }>>();
  let resets = 0;
  let d1: readonly ParameterDumpEntry[] | undefined;

  // Step 1: plugin.restart and plugin.edit count only inside a parameter's points (FR-028 "Notifications").
  let counting = false;
  let events = 0;
  const unsubscribe = session.onEvent((event) => {
    if (counting && (event.method === 'plugin.restart' || event.method === 'plugin.edit')) events += 1;
  });

  try {
    const sampled = parameters.filter((p) => p.needs === 'table').sort((a, b) => a.vstId - b.vstId);
    for (const p of sampled) {
      // Step 2.1: the value before the points, from D0, or from D1 once a reset has happened.
      const before = valueOf(d1 ?? d0, p.vstId);

      // Steps 2.2 to 2.5.
      counting = true;
      events = 0;
      const points: DisplayPoint[] = [];
      for (const normalizedValue of TABLE_POINTS) {
        points.push({ normalizedValue, display: await displayAt(session, p.id, normalizedValue) });
      }
      const defaultDisplay = await displayAt(session, p.id, p.defaultNormalizedValue);
      counting = false;
      tables.set(p.vstId, { kind: 'table', default: defaultDisplay, points });

      // Step 3.
      if (events > 0) {
        await session.resetToKnownState();
        resets += 1;
        d1 ??= await session.listParameters();
      } else {
        await session.setParameter(p.id, before);
      }
    }

    // Steps 4 and 5.
    const final = await session.listParameters();
    if (d1 === undefined) {
      checkRestored(d0, final, FINAL_TOLERANCE, 'D0');
    } else {
      checkRestored(d0, d1, RESET_TOLERANCE, 'D0');
      checkRestored(d1, final, FINAL_TOLERANCE, 'D1');
    }
  } finally {
    counting = false;
    unsubscribe();
  }
  return { tables, resets };
}

async function displayAt(session: HostAdapter, semanticId: string, value: number): Promise<string> {
  await session.setParameter(semanticId, value);
  return (await session.getParameterDisplay(semanticId)).valueString;
}

function valueOf(dump: readonly ParameterDumpEntry[], vstId: number): number {
  const entry = dump.find((e) => e.id === vstId);
  if (entry === undefined) throw new Error(`VST ID ${String(vstId)} is not in the dump; drift is checked before sampling`);
  return entry.value;
}

/** Every entry of `expected` must be in `found` with `value` within `tolerance`; otherwise `baseline_not_restored`. */
function checkRestored(
  expected: readonly ParameterDumpEntry[],
  found: readonly ParameterDumpEntry[],
  tolerance: number,
  against: 'D0' | 'D1',
): void {
  const foundById = new Map<number, ParameterDumpEntry>(found.map((e) => [e.id, e]));
  const differing = expected
    .map((e) => ({ vstId: e.id, title: e.title, expected: e.value, found: foundById.get(e.id)?.value ?? null }))
    .filter((d) => d.found === null || Math.abs(d.found - d.expected) > tolerance);
  if (differing.length === 0) return;
  const listed = differing
    .map((d) => `VST ID ${String(d.vstId)} "${d.title}" expected ${String(d.expected)}, found ${String(d.found)}`)
    .join('; ');
  throw new MetadataError(
    'baseline_not_restored',
    `display sampling did not restore the baseline: compared with ${against}: ${listed}`,
    { parameters: differing, against },
  );
}
