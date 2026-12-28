// SC-005, the run (specs/krate-demo-phase23/spec.md FR-033; plan.md section 7.2 row 005; tasks.md T047): the measured place of
// an element is in element-areas.json and nowhere else. `krate-demo run` goes through a whole file on the fake host, with a
// rectangle of four numbers that nothing else in a run has; then every message, every file of the project and every line on
// the console is searched for them. The scripted capture's record says a picture of 3840 x 2160 here, so that the numbers
// can lie above the identifiers and the counters of a short run.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { afterEach, describe, expect, it } from 'vitest';

import type { ElementAreas } from '../../src/assembly/areas.ts';
import type { Area } from '../../src/capture/area.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import type { CaptureRecord } from '../../src/capture/types.ts';
import { runRunCommand } from '../../src/cli/run-command.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import { readRunRecord } from '../../src/engine/jobs.ts';
import type { RunRecord } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { loadProtocolValidators } from '../../src/host/schemas.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeMeasuringFault } from '../helpers/fake-presentation.ts';
import { listTree } from '../helpers/listing.ts';
import { SCRIPTED_VIDEO, scriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p23-no-place-');
useEngineHarness();

const hosts: FakeEngineHost[] = [];
afterEach(async () => {
  for (const host of hosts.splice(0)) for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  await settleEngine();
});

// ---- The search ------------------------------------------------------------------------------------------------------

const PICTURE = { width: 3840, height: 2160 };
/** No multiple of four (a process ID of Windows) or of ten (a time on the test's clock), nor are the two far edges. */
const AREA: Area = { x: 1733, y: 1019, width: 1906, height: 1102 };
const PLACES: readonly number[] = [AREA.x, AREA.y, AREA.width, AREA.height, AREA.x + AREA.width, AREA.y + AREA.height];

/** The hashes and the state bytes: digits in them say nothing. */
const OPAQUE = /[A-Za-z0-9+/=]{40,}/g;

/**
 * The numbers of the rectangle, or of its far edges, that stand in `text`. A digit before or after makes another number, and
 * so does the point of a fraction before it. None of them alone means that no pair of them is there either.
 */
function placesIn(text: string): readonly number[] {
  const readable = text.replaceAll(OPAQUE, '');
  return PLACES.filter((n) => new RegExp(`(?<!\\d|\\d\\.)${String(n)}(?!\\d)`).test(readable));
}

// ---- The run ---------------------------------------------------------------------------------------------------------

type Json = Record<string, unknown>;
const STYLES = ['demo_focus', 'measure_dark', 'measure_light'];
const SCHEMA: PresentationSchemaDocument = {
  ...readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument, highlightStyles: STYLES };
const CAPABILITIES: PresentationCapabilities = {
  ...readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities, highlightStyles: STYLES };
const RUN_CONFIGURATION = { ...TEST_RUN_CONFIGURATION, retries: 0, capture: { videoSize: PICTURE },
  process: { ...TEST_RUN_CONFIGURATION.process, sampleRate: 48_000, blockSize: 480 } };

const CUTOFF = 'filter.cutoff_control';
const SEGMENT = 'intro';
const ACTIONS: readonly Json[] = [{ type: 'wait', durationMs: 300 }, { type: 'select_page', pageId: 'page.filter' },
  { type: 'wait', durationMs: 400 }, { type: 'presentation', action: 'highlight', elementId: CUTOFF },
  { type: 'wait', durationMs: 400 }];

/** The scripted capture whose finished record has `PICTURE` wherever its own has the picture's size. */
function captureOfPicture(): CaptureController {
  const capture = scriptedCapture({}, { clock: systemClock });
  const enlarged = (record: CaptureRecord): CaptureRecord => {
    const own = record.configuration.videoSize;
    return JSON.parse(JSON.stringify(record), (_, value: unknown) => {
      if (typeof value !== 'object' || value === null || !('width' in value) || !('height' in value)) return value;
      return value.width === own.width && value.height === own.height ? { ...value, ...PICTURE } : value;
    }) as CaptureRecord;
  };
  return { ...capture, finish: async (content) => enlarged(await capture.finish(content)) };
}

interface Text { readonly where: string; readonly text: string }
interface Ran {
  readonly exitCode: number;
  readonly record: RunRecord;
  /** Every message between the engine and the host, one per line of the session's protocol log. */
  readonly messages: readonly { readonly dir: 'in' | 'out'; readonly line: string }[];
  readonly console: readonly Text[];
  /** Every file of the project but element-areas.json, by its path: the logs, the run's record and events, the manifest. */
  readonly files: readonly Text[];
  /** The paths of the files named element-areas.json. */
  readonly areaFiles: readonly string[];
  readonly projectDir: string;
}

/** `krate-demo run` over a file of one segment, whose cutoff is measured after its page was selected. */
async function run(fault?: FakeMeasuringFault): Promise<Ran> {
  const snapshot: Snapshot = { ...exampleSnapshot(), presentation: { capabilities: CAPABILITIES, schema: SCHEMA } };
  const project = await buildEngineProject(temp.path,
    { demo: oneSegmentFile(ACTIONS), snapshot, runConfiguration: RUN_CONFIGURATION });
  const host = fakeEngineHost({ clock: systemClock, snapshot,
    presentation: { schema: SCHEMA, areas: { [CUTOFF]: AREA }, measuringFault: () => fault } });
  hosts.push(host);
  const lines: Text[] = [];
  const exitCode = await driveEngine(runRunCommand([project.dir, '--host', project.hostExe], {
    cwd: temp.path, env: project.env,
    stdout: (text) => lines.push({ where: 'stdout', text }), stderr: (text) => lines.push({ where: 'stderr', text }),
    signals: { on: () => undefined, off: () => undefined },
  }, { engine: { openHost: host.openHost, createCapture: captureOfPicture, clock: systemClock,
    frameSource: () => host.frameSource(SCRIPTED_VIDEO),
    neededAreas: () => [{ elementId: CUTOFF, afterAction: 1, shotIndexes: [0] }] } }));

  const all = listTree(project.dir).filter((e) => e.kind === 'file').map((e) => e.path);
  const read = (relative: string): string => fs.readFileSync(path.join(project.dir, relative), 'utf8');
  const only = (name: string): string => {
    const [found, ...others] = all.filter((p) => path.posix.basename(p) === name);
    if (found === undefined || others.length > 0) throw new Error(`not one ${name} in the project: ${all.join(', ')}`);
    return read(found);
  };
  const record = readRunRecord(only('run-record.json'));
  // The random parts of the paths and of the run's name are no numbers that a run writes down.
  const named = ({ where, text }: Text): Text => ({ where, text: [JSON.stringify(JSON.stringify(temp.path)).slice(3, -3),
    JSON.stringify(temp.path).slice(1, -1), temp.path, record.runId].reduce((t, name) => t.replaceAll(name, '<name>'), text) });
  const isAreas = (p: string): boolean => path.posix.basename(p).startsWith('element-areas.json');
  return { exitCode, record, projectDir: project.dir, console: lines.map(named),
    messages: only('protocol.jsonl').trimEnd().split('\n').map((l) => JSON.parse(l) as Ran['messages'][number]),
    files: all.filter((p) => !isAreas(p)).map((p) => named({ where: p, text: read(p) })), areaFiles: all.filter(isAreas) };
}

/** Where a number of the rectangle stands, in the files and on the console. */
const leaksOf = ({ console: lines, files }: Pick<Ran, 'console' | 'files'>): readonly string[] =>
  [...lines, ...files].flatMap(({ where, text }) => placesIn(text).map((n) => `${where}: ${String(n)}`));

/** The measuring ran: a case without it would find nothing and prove nothing. */
function expectMeasured({ messages }: Ran): void {
  const asked = messages.filter((m) => m.dir === 'in').map((m) => m.line);
  for (const style of ['measure_dark', 'measure_light']) {
    expect(asked.filter((line) => line.includes(`"${style}"`)), style).toHaveLength(1);
  }
}

/** The first problem of each message that its schema refuses. */
function problemsOf(messages: Ran['messages']): readonly string[] {
  const validators = loadProtocolValidators();
  const pending = new Map<unknown, string>();
  return messages.flatMap(({ dir, line }) => {
    const message = JSON.parse(line) as { readonly id?: unknown; readonly method?: string };
    const isRequest = dir === 'in';
    if (isRequest && message.method !== undefined) pending.set(message.id, message.method);
    const check = isRequest ? validators.validateRequest(message)
      : validators.validateIncoming(message, message.method === undefined ? pending.get(message.id) : undefined);
    return check.ok ? [] : [`${check.path} ${check.message}: ${line.slice(0, 200)}`];
  });
}

describe('a measured place', () => {
  it('is in element-areas.json, and in no message, log, event, record or console line', async () => {
    const ran = await run();
    expect(ran.exitCode).toBe(0);
    expectMeasured(ran);
    expect(ran.areaFiles).toEqual([expectedPath('element-areas', SEGMENT)]);
    const areas = JSON.parse(fs.readFileSync(path.join(ran.projectDir, expectedPath('element-areas', SEGMENT)), 'utf8')) as ElementAreas;
    expect(areas.recording).toMatchObject(PICTURE);
    expect(areas.areas).toEqual([{ elementId: CUTOFF, afterAction: 1, ...AREA }]);

    // What was searched has the files and the lines that count.
    const searched = ran.files.map((f) => path.posix.basename(f.where));
    expect(searched).toEqual(expect.arrayContaining(['execution-log.json', 'run-record.json', 'run-events.jsonl', 'protocol.jsonl',
      'capture-record.json', 'capture-log.jsonl', 'validation-report.json', 'plugin-metadata.json', 'demo.json']));
    const log = ran.files.find((f) => f.where === expectedPath('execution-log', SEGMENT));
    expect(readExecutionLog(log?.text.replaceAll('<name>', ran.record.runId) ?? '').measuring?.areas).toHaveLength(1);
    expect(ran.console.map((l) => l.where)).toEqual(expect.arrayContaining(['stdout', 'stderr']));

    expect(leaksOf(ran)).toEqual([]);
  });

  it('that cannot be used is in no finding either, nor in what the attempt leaves', async () => {
    const ran = await run('second_spot');
    expectMeasured(ran);
    expect(ran.exitCode).toBe(4);
    // Whether this failure has a finding is for engine-measure-failures.test.ts; one that is there is in the record's file.
    expect(ran.record.segments[0]?.attempts.map((a) => [a.category, a.reason])).toEqual([['capture_failed', 'element_not_measured']]);
    expect(ran.areaFiles).toEqual([]);
    expect(leaksOf(ran)).toEqual([]);
  });

  it('needs no new message: every one is valid by its schema', async () => {
    const ran = await run();
    expectMeasured(ran);
    expect(ran.messages.filter((m) => m.dir === 'out').length).toBeGreaterThan(100);
    expect(problemsOf(ran.messages)).toEqual([]);

    // A place in one of them would be refused.
    const request = ran.messages.find((m) => m.dir === 'in' && m.line.includes('"measure_dark"'));
    if (request === undefined) throw new Error('no request for measure_dark');
    const planted = request.line.replace('"style":"measure_dark"', `"style":"measure_dark","x":${String(AREA.x)}`);
    expect(planted).not.toBe(request.line);
    expect(problemsOf([{ dir: 'in', line: planted }])).toHaveLength(1);
  });
});

describe('the search', () => {
  it('finds a number planted in a file, a message or a console line of a run', async () => {
    const ran = await run();
    expect(leaksOf(ran)).toEqual([]);
    for (const list of ['console', 'files'] as const) {
      for (const [i, { where, text }] of ran[list].entries()) {
        const planted = ran[list].with(i, { where, text: `${text} at ${String(AREA.y)}` });
        expect(leaksOf({ console: ran.console, files: ran.files, [list]: planted })).toEqual([`${where}: ${String(AREA.y)}`]);
      }
    }
  });

  it.each<[string, string, readonly number[]]>([
    ['a member of a document', JSON.stringify({ areas: [{ x: AREA.x }] }), [AREA.x]],
    ['a list', JSON.stringify([AREA.x, AREA.y, AREA.width, AREA.height]), [AREA.x, AREA.y, AREA.width, AREA.height]],
    ['a text in a document', JSON.stringify({ message: `at ${String(AREA.x)},${String(AREA.y)}` }), [AREA.x, AREA.y]],
    ['a size', `${String(AREA.width)}x${String(AREA.height)}px`, [AREA.width, AREA.height]],
    ['a fraction', `${String(AREA.height)}.5`, [AREA.height]],
    ['the far edges', `to (3639, 2121)`, [3639, 2121]],
    ['a longer number', `1${String(AREA.x)} ${String(AREA.x)}0`, []],
    ['the digits after a point', `0.${String(AREA.x)}`, []],
    ['a hash', `${'a'.repeat(30)}${String(AREA.x)}${'b'.repeat(30)}`, []],
  ])('reads %s', (_, text, found) => {
    expect(placesIn(text)).toEqual(found);
  });
});
