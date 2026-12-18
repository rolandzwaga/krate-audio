// The trace at module level (specs/krate-demo-phase4/spec.md FR-041, FR-042; plan section 3.7; tasks.md T022).
// Manifests are built in memory: file hashes are repeated-digit strings, part fingerprints are recorded values the
// trace only copies, set fingerprints come from canonical.ts's setFingerprint (FR-037). Every expected node is written
// by hand below from the manifest the case builds, never derived from the module under test.
// Phase 6 (specs/krate-demo-phase6/plan.md PD7, section 7.2; tasks.md T026): the replay inputs are [segment-replay
// part, replay-map part, whole plugin-build], and a replay-map node carries snapshotSha256.

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { setFingerprint } from '../../src/project/canonical.ts';
import { ProjectError } from '../../src/project/errors.ts';
import type { TraceNode } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { ArtifactKind } from '../../src/project/kinds.ts';
import type { ArtifactEntry, InputRecord, Manifest } from '../../src/project/manifest.ts';
import { trace } from '../../src/project/trace.ts';

const h = (digit: string): string => digit.repeat(64);

const DEMO = h('0');
const BUILD = h('1');
const METADATA = h('2');
const REPORT = h('3');
const LOG_S1 = h('4');
const LOG_S2 = h('5');
const VOICE_N1 = h('b');
const VOICE_N2 = h('c');
const TRACK = h('d');
const SUBTITLES = h('e');
/** A re-recorded narration-track's hash. */
const OTHER_TRACK = h('7').slice(0, 32) + h('6').slice(0, 32);
/** Recorded part fingerprints: the trace copies them, it never computes one. */
const FP_REPLAY_S1 = h('6');
const FP_REPLAY_S2 = h('7');
const FP_TEXT_N1 = h('8');
const FP_TEXT_N2 = h('9');
const FP_NARRATION = h('a');
const FP_TIMELINE = h('f');

function entry(
  kind: ArtifactKind,
  key: string | undefined,
  sha256: string,
  inputs: readonly InputRecord[],
  gatedBy?: string,
): ArtifactEntry {
  const base = {
    kind,
    path: expectedPath(kind, key),
    sha256,
    bytes: 10,
    recordedAt: '2026-12-17T00:00:00.000Z',
    recordedBy: { name: 'krate-demo', version: '0.1.0' },
    formatVersion: null,
    inputs,
  } as const;
  const keyed = key === undefined ? base : { ...base, key };
  return gatedBy === undefined ? keyed : { ...keyed, gatedBy };
}

const whole = (kind: ArtifactKind, sha256: string): InputRecord => ({ kind, sha256 });
const setOf = (kind: ArtifactKind, members: readonly (readonly [string, string])[]): InputRecord => ({
  kind,
  set: true,
  fingerprint: setFingerprint(members.map(([key, sha256]) => ({ key, sha256 }))),
});
const partOf = (part: string, fingerprint: string, demoFileSha256: string = DEMO): InputRecord => ({
  kind: 'demo-file',
  part,
  fingerprint,
  demoFileSha256,
});

/** Phase 6 PD7: the snapshot's replay-map part, recorded against METADATA. */
const FP_REPLAY_MAP = h('8').slice(0, 32) + h('9').slice(0, 32);
const replayMapOf = (fingerprint: string = FP_REPLAY_MAP, snapshotSha256: string = METADATA): InputRecord => ({
  kind: 'plugin-metadata',
  part: 'replay-map',
  fingerprint,
  snapshotSha256,
});

const replayInputs = (fp: string, key: string): readonly InputRecord[] => [
  partOf(`segment-replay:${key}`, fp),
  replayMapOf(),
  whole('plugin-build', BUILD),
];

