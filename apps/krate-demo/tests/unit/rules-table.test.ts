// SC-032's table half and the rules table as data (specs/krate-demo-phase4/spec.md FR-020, FR-046, FR-099; plan
// §3.2.1; tasks.md T009 and correction 3: "a DAG" is read as acyclic, not as index-ordered).

import { describe, expect, it } from 'vitest';

import { ARTIFACT_KINDS, KIND_RULES, expectedPath, isArtifactKind, ruleOf } from '../../src/project/kinds.ts';
import type { ArtifactKind, KindRule, RuleInput } from '../../src/project/kinds.ts';

const W = (kind: ArtifactKind): RuleInput => ({ type: 'whole', kind });
const S = (kind: ArtifactKind): RuleInput => ({ type: 'set', kind });
const P = (part: 'segment-replay' | 'narration-text' | 'narration' | 'titles' | 'timeline'): RuleInput => ({
  type: 'part',
  part,
});

// Written by hand from plan §3.2.1 (spec FR-020 paths, FR-046 inputs), never from the code under test.
const replayInputs = [P('segment-replay'), W('plugin-metadata'), W('plugin-build')];
const HAND_TABLE: readonly Omit<KindRule, 'narrowedBy'>[] = [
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
];

const HAND_PATHS: Readonly<Record<ArtifactKind, string>> = {
  'demo-file': 'demo.json',
  'plugin-metadata': 'metadata/plugin-metadata.json',
  'plugin-build': 'metadata/plugin-build.json',
  'validation-report': 'validation/validation-report.json',
  'execution-log': 'execution/segments/s1/execution-log.json',
  'screen-recording': 'media/segments/s1/screen-recording.mkv',
  'plugin-audio': 'media/segments/s1/plugin-audio.wav',
  'voice-audio': 'voice/s1.wav',
  'narration-track': 'media/narration.wav',
  subtitles: 'media/subtitles.srt',
  'assembly-config': 'render/assembly.json',
  'final-video': 'render/final-demo.mp4',
};

const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'];
const PART_NAMES = ['segment-replay', 'narration-text', 'narration', 'titles', 'timeline'];

describe('SC-032 provisional metadata input', () => {
  it('marks exactly the three replay rows, each with a whole plugin-metadata input', () => {
    const marked = KIND_RULES.filter((r) => r.narrowedBy === 'phase-6');
    expect(marked.map((r) => r.kind)).toEqual(REPLAY_KINDS);
    for (const row of marked) {
      expect(row.inputs).toContainEqual({ type: 'whole', kind: 'plugin-metadata' });
    }
    for (const row of KIND_RULES) {
      if (!REPLAY_KINDS.includes(row.kind)) expect(row.narrowedBy).toBeNull();
    }
  });

  it('the twelve rows equal the hand-written table, in ARTIFACT_KINDS order', () => {
    expect(KIND_RULES.map((r) => r.kind)).toEqual([...ARTIFACT_KINDS]);
    expect(KIND_RULES.map(({ kind, keyedBy, pathTemplate, inputs, replay }) => ({
      kind,
      keyedBy,
      pathTemplate,
      inputs,
      replay,
    }))).toStrictEqual(HAND_TABLE);
  });

  it('the table is acyclic and every input is well formed', () => {
    const byKind = new Map(KIND_RULES.map((r) => [r.kind, r]));
    const deps = new Map<ArtifactKind, ArtifactKind[]>();
    for (const row of KIND_RULES) {
      const named: ArtifactKind[] = [];
      for (const input of row.inputs) {
        if (input.type === 'part') {
          expect(PART_NAMES).toContain(input.part);
          named.push('demo-file');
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
      const keyed = ['execution-log', 'screen-recording', 'plugin-audio', 'voice-audio'].includes(kind);
      expect(expectedPath(kind, keyed ? 's1' : undefined)).toBe(HAND_PATHS[kind]);
    }
  });

  it('expectedPath throws for a keyed kind without a key', () => {
    expect(() => expectedPath('screen-recording', undefined)).toThrow(Error);
  });

  it('isArtifactKind knows the twelve and nothing else', () => {
    for (const kind of ARTIFACT_KINDS) expect(isArtifactKind(kind)).toBe(true);
    expect(isArtifactKind('parsed-documentation')).toBe(false);
    expect(isArtifactKind('approved-plan')).toBe(false);
    expect(isArtifactKind('Demo-File')).toBe(false);
  });
});
