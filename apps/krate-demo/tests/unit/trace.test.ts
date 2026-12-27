// The trace and the provenance block (specs/krate-demo-phase4/spec.md SC-010, FR-037, FR-040 to FR-042; plan
// section 3.7 and section 7 row SC-010; tasks.md T016). EXPECTED-RED until T023: every case fails with
// `not implemented yet (T023 ...)` while the fixture records its entries.
// Expected hashes come from node:crypto over the bytes on disk, the expected set fingerprint from this file's own
// writer (FR-037's sorted [key, sha256] list as canonical JSON): never from the code under test.
// Phase 6 (specs/krate-demo-phase6/plan.md PD7, section 7.2; tasks.md T026): a replay entry's inputs are its segment
// part, the snapshot's replay-map part (a leaf carrying snapshotSha256) and the whole plugin-build.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import type { ArtifactKind, Trace, TraceNode } from '../../src/project/index.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** Members the manifest schema does not name (SC-010); no real URL, so the no-AI check of tests/ finds nothing. */
const PROVENANCE = { manualUrl: 'file:manual.pdf', model: 'author-chosen', note: 'n' } as const;

const REPLAY_KINDS: readonly ArtifactKind[] = ['execution-log', 'screen-recording', 'plugin-audio'];

/** Every part the trace of final-video reaches (plan section 3.2.1 table; part names as plan section 3.3 records). */
const FINAL_VIDEO_PARTS: readonly string[] = [
  'narration',
  'narration-text:n1',
  'narration-text:n2',
  'segment-replay:s1',
  'segment-replay:s2',
  'timeline',
  'titles',
];

function sha256Of(bytes: string | Uint8Array): string {
  return createHash('sha256').update(bytes).digest('hex');
}

function fileSha(f: FixtureProject, kind: ArtifactKind, key?: string): string {
  return sha256Of(fs.readFileSync(f.absPathOf(kind, key)));
}

/** FR-037, written here: SHA-256 of the key-sorted [key, sha256] list as JSON with no whitespace (canonical form). */
function ownSetFingerprint(members: readonly (readonly [string, string])[]): string {
  const sorted = [...members].sort((a, b) => (a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0));
  return sha256Of(JSON.stringify(sorted));
}

interface Visited {
  readonly node: TraceNode;
  readonly parent: TraceNode | undefined;
}

/** Every node of the tree with its parent, depth first. */
function allNodes(root: TraceNode): Visited[] {
  const out: Visited[] = [];
  const visit = (node: TraceNode, parent: TraceNode | undefined): void => {
    out.push({ node, parent });
    for (const child of node.inputs) visit(child, node);
  };
  visit(root, undefined);
  return out;
}

function isPart(node: TraceNode): boolean {
  return node.part !== undefined;
}

function isWhole(node: TraceNode): boolean {
  return node.part === undefined && node.set === undefined;
}

/** A replay entry node: a whole member of a replay kind, keyed (a set node of that kind is not an entry). */
function isReplayEntry(node: TraceNode): boolean {
  return REPLAY_KINDS.includes(node.kind) && isWhole(node) && node.key !== undefined;
}

/** The one direct input of `node` of this kind and shape. */
function inputOf(node: TraceNode, kind: ArtifactKind, shape: 'whole' | 'set'): TraceNode {
  const found = node.inputs.filter((n) => n.kind === kind && (shape === 'set' ? n.set === true : isWhole(n)));
  expect(found, `${node.kind} has one ${shape} ${kind} input`).toHaveLength(1);
  const [only] = found;
  if (only === undefined) throw new Error(`${node.kind} has no ${shape} ${kind} input`);
  return only;
}

/** The part children of a node. */
function partsOf(node: TraceNode): TraceNode[] {
  return node.inputs.filter(isPart);
}

/** The demo-file part children of a node (Phase 6: a replay entry also has the snapshot's replay-map part). */
function demoPartsOf(node: TraceNode): TraceNode[] {
  return partsOf(node).filter((n) => n.kind === 'demo-file');
}

