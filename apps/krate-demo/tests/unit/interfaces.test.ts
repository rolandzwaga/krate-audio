// The ten component interfaces: specs/krate-demo-phase4/spec.md FR-007, FR-009, FR-010 and SC-013; plan section 3.10
// and section 7 row "SC-013"; tasks.md T005. The type-level half is checked by `npm run typecheck` (tsc reads tests/).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, expectTypeOf, it } from 'vitest';

import type { AuthoringCatalog, AuthoringPackExporter, CatalogElement } from '../../src/authoring/index.ts';
import type { ExampleFile, fittingExamples } from '../../src/authoring/examples.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import type { PresentationOutput } from '../../src/cli/presentation.ts';
import type { PresentationOperation } from '../../src/cli/presentation-args.ts';
import type { CommandName, ParsedCommand } from '../../src/cli/usage.ts';
import type { ExecutionEngine } from '../../src/engine/index.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { ControllerType } from '../../src/host/midi.ts';
import type { PluginMidi } from '../../src/host/types.ts';
import type { ChangeEntity, ChangeLine } from '../../src/metadata/diff.ts';
import type { MetadataProvider, Snapshot, SnapshotMidi, SnapshotPresentation } from '../../src/metadata/index.ts';
import type { MetadataErrorName } from '../../src/metadata/errors.ts';
import type { snapshotMidi } from '../../src/metadata/midi.ts';
import type { AuthoringView, CoveredElements, Sidecar } from '../../src/metadata/types.ts';
import type { FreezeHold, NarrationImporter, SegmentFacts } from '../../src/narration/index.ts';
import type { PresentationAdapter } from '../../src/presentation/index.ts';
import type { ProjectManager } from '../../src/project/index.ts';
import type { AcceptedPresentationSchema, DemoFileValidator, HighlightModel, PresentationIndex, ViewModel, ViewStep,
  WalkProblem } from '../../src/validator/index.ts';
import type { CatalogIndex, MidiEntry, MidiIndex } from '../../src/validator/catalog.ts';
import type { ControllerClear, controllerFacts, ControllerFact, ControllerMovement, PedalTarget, pedalTargets,
  resolveControllers, soundsUntil } from '../../src/validator/controllers.ts';
import type { ValidatedDemo, ValidationContext } from '../../src/validator/gate.ts';
import type { WalkInput } from '../../src/validator/presentation-walk.ts';
import type { Control, ControllerAction, controlOf, ResolvedController, ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFileAction, EntryState } from '../../src/validator/types.ts';
import type { RenderDeps } from '../../src/assembly/deps.ts';
import type { AssemblyInput, DrawnText, Format, NamedFile, Placement, RenderJob, Size, StaleArtifact, ThumbnailJob,
  ThumbnailPlan, VideoCompositor } from '../../src/assembly/index.ts';
import type { planThumbnail, renderThumbnail } from '../../src/assembly/thumbnail.ts';
import type { PackErrorCode } from '../../src/authoring/errors.ts';

const SRC_DIR = fileURLToPath(new URL('../../src', import.meta.url));

interface Expected {
  readonly dir: string;
  readonly name: string;
  readonly responsibility?: string; // the roadmap component table's wording (Krate-demo-roadmap.md:252-265)
  readonly phase?: string; // the owning phase, as the doc comment names it
}

