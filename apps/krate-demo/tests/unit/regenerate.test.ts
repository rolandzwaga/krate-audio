// Regeneration: re-recording after one segment's actions changed (specs/krate-demo-phase4/spec.md SC-006, SC-026,
// FR-024, FR-046, FR-049, FR-055, FR-097, FR-100; plan section 3.3, 3.6 and section 7 rows SC-006, SC-026; tasks.md
// T015 and its correction 2). EXPECTED-RED until T023: every case fails with `not implemented yet (T023 ...)` while
// the fixture records its entries.
// Every expected state and reason is written by hand below from FR-046's input order and FR-049's first-problem rule
// (plan section 3.2.1 table, section 3.6), never computed by the code under test. A re-recorded entry gets NEW bytes
// where the case says so (correction 2: a real regeneration produces new bytes; identical bytes would leave a set's
// fingerprint, or a whole input's hash, unchanged).

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import { ProjectError } from '../../src/project/index.ts';
import type { ArtifactKind, ProjectErrorCode, StatusLine, StatusReport } from '../../src/project/index.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** The sixteen entries the fixture records (plan section 7 "Helpers"), written by hand. */
const ALL_IDS: readonly string[] = [
  'demo-file',
  'plugin-metadata',
  'plugin-build',
  'validation-report',
  'execution-log:s1',
  'execution-log:s2',
  'screen-recording:s1',
  'screen-recording:s2',
  'plugin-audio:s1',
  'plugin-audio:s2',
  'voice-audio:n1',
  'voice-audio:n2',
  'narration-track',
  'subtitles',
  'assembly-config',
  'final-video',
];

const REPLAY_KINDS: readonly ArtifactKind[] = ['execution-log', 'screen-recording', 'plugin-audio'];

function idOf(line: Pick<StatusLine, 'kind' | 'key'>): string {
  return line.key === undefined ? line.kind : `${line.kind}:${line.key}`;
}

/** Each status line as `id → state`, a stale line as `id → 'stale: <reason>'`; two lines for one id fail. */
function statusMap(report: StatusReport): Record<string, string> {
  const map: Record<string, string> = {};
  for (const line of report.lines) {
    const id = idOf(line);
    expect(Object.hasOwn(map, id), `two status lines for ${id}`).toBe(false);
    map[id] = line.state === 'stale' ? `stale: ${line.reason ?? '(no reason)'}` : line.state;
  }
  return map;
}

/** Every one of the sixteen entries current except the stale ones, each with its hand-derived reason. */
function expectedMap(stale: Readonly<Record<string, string>>): Record<string, string> {
  const map: Record<string, string> = {};
  for (const id of ALL_IDS) map[id] = Object.hasOwn(stale, id) ? `stale: ${String(stale[id])}` : 'current';
  return map;
}

async function expectStatus(f: FixtureProject, stale: Readonly<Record<string, string>>): Promise<void> {
  expect(statusMap(await f.pm.status())).toEqual(expectedMap(stale));
}

/** SC-005 case 3, the same edit as staleness.test.ts: s1's actions changed, no start time moved. */
function applyCase3(f: FixtureProject): void {
  const doc = f.demo();
  const s1 = doc.segments.find((s) => s.id === 's1');
  if (s1 === undefined) throw new Error('fixture demo has no segment s1');
  s1.actions = [{ atMs: 0, set: 'p.level', value: 0.5 }];
  f.writeDemo(doc);
}

/** New bytes for (kind, key): a real regeneration writes a new file (correction 2). */
function writeNewBytes(f: FixtureProject, kind: ArtifactKind, key?: string): void {
  f.writeArtifact(kind, key, `${key === undefined ? kind : `${kind} ${key}`} regenerated\n`);
}