/** Object keys sorted by UTF-16 code unit, no whitespace: this file's own canonical JSON (Phase 4 FR-036). */
function ownCanonical(value: unknown): string {
  if (Array.isArray(value)) return `[${value.map((v: unknown) => ownCanonical(v)).join(',')}]`;
  if (typeof value === 'object' && value !== null) {
    const record = value as Record<string, unknown>;
    return `{${Object.keys(record)
      .sort()
      .map((k) => `${JSON.stringify(k)}:${ownCanonical(record[k])}`)
      .join(',')}}`;
  }
  return JSON.stringify(value);
}

/** Phase 6 PD5, written here: SHA-256 of the canonical JSON of the snapshot's { adapter, patterns } on disk. */
function ownReplayMapFingerprint(f: FixtureProject): string {
  const snapshot = JSON.parse(fs.readFileSync(f.absPathOf('plugin-metadata'), 'utf8')) as Record<string, unknown>;
  return sha256Of(ownCanonical({ adapter: snapshot.adapter, patterns: snapshot.patterns }));
}

function manifestJson(f: FixtureProject): Record<string, unknown> {
  const value: unknown = JSON.parse(f.manifestBytes().toString('utf8'));
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error('project.json: no object');
  return value as Record<string, unknown>;
}

/** SC-010 case 2's edit: narration[n1].text changed and demo-file re-recorded. Returns H0 and H1. */
async function changeNarrationText(f: FixtureProject): Promise<{ h0: string; h1: string }> {
  const h0 = fileSha(f, 'demo-file');
  const doc = f.demo();
  const n1 = doc.narration[0];
  if (n1?.id !== 'n1') throw new Error('fixture: narration[0] is not n1');
  n1.text = 'First sentence, said again.';
  f.writeDemo(doc);
  await f.record('demo-file');
  const h1 = fileSha(f, 'demo-file');
  expect(h1).not.toBe(h0);
  return { h0, h1 };
}

function traceOfFinalVideo(f: FixtureProject): Trace {
  return f.pm.trace({ kind: 'final-video' });
}