// The test's own copy of plan section 3.10's table (never read from the code under test).
const NINE: readonly Expected[] = [
  { dir: 'metadata', name: 'MetadataProvider', responsibility: 'supply authoritative parameter and UI / page information', phase: 'Phase 6' },
  { dir: 'validator', name: 'DemoFileValidator', responsibility: 'reject invalid or unsupported instructions', phase: 'Phase 7' },
  { dir: 'engine', name: 'ExecutionEngine', responsibility: 'execute validated actions deterministically', phase: 'Phase 10' },
  { dir: 'host', name: 'HostAdapter', responsibility: 'load the plugin, set parameters, send MIDI, manage state', phase: 'Phase 5' },
  { dir: 'presentation', name: 'PresentationAdapter', responsibility: 'handle visual-only host / plugin presentation actions', phase: 'Phases 5' },
  { dir: 'capture', name: 'CaptureController', responsibility: 'record plugin video and audio', phase: 'Phase 9' },
  { dir: 'narration', name: 'NarrationImporter', responsibility: 'import the supplied voice audio and fit it to the timeline', phase: 'Phase 14' },
  { dir: 'assembly', name: 'VideoCompositor', responsibility: 'synchronise and assemble assets', phase: 'Phase 15' },
  { dir: 'authoring', name: 'AuthoringPackExporter', responsibility: "give the file's author the format specification and the valid names", phase: 'Phase 8' },
];

const TEN: readonly Expected[] = [...NINE, { dir: 'project', name: 'ProjectManager' }];

function readEntry(dir: string): string {
  return fs.readFileSync(path.join(SRC_DIR, dir, 'index.ts'), 'utf8');
}

/** The doc comment directly above `export interface <name>`, its `*` margins removed and whitespace collapsed. */
function docCommentOf(text: string, name: string): string | undefined {
  const match = new RegExp(String.raw`\/\*\*([\s\S]*?)\*\/\s*export interface ` + name + String.raw`\b`).exec(text);
  const body = match?.[1];
  if (body === undefined) return undefined;
  return body.replace(/^\s*\*/gm, ' ').replace(/\s+/g, ' ').trim();
}

describe('SC-013 interfaces', () => {
  it.each(TEN.map((e) => [e.name, e.dir] as const))('each interface is exported from its entry module: %s in src/%s', (name, dir) => {
    expect(readEntry(dir)).toMatch(new RegExp(String.raw`^export interface ` + name + String.raw`\b`, 'm'));
  });

  it.each(NINE)('the doc comment of $name names its responsibility and its phase', (expected) => {
    const comment = docCommentOf(readEntry(expected.dir), expected.name);
    expect(comment).toBeDefined();
    const lower = (comment ?? '').toLowerCase();
    expect(lower).toContain((expected.responsibility ?? '').toLowerCase());
    expect(comment).toContain(expected.phase ?? '');
    // Phase 6 built the metadata provider and Phase 7 the validator: their comments describe the built component
    // (krate-demo-phase6 tasks.md T002, krate-demo-phase7 tasks.md T002), and Phase 8 the authoring pack exporter
    // (krate-demo-phase8 tasks.md T002), and Phase 9 the capture controller (krate-demo-phase9 tasks.md T002), and
    // Phase 10 builds the engine (krate-demo-phase10 tasks.md T002, correction 4), and Phase 14 the narration importer
    // (krate-demo-phase14 tasks.md T002, correction 2), and Phase 15 the video compositor (krate-demo-phase15 tasks.md
    // T003, correction 13).
    if (!['metadata', 'validator', 'authoring', 'capture', 'engine', 'narration', 'assembly'].includes(expected.dir)) {
      expect(lower).toContain('defines its operations');
    }
  });

  it('the marker-only interfaces have exactly the component member', () => {
    expectTypeOf<keyof MetadataProvider>().toEqualTypeOf<
      'component' | 'generate' | 'readSnapshot' | 'adapterMaps' | 'authoringView' | 'diff' | 'loadPatterns'
    >();
    expectTypeOf<MetadataProvider['component']>().toEqualTypeOf<'metadata'>();
    expectTypeOf<keyof DemoFileValidator>().toEqualTypeOf<'component' | 'validate' | 'renderText' | 'tables'>();
    expectTypeOf<DemoFileValidator['component']>().toEqualTypeOf<'validator'>();
    expectTypeOf<keyof ExecutionEngine>().toEqualTypeOf<
      'component' | 'compile' | 'run' | 'pause' | 'continue' | 'abort' | 'onEvent'
    >();
    expectTypeOf<ExecutionEngine['component']>().toEqualTypeOf<'engine'>();
    expectTypeOf<HostAdapter['component']>().toEqualTypeOf<'host'>();
    expectTypeOf<PresentationAdapter['component']>().toEqualTypeOf<'presentation'>();
    expectTypeOf<keyof CaptureController>().toEqualTypeOf<
      'component' | 'preflight' | 'start' | 'finish' | 'abort' | 'status' | 'onEvent'
    >();
    expectTypeOf<CaptureController['component']>().toEqualTypeOf<'capture'>();
    expectTypeOf<keyof NarrationImporter>().toEqualTypeOf<
      'component' | 'writeScript' | 'importVoice' | 'voiceTimings' | 'planHolds' | 'segmentResult' | 'fit'
      | 'buildNarrationTrack' | 'writeTrackTo' | 'readiness'
    >();
    expectTypeOf<NarrationImporter['component']>().toEqualTypeOf<'narration'>();
    expectTypeOf<keyof VideoCompositor>().toEqualTypeOf<
      'component' | 'build' | 'render' | 'staleArtifacts' | 'planThumbnail' | 'renderThumbnail'
    >();
    expectTypeOf<VideoCompositor['component']>().toEqualTypeOf<'assembly'>();
    expectTypeOf<keyof AuthoringPackExporter>().toEqualTypeOf<'component' | 'buildPack' | 'exportPack'>();
    expectTypeOf<AuthoringPackExporter['component']>().toEqualTypeOf<'authoring'>();
    // ProjectManager is the tenth and the complete one (its members are SC-031's case).
    expectTypeOf<ProjectManager>().not.toBeNever();
  });
});

