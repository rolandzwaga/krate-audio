// SC-032's table half and the rules table as data (specs/krate-demo-phase4/spec.md FR-020, FR-046, FR-099; plan
// §3.2.1; tasks.md T009 and correction 3: "a DAG" is read as acyclic, not as index-ordered). Phase 6 closes FR-099
// (specs/krate-demo-phase6/spec.md DS9, FR-053, SC-014; plan PD4, 3.19; tasks.md T026): the replay rows read the
// snapshot's replay-map part and no row carries a narrowedBy member. Phase 22 adds the four published kinds, keyed by
// the publishing preset (specs/krate-demo-phase22/spec.md DS10, FR-048; plan 3.9, PD19; tasks.md T025). Phase 23 adds
// element-areas, a replay kind that a segment may do without (specs/krate-demo-phase23/plan.md 3.7, PD6; tasks.md T032).

import { describe, expect, it } from 'vitest';

import {
  ARTIFACT_KINDS,
  KIND_RULES,
  PART_SOURCES,
  expectedPath,
  isArtifactKind,
  ruleOf,
} from '../../src/project/kinds.ts';
import type { ArtifactKind, KindRule, PartName, RuleInput } from '../../src/project/kinds.ts';

const W = (kind: ArtifactKind): RuleInput => ({ type: 'whole', kind });
const S = (kind: ArtifactKind): RuleInput => ({ type: 'set', kind });
const P = (part: PartName): RuleInput => ({ type: 'part', part });

// Written by hand from plan §3.2.1 (spec FR-020 paths, FR-046 inputs) and Phase 6 DS9, never from the code under test.
const replayInputs = [P('segment-replay'), P('replay-map'), W('plugin-build')];
/** Phase 22 plan 3.9: the one input list of the four published kinds. */
const publishedInputs = [
  P('titles'),
  P('timeline'),
  P('narration'),
  S('execution-log'),
  S('screen-recording'),
  S('plugin-audio'),
  W('narration-track'),
];
const HAND_TABLE: readonly KindRule[] = [
  { kind: 'demo-file', keyedBy: null, pathTemplate: 'demo.json', inputs: [], replay: false },
  {
    kind: 'plugin-metadata',
    keyedBy: null,
    pathTemplate: 'metadata/plugin-metadata.json',
    inputs: [W('plugin-build')],
    replay: false,
  },
  { kind: 'plugin-build', keyedBy: null, pathTemplate: 'metadata/plugin-build.json', inputs: [], replay: false },
  {
    kind: 'validation-report',
    keyedBy: null,
    pathTemplate: 'validation/validation-report.json',
    inputs: [W('demo-file'), W('plugin-metadata'), W('plugin-build')],
    replay: false,
  },
  {
    kind: 'execution-log',
    keyedBy: 'demo-segment',
    pathTemplate: 'execution/segments/<key>/execution-log.json',
    inputs: replayInputs,
    replay: true,
  },
  {
    kind: 'screen-recording',
    keyedBy: 'demo-segment',
    pathTemplate: 'media/segments/<key>/screen-recording.mkv',
    inputs: replayInputs,
    replay: true,
  },
  {
    kind: 'plugin-audio',
    keyedBy: 'demo-segment',
    pathTemplate: 'media/segments/<key>/plugin-audio.wav',
    inputs: replayInputs,
    replay: true,
  },
  {
    kind: 'element-areas',
    keyedBy: 'demo-segment',
    pathTemplate: 'execution/segments/<key>/element-areas.json',
    inputs: replayInputs,
    replay: true,
    optional: true,
  },
  {
    kind: 'voice-audio',
    keyedBy: 'narration-segment',
    pathTemplate: 'voice/<key>.wav',
    inputs: [P('narration-text')],
    replay: false,
  },
  {
    kind: 'narration-track',
    keyedBy: null,
    pathTemplate: 'media/narration.wav',
    inputs: [S('voice-audio'), P('narration'), P('timeline'), S('execution-log')],
    replay: false,
  },
  {
    kind: 'subtitles',
    keyedBy: null,
    pathTemplate: 'media/subtitles.srt',
    inputs: [P('narration'), P('timeline'), W('narration-track')],
    replay: false,
  },
  {
    kind: 'assembly-config',
    keyedBy: null,
    pathTemplate: 'render/assembly.json',
    inputs: [
      P('titles'),
      P('timeline'),
      S('execution-log'),
      S('screen-recording'),
      S('plugin-audio'),
      W('narration-track'),
      W('subtitles'),
    ],
    replay: false,
  },
  {
    kind: 'final-video',
    keyedBy: null,
    pathTemplate: 'render/final-demo.mp4',
    inputs: [W('assembly-config'), S('screen-recording'), S('plugin-audio'), W('narration-track'), W('subtitles')],
    replay: false,
  },
  {
    kind: 'published-assembly',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/assembly.json',
    inputs: publishedInputs,
    replay: false,
  },
  {
    kind: 'published-subtitles',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/subtitles.srt',
    inputs: publishedInputs,
    replay: false,
  },
  {
    kind: 'published-thumbnail',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/thumbnail.jpg',
    inputs: publishedInputs,
    replay: false,
  },
  {
    kind: 'published-video',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/video.mp4',
    inputs: publishedInputs,
    replay: false,
  },
];