/** A small project, every entry current: the roots, a report, two execution logs, two voices, a track, subtitles. */
function baseline(): ArtifactEntry[] {
  return [
    entry('demo-file', undefined, DEMO, []),
    entry('plugin-metadata', undefined, METADATA, [whole('plugin-build', BUILD)]),
    entry('plugin-build', undefined, BUILD, []),
    entry('validation-report', undefined, REPORT, [
      whole('demo-file', DEMO),
      whole('plugin-metadata', METADATA),
      whole('plugin-build', BUILD),
    ]),
    entry('execution-log', 's1', LOG_S1, replayInputs(FP_REPLAY_S1, 's1'), REPORT),
    entry('execution-log', 's2', LOG_S2, replayInputs(FP_REPLAY_S2, 's2'), REPORT),
    entry('voice-audio', 'n1', VOICE_N1, [partOf('narration-text:n1', FP_TEXT_N1)]),
    entry('voice-audio', 'n2', VOICE_N2, [partOf('narration-text:n2', FP_TEXT_N2)]),
    entry('narration-track', undefined, TRACK, [
      setOf('voice-audio', [
        ['n1', VOICE_N1],
        ['n2', VOICE_N2],
      ]),
      partOf('narration', FP_NARRATION),
      partOf('timeline', FP_TIMELINE),
      setOf('execution-log', [
        ['s1', LOG_S1],
        ['s2', LOG_S2],
      ]),
    ]),
    entry('subtitles', undefined, SUBTITLES, [
      partOf('narration', FP_NARRATION),
      partOf('timeline', FP_TIMELINE),
      whole('narration-track', TRACK),
    ]),
  ];
}

function manifestOf(artifacts: readonly ArtifactEntry[], provenance?: Readonly<Record<string, unknown>>): Manifest {
  const base = {
    schemaVersion: 1,
    tool: { name: 'krate-demo', version: '0.1.0' },
    createdAt: '2026-12-17T00:00:00.000Z',
    plugin: { module: 'C:\\build\\Fixture.vst3' },
    artifacts,
  } as const;
  return provenance === undefined ? base : { ...base, provenance };
}

/** Replaces the entry of (kind, key) with a new one. */
function replaced(artifacts: readonly ArtifactEntry[], next: ArtifactEntry): ArtifactEntry[] {
  return artifacts.map((e) => (e.kind === next.kind && e.key === next.key ? next : e));
}

// ---- the expected nodes, written out by hand ----

const BUILD_NODE: TraceNode = {
  kind: 'plugin-build',
  path: 'metadata/plugin-build.json',
  sha256: BUILD,
  superseded: false,
  inputs: [],
};
const METADATA_NODE: TraceNode = {
  kind: 'plugin-metadata',
  path: 'metadata/plugin-metadata.json',
  sha256: METADATA,
  superseded: false,
  inputs: [BUILD_NODE],
};
const partNode = (part: string, fingerprint: string, demoFileSha256: string = DEMO): TraceNode => ({
  kind: 'demo-file',
  path: 'demo.json',
  part,
  fingerprint,
  demoFileSha256,
  superseded: false,
  inputs: [],
});
const REPLAY_MAP_NODE: TraceNode = {
  kind: 'plugin-metadata',
  path: 'metadata/plugin-metadata.json',
  part: 'replay-map',
  fingerprint: FP_REPLAY_MAP,
  snapshotSha256: METADATA,
  superseded: false,
  inputs: [],
};
const logNode = (key: string, sha256: string, fp: string): TraceNode => ({
  kind: 'execution-log',
  key,
  path: `execution/segments/${key}/execution-log.json`,
  sha256,
  gatedBy: REPORT,
  superseded: false,
  inputs: [partNode(`segment-replay:${key}`, fp), REPLAY_MAP_NODE, BUILD_NODE],
});
const voiceNode = (key: string, sha256: string, fp: string): TraceNode => ({
  kind: 'voice-audio',
  key,
  path: `voice/${key}.wav`,
  sha256,
  superseded: false,
  inputs: [partNode(`narration-text:${key}`, fp)],
});

const VOICE_SET_FP = setFingerprint([
  { key: 'n1', sha256: VOICE_N1 },
  { key: 'n2', sha256: VOICE_N2 },
]);
const LOG_SET_FP = setFingerprint([
  { key: 's1', sha256: LOG_S1 },
  { key: 's2', sha256: LOG_S2 },
]);

