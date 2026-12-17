// Forget: removing an entry from the manifest and leaving its file on disk (specs/krate-demo-phase4/spec.md SC-027,
// FR-024, FR-026, FR-049, FR-054, FR-098, FR-101; plan PD10, section 3.4 and section 7 rows SC-027, PD10; tasks.md
// T015, its correction 1 and ruling R-2). EXPECTED-RED until T023: every case fails with
// `not implemented yet (T023 ...)` while the fixture records its entries.
// Every expected state and reason is written by hand below from FR-046's input order and FR-049's first-problem rule
// (plan section 3.2.1 table, section 3.6), never computed by the code under test. Expected file hashes come from
// node:crypto over the bytes on disk.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import { nodeFsOps } from '../../src/project/fs-ops.ts';
import { openProject, ProjectError } from '../../src/project/index.ts';
import type {
  ArtifactKind,
  ArtifactRef,
  FsOps,
  ProjectErrorCode,
  StatusLine,
  StatusReport,
} from '../../src/project/index.ts';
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

const S2_REPLAY: readonly ArtifactRef[] = [
  { kind: 'screen-recording', key: 's2' },
  { kind: 'plugin-audio', key: 's2' },
  { kind: 'execution-log', key: 's2' },
];

function refId(ref: Pick<StatusLine, 'kind' | 'key'>): string {
  return ref.key === undefined ? ref.kind : `${ref.kind}:${ref.key}`;
}

/** Each status line as `id → state`, a stale line as `id → 'stale: <reason>'`; two lines for one id fail. */
function statusMap(report: StatusReport): Record<string, string> {
  const map: Record<string, string> = {};
  for (const line of report.lines) {
    const id = refId(line);
    expect(Object.hasOwn(map, id), `two status lines for ${id}`).toBe(false);
    map[id] = line.state === 'stale' ? `stale: ${line.reason ?? '(no reason)'}` : line.state;
  }
  return map;
}

interface Expected {
  /** The entries that are no longer in the manifest. */
  readonly forgotten: readonly string[];
  readonly stale: Readonly<Record<string, string>>;
  readonly notRecorded?: readonly string[];
}

/** Every remaining entry current except the stale ones; the not-recorded ids added (FR-101). */
function expectedMap(expected: Expected): Record<string, string> {
  const map: Record<string, string> = {};
  for (const id of ALL_IDS) {
    if (expected.forgotten.includes(id)) continue;
    map[id] = Object.hasOwn(expected.stale, id) ? `stale: ${String(expected.stale[id])}` : 'current';
  }
  for (const id of expected.notRecorded ?? []) map[id] = 'not-recorded';
  return map;
}

async function expectStatus(f: FixtureProject, expected: Expected): Promise<void> {
  expect(statusMap(await f.pm.status())).toEqual(expectedMap(expected));
}

/** SC-005 case 7, the same edit as staleness.test.ts: segment s2 removed, its narration element untouched. */
function applyCase7(f: FixtureProject): void {
  const doc = f.demo();
  doc.segments = doc.segments.filter((s) => s.id !== 's2');
  f.writeDemo(doc);
}

