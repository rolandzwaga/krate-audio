// The artifact kinds and the rules table (plan §3.2.1; FR-020 paths, FR-046 inputs, FR-100). Phase 4's FR-099 is
// closed by Phase 6 (specs/krate-demo-phase6/spec.md DS9, FR-053; plan PD4): the replay rows read the snapshot's
// replay-map part. Phase 22 (specs/krate-demo-phase22/spec.md DS10; plan 3.9): the four files of a preset export, keyed
// by the preset. Phase 23 (specs/krate-demo-phase23/plan.md 3.7, PD6): element-areas, which a segment may do without.

export const ARTIFACT_KINDS = [
  'demo-file', 'plugin-metadata', 'plugin-build', 'validation-report', 'execution-log', 'screen-recording',
  'plugin-audio', 'element-areas', 'voice-audio', 'narration-track', 'subtitles', 'assembly-config', 'final-video',
  'published-assembly', 'published-subtitles', 'published-thumbnail', 'published-video',
] as const;
export type ArtifactKind = (typeof ARTIFACT_KINDS)[number];

export type KeyDomain = 'demo-segment' | 'narration-segment' | 'publishing-preset';
export type PartName = 'segment-replay' | 'narration-text' | 'narration' | 'titles' | 'timeline' | 'replay-map';

/**
 * Each part's source kind, and whether the entry's key is appended to it (Phase 6 PD4): the demo-file parts of
 * Phase 4, and the snapshot's replay-map, `{adapter, patterns}` (DS9).
 */
export const PART_SOURCES: Readonly<Record<PartName, { source: 'demo-file' | 'plugin-metadata'; keyed: boolean }>> = {
  'segment-replay': { source: 'demo-file', keyed: true },
  'narration-text': { source: 'demo-file', keyed: true },
  narration: { source: 'demo-file', keyed: false },
  titles: { source: 'demo-file', keyed: false },
  timeline: { source: 'demo-file', keyed: false },
  'replay-map': { source: 'plugin-metadata', keyed: false },
};

export type RuleInput =
  | { readonly type: 'whole'; readonly kind: ArtifactKind } // an unkeyed kind's one entry
  | { readonly type: 'set'; readonly kind: ArtifactKind } // every entry of a keyed kind
  | { readonly type: 'part'; readonly part: PartName }; // a keyed part (PART_SOURCES) takes the entry's own key

export interface KindRule {
  readonly kind: ArtifactKind;
  readonly keyedBy: KeyDomain | null;
  readonly pathTemplate: string; // '<key>' is replaced by the entry's key
  readonly inputs: readonly RuleInput[]; // FR-046 order: the order of first-problem search (FR-049)
  readonly replay: boolean; // gated by a current validation report (FR-100)
  readonly optional?: true; // a key may have no entry: `status` prints no not-recorded line for it
}

const whole = (kind: ArtifactKind): RuleInput => ({ type: 'whole', kind });
const set = (kind: ArtifactKind): RuleInput => ({ type: 'set', kind });
const part = (name: PartName): RuleInput => ({ type: 'part', part: name });

// The four replay rows read their segment's actions, the snapshot's replay-map part (the parameter map, the preset
// map and the pattern events, DS9) and the build; a snapshot change outside that part leaves them current (FR-054).
const REPLAY_INPUTS: readonly RuleInput[] = [part('segment-replay'), part('replay-map'), whole('plugin-build')];

// The four published files are made in one step from the same inputs, and none is an input of another, so they become
// stale together (Phase 22 DS10, PD19).
const PUBLISHED_INPUTS: readonly RuleInput[] = [
  part('titles'),
  part('timeline'),
  part('narration'),
  set('execution-log'),
  set('screen-recording'),
  set('plugin-audio'),
  whole('narration-track'),
];

