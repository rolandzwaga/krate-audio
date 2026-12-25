// The narration scaffold (specs/krate-demo-phase14/tasks.md T002): the constants of plan section 3.1 (FR-045, FR-047),
// the usage errors of the two narration commands and the absence of a voice-first switch (FR-001, FR-007, FR-047), and
// `waitEndMs`, the one rule for a wait's end (tasks.md correction 7).

import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import { parseCommand } from '../../src/cli/usage.ts';
import {
  DECLARED_LENGTH_SLACK_MS, FREEZE_HOLD_MAX_MS, INPUT_FORMATS, LIVE_HOLD_MAX_MS, NARRATION_GAP_MS,
  SILENCE_THRESHOLD, SILENCE_WARNING_MS, TOOL_TIMEOUT_MS, VOICE_FIRST,
} from '../../src/narration/constants.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { releaseModel, resolveSegment, waitEndMs } from '../../src/validator/timeline.ts';
import type { ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

describe('the constants (plan section 3.1, FR-045, FR-047)', () => {
  it('the constants', () => {
    expect(NARRATION_GAP_MS).toBe(300);
    expect(LIVE_HOLD_MAX_MS).toBe(10_000);
    expect(FREEZE_HOLD_MAX_MS).toBe(3000);
    expect(VOICE_FIRST).toBe(true);
    expect(SILENCE_WARNING_MS).toBe(500);
    expect(SILENCE_THRESHOLD).toBe(0.001);
    expect(DECLARED_LENGTH_SLACK_MS).toBe(100);
    expect(TOOL_TIMEOUT_MS).toBe(120_000);
    expect(INPUT_FORMATS).toEqual({ '.wav': 'wav', '.flac': 'flac', '.mp3': 'mp3', '.m4a': 'mov' });
  });
});

describe('usage errors exit 2 (FR-001, FR-007, FR-047)', () => {
  const temp = useTempDir('krate-demo-p14-scaffold-');

  // The test's own copies of the usage lines (DS1; Phase 10 FR-061).
  const SCRIPT_USAGE = 'Usage: krate-demo narration-script <projectDir> --out <dir>';
  const IMPORT_USAGE = 'Usage: krate-demo import-voice <projectDir> --from <dir> [--confirm-text <id>]...';
  const RUN_USAGE =
    'Usage: krate-demo run <projectDir> --host <krate_demo_host.exe> [--dry-run] [--segment <id>]... [--resume]';

  const CASES: readonly (readonly [readonly string[], string, string])[] = [
    [['narration-script', 'p'], 'missing --out <dir>', SCRIPT_USAGE],
    [['narration-script', '--out', 'o'], 'missing <projectDir>', SCRIPT_USAGE],
    [['narration-script', 'p', '--out', 'o', '--bogus'], "unknown option '--bogus'", SCRIPT_USAGE],
    [['import-voice', 'p'], 'missing --from <dir>', IMPORT_USAGE],
    [['import-voice', 'p', '--from', 'f', '--bogus'], "unknown option '--bogus'", IMPORT_USAGE],
    [['run', 'p', '--host', 'h.exe', '--voice-first'], "unknown option '--voice-first'", RUN_USAGE],
    [['run', 'p', '--host', 'h.exe', '--no-voice-first'], "unknown option '--no-voice-first'", RUN_USAGE],
  ];

  it.each(CASES)('usage errors exit 2: %j', async (args, problem, usage) => {
    let stdout = '';
    let stderr = '';
    const before = listTree(temp.path);
    const code = await runCli(args, {
      cwd: temp.path,
      env: {},
      stdout: (t) => {
        stdout += t;
      },
      stderr: (t) => {
        stderr += t;
      },
    });
    expect(code).toBe(2);
    expect(stdout).toBe('');
    expect(stderr).toBe(`krate-demo ${args[0] ?? ''}: ${problem}\n${usage}\n`);
    expect(listTree(temp.path)).toEqual(before);
  });

  it('import-voice takes --confirm-text more than once, in order', () => {
    expect(parseCommand('import-voice', ['p', '--from', 'f', '--confirm-text', 'b', '--confirm-text', 'a'])).toEqual({
      sub: 'import-voice', projectDir: 'p', from: 'f', confirmText: ['b', 'a'],
    });
    expect(parseCommand('import-voice', ['p', '--from', 'f']).confirmText).toEqual([]);
  });
});

describe('waitEndMs (tasks.md correction 7)', () => {
  function resolve(actions: readonly unknown[]): ResolvedSegment {
    const file = oneSegmentFile(actions) as unknown as DemoFile;
    const source = file.segments[0];
    if (source === undefined) throw new Error('oneSegmentFile gave no segment');
    return resolveSegment(source, 0, indexCatalog(exampleSnapshot()), releaseModel(DEFAULT_RUN_CONFIGURATION, undefined));
  }

  it('a wait before another action ends at that action, a wait as the last action at the segment end', () => {
    const resolved = resolve([
      { type: 'wait', durationMs: 1200 },
      { type: 'capture_marker', marker: 'middle' },
      { type: 'wait', durationMs: 700 },
    ]);
    expect(resolved.durationMs).toBe(1900);
    expect(waitEndMs(resolved, 0)).toBe(1200);
    expect(waitEndMs(resolved, 2)).toBe(1900);
  });
});