function sha256Of(file: string): string {
  return createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

/** A kind name outside the twelve, typed as a kind so the call compiles (the refusal is the runtime check). */
function foreignKind(name: string): ArtifactKind {
  return name as ArtifactKind;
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

function tmpFiles(dir: string): string[] {
  return fs.readdirSync(dir).filter((name) => name.endsWith('.tmp'));
}

describe('SC-027 forget', () => {
  const temp = useTempDir();

  it('after s2 is removed, forgetting its three entries lets the downstream kinds record', async () => {
    const f = await buildFixtureProject(temp.path);
    const s2Files = S2_REPLAY.map((ref) => f.absPathOf(ref.kind, ref.key));
    const s2Hashes = s2Files.map(sha256Of);
    applyCase7(f);
    await f.record('demo-file');
    await f.record('validation-report');

    // FR-024 names the first input that is not current in FR-046 order: part titles and part timeline are usable,
    // set execution-log comes before set screen-recording (ruling R-2).
    const assembly = await refusedUnchanged(f, () => f.record('assembly-config'), 'E_INPUT_NOT_CURRENT');
    expect(assembly.message).toContain('execution-log:s2 stale');
    const video = await refusedUnchanged(f, () => f.record('final-video'), 'E_INPUT_NOT_CURRENT');
    expect(video.message).toContain('assembly-config stale');

    for (const ref of S2_REPLAY) await f.pm.forget(ref);

    // Correction 1: assembly-config's FIRST input, part titles, changed when s2 left `segments` (FR-049).
    const forgotten = S2_REPLAY.map(refId);
    await expectStatus(f, {
      forgotten,
      stale: {
        'narration-track': 'part timeline changed',
        subtitles: 'part timeline changed',
        'assembly-config': 'part titles changed',
        'final-video': 'assembly-config stale',
      },
    });

    for (const kind of ['narration-track', 'subtitles', 'assembly-config', 'final-video'] as const) {
      await f.record(kind);
    }
    const lines = (await f.pm.status()).lines;
    expect(lines.filter((line) => line.key === 's2').map(refId)).toEqual([]);
    await expectStatus(f, { forgotten, stale: {} });

    // forget leaves the files on disk (FR-098).
    expect(s2Files.map(sha256Of)).toEqual(s2Hashes);
  });

  const refusals: readonly (readonly [string, ArtifactRef, ProjectErrorCode])[] = [
    ['demo-file', { kind: 'demo-file' }, 'E_FORGET_ROOT'],
    ['plugin-build', { kind: 'plugin-build' }, 'E_FORGET_ROOT'],
    ['an unknown kind', { kind: foreignKind('approved-plan') }, 'E_KIND_UNKNOWN'],
    ['a keyed kind without a key', { kind: 'execution-log' }, 'E_KEY_REQUIRED'],
    ['an unkeyed kind with a key', { kind: 'narration-track', key: 's1' }, 'E_KEY_FORBIDDEN'],
    ['a (kind, key) with no entry', { kind: 'screen-recording', key: 's9' }, 'E_FORGET_NO_ENTRY'],
  ];

  it.each(refusals)('refuses %s', async (_name, ref, code) => {
    const f = await buildFixtureProject(temp.path);
    await refusedUnchanged(f, () => f.pm.forget(ref), code);
    await expectStatus(f, { forgotten: [], stale: {} });
  });

  it('a failing rename leaves project.json byte-identical and no temporary file', async () => {
    const f = await buildFixtureProject(temp.path);
    let renames = 0;
    const fsOps: FsOps = {
      ...nodeFsOps,
      rename: () => {
        renames += 1;
        return Promise.reject(Object.assign(new Error('injected rename fault'), { code: 'EIO' }));
      },
    };
    const pm = await openProject(f.dir, { env: f.env, fsOps });
    await refusedUnchanged(f, () => pm.forget({ kind: 'screen-recording', key: 's2' }), 'E_WRITE_FAILED');
    expect(renames).toBe(1);
    expect(tmpFiles(f.dir)).toEqual([]);
    expect(fs.existsSync(f.absPathOf('screen-recording', 's2'))).toBe(true);
  });
});

describe('FR-098 a forgotten set member changes the set', () => {
  const temp = useTempDir();

  it('forgetting execution-log:s2 stales narration-track and assembly-config with set execution-log changed', async () => {
    const f = await buildFixtureProject(temp.path);
    await f.pm.forget({ kind: 'execution-log', key: 's2' });
    await expectStatus(f, {
      forgotten: ['execution-log:s2'],
      stale: {
        'narration-track': 'set execution-log changed',
        subtitles: 'narration-track stale',
        'assembly-config': 'set execution-log changed',
        'final-video': 'assembly-config stale',
      },
      // demo.json on disk still holds s2, so its execution log is implied and has no entry (FR-101).
      notRecorded: ['execution-log:s2'],
    });
  });
});

describe('PD10 a forgotten whole input reads <kind> changed', () => {
  const temp = useTempDir();

  it('forgetting narration-track stales subtitles and assembly-config with narration-track changed', async () => {
    const f = await buildFixtureProject(temp.path);
    const file = f.absPathOf('narration-track');
    const before = sha256Of(file);
    await f.pm.forget({ kind: 'narration-track' });
    await expectStatus(f, {
      forgotten: ['narration-track'],
      stale: {
        // Their earlier inputs (parts narration, timeline, titles; the three sets) are current.
        subtitles: 'narration-track changed',
        'assembly-config': 'narration-track changed',
        'final-video': 'assembly-config stale',
      },
    });
    expect(sha256Of(file)).toBe(before);
  });
});
