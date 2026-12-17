// The artifact kinds and the rules table (plan §3.2.1; FR-020 paths, FR-046 inputs, FR-099, FR-100).

export const ARTIFACT_KINDS = [
  'demo-file', 'plugin-metadata', 'plugin-build', 'validation-report', 'execution-log', 'screen-recording',
  'plugin-audio', 'voice-audio', 'narration-track', 'subtitles', 'assembly-config', 'final-video',
] as const;
export type ArtifactKind = (typeof ARTIFACT_KINDS)[number];

export type KeyDomain = 'demo-segment' | 'narration-segment';
export type PartName = 'segment-replay' | 'narration-text' | 'narration' | 'titles' | 'timeline';

export type RuleInput =
  | { readonly type: 'whole'; readonly kind: ArtifactKind } // an unkeyed kind's one entry
  | { readonly type: 'set'; readonly kind: ArtifactKind } // every entry of a keyed kind
  | { readonly type: 'part'; readonly part: PartName }; // keyed parts take the entry's own key

export interface KindRule {
  readonly kind: ArtifactKind;
  readonly keyedBy: KeyDomain | null;
  readonly pathTemplate: string; // '<key>' is replaced by the entry's key
  readonly inputs: readonly RuleInput[]; // FR-046 order: the order of first-problem search (FR-049)
  readonly replay: boolean; // gated by a current validation report (FR-100)
  readonly narrowedBy: 'phase-6' | null; // FR-099: provisional whole-snapshot input, Phase 6 narrows it
}

const whole = (kind: ArtifactKind): RuleInput => ({ type: 'whole', kind });
const set = (kind: ArtifactKind): RuleInput => ({ type: 'set', kind });
const part = (name: PartName): RuleInput => ({ type: 'part', part: name });

// The three replay rows take the whole plugin-metadata snapshot provisionally; Phase 6 narrows it (FR-099).
const REPLAY_INPUTS: readonly RuleInput[] = [part('segment-replay'), whole('plugin-metadata'), whole('plugin-build')];

/** One row per kind, in ARTIFACT_KINDS order: FR-020's paths and FR-046's inputs as data. */
export const KIND_RULES: readonly KindRule[] = [
  { kind: 'demo-file', keyedBy: null, pathTemplate: 'demo.json', inputs: [], replay: false, narrowedBy: null },
  {
    kind: 'plugin-metadata',
    keyedBy: null,
    pathTemplate: 'metadata/plugin-metadata.json',
    inputs: [whole('plugin-build')],
    replay: false,
    narrowedBy: null,
  },
  {
    kind: 'plugin-build',
    keyedBy: null,
    pathTemplate: 'metadata/plugin-build.json',
    inputs: [],
    replay: false,
    narrowedBy: null,
  },
  {
    kind: 'validation-report',
    keyedBy: null,
    pathTemplate: 'validation/validation-report.json',
    inputs: [whole('demo-file'), whole('plugin-metadata'), whole('plugin-build')],
    replay: false,
    narrowedBy: null,
  },
  {
    kind: 'execution-log',
    keyedBy: 'demo-segment',
    pathTemplate: 'execution/segments/<key>/execution-log.json',
    inputs: REPLAY_INPUTS,
    replay: true,
    narrowedBy: 'phase-6',
  },
  {
    kind: 'screen-recording',
    keyedBy: 'demo-segment',
    pathTemplate: 'media/segments/<key>/screen-recording.mkv',
    inputs: REPLAY_INPUTS,
    replay: true,
    narrowedBy: 'phase-6',
  },
  {
    kind: 'plugin-audio',
    keyedBy: 'demo-segment',
    pathTemplate: 'media/segments/<key>/plugin-audio.wav',
    inputs: REPLAY_INPUTS,
    replay: true,
    narrowedBy: 'phase-6',
  },
  {
    kind: 'voice-audio',
    keyedBy: 'narration-segment',
    pathTemplate: 'voice/<key>.wav',
    inputs: [part('narration-text')],
    replay: false,
    narrowedBy: null,
  },
  {
    kind: 'narration-track',
    keyedBy: null,
    pathTemplate: 'media/narration.wav',
    inputs: [set('voice-audio'), part('narration'), part('timeline'), set('execution-log')],
    replay: false,
    narrowedBy: null,
  },
  {
    kind: 'subtitles',
    keyedBy: null,
    pathTemplate: 'media/subtitles.srt',
    inputs: [part('narration'), part('timeline'), whole('narration-track')],
    replay: false,
    narrowedBy: null,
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
    narrowedBy: null,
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
    narrowedBy: null,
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