// The exports later tasks of Phase 12 are written against (specs/krate-demo-phase12/plan.md sections 3.7 to 3.9, 3.14;
// tasks.md rule 7 and T003). The engine's are in engine-api-types.test.ts, the host's in host-api-types.test.ts.
describe('krate-demo-phase12: the frozen presentation signatures', () => {
  it.each([
    ['validator/presentation-state.ts', ['EXPANSION_ACTIONS', 'applyToView', 'coveredBy', 'defaultView', 'highlightsAt', 'indexSchema', 'visibleIn']],
    ['validator/presentation-walk.ts', ['followView', 'walkPresentation']],
    ['metadata/presentation-check.ts', ['presentationProblems']],
    ['cli/presentation.ts', ['presentationCommand']],
    ['cli/presentation-args.ts', ['PRESENTATION_OPERATIONS', 'parsePresentationArgs']],
  ] as const)('the value exports of src/%s', async (file, names) => {
    const module = await import(new URL(`../../src/${file}`, import.meta.url).href) as Record<string, unknown>;
    expect(Object.keys(module).sort()).toEqual([...names]);
  });

  it('the view model, the walk and what the gate binds (section 3.8)', () => {
    expectTypeOf<keyof PresentationIndex>().toEqualTypeOf<
      'byId' | 'ancestors' | 'tabGroup' | 'defaultTabs' | 'defaultExpanded' | 'pageTabs' | 'coveringPanels'
    >();
    expectTypeOf<ViewModel>().toEqualTypeOf<{
      readonly selected: ReadonlySet<string>; readonly expanded: ReadonlyMap<string, boolean>;
    }>();
    expectTypeOf<ViewStep['kind']>().toEqualTypeOf<'select_page' | 'select' | 'expanded' | 'reset'>();
    expectTypeOf<HighlightModel>().toEqualTypeOf<
      ReadonlyMap<string, { readonly startMs: number; readonly durationMs: number | null }>
    >();
    expectTypeOf<keyof WalkInput>().toEqualTypeOf<
      'index' | 'tables' | 'segment' | 'entry' | 'capabilities' | 'maxHighlights'
    >();
    expectTypeOf<WalkProblem['kind']>().toEqualTypeOf<
      'element_unavailable' | 'too_many_highlights' | 'page_without_tab' | 'highlighting_not_offered'
    >();
    expectTypeOf<WalkProblem['at']>().toEqualTypeOf<
      number | { readonly entry: 'pageId' } | { readonly entryPanel: number }
    >();
    expectTypeOf<ValidatedDemo['presentation']>().toEqualTypeOf<{
      readonly schema: AcceptedPresentationSchema; readonly maxHighlights: number | null;
      readonly capabilities: readonly string[];
    } | undefined>();
    expectTypeOf<ValidationContext['presentationCapabilities']>().toEqualTypeOf<unknown>();
    expectTypeOf<keyof EntryState>().toEqualTypeOf<'presetId' | 'parameters' | 'pageId' | 'panels'>();
  });

  it('the snapshot, the catalog and the examples that fit (sections 3.7, 3.9)', () => {
    expectTypeOf<Snapshot['presentation']>().toEqualTypeOf<SnapshotPresentation | undefined>();
    expectTypeOf<keyof SnapshotPresentation>().toEqualTypeOf<'capabilities' | 'schema'>();
    expectTypeOf<'presentation_schema_invalid'>().toExtend<MetadataErrorName>();
    expectTypeOf<AuthoringCatalog['elements']>().toEqualTypeOf<readonly CatalogElement[] | undefined>();
    expectTypeOf<AuthoringCatalog['highlightStyles']>().toEqualTypeOf<readonly string[] | undefined>();
    expectTypeOf<AuthoringCatalog['maxHighlights']>().toEqualTypeOf<number | undefined>();
    expectTypeOf<keyof CatalogElement>().toEqualTypeOf<
      'id' | 'type' | 'name' | 'description' | 'parent' | 'actions' | 'relatedParameters' | 'default' | 'coveredWhileExpanded'
    >();
    expectTypeOf<typeof fittingExamples>().toEqualTypeOf<
      (examples: readonly ExampleFile[], catalog: AuthoringCatalog) => readonly ExampleFile[]
    >();
  });

  it('the covering relation is optional in the sidecar and the authoring view (krate-demo-phase18 plan section 3.1)', () => {
    expectTypeOf<AuthoringView['coveredElements']>().toEqualTypeOf<readonly CoveredElements[] | undefined>();
    expectTypeOf<Sidecar['coveredElements']>().toEqualTypeOf<readonly CoveredElements[] | undefined>();
    expectTypeOf<CatalogElement['coveredWhileExpanded']>().toEqualTypeOf<readonly string[] | undefined>();
  });

  it('the command (section 3.14)', () => {
    expectTypeOf<'presentation'>().toExtend<CommandName>();
    expectTypeOf<PresentationOperation>().toEqualTypeOf<
      'get_presentation_schema' | 'get_presentation_state' | 'get_presentation_capabilities'
      | 'perform_presentation_action' | 'set_presentation_state' | 'wait_for_presentation_operation'
      | 'clear_all_highlights' | 'reset_presentation_state'
    >();
    expectTypeOf<Extract<ParsedCommand, { sub: 'presentation' }>['operation']>().toEqualTypeOf<PresentationOperation>();
    expectTypeOf<keyof PresentationOutput>().toEqualTypeOf<
      'schemaVersion' | 'operation' | 'before' | 'answer' | 'record' | 'timedOut'
    >();
  });
});