const HAND_PATHS: Readonly<Record<ArtifactKind, string>> = {
  'demo-file': 'demo.json',
  'plugin-metadata': 'metadata/plugin-metadata.json',
  'plugin-build': 'metadata/plugin-build.json',
  'validation-report': 'validation/validation-report.json',
  'execution-log': 'execution/segments/s1/execution-log.json',
  'screen-recording': 'media/segments/s1/screen-recording.mkv',
  'plugin-audio': 'media/segments/s1/plugin-audio.wav',
  'element-areas': 'execution/segments/s1/element-areas.json',
  'voice-audio': 'voice/s1.wav',
  'narration-track': 'media/narration.wav',
  subtitles: 'media/subtitles.srt',
  'assembly-config': 'render/assembly.json',
  'final-video': 'render/final-demo.mp4',
  'published-assembly': 'publish/s1/assembly.json',
  'published-subtitles': 'publish/s1/subtitles.srt',
  'published-thumbnail': 'publish/s1/thumbnail.jpg',
  'published-video': 'publish/s1/video.mp4',
};

const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio', 'element-areas'];
const PUBLISHED_KINDS: readonly string[] = [
  'published-assembly', 'published-subtitles', 'published-thumbnail', 'published-video',
];
/** Each part and the kind whose file backs it (Phase 6 PD4), written by hand. */
const PART_SOURCE: Readonly<Record<string, ArtifactKind>> = {
  'segment-replay': 'demo-file',
  'narration-text': 'demo-file',
  narration: 'demo-file',
  titles: 'demo-file',
  timeline: 'demo-file',
  'replay-map': 'plugin-metadata',
};