/** Runs `action`, expects a ProjectError with `code` and project.json byte-identical, and returns the error. */
async function refusedUnchanged(
  f: FixtureProject,
  action: () => Promise<unknown>,
  code: ProjectErrorCode,
): Promise<ProjectError> {
  const before = f.manifestBytes();
  let caught: unknown;
  try {
    await action();
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(ProjectError);
  const error = caught as ProjectError;
  expect(error.code).toBe(code);
  expect(f.manifestBytes()).toEqual(before);
  return error;
}

/** The parsed `artifacts` array of project.json. */
function manifestArtifacts(f: FixtureProject): Record<string, unknown>[] {
  const value: unknown = JSON.parse(f.manifestBytes().toString('utf8'));
  if (typeof value !== 'object' || value === null || !('artifacts' in value) || !Array.isArray(value.artifacts)) {
    throw new Error('project.json has no artifacts array');
  }
  return value.artifacts as Record<string, unknown>[];
}

function s2Entries(f: FixtureProject): Record<string, unknown>[] {
  return manifestArtifacts(f).filter((entry) => entry.key === 's2');
}

/** No entry of a replay kind lacks a string key (FR-097, SC-026). */
function expectEveryReplayEntryKeyed(f: FixtureProject): void {
  for (const entry of manifestArtifacts(f)) {
    if (typeof entry.kind === 'string' && (REPLAY_KINDS as readonly string[]).includes(entry.kind)) {
      expect(typeof entry.key, `${entry.kind} entry without a key`).toBe('string');
    }
  }
}

/** After case 3 and demo-file re-recorded, before the report is (hand-derived from FR-046 / FR-049). */
const AFTER_DEMO_FILE: Readonly<Record<string, string>> = {
  // Its first input, the whole demo-file, has a current entry whose hash differs from the recorded one.
  'validation-report': 'demo-file changed',
  'execution-log:s1': 'part segment-replay:s1 changed',
  'screen-recording:s1': 'part segment-replay:s1 changed',
  'plugin-audio:s1': 'part segment-replay:s1 changed',
  // set voice-audio, part narration and part timeline are unchanged by case 3; set execution-log's fingerprint is
  // unchanged and its first member in key order is stale.
  'narration-track': 'execution-log:s1 stale',
  subtitles: 'narration-track stale',
  'assembly-config': 'execution-log:s1 stale',
  'final-video': 'assembly-config stale',
};

/** After the report and s1's three replay entries are re-recorded with new bytes. */
const AFTER_S1_REPLAY: Readonly<Record<string, string>> = {
  // execution-log:s1 was re-recorded, so the set's fingerprint differs (FR-049's set form).
  'narration-track': 'set execution-log changed',
  subtitles: 'narration-track stale',
  'assembly-config': 'set execution-log changed',
  'final-video': 'assembly-config stale',
};

describe('SC-006 re-record', () => {
  const temp = useTempDir();

  it("re-recording demo-file, report and s1's recordings makes those five current", async () => {
    const f = await buildFixtureProject(temp.path);
    applyCase3(f);

    await f.record('demo-file');
    await expectStatus(f, AFTER_DEMO_FILE);

    await f.record('validation-report');
    for (const kind of ['screen-recording', 'plugin-audio', 'execution-log'] as const) {
      writeNewBytes(f, kind, 's1');
      await f.record(kind, 's1');
    }
    await expectStatus(f, AFTER_S1_REPLAY);

    // The narration and render kinds stay stale until each is re-recorded (FR-055), each with new bytes.
    writeNewBytes(f, 'narration-track');
    await f.record('narration-track');
    await expectStatus(f, {
      subtitles: 'narration-track changed',
      'assembly-config': 'set execution-log changed',
      'final-video': 'assembly-config stale',
    });

    writeNewBytes(f, 'subtitles');
    await f.record('subtitles');
    await expectStatus(f, {
      'assembly-config': 'set execution-log changed',
      'final-video': 'assembly-config stale',
    });

    writeNewBytes(f, 'assembly-config');
    await f.record('assembly-config');
    await expectStatus(f, { 'final-video': 'assembly-config changed' });

    writeNewBytes(f, 'final-video');
    await f.record('final-video');
    await expectStatus(f, {});
  });

  it('recording screen-recording:s1 before demo-file is refused naming demo-file', async () => {
    const f = await buildFixtureProject(temp.path);
    applyCase3(f);
    writeNewBytes(f, 'screen-recording', 's1');
    const error = await refusedUnchanged(f, () => f.record('screen-recording', 's1'), 'E_INPUT_NOT_CURRENT');
    expect(error.subject).toBe('demo-file');
    expect(error.message).toContain('demo-file modified');
  });
});

// Phase 6 FR-054 (specs/krate-demo-phase6/plan.md section 7.2; tasks.md T026): a regenerated snapshot, written
// through the fixture's own snapshot helper (minimalSnapshot()), re-records only what reads the part that changed.
describe('Phase 6 snapshot regeneration', () => {
  const temp = useTempDir();

  const REPLAY_IDS = ['s1', 's2'].flatMap((key) => REPLAY_KINDS.map((kind) => `${kind}:${key}`));

  it('a description-only snapshot: re-recording it and the report makes everything current', async () => {
    const f = await buildFixtureProject(temp.path);
    const snapshot = f.snapshot();
    const [gain] = snapshot.authoring.parameters;
    if (gain === undefined) throw new Error('fixture snapshot has no parameter');
    f.writeSnapshot({
      ...snapshot,
      authoring: { ...snapshot.authoring, parameters: [{ ...gain, description: 'A regenerated description.' }] },
    });
    await f.record('plugin-metadata');
    await expectStatus(f, { 'validation-report': 'plugin-metadata changed' });
    await f.record('validation-report');
    await expectStatus(f, {});
  });

  it('a new parameter map: the snapshot, the report and every replay entry re-recorded', async () => {
    const f = await buildFixtureProject(temp.path);
    const snapshot = f.snapshot();
    f.writeSnapshot({ ...snapshot, adapter: { ...snapshot.adapter, parameters: [] } });
    await f.record('plugin-metadata');
    await expectStatus(f, {
      'validation-report': 'plugin-metadata changed',
      ...Object.fromEntries(REPLAY_IDS.map((id) => [id, 'plugin-metadata part replay-map changed'])),
      'narration-track': 'execution-log:s1 stale',
      subtitles: 'narration-track stale',
      'assembly-config': 'execution-log:s1 stale',
      'final-video': 'assembly-config stale',
    });

    await f.record('validation-report');
    for (const key of ['s1', 's2']) {
      for (const kind of REPLAY_KINDS) {
        writeNewBytes(f, kind, key);
        await f.record(kind, key);
      }
    }
    await expectStatus(f, AFTER_S1_REPLAY);
  });
});

describe('SC-026 one-segment regeneration', () => {
  const temp = useTempDir();

  it('regenerates s1 only; the downstream kinds record with no full run', async () => {
    const f = await buildFixtureProject(temp.path);
    const s2Before = s2Entries(f);
    expect(s2Before).toHaveLength(3);
    applyCase3(f);

    await f.record('demo-file');
    await f.record('validation-report');
    for (const kind of ['execution-log', 'screen-recording', 'plugin-audio'] as const) {
      writeNewBytes(f, kind, 's1');
      await f.record(kind, 's1');
    }
    await expectStatus(f, AFTER_S1_REPLAY);

    // The narration track rebuilt from unchanged voice files, narration and timeline has the same bytes, so subtitles
    // (whose only non-part input it is) reads current again and assembly-config can record before subtitles is.
    await f.record('narration-track');
    writeNewBytes(f, 'assembly-config');
    await f.record('assembly-config');
    await expectStatus(f, { 'final-video': 'assembly-config changed' });

    await f.record('subtitles');
    writeNewBytes(f, 'final-video');
    await f.record('final-video');
    await expectStatus(f, {});

    // No s2 entry was touched, and no replay entry exists without a key.
    expect(s2Entries(f)).toEqual(s2Before);
    expectEveryReplayEntryKeyed(f);
  });

  it('the element areas of s1 become stale with its recordings, those of s2 do not (Phase 23 T032)', async () => {
    const f = await buildFixtureProject(temp.path);
    for (const key of ['s1', 's2']) {
      f.writeArtifact('element-areas', key, `areas of ${key}\n`);
      await f.record('element-areas', key);
    }
    applyCase3(f);
    await f.record('demo-file');
    expect(statusMap(await f.pm.status())).toEqual({ ...expectedMap(AFTER_DEMO_FILE),
      'element-areas:s1': 'stale: part segment-replay:s1 changed', 'element-areas:s2': 'current' });
  });

  it.each<ArtifactKind>([...REPLAY_KINDS, 'element-areas'])('recording %s with no key is refused E_KEY_REQUIRED', async (kind) => {
    const f = await buildFixtureProject(temp.path);
    if (kind === 'element-areas') f.writeArtifact(kind, 's1', 'areas of s1\n'); // the fixture has no such file
    const at = f.pathOf(kind, 's1');
    expect(fs.existsSync(f.absPathOf(kind, 's1'))).toBe(true);
    await refusedUnchanged(f, () => f.pm.record({ kind, path: at }), 'E_KEY_REQUIRED');
    expect(f.pm.entries().filter((e) => e.kind === kind && e.key === undefined)).toEqual([]);
    expectEveryReplayEntryKeyed(f);
  });
});