// The exports later tasks of Phase 25 are written against (specs/krate-demo-phase25/plan.md sections 3.10 to 3.13;
// tasks.md rule 7 and T005). The engine's are in engine-api-types.test.ts, the host's in host-api-types.test.ts.
describe('krate-demo-phase25: the frozen controller signatures', () => {
  it.each([
    ['metadata/midi.ts', ['snapshotMidi']],
    ['validator/controllers.ts', ['controllerFacts', 'pedalTargets', 'resolveControllers', 'soundsUntil']],
  ] as const)('the value exports of src/%s', async (file, names) => {
    const module = await import(new URL(`../../src/${file}`, import.meta.url).href) as Record<string, unknown>;
    expect(Object.keys(module).sort()).toEqual([...names]);
  });

  it('the snapshot member, without a ParamID (section 4.4)', () => {
    expectTypeOf<Snapshot['midi']>().toEqualTypeOf<SnapshotMidi | undefined>();
    expectTypeOf<SnapshotMidi>().toEqualTypeOf<{
      readonly controllers: readonly {
        readonly type: ControllerType; readonly controller?: number; readonly name: string;
        readonly channels: readonly number[]; readonly default: number; readonly target: number;
        readonly parameterId?: string;
      }[];
      readonly programs: readonly {
        readonly channels: readonly number[]; readonly count: number; readonly parameterId?: string;
      }[];
    }>();
    expectTypeOf<typeof snapshotMidi>().toEqualTypeOf<
      (midi: PluginMidi, titleOf: ReadonlyMap<number, string>, semanticIdOf: ReadonlyMap<number, string>) => SnapshotMidi
    >();
  });

  it('the catalog index (section 3.10)', () => {
    expectTypeOf<CatalogIndex['midi']>().toEqualTypeOf<MidiIndex>();
    expectTypeOf<keyof MidiIndex>().toEqualTypeOf<'known' | 'controllers' | 'programs' | 'controllerAt' | 'programsAt'>();
    expectTypeOf<MidiIndex['controllerAt']>().toEqualTypeOf<
      (type: ControllerType, controller: number | undefined, channel: number) => MidiEntry | undefined
    >();
    expectTypeOf<MidiIndex['programsAt']>().toEqualTypeOf<
      (channel: number) => MidiIndex['programs'][number] | undefined
    >();
    expectTypeOf<keyof MidiEntry>().toEqualTypeOf<
      'type' | 'controller' | 'name' | 'channels' | 'default' | 'target' | 'parameterId'
    >();
  });

  it('the resolved movements and the pedal (sections 3.11, 3.12)', () => {
    expectTypeOf<ResolvedSegment['controllers']>().toEqualTypeOf<readonly ResolvedController[]>();
    expectTypeOf<ResolvedSegment['clears'][number]['kind']>().toEqualTypeOf<
      'load_preset' | 'non_automatable_set' | 'program_change'
    >();
    expectTypeOf<keyof ResolvedController>().toEqualTypeOf<
      'path' | 'target' | 'type' | 'controller' | 'channel' | 'startMs' | 'endMs' | 'from' | 'to' | 'defaultNumber' | 'name'
    >();
    expectTypeOf<keyof ControllerMovement>().toEqualTypeOf<
      'path' | 'actionIndex' | 'eventIndex' | 'channel' | 'startMs' | 'endMs' | 'to' | 'entry'
    >();
    expectTypeOf<PedalTarget['end']>().toEqualTypeOf<
      { readonly state: 'up' | 'down' } | { readonly state: 'lifted_in_group'; readonly atMs: number }
    >();
    expectTypeOf<ControllerFact['kind']>().toEqualTypeOf<
      'pedal_down_at_end' | 'away_at_end' | 'past_end' | 'overlap' | 'ramp_at_clear' | 'away_at_clear'
    >();
    expectTypeOf<typeof resolveControllers>().toEqualTypeOf<
      (movements: readonly ControllerMovement[], clears: readonly ControllerClear[]) => readonly ResolvedController[]
    >();
    expectTypeOf<typeof pedalTargets>().toEqualTypeOf<
      (controllers: readonly ResolvedController[], midi: MidiIndex) => readonly PedalTarget[]
    >();
    expectTypeOf<typeof soundsUntil>().toEqualTypeOf<
      (noteOffMs: number, channel: number, releaseMs: number, segmentEndMs: number, pedals: readonly PedalTarget[]) => number
    >();
    expectTypeOf<typeof controllerFacts>().toEqualTypeOf<
      (controllers: readonly ResolvedController[], pedals: readonly PedalTarget[], clears: readonly ControllerClear[],
        segmentEndMs: number) => readonly ControllerFact[]
    >();
  });
});

