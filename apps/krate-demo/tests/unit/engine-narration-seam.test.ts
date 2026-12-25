// `NarrationImporter` is the only coupling between the engine and narration, and all that Phase 15's compositor needs
// (specs/krate-demo-phase14/spec.md SC-015, FR-026, FR-042, FR-043, FR-049; plan section 7.2 row SC-015; tasks.md T061).
// The `expectTypeOf` lines are checked by `npm run typecheck` (tsc reads tests/).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, describe, expect, expectTypeOf, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo } from '../../src/engine/compile.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import { systemClock } from '../../src/host/clock.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type {
  NarrationFit, NarrationImporter, NarrationProject, Readiness, VoiceTiming,
} from '../../src/narration/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { SegmentHold } from '../../src/validator/timeline.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost } from '../helpers/fake-engine-host.ts';
import { fixtureImporter } from '../helpers/fixture-importer.ts';
import { runtimeImportGraph, runtimeSpecifiers } from '../helpers/import-graph.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import { stripComments } from '../helpers/strip-comments.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));
const NARRATION_INDEX = path.join(PACKAGE_DIR, 'src', 'narration', 'index.ts');

// ---- The engine applies what the importer says ---------------------------------------------------------------------------

describe('SC-015: the engine takes its holds from the interface', () => {
  const temp = useTempDir('krate-demo-p14-seam-');
  useEngineHarness();
  let host: FakeEngineHost | undefined;

  afterEach(async () => {
    for (const s of host?.sessions ?? []) if (!s.exited) s.process.exitWith(1, null);
    host = undefined;
    await settleEngine();
  });

  it("a fixture importer's holds are applied exactly", async () => {
    // The project has no voice file, and by the live rule a voice of 1000 ms needs no hold: these can only come from the
    // fixture.
    const holds = new Map<string, readonly SegmentHold[]>([
      ['first', [{ actionIndex: 1, holdMs: 700 }, { actionIndex: 2, holdMs: 41 }, { actionIndex: null, holdMs: 1234 }]],
      ['second', [{ actionIndex: null, holdMs: 900 }]],
    ]);
    const voices = new Map(['first', 'second'].map((id, i): [string, VoiceTiming] => [id, {
      narrationSegmentId: `${id}_voice`, demoSegmentId: id, state: 'current', sha256: String(i + 1).repeat(64), durationMs: 1000,
    }]));
    const importer = fixtureImporter({ voices, holds });
    const project = await buildNarrationProject(temp.path, [
      { id: 'first', voice: { state: 'missing' }, recording: false, actions: [
        { type: 'wait', durationMs: 2500 }, { type: 'capture_marker', marker: 'mid' }, { type: 'wait', durationMs: 500 },
        { type: 'midi', action: 'play_note', note: 36, velocity: 100, durationMs: 300 }, { type: 'wait', durationMs: 2500 },
      ] },
      { id: 'second', voice: { state: 'missing' }, recording: false },
      { id: 'third', voice: { state: 'missing' }, recording: false },
    ]);

    const fake = fakeEngineHost({ clock: systemClock });
    host = fake;
    const compiled: CompiledDemo[] = [];
    const engine = createExecutionEngine({
      openHost: fake.openHost, clock: systemClock, createNarration: () => importer,
      createCapture: () => scriptedCapture({}, { clock: systemClock }),
      compile: async (validated, options) => {
        const result = await compile(validated, options);
        compiled.push(result);
        return result;
      },
    });
    const result = await driveEngine(engine.run({ projectDir: project.dir, hostExe: project.hostExe, mode: 'full',
      dryRun: false, env: project.env, commandLine: ['krate-demo', 'run', project.dir] }));
    if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}`);
    expect(result.exitCode).toBe(0);
    expect(result.record.segments.map((s) => [s.id, s.outcome]))
      .toEqual([['first', 'completed'], ['second', 'completed'], ['third', 'completed']]);
    expect(importer.voiceTimingsCalls).toBe(1);

    // The compiled schedule: 5500 + 1975 ms, 5000 + 900 ms, and the file's own 5000 ms.
    expect(compiled.at(-1)?.segments.map((s) => [s.id, s.durationMs, s.holds])).toEqual([
      ['first', 7475, holds.get('first')], ['second', 5900, holds.get('second')], ['third', 5000, undefined]]);

    // The logs: the importer's answer as it gave it, and the times that follow from it.
    const logOf = (id: string): ExecutionLog => readExecutionLog(
      fs.readFileSync(path.join(project.dir, ...expectedPath('execution-log', id).split('/')), 'utf8'));
    const [first, second, third] = [logOf('first'), logOf('second'), logOf('third')];
    const end = { actionIndex: null, marker: null };
    expect(first.narrationTiming).toEqual({ narrationSegmentId: 'first_voice', voiceState: 'current',
      voiceSha256: '1'.repeat(64), voiceDurationMs: 1000, source: 'voice',
      holdPoints: [{ actionIndex: 1, marker: 'mid' }, { actionIndex: 2, marker: null }, end], holds: holds.get('first') });
    expect(second.narrationTiming).toEqual({ narrationSegmentId: 'second_voice', voiceState: 'current',
      voiceSha256: '2'.repeat(64), voiceDurationMs: 1000, source: 'voice', holdPoints: [end], holds: holds.get('second') });
    expect(third.narrationTiming).toEqual({ narrationSegmentId: 'third_voice', voiceState: 'missing', source: 'file',
      reason: 'no_current_voice', holdPoints: [end], holds: [] });
    expect(first.actions.map((a) => [a.cursorMs, a.sample])).toEqual(
      [0, 2500, 2500 + 700, 3000 + 741, 3000 + 741].map((ms) => [ms, ms * 48]));
    expect([first, second, third].map(({ capture }) =>
      (capture?.content?.endSample ?? 0) - (capture?.content?.startSample ?? 0))).toEqual([7475 * 48, 5900 * 48, 5000 * 48]);

    // What the host got.
    const start = first.take?.contentStartSample ?? Number.NaN;
    const notes = (fake.sessions[0]?.uploads ?? []).flatMap((u) => u.entries
      .filter((e) => e.kind === 'noteOn' || e.kind === 'noteOff')
      .map((e) => [e.kind, Number(u.baseSample) + Number(e.sample) - start]));
    expect(notes).toEqual([['noteOn', 3741 * 48], ['noteOff', 4041 * 48]]);
  });
});

// ---- A consumer of the results -------------------------------------------------------------------------------------------

interface CompositorView {
  readonly durationMs: number;
  /** Segments and gaps in time order: the start and the length on the final timeline. */
  readonly picture: readonly (readonly [name: string, startMs: number, lengthMs: number])[];
  readonly freezes: readonly (readonly [segmentId: string, atContentMs: number, holdMs: number])[];
  readonly subtitles: readonly (readonly [narrationSegmentId: string, startMs: number, endMs: number])[];
  readonly voiceFiles: readonly string[];
  readonly previewAllowed: boolean;
  readonly exportRefusals: readonly string[];
}

/** Stands in for Phase 15's compositor: it knows the types of src/narration/index.ts and nothing else of narration. */
async function compositorView(importer: NarrationImporter, project: NarrationProject): Promise<CompositorView> {
  const { previewAllowed, exportRefusals }: Readiness = await importer.readiness(project);
  const { items, durationMs }: NarrationFit = await importer.fit(project);
  const segments = items.flatMap((i) => (i.kind === 'segment' ? [i] : []));
  return {
    durationMs,
    picture: items.map((i) => (i.kind === 'gap' ? [`after ${i.afterSegmentId}`, i.startMs, i.lengthMs] as const
      : [i.segmentId, i.startMs, i.holds.reduce((ms, h) => ms + h.holdMs, i.contentMs)] as const)),
    freezes: segments.flatMap((s) => s.holds.map((h) => [s.segmentId, h.atContentMs, h.holdMs] as const)),
    subtitles: segments.map(({ narration: n }) => [n.narrationSegmentId, n.startMs, n.endMs] as const),
    voiceFiles: segments.flatMap(({ narration: n }) => (n.voicePath === null ? [] : [n.voicePath])),
    previewAllowed, exportRefusals,
  };
}

describe('SC-015: a consumer of the interface', () => {
  const temp = useTempDir('krate-demo-p14-consumer-');

  it('a consumer of the types reads fit and readiness', async () => {
    // first: 7700 + 300 ms in 5000 ms of content and a 2000 ms gap, so 1000 ms of freeze. second has no voice.
    const built = await buildNarrationProject(temp.path, [
      { id: 'first', voice: { durationMs: 7700 }, recording: { holds: [] } },
      { id: 'second', startTimeMs: 7000, voice: { state: 'missing' } },
    ]);
    const project = await built.open();
    const importer = createNarrationImporter();
    const view = await compositorView(importer, project);
    // The timeline starts with the demonstration and ends with it: nothing is left for a title or a card (FR-049).
    expect(view).toEqual({
      durationMs: 13_000,
      picture: [['first', 0, 6000], ['after first', 6000, 2000], ['second', 8000, 5000]],
      freezes: [['first', 5000, 1000]],
      subtitles: [['first_voice', 0, 7700], ['second_voice', 8000, 11_000]],
      voiceFiles: [expectedPath('voice-audio', 'first_voice')],
      previewAllowed: true,
      exportRefusals: [
        `segment second: voice file second_voice is missing; run krate-demo import-voice "${built.dir}" --from <dir>`],
    });

    // The results are plain data: a fixture that gives them back from JSON serves the same consumer.
    const copyOf = <T>(value: T): T => JSON.parse(JSON.stringify(value)) as T;
    const [fit, readiness] = [await importer.fit(project), await importer.readiness(project)];
    expect(copyOf(fit)).toEqual(fit);
    expect(copyOf(readiness)).toEqual(readiness);
    const fixture = fixtureImporter({ members: {
      fit: () => Promise.resolve(copyOf(fit)), readiness: () => Promise.resolve(copyOf(readiness)) } });
    expect(await compositorView(fixture, project)).toEqual(view);
  });
});

// ---- The engine's imports ------------------------------------------------------------------------------------------------

const ENGINE_FILES = fs.readdirSync(path.join(PACKAGE_DIR, 'src', 'engine'), { recursive: true, encoding: 'utf8' })
  .filter((name) => name.endsWith('.ts'))
  .map((name) => `src/engine/${name.split(path.sep).join('/')}`)
  .sort();

/** An `import(...)` whose argument is not one quoted text, so that no scan can tell what it loads. */
const COMPUTED_IMPORT = /\bimport\s*\((?!\s*['"][^'"]+['"]\s*\))/g;

/** The value imports from src/narration/ in one module's text, static and dynamic, and every import of unknown target. */
function narrationImports(file: string, text: string): string[] {
  return [
    ...runtimeSpecifiers(text).filter((s) => path.posix.join(path.posix.dirname(file), s).startsWith('src/narration/')),
    ...Array.from(stripComments(text).matchAll(COMPUTED_IMPORT), () => 'computed import'),
  ].map((found) => `${file}: ${found}`);
}

describe('SC-015: the import scan over src/engine/', () => {
  const read = (file: string): string => fs.readFileSync(path.join(PACKAGE_DIR, file), 'utf8');

  it('one value import from narration', () => {
    expect(ENGINE_FILES).toContain('src/engine/run.ts');
    expect(ENGINE_FILES.flatMap((file) => narrationImports(file, read(file))))
      .toEqual(['src/engine/defaults.ts: ../narration/importer.ts']);
  });

  it('it is the lazy one: no engine module loads narration, directly or through another module', () => {
    const narrationOf = (graph: ReadonlySet<string>): string[] => [...graph].filter((f) => f.startsWith('src/narration/'));
    for (const file of ENGINE_FILES) expect(narrationOf(runtimeImportGraph(file, { dynamic: false })), file).toEqual([]);
    expect(narrationOf(runtimeImportGraph('src/engine/defaults.ts'))).toContain('src/narration/importer.ts');
  });

  it("the scan's own cases: it sees a second one", () => {
    const defaults = read('src/engine/defaults.ts');
    const second = (line: string): string[] => narrationImports('src/engine/defaults.ts', `${line}\n${defaults}`);
    for (const line of [
      "import { planLiveHolds } from '../narration/holds.ts';",
      "import {\n  planLiveHolds,\n} from '../narration/holds.ts';",
      "import * as holds from '../narration/holds.ts';",
      "import { type PlannedSegment } from '../narration/holds.ts';", // kept at run time (verbatimModuleSyntax)
      "import '../narration/holds.ts';",
      "export { planLiveHolds } from '../narration/holds.ts';",
      "export * from '../narration/holds.ts';",
      "const holds = await import('../narration/holds.ts');",
      "const holds = await import(\n  '../narration/holds.ts'\n);",
    ]) {
      expect(second(line).sort(), line)
        .toEqual(['src/engine/defaults.ts: ../narration/holds.ts', 'src/engine/defaults.ts: ../narration/importer.ts']);
    }
    for (const line of ['await import(`../narration/holds.ts`);', "await import('../narration/' + name);", 'await import(name);']) {
      expect(second(line), line)
        .toEqual(['src/engine/defaults.ts: ../narration/importer.ts', 'src/engine/defaults.ts: computed import']);
    }
    for (const line of [
      "import type { PlannedSegment } from '../narration/index.ts';",
      "export type { PlannedSegment } from '../narration/index.ts';",
      "// import { planLiveHolds } from '../narration/holds.ts';",
      "import { planNarration } from './narration-plan.ts';",
    ]) {
      expect(second(line), line).toEqual(['src/engine/defaults.ts: ../narration/importer.ts']);
    }
  });
});

// ---- The interface's rules -----------------------------------------------------------------------------------------------

/** Depth countdown, so a recursive type ends the walk. */
type Prev = [never, 0, 1, 2, 3, 4, 5, 6, 7, 8];

/** The names of the members of `T`, at any depth, that can hold a number. */
type NumberNames<T, D extends number = 8> = [D] extends [never] ? never
  : T extends (...args: never[]) => unknown ? never
    : T extends readonly (infer E)[] ? NumberNames<E, Prev[D]>
      : T extends object
        ? { [K in keyof T & string]-?: ([Extract<T[K], number>] extends [never] ? never : K) | NumberNames<T[K], Prev[D]> }[keyof T & string]
        : never;

/** Those that name a title or a card. */
type TitleLengths<T> = Extract<Lowercase<NumberNames<T>>, `${string}title${string}` | `${string}card${string}`>;

describe('SC-015: the interface states and keeps its rules', () => {
  const source = fs.readFileSync(NARRATION_INDEX, 'utf8');

  it('the doc comment states the rules', () => {
    const doc = (/\/\*\*((?:(?!\*\/)[\s\S])*)\*\/\s*export interface NarrationImporter\b/.exec(source)?.[1] ?? '')
      .replace(/^\s*\*/gm, ' ').replace(/\s+/g, ' ').trim();
    for (const rule of [
      // FR-043, the seven adapter aspects as ruling S2 leaves them.
      'Text input is the script `writeScript` exports.',
      'The accepted formats are WAV, FLAC, MP3 and M4A with one or two channels',
      'The length and the metadata of a voice come from the import',
      "The pronunciation dictionary is the plugin's pronunciation list, which the script carries.",
      'No member names a voice, a language, an accent or a speech rate',
      // FR-049, the rule for Phase 15.
      'cover the demonstration only',
      '`fit` and `buildNarrationTrack` take no length for an opening title or a section card.',
      'Phase 15 shifts the picture, the narration, the subtitles and the chapters together by the length of its opening title',
      'draws section titles in a title band of their own',
    ]) {
      expect(doc).toContain(rule);
    }
    // Corrected in Phase 15 (specs/krate-demo-phase15/spec.md FR-067).
    expect(doc).not.toContain('over the picture or inside gaps');
  });

  it('no member names a speaker, a language, an accent or a speech rate', () => {
    const unwanted = /^(?:speaker|language|locale|accent|rate|speed|tempo|pitch)$/i;
    const found = (text: string): string[] => (stripComments(text).match(/[A-Za-z_$][\w$]*/g) ?? [])
      .filter((name) => name.split(/(?=[A-Z])|_/).some((word) => unwanted.test(word)));
    expect(found('interface A { readonly speechRate: number; narration: string; voice_language: string }'))
      .toEqual(['speechRate', 'voice_language']);
    expect(found(source)).toEqual([]);
  });

  it("the types of fit's inputs hold no title or card length", () => {
    expectTypeOf<Parameters<NarrationImporter['fit']>>().toEqualTypeOf<[project: NarrationProject]>();
    expectTypeOf<Parameters<NarrationImporter['buildNarrationTrack']>>()
      .toEqualTypeOf<[project: NarrationProject, fit: NarrationFit]>();
    expectTypeOf<keyof NarrationProject>().toEqualTypeOf<'pm' | 'demo' | 'status'>();
    expectTypeOf<TitleLengths<NarrationProject>>().toEqualTypeOf<never>();
    expectTypeOf<TitleLengths<NarrationFit>>().toEqualTypeOf<never>();

    // The walk's own cases: it reaches the demo file's lengths and the timeline's, and it finds a title's.
    expectTypeOf<'targetDurationMs' | 'startTimeMs' | 'estimatedDurationMs'>().toExtend<NumberNames<NarrationProject>>();
    expectTypeOf<'durationMs' | 'contentMs' | 'holdMs' | 'lengthMs'>().toExtend<NumberNames<NarrationFit>>();
    expectTypeOf<TitleLengths<{ readonly title: string; readonly a: readonly { readonly openingTitleMs?: number }[] }>>()
      .toEqualTypeOf<'openingtitlems'>();
  });
});