const TRACK_NODE: TraceNode = {
  kind: 'narration-track',
  path: 'media/narration.wav',
  sha256: TRACK,
  superseded: false,
  inputs: [
    {
      kind: 'voice-audio',
      set: true,
      fingerprint: VOICE_SET_FP,
      superseded: false,
      inputs: [voiceNode('n1', VOICE_N1, FP_TEXT_N1), voiceNode('n2', VOICE_N2, FP_TEXT_N2)],
    },
    partNode('narration', FP_NARRATION),
    partNode('timeline', FP_TIMELINE),
    {
      kind: 'execution-log',
      set: true,
      fingerprint: LOG_SET_FP,
      superseded: false,
      inputs: [logNode('s1', LOG_S1, FP_REPLAY_S1), logNode('s2', LOG_S2, FP_REPLAY_S2)],
    },
  ],
};

function childOf(node: TraceNode, index: number): TraceNode {
  const child = node.inputs[index];
  if (child === undefined) throw new Error(`${node.kind} has no input ${String(index)}`);
  return child;
}

function catchProjectError(run: () => unknown): ProjectError {
  try {
    run();
  } catch (error) {
    if (error instanceof ProjectError) return error;
    throw error;
  }
  throw new Error('no ProjectError thrown');
}

describe('trace: the root (FR-041)', () => {
  it('the root carries the entry\'s own kind, path and sha256, and its inputs in recorded order', () => {
    const t = trace(manifestOf(baseline()), { kind: 'subtitles' });
    expect(t.root).toStrictEqual({
      kind: 'subtitles',
      path: 'media/subtitles.srt',
      sha256: SUBTITLES,
      superseded: false,
      inputs: [partNode('narration', FP_NARRATION), partNode('timeline', FP_TIMELINE), TRACK_NODE],
    });
  });

  it('a keyed root carries its key and, for a replay kind, its gatedBy', () => {
    const t = trace(manifestOf(baseline()), { kind: 'execution-log', key: 's2' });
    expect(t.root).toStrictEqual(logNode('s2', LOG_S2, FP_REPLAY_S2));
    expect(t.root.gatedBy).toBe(REPORT);
  });

  it('a root with no inputs is a leaf', () => {
    expect(trace(manifestOf(baseline()), { kind: 'plugin-build' }).root).toStrictEqual(BUILD_NODE);
  });
});

describe('trace: whole inputs (FR-041)', () => {
  it('descends into the current entry while its sha256 equals the recorded one', () => {
    const root = trace(manifestOf(baseline()), { kind: 'validation-report' }).root;
    expect(root.inputs).toStrictEqual([
      { kind: 'demo-file', path: 'demo.json', sha256: DEMO, superseded: false, inputs: [] },
      METADATA_NODE,
      BUILD_NODE,
    ]);
  });

  it('is superseded with no inputs and the RECORDED hash when the current entry has another hash', () => {
    const artifacts = replaced(baseline(), entry('narration-track', undefined, OTHER_TRACK, []));
    const root = trace(manifestOf(artifacts), { kind: 'subtitles' }).root;
    expect(childOf(root, 2)).toStrictEqual({
      kind: 'narration-track',
      path: 'media/narration.wav',
      sha256: TRACK,
      superseded: true,
      inputs: [],
    });
  });

  it('is superseded with no path and no inputs when the entry is gone', () => {
    const artifacts = baseline().filter((e) => e.kind !== 'narration-track');
    const root = trace(manifestOf(artifacts), { kind: 'subtitles' }).root;
    expect(childOf(root, 2)).toStrictEqual({
      kind: 'narration-track',
      sha256: TRACK,
      superseded: true,
      inputs: [],
    });
  });

  it('a superseded node deep in the tree leaves its siblings and ancestors as they were', () => {
    const artifacts = replaced(baseline(), entry('plugin-build', undefined, h('7'), []));
    const root = trace(manifestOf(artifacts), { kind: 'validation-report' }).root;
    const supersededBuild: TraceNode = {
      kind: 'plugin-build',
      path: 'metadata/plugin-build.json',
      sha256: BUILD,
      superseded: true,
      inputs: [],
    };
    expect(root.superseded).toBe(false);
    expect(root.inputs).toStrictEqual([
      { kind: 'demo-file', path: 'demo.json', sha256: DEMO, superseded: false, inputs: [] },
      { ...METADATA_NODE, inputs: [supersededBuild] },
      supersededBuild,
    ]);
  });
});