// The types later tasks of Phase 22 are written against (specs/krate-demo-phase22/plan.md sections 3.3, 3.4, 3.7 to 3.9;
// tasks.md T023 and correction 9). `Pick` also compares that a member is optional and readonly.
describe('krate-demo-phase22: the frozen entry types', () => {
  it('the narration wait (section 3.3)', () => {
    expectTypeOf<Pick<SegmentFacts, 'narrationWait'>>().toEqualTypeOf<{
      readonly narrationWait?: { readonly actionIndex: number; readonly endMs: number; readonly isLastAction: boolean };
    }>();
    expectTypeOf<Pick<FreezeHold, 'place'>>().toEqualTypeOf<{ readonly place?: 'narration_wait' }>();
  });

  it('the change list and the pack error (section 3.4, tasks.md T023)', () => {
    expectTypeOf<'value'>().toExtend<ChangeEntity>();
    expectTypeOf<Pick<ChangeLine, 'name'>>().toEqualTypeOf<{ readonly name?: string }>();
    expectTypeOf<'E_CHANGES_FROM'>().toExtend<PackErrorCode>();
  });

  it('the published format and its stale artifacts (sections 3.7, 3.9)', () => {
    expectTypeOf<Pick<Format, 'editList'>>().toEqualTypeOf<{ readonly editList?: false }>();
    expectTypeOf<Pick<AssemblyInput, 'publishing'>>().toEqualTypeOf<{
      readonly publishing?: { readonly audioBitRate: number };
    }>();
    expectTypeOf<Pick<StaleArtifact, 'key'>>().toEqualTypeOf<{ readonly key?: string }>();
    expectTypeOf<StaleArtifact['kind']>().toEqualTypeOf<
      'subtitles' | 'assembly-config' | 'final-video'
      | 'published-assembly' | 'published-subtitles' | 'published-thumbnail' | 'published-video'
    >();
  });

  it('the thumbnail (section 3.8)', () => {
    expectTypeOf<ThumbnailPlan>().toEqualTypeOf<{
      readonly source: NamedFile; readonly sourceFrameRate: number; readonly sourceFrame: number; readonly canvas: Size;
      readonly placement: Placement; readonly title: DrawnText | null; readonly background: string; readonly font: string;
    }>();
    expectTypeOf<keyof ThumbnailJob>().toEqualTypeOf<Exclude<keyof RenderJob, 'assemblyPath' | 'onProgress'> | 'plan'>();
    expectTypeOf<ThumbnailJob['plan']>().toEqualTypeOf<ThumbnailPlan>();
    expectTypeOf<typeof planThumbnail>().toEqualTypeOf<(input: AssemblyInput) => ThumbnailPlan>();
    expectTypeOf<typeof renderThumbnail>().toEqualTypeOf<(job: ThumbnailJob, deps: RenderDeps) => Promise<void>>();
    expectTypeOf<VideoCompositor['planThumbnail']>().toEqualTypeOf<(input: AssemblyInput) => ThumbnailPlan>();
    expectTypeOf<VideoCompositor['renderThumbnail']>().toEqualTypeOf<(job: ThumbnailJob) => Promise<void>>();
  });

  it('the mapping of an action to a controller (tasks.md correction 9)', () => {
    expectTypeOf<ControllerAction>().toExtend<DemoFileAction>();
    expectTypeOf<keyof Control>().toEqualTypeOf<'type' | 'controller' | 'to'>();
    expectTypeOf<typeof controlOf>().toEqualTypeOf<(a: ControllerAction) => Control>();
  });
});