describe('SC-010 trace', () => {
  const tmp = useTempDir();

  it('case 1: final-video reaches demo-file, plugin-build and plugin-metadata, with gatedBy and provenance', async () => {
    const f = await buildFixtureProject(tmp.path, { provenance: PROVENANCE });
    const h0 = fileSha(f, 'demo-file');
    const reportSha = fileSha(f, 'validation-report');
    const buildSha = fileSha(f, 'plugin-build');
    const metadataSha = fileSha(f, 'plugin-metadata');

    const t = traceOfFinalVideo(f);
    expect(t.root.kind).toBe('final-video');
    expect(t.root.sha256).toBe(fileSha(f, 'final-video'));
    const nodes = allNodes(t.root).map((v) => v.node);
    // Every entry of the fixture is current, so the walk descends everywhere (FR-041).
    expect(nodes.filter((n) => n.superseded)).toEqual([]);

    // demo-file, as the demoFileSha256 of every demo-file part node (FR-042); a part node is a leaf.
    const parts = nodes.filter(isPart);
    expect([...new Set(parts.map((n) => n.kind))].sort()).toEqual(['demo-file', 'plugin-metadata']);
    const demoParts = parts.filter((n) => n.kind === 'demo-file');
    expect([...new Set(demoParts.map((n) => n.part))].sort()).toEqual(FINAL_VIDEO_PARTS);
    for (const part of demoParts) {
      expect(part.demoFileSha256).toBe(h0);
      expect(part.snapshotSha256).toBeUndefined();
      expect(part.inputs).toEqual([]);
    }

    // plugin-metadata, as the snapshotSha256 of every replay-map part node (Phase 6 PD7); a leaf too.
    const mapParts = parts.filter((n) => n.kind === 'plugin-metadata');
    expect(mapParts.length).toBeGreaterThan(0);
    for (const part of mapParts) {
      expect(part.part).toBe('replay-map');
      expect(part.path).toBe(f.pathOf('plugin-metadata'));
      expect(part.snapshotSha256).toBe(metadataSha);
      expect(part.fingerprint).toBe(ownReplayMapFingerprint(f));
      expect(part.demoFileSha256).toBeUndefined();
      expect(part.superseded).toBe(false);
      expect(part.inputs).toEqual([]);
    }

    // plugin-build with its recorded hash. No whole plugin-metadata node is on final-video's walk: only the
    // validation report takes the whole snapshot, and it is a gate, not an input (FR-037).
    const builds = nodes.filter((n) => n.kind === 'plugin-build' && isWhole(n));
    expect(builds.length).toBeGreaterThan(0);
    for (const n of builds) expect(n.sha256).toBe(buildSha);
    expect(nodes.filter((n) => n.kind === 'plugin-metadata' && isWhole(n))).toEqual([]);

    // Each replay entry, s1 and s2 of the three kinds, carries gatedBy = the report's sha256 and its own part.
    const replay = nodes.filter(isReplayEntry);
    const replayIds = new Set(replay.map((n) => `${n.kind}:${String(n.key)}`));
    expect([...replayIds].sort()).toEqual([
      'execution-log:s1',
      'execution-log:s2',
      'plugin-audio:s1',
      'plugin-audio:s2',
      'screen-recording:s1',
      'screen-recording:s2',
    ]);
    for (const n of replay) {
      expect(n.gatedBy).toBe(reportSha);
      expect(n.sha256).toBe(fileSha(f, n.kind, n.key));
      // Phase 6 DS9: [part segment-replay, part replay-map, whole plugin-build].
      expect(n.inputs.map((p) => `${p.kind} ${p.part ?? 'whole'}`)).toEqual([
        `demo-file segment-replay:${String(n.key)}`,
        'plugin-metadata replay-map',
        'plugin-build whole',
      ]);
      expect(partsOf(n).find((p) => p.kind === 'plugin-metadata')?.snapshotSha256).toBe(metadataSha);
      expect(inputOf(n, 'plugin-build', 'whole').sha256).toBe(buildSha);
    }
    for (const n of nodes) {
      if (!REPLAY_KINDS.includes(n.kind)) expect(n.gatedBy, `${n.kind} carries no gatedBy`).toBeUndefined();
    }

    // The block is copied verbatim into the manifest and carried by the trace (FR-040, FR-041).
    expect(t.provenance).toStrictEqual(PROVENANCE);
    expect(manifestJson(f).provenance).toStrictEqual(PROVENANCE);
  });

  it('element areas have the three inputs and the gate of a recording (Phase 23 T032)', async () => {
    const f = await buildFixtureProject(tmp.path);
    f.writeArtifact('element-areas', 's1', 'areas of s1\n');
    await f.record('element-areas', 's1');
    const { root } = f.pm.trace({ kind: 'element-areas', key: 's1' });
    expect(root.gatedBy).toBe(fileSha(f, 'validation-report'));
    expect(root.sha256).toBe(fileSha(f, 'element-areas', 's1'));
    expect(root.inputs.map((p) => `${p.kind} ${p.part ?? 'whole'}`)).toEqual([
      'demo-file segment-replay:s1',
      'plugin-metadata replay-map',
      'plugin-build whole',
    ]);
  });

  it('case 2: after the narration edit every recording and execution-log part still names H0', async () => {
    const f = await buildFixtureProject(tmp.path, { provenance: PROVENANCE });
    const { h0, h1 } = await changeNarrationText(f);

    const t = traceOfFinalVideo(f);
    const visited = allNodes(t.root);
    // No entry under final-video was re-recorded, so nothing is superseded.
    expect(visited.filter((v) => v.node.superseded).map((v) => v.node.kind)).toEqual([]);

    const replayParts = visited.filter(
      (v) => isPart(v.node) && v.node.kind === 'demo-file' && v.parent !== undefined && isReplayEntry(v.parent),
    );
    expect(replayParts.length).toBeGreaterThan(0);
    for (const { node } of replayParts) {
      expect(node.demoFileSha256).toBe(h0);
      expect(node.demoFileSha256).not.toBe(h1);
    }
    // Nothing in final-video's lineage was recorded from H1.
    for (const { node } of visited) {
      if (isPart(node)) expect(node.demoFileSha256).not.toBe(h1);
    }

    // assembly-config's entry is unchanged: not superseded, and the walk reaches the recordings through it.
    const assembly = inputOf(t.root, 'assembly-config', 'whole');
    expect(assembly.superseded).toBe(false);
    expect(assembly.sha256).toBe(fileSha(f, 'assembly-config'));
    for (const kind of REPLAY_KINDS) {
      const set = inputOf(assembly, kind, 'set');
      expect(set.superseded).toBe(false);
      expect(set.inputs.map((n) => n.key)).toEqual(['s1', 's2']);
      for (const member of set.inputs) {
        expect(member.kind).toBe(kind);
        expect(demoPartsOf(member).map((p) => p.demoFileSha256)).toEqual([h0]);
      }
    }
  });

  it('case 3: a demo file re-recorded without the block leaves the manifest and the trace without provenance', async () => {
    const f = await buildFixtureProject(tmp.path, { provenance: PROVENANCE });
    expect(traceOfFinalVideo(f).provenance).toStrictEqual(PROVENANCE);
    expect(Object.hasOwn(manifestJson(f), 'provenance')).toBe(true);

    const doc = f.demo();
    delete doc.provenance;
    f.writeDemo(doc);
    await f.record('demo-file');

    expect(Object.hasOwn(manifestJson(f), 'provenance')).toBe(false);
    const t = traceOfFinalVideo(f);
    expect(Object.hasOwn(t, 'provenance')).toBe(false);
    expect(t.provenance).toBeUndefined();
  });

  it('case 4: a re-recorded input is superseded, with its old recorded hash and no inputs', async () => {
    const f = await buildFixtureProject(tmp.path, { provenance: PROVENANCE });
    await changeNarrationText(f);
    const n1Old = fileSha(f, 'voice-audio', 'n1');
    const n2 = fileSha(f, 'voice-audio', 'n2');
    const trackOld = fileSha(f, 'narration-track');

    // New bytes for voice-audio:n1, re-recorded: the set narration-track recorded no longer matches.
    f.writeArtifact('voice-audio', 'n1', 'voice-audio n1, regenerated\n');
    await f.record('voice-audio', 'n1');
    const n1New = fileSha(f, 'voice-audio', 'n1');
    expect(n1New).not.toBe(n1Old);

    let track = inputOf(traceOfFinalVideo(f).root, 'narration-track', 'whole');
    expect(track.superseded).toBe(false);
    expect(track.sha256).toBe(trackOld);
    const voices = inputOf(track, 'voice-audio', 'set');
    expect(voices.superseded).toBe(true);
    expect(voices.fingerprint).toBe(
      ownSetFingerprint([
        ['n1', n1Old],
        ['n2', n2],
      ]),
    );
    expect(voices.fingerprint).not.toBe(
      ownSetFingerprint([
        ['n1', n1New],
        ['n2', n2],
      ]),
    );
    expect(voices.inputs).toEqual([]);

    // New bytes for narration-track, re-recorded: final-video's whole input is superseded.
    f.writeArtifact('narration-track', undefined, 'narration-track, regenerated\n');
    await f.record('narration-track');
    const trackNew = fileSha(f, 'narration-track');
    expect(trackNew).not.toBe(trackOld);

    track = inputOf(traceOfFinalVideo(f).root, 'narration-track', 'whole');
    expect(track.superseded).toBe(true);
    expect(track.sha256).toBe(trackOld);
    expect(track.sha256).not.toBe(trackNew);
    expect(track.inputs).toEqual([]);
  });
});