describe('trace: set inputs (FR-037, FR-041)', () => {
  it('descends into each current member in key order while the set fingerprint equals the recorded one', () => {
    // Manifest order puts n2 before n1: the members still come in key order.
    const artifacts = baseline();
    const n1 = artifacts.findIndex((e) => e.kind === 'voice-audio' && e.key === 'n1');
    const [moved] = artifacts.splice(n1, 1);
    if (moved === undefined) throw new Error('baseline: no voice-audio:n1');
    artifacts.push(moved);
    const root = trace(manifestOf(artifacts), { kind: 'narration-track' }).root;
    expect(root).toStrictEqual(TRACK_NODE);
  });

  it('is superseded with no inputs and the recorded fingerprint when a member was re-recorded', () => {
    const artifacts = replaced(
      baseline(),
      entry('voice-audio', 'n1', h('3'), [partOf('narration-text:n1', h('4'), h('5'))]),
    );
    const set = childOf(trace(manifestOf(artifacts), { kind: 'narration-track' }).root, 0);
    expect(set).toStrictEqual({
      kind: 'voice-audio',
      set: true,
      fingerprint: VOICE_SET_FP,
      superseded: true,
      inputs: [],
    });
  });

  it('is superseded when a member was added or removed', () => {
    const added = [...baseline(), entry('voice-audio', 'n3', h('3'), [partOf('narration-text:n3', h('4'))])];
    expect(childOf(trace(manifestOf(added), { kind: 'narration-track' }).root, 0).superseded).toBe(true);
    const removed = baseline().filter((e) => !(e.kind === 'voice-audio' && e.key === 'n2'));
    const set = childOf(trace(manifestOf(removed), { kind: 'narration-track' }).root, 0);
    expect(set.superseded).toBe(true);
    expect(set.inputs).toEqual([]);
  });

  it('an empty set recorded empty and still empty is not superseded and has no members', () => {
    const artifacts = [
      ...baseline().filter((e) => e.kind !== 'voice-audio' && e.kind !== 'narration-track'),
      entry('narration-track', undefined, TRACK, [setOf('voice-audio', [])]),
    ];
    const set = childOf(trace(manifestOf(artifacts), { kind: 'narration-track' }).root, 0);
    expect(set).toStrictEqual({
      kind: 'voice-audio',
      set: true,
      fingerprint: setFingerprint([]),
      superseded: false,
      inputs: [],
    });
  });
});

