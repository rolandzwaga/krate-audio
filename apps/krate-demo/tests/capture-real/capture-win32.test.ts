// Opt-in, never a gate case: the production Windows queries of src/capture/win32-query.ts on the dev box
// (specs/krate-demo-phase9/tasks.md T036; plan.md section 7.3 row `capture-win32.test.ts`; R3). Collected only by
// vitest.capture.config.ts (`npm run test:capture`); vitest.config.ts includes tests/unit/** alone.
//
// Every query runs through `productionSeams.runTool` (src/capture/seams.ts), so each embedded script is compiled by
// the real Windows PowerShell 5.1 `Add-Type` before lane C9. Read-only: nothing is recorded, moved, focused or sent,
// and process.env is read, never written.
//
// A failed or timed-out query reads exactly like a legitimate "no window" (`measureWindow` returns
// `{ found: false, matches: 0 }` for both, win32-query.ts NOT_FOUND), so every case also requires each PowerShell
// run it caused to have exited 0 with no error: that is the "no error" of plan 7.3 and what proves the script compiled.

import { randomUUID } from 'node:crypto';
import { describe, expect, it } from 'vitest';

import { productionSeams, type ToolResult, type ToolRunner } from '../../src/capture/seams.ts';
import type { NotificationState } from '../../src/capture/types.ts';
import { listOutputs, measureWindow, notificationState, primaryOutputIndex } from '../../src/capture/win32-query.ts';

if (process.platform !== 'win32') {
  throw new Error('capture-win32.test.ts runs only on Windows (Krate Demo is a Windows application)');
}

/** The seven `QUERY_USER_NOTIFICATION_STATE` names (plan 3.6); `unknown` is not among them. */
const QUNS_NAMES: readonly NotificationState[] = [
  'QUNS_NOT_PRESENT',
  'QUNS_BUSY',
  'QUNS_RUNNING_D3D_FULL_SCREEN',
  'QUNS_PRESENTATION_MODE',
  'QUNS_ACCEPTS_NOTIFICATIONS',
  'QUNS_QUIET_TIME',
  'QUNS_APP',
];

/** `productionSeams.runTool`, recording every run's exe and result so a case can require a clean exit. */
function recordingRunner(): { run: ToolRunner; runs: { exe: string; result: ToolResult }[] } {
  const runs: { exe: string; result: ToolResult }[] = [];
  const run: ToolRunner = async (exe, args, options) => {
    const result = await productionSeams.runTool(exe, args, options);
    runs.push({ exe, result });
    return result;
  };
  return { run, runs };
}

/** Each run was PowerShell and exited 0 with no error; a failure names its stderr (an `Add-Type` compile error). */
function expectCleanRuns(runs: readonly { exe: string; result: ToolResult }[], count: number): void {
  expect(runs).toHaveLength(count);
  for (const { exe, result } of runs) {
    expect(exe).toBe('powershell.exe');
    expect(result.error, result.stderr).toBeUndefined();
    expect(result.status, result.stderr).toBe(0);
  }
}

const env = (): NodeJS.ProcessEnv => ({ ...process.env });

describe('capture-win32 (opt-in): the production Windows queries', () => {
  it('measureWindow for a fresh random title finds nothing, with no error', async () => {
    const { run, runs } = recordingRunner();
    const title = `krate-demo-no-such-window-${randomUUID()}`;
    const m = await measureWindow(run, env(), title);
    expectCleanRuns(runs, 1);
    expect(m).toEqual({ found: false, matches: 0 });
  });

  it('notificationState is one of the seven QUNS_* names, never unknown', async () => {
    const { run, runs } = recordingRunner();
    const state = await notificationState(run, env());
    expectCleanRuns(runs, 1);
    expect(state).not.toBe('unknown');
    expect(QUNS_NAMES).toContain(state);
  });

  it('primaryOutputIndex is a non-null integer on the dev box', async () => {
    const { run, runs } = recordingRunner();
    const index = await primaryOutputIndex(run, env());
    expectCleanRuns(runs, 1);
    expect(index).not.toBeNull();
    expect(Number.isInteger(index)).toBe(true);
    expect(index).toBeGreaterThanOrEqual(0);
  });

  // The fourth embedded script (OUTPUTS_SCRIPT) compiled too: adapter 0 lists the primary output at the same index.
  it('listOutputs lists adapter 0 with exactly one primary output, at primaryOutputIndex', async () => {
    const { run, runs } = recordingRunner();
    const outputs = await listOutputs(run, env());
    const index = await primaryOutputIndex(run, env());
    expectCleanRuns(runs, 2);
    const primaries = outputs.filter((o) => o.primary);
    expect(primaries).toHaveLength(1);
    expect(primaries[0]?.index).toBe(index);
    for (const o of outputs) {
      expect(o.width).toBeGreaterThan(0);
      expect(o.height).toBeGreaterThan(0);
    }
  });
});