describe('SC-032 narrowed metadata input (Phase 6 SC-014)', () => {
  it('the replay rows read [part segment-replay, part replay-map, whole plugin-build]; no narrowedBy', () => {
    for (const row of KIND_RULES) {
      expect(Object.hasOwn(row, 'narrowedBy'), `${row.kind} has a narrowedBy member`).toBe(false);
      if (REPLAY_KINDS.includes(row.kind)) expect(row.inputs).toStrictEqual(replayInputs);
      else expect(row.inputs).not.toContainEqual({ type: 'part', part: 'replay-map' });
    }
    expect(KIND_RULES.filter((r) => r.replay).map((r) => r.kind)).toEqual(REPLAY_KINDS);
  });

  it('PART_SOURCES: replay-map is the one plugin-metadata part, unkeyed', () => {
    expect(PART_SOURCES).toStrictEqual({
      'segment-replay': { source: 'demo-file', keyed: true },
      'narration-text': { source: 'demo-file', keyed: true },
      narration: { source: 'demo-file', keyed: false },
      titles: { source: 'demo-file', keyed: false },
      timeline: { source: 'demo-file', keyed: false },
      'replay-map': { source: 'plugin-metadata', keyed: false },
    });
  });

  it('the rows equal the hand-written table, in ARTIFACT_KINDS order', () => {
    expect(KIND_RULES.map((r) => r.kind)).toEqual([...ARTIFACT_KINDS]);
    expect(KIND_RULES).toStrictEqual(HAND_TABLE);
  });

  it('element-areas is the one optional kind, right after plugin-audio (Phase 23 PD6)', () => {
    expect(KIND_RULES.filter((r) => r.optional === true).map((r) => r.kind)).toEqual(['element-areas']);
    expect(ARTIFACT_KINDS.indexOf('element-areas')).toBe(ARTIFACT_KINDS.indexOf('plugin-audio') + 1);
  });

  it('no published kind is an input of any row, so the four become stale together (Phase 22 PD19)', () => {
    expect(KIND_RULES.filter((r) => r.keyedBy === 'publishing-preset').map((r) => r.kind)).toEqual(PUBLISHED_KINDS);
    for (const row of KIND_RULES) {
      for (const input of row.inputs) {
        if (input.type !== 'part') expect(PUBLISHED_KINDS, `${row.kind} names ${input.kind}`).not.toContain(input.kind);
      }
    }
  });

  it('the table is acyclic and every input is well formed', () => {
    const byKind = new Map(KIND_RULES.map((r) => [r.kind, r]));
    const deps = new Map<ArtifactKind, ArtifactKind[]>();
    for (const row of KIND_RULES) {
      const named: ArtifactKind[] = [];
      for (const input of row.inputs) {
        if (input.type === 'part') {
          const source = PART_SOURCE[input.part];
          expect(source, `${row.kind} names part ${input.part}`).toBeDefined();
          if (source !== undefined) named.push(source);
          continue;
        }
        const target = byKind.get(input.kind);
        expect(target, `${row.kind} names ${input.kind}`).toBeDefined();
        if (input.type === 'set') expect(target?.keyedBy, `set ${input.kind}`).not.toBeNull();
        else expect(target?.keyedBy, `whole ${input.kind}`).toBeNull();
        named.push(input.kind);
      }
      deps.set(row.kind, named);
    }

    // Kahn's algorithm: a topological order exists exactly when the graph has no cycle.
    const done = new Set<ArtifactKind>();
    let progressed = true;
    while (progressed) {
      progressed = false;
      for (const [kind, named] of deps) {
        if (!done.has(kind) && named.every((d) => done.has(d))) {
          done.add(kind);
          progressed = true;
        }
      }
    }
    expect([...done].sort()).toEqual([...ARTIFACT_KINDS].sort());
  });

  it('ruleOf returns each kind its own row', () => {
    for (const kind of ARTIFACT_KINDS) expect(ruleOf(kind).kind).toBe(kind);
  });
});

describe('kinds', () => {
  it('expectedPath gives the FR-020 path with the key substituted', () => {
    for (const kind of ARTIFACT_KINDS) {
      const keyed = [...REPLAY_KINDS, 'voice-audio', ...PUBLISHED_KINDS].includes(kind);
      expect(expectedPath(kind, keyed ? 's1' : undefined)).toBe(HAND_PATHS[kind]);
    }
  });

  it('expectedPath throws for a keyed kind without a key', () => {
    expect(() => expectedPath('screen-recording', undefined)).toThrow(Error);
    expect(() => expectedPath('published-video', undefined)).toThrow(Error);
  });

  it('isArtifactKind knows the kinds and nothing else', () => {
    for (const kind of ARTIFACT_KINDS) expect(isArtifactKind(kind)).toBe(true);
    expect(isArtifactKind('parsed-documentation')).toBe(false);
    expect(isArtifactKind('approved-plan')).toBe(false);
    expect(isArtifactKind('Demo-File')).toBe(false);
  });
});