/** One row per kind, in ARTIFACT_KINDS order: FR-020's paths and FR-046's inputs as data. */
export const KIND_RULES: readonly KindRule[] = [
  { kind: 'demo-file', keyedBy: null, pathTemplate: 'demo.json', inputs: [], replay: false },
  {
    kind: 'plugin-metadata',
    keyedBy: null,
    pathTemplate: 'metadata/plugin-metadata.json',
    inputs: [whole('plugin-build')],
    replay: false,
  },
  {
    kind: 'plugin-build',
    keyedBy: null,
    pathTemplate: 'metadata/plugin-build.json',
    inputs: [],
    replay: false,
  },
  {
    kind: 'validation-report',
    keyedBy: null,
    pathTemplate: 'validation/validation-report.json',
    inputs: [whole('demo-file'), whole('plugin-metadata'), whole('plugin-build')],
    replay: false,
  },
  {
    kind: 'execution-log',
    keyedBy: 'demo-segment',
    pathTemplate: 'execution/segments/<key>/execution-log.json',
    inputs: REPLAY_INPUTS,
    replay: true,
  },
  {
    kind: 'screen-recording',
    keyedBy: 'demo-segment',
    pathTemplate: 'media/segments/<key>/screen-recording.mkv',
    inputs: REPLAY_INPUTS,
    replay: true,
  },
  {
    kind: 'plugin-audio',
    keyedBy: 'demo-segment',
    pathTemplate: 'media/segments/<key>/plugin-audio.wav',
    inputs: REPLAY_INPUTS,
    replay: true,
  },
  {
    kind: 'element-areas',
    keyedBy: 'demo-segment',
    pathTemplate: 'execution/segments/<key>/element-areas.json',
    inputs: REPLAY_INPUTS,
    replay: true,
    optional: true,
  },
  {
    kind: 'voice-audio',
    keyedBy: 'narration-segment',
    pathTemplate: 'voice/<key>.wav',
    inputs: [part('narration-text')],
    replay: false,
  },
  {
    kind: 'narration-track',
    keyedBy: null,
    pathTemplate: 'media/narration.wav',
    inputs: [set('voice-audio'), part('narration'), part('timeline'), set('execution-log')],
    replay: false,
  },
  {
    kind: 'subtitles',
    keyedBy: null,
    pathTemplate: 'media/subtitles.srt',
    inputs: [part('narration'), part('timeline'), whole('narration-track')],
    replay: false,
  },
  {
    kind: 'assembly-config',
    keyedBy: null,
    pathTemplate: 'render/assembly.json',
    inputs: [
      part('titles'),
      part('timeline'),
      set('execution-log'),
      set('screen-recording'),
      set('plugin-audio'),
      whole('narration-track'),
      whole('subtitles'),
    ],
    replay: false,
  },
  {
    kind: 'final-video',
    keyedBy: null,
    pathTemplate: 'render/final-demo.mp4',
    inputs: [
      whole('assembly-config'),
      set('screen-recording'),
      set('plugin-audio'),
      whole('narration-track'),
      whole('subtitles'),
    ],
    replay: false,
  },
  {
    kind: 'published-assembly',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/assembly.json',
    inputs: PUBLISHED_INPUTS,
    replay: false,
  },
  {
    kind: 'published-subtitles',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/subtitles.srt',
    inputs: PUBLISHED_INPUTS,
    replay: false,
  },
  {
    kind: 'published-thumbnail',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/thumbnail.jpg',
    inputs: PUBLISHED_INPUTS,
    replay: false,
  },
  {
    kind: 'published-video',
    keyedBy: 'publishing-preset',
    pathTemplate: 'publish/<key>/video.mp4',
    inputs: PUBLISHED_INPUTS,
    replay: false,
  },
];

export function ruleOf(kind: ArtifactKind): KindRule {
  const rule = KIND_RULES.find((r) => r.kind === kind);
  if (rule === undefined) throw new Error(`no rules-table row for kind ${kind}`);
  return rule;
}

export function isArtifactKind(value: string): value is ArtifactKind {
  return (ARTIFACT_KINDS as readonly string[]).includes(value);
}

/** The kind's FR-020 path with the key substituted. A keyed kind without a key throws: callers check first. */
export function expectedPath(kind: ArtifactKind, key: string | undefined): string {
  const rule = ruleOf(kind);
  if (rule.keyedBy === null) return rule.pathTemplate;
  if (key === undefined) throw new Error(`kind ${kind} is keyed by ${rule.keyedBy} and needs a key`);
  return rule.pathTemplate.replace('<key>', () => key);
}