describe('trace: part inputs and replay nodes (FR-041, FR-042)', () => {
  it('a part node is a leaf carrying part, fingerprint and demoFileSha256 as recorded, after demo-file changed', () => {
    // demo-file re-recorded with another hash: the parts still name the hash they were made from, never superseded.
    const artifacts = replaced(baseline(), entry('demo-file', undefined, h('9'), []));
    const root = trace(manifestOf(artifacts), { kind: 'voice-audio', key: 'n1' }).root;
    expect(root.inputs).toStrictEqual([partNode('narration-text:n1', FP_TEXT_N1, DEMO)]);
  });

  it('a part node has no path once demo-file has no entry', () => {
    const artifacts = baseline().filter((e) => e.kind !== 'demo-file');
    const root = trace(manifestOf(artifacts), { kind: 'voice-audio', key: 'n2' }).root;
    expect(root.inputs).toStrictEqual([
      {
        kind: 'demo-file',
        part: 'narration-text:n2',
        fingerprint: FP_TEXT_N2,
        demoFileSha256: DEMO,
        superseded: false,
        inputs: [],
      },
    ]);
  });

  it('a replay-map node is a leaf carrying part, fingerprint and snapshotSha256 as recorded (Phase 6 PD7)', () => {
    const root = trace(manifestOf(baseline()), { kind: 'execution-log', key: 's1' }).root;
    expect(childOf(root, 1)).toStrictEqual(REPLAY_MAP_NODE);
    expect(Object.hasOwn(childOf(root, 1), 'demoFileSha256')).toBe(false);
  });

  it('a replay-map node is never superseded: plugin-metadata re-recorded, it still names the recorded hash', () => {
    const artifacts = replaced(baseline(), entry('plugin-metadata', undefined, h('9'), [whole('plugin-build', BUILD)]));
    const root = trace(manifestOf(artifacts), { kind: 'execution-log', key: 's2' }).root;
    expect(childOf(root, 1)).toStrictEqual(REPLAY_MAP_NODE);
  });

  it('a replay-map node has no path once plugin-metadata has no entry', () => {
    const artifacts = baseline().filter((e) => e.kind !== 'plugin-metadata');
    const root = trace(manifestOf(artifacts), { kind: 'execution-log', key: 's1' }).root;
    expect(childOf(root, 1)).toStrictEqual({
      kind: 'plugin-metadata',
      part: 'replay-map',
      fingerprint: FP_REPLAY_MAP,
      snapshotSha256: METADATA,
      superseded: false,
      inputs: [],
    });
  });

  it('every replay node reached carries gatedBy, every other node none', () => {
    const t = trace(manifestOf(baseline()), { kind: 'narration-track' });
    const seen: TraceNode[] = [];
    const visit = (node: TraceNode): void => {
      seen.push(node);
      for (const child of node.inputs) visit(child);
    };
    visit(t.root);
    const replay = seen.filter((n) => n.kind === 'execution-log' && n.set === undefined);
    expect(replay.map((n) => n.key)).toEqual(['s1', 's2']);
    for (const n of replay) expect(n.gatedBy).toBe(REPORT);
    for (const n of seen.filter((s) => !replay.includes(s))) expect(Object.hasOwn(n, 'gatedBy')).toBe(false);
  });
});

describe('trace: provenance (FR-040, FR-041)', () => {
  it('the trace carries the manifest\'s provenance as it is', () => {
    const provenance = { manualUrl: 'file:manual.pdf', model: 'author-chosen', nested: { list: [1, 'two'] } };
    const t = trace(manifestOf(baseline(), provenance), { kind: 'plugin-build' });
    expect(t.provenance).toStrictEqual(provenance);
  });

  it('a manifest without provenance gives a trace without the member', () => {
    const t = trace(manifestOf(baseline()), { kind: 'plugin-build' });
    expect(Object.hasOwn(t, 'provenance')).toBe(false);
  });
});

describe('trace: refusals', () => {
  it('an unkeyed kind with no entry is E_NO_ENTRY naming it', () => {
    const error = catchProjectError(() => trace(manifestOf(baseline()), { kind: 'final-video' }));
    expect(error.code).toBe('E_NO_ENTRY');
    expect(error.subject).toBe('final-video');
    expect(error.message).toContain('final-video');
  });

  it('a keyed kind with no entry for the key is E_NO_ENTRY naming kind:key', () => {
    const error = catchProjectError(() => trace(manifestOf(baseline()), { kind: 'execution-log', key: 's9' }));
    expect(error.code).toBe('E_NO_ENTRY');
    expect(error.subject).toBe('execution-log:s9');
    expect(error.message).toContain('execution-log:s9');
  });
});

describe('trace.ts reads the manifest alone', () => {
  it('imports no node:fs module', () => {
    const source = fs.readFileSync(fileURLToPath(new URL('../../src/project/trace.ts', import.meta.url)), 'utf8');
    expect(source).not.toMatch(/from\s+['"](?:node:)?fs(?:\/promises)?['"]/);
  });
});
