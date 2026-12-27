// SC-033: what the recording is told about the changes that the plugin reported (specs/krate-demo-phase12/spec.md FR-046;
// plan.md section 3.12 "Finish"; tasks.md T072). Every case drives `runSegmentWithRetries` on the fake engine host with the
// scripted plugin (tests/helpers/fake-presentation.ts), the scripted capture and vitest's fake timers. A block is 10 ms, the
// step of the clock, so the loop's sample and the clock agree at every look. A hidden highlight that goes: SC-041
// (specs/krate-demo-phase13/spec.md FR-063); a covered one: SC-007 (specs/krate-demo-phase18/spec.md FR-014).

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import type { TakeContent } from '../../src/capture/types.ts';
import { measureUiChanges, summariseFrames, verifyUiUpdates } from '../../src/capture/verify.ts';
import type { CheckResult } from '../../src/capture/verify.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { frameStream, LAYOUT, TAKE, takeFacts, takeSequence } from '../helpers/capture-frames.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakePresentationScript } from '../helpers/fake-presentation.ts';
import type { AttemptScript } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-visible-');
const track = useEngineHarness();

const EXAMPLE = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
/** The example synth with a second nested tab and a panel on the filter page, both hidden while the main page shows. */
const SCHEMA: PresentationSchemaDocument = { ...EXAMPLE, elements: [...EXAMPLE.elements,
  { id: 'main.env_tab', type: 'tab', label: 'Filter envelope', description: 'Shows the filter envelope',
    parent: 'page.filter', actions: ['select'] },
  { id: 'filter.more_panel', type: 'panel', label: 'More', description: 'Holds more filter controls',
    parent: 'page.filter', actions: ['expand', 'collapse'], default: { expanded: false } }] };
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;

function snapshotWithNestedPage(): Snapshot {
  const snapshot = exampleSnapshot();
  const filter = snapshot.authoring.pages.find((p) => p.id === 'page.filter');
  if (filter === undefined) throw new Error('no page.filter');
  return { ...snapshot, authoring: { ...snapshot.authoring,
    pages: [...snapshot.authoring.pages, { ...filter, id: 'main.env_tab', name: 'Filter envelope' }] } };
}

const PER_MS = 48;
const CFG = { retries: 0,
  process: { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 } };

type Json = Record<string, unknown>;
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const act = (action: string, elementId?: string, args?: Json): Json => ({ type: 'presentation', action,
  ...(elementId === undefined ? {} : { elementId }), ...(args === undefined ? {} : { arguments: args }) });
const selectPage = (pageId: string): Json => ({ type: 'select_page', pageId });
const RESET = act('reset_presentation_state');
const POPUP = 'osc.wave_popup';
const PANEL = 'env.envelope_panel';
/** A control in PANEL, which is collapsed by default. */
const IN_PANEL = 'env.attack_control';

interface Ran {
  readonly result: SegmentRunResult; readonly log: ExecutionLog; readonly contentStart: number;
  readonly content: TakeContent;
}

/** The context of a file with the one segment of `actions`. */
async function contextFor(actions: readonly Json[], more: RunContextOverrides): Promise<TestRunContext> {
  return track(await makeRunContext(fs.mkdtempSync(path.join(temp.path, 'run-')), { demo: oneSegmentFile(actions),
    snapshot: snapshotWithNestedPage(), cfg: CFG,
    live: { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES }, ...more }));
}

/** Runs the one segment of `actions`; `scripts` is what the plugin does with each action, by the action's name. */
async function run(actions: readonly Json[], scripts: Readonly<Record<string, FakePresentationScript>> = {},
  more: RunContextOverrides = {}): Promise<Ran> {
  return runIn(await contextFor(actions, { host: { presentation: { schema: SCHEMA, script: (call) =>
    (call.method === 'presentation.performAction' ? scripts[call.params.request.action] : undefined) } }, ...more }));
}

async function runIn(rc: TestRunContext): Promise<Ran> {
  await prepareTestRun(rc);
  const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0));
  const log = result.attempts[0]?.log;
  const finish = rc.capture.calls.find((c) => c.method === 'finish');
  if (log === undefined || log === null || finish === undefined) throw new Error('no log, or the take was not finished');
  return { result, log, contentStart: log.take?.contentStartSample ?? NaN, content: finish.content };
}

const pathOf = (j: number): string => `/segments/0/actions/${String(j)}`;
const issueOf = (log: ExecutionLog, j: number): number => log.actions[j]?.live?.issueSample ?? NaN;
/** One entry per given action, at its issue. */
const at = (log: ExecutionLog, ...js: readonly number[]): TakeContent['visibleChanges'] =>
  js.map((j) => ({ sample: issueOf(log, j), label: pathOf(j) }));

function expectCompleted({ result }: Ran): void {
  expect(result.failure).toBeUndefined();
  expect(result.outcome).toBe('completed');
}

describe('an action that changed what shows', () => {
  it('gives one entry with its path, at its issue and not at its completion', async () => {
    const ran = await run([act('open', POPUP), wait(400), act('highlight', PANEL), wait(400), selectPage('page.filter'), wait(400)],
      { open: { delayMs: 200 }, highlight: { delayMs: 150 } });
    expectCompleted(ran);
    const { log, content } = ran;
    // The tab switch reports the popup, the highlight, both tabs and everything on both pages, and still counts once.
    expect(content.visibleChanges).toEqual(at(log, 0, 2, 4));
    expect(log.actions[0]?.live?.completionSample).toBeGreaterThanOrEqual(issueOf(log, 0) + 200 * PER_MS);
  });

  it('that changed nothing gives none', async () => {
    const ran = await run([act('select', 'page.main'), wait(300), act('close', POPUP), wait(300), act('collapse', PANEL),
      wait(300), act('clear_all_highlights'), RESET, wait(300)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual([]);
  });

  it('a highlight that ends by its own duration gives none for its end', async () => {
    const ran = await run([wait(300), act('highlight', PANEL, { style: 'demo_focus', durationMs: 500 }), wait(1500)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 1));
  });
});

describe('a reset that changes hidden elements', () => {
  it('only a nested tab on a page that is not showing: no entry, and the take passes', async () => {
    const ran = await run([selectPage('main.env_tab'), wait(400), selectPage('page.main'), wait(400), RESET, wait(400)]);
    expectCompleted(ran);
    expect(ran.log.actions[4]?.live?.presentation?.status).toBe('completed');
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2));
  });

  it('only a panel on a page that is not showing: no entry', async () => {
    const ran = await run([selectPage('page.filter'), wait(400), act('expand', 'filter.more_panel'), wait(400),
      selectPage('page.main'), wait(400), RESET, wait(400)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4));
  });

  it('a hidden tab and a popup that shows: one entry', async () => {
    const ran = await run([selectPage('main.env_tab'), wait(400), selectPage('page.main'), wait(400), act('open', POPUP),
      wait(400), RESET, wait(400)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4, 6));
  });
});

describe('an action that removes a highlight in a panel', () => {
  const REMOVALS: readonly [string, Json][] = [['clear_all_highlights', act('clear_all_highlights')],
    ['reset_presentation_state', RESET]];
  /** The control is highlighted while the panel is expanded. */
  const LIT = [act('expand', PANEL), wait(400), act('highlight', IN_PANEL), wait(400)];

  it.each(REMOVALS)('%s with only a hidden highlight: no entry', async (_, removal) => {
    const ran = await run([...LIT, act('collapse', PANEL), wait(400), removal, wait(400)]);
    expectCompleted(ran);
    expect(ran.log.actions[6]?.live?.presentation?.status).toBe('completed');
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4));
  });

  it.each(REMOVALS)('%s with the panel expanded: one entry', async (_, removal) => {
    const ran = await run([...LIT, removal, wait(400)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4));
  });

  it.each(REMOVALS)('%s with the highlight of the collapsed panel itself: one entry', async (_, removal) => {
    const ran = await run([act('highlight', PANEL), wait(500), removal, wait(500)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2));
  });

  it.each(REMOVALS)('%s with a hidden highlight and one outside the panel: one entry', async (_, removal) => {
    const ran = await run([...LIT, act('collapse', PANEL), wait(400), act('highlight', 'main.voice_region'), wait(400),
      removal, wait(400)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4, 6, 8));
  });

  it('a reset with a hidden highlight and a popup that shows: one entry', async () => {
    const ran = await run([...LIT, act('collapse', PANEL), wait(400), act('open', POPUP), wait(400), RESET, wait(400)]);
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4, 6, 8));
  });
});

describe('an action that removes a covered highlight', () => {
  const COVERED = 'main.voice_scroll';
  const CLEAR = act('clear_all_highlights');
  /** PANEL covers the scroll container and with it the region inside. */
  const snapshot = (): Snapshot => {
    const nested = snapshotWithNestedPage();
    return { ...nested, authoring: { ...nested.authoring, coveredElements: [{ panelId: PANEL, elementIds: [COVERED] }] } };
  };
  /** The element is highlighted while it shows; then the panel opens over it. */
  const litThenCovered = (elementId: string): readonly Json[] =>
    [act('highlight', elementId), wait(400), act('expand', PANEL), wait(400)];

  it.each([['the covered element', COVERED], ['an element inside it', 'main.voice_region']])(
    'clear_all_highlights with only the highlight of %s: no entry', async (_, elementId) => {
      const ran = await run([...litThenCovered(elementId), CLEAR, wait(400)], {}, { snapshot: snapshot() });
      expectCompleted(ran);
      expect(ran.log.actions[4]?.live?.presentation?.status).toBe('completed');
      expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2));
    });

  it('the same after lost events, by a resync: no entry', async () => {
    const box: { rc?: TestRunContext } = {};
    const rc = await contextFor([...litThenCovered(COVERED), CLEAR, wait(400)], { snapshot: snapshot(),
      host: { presentation: { schema: SCHEMA, script: (call) => {
        // Not the clear of the segment's preparation: nothing is processed then.
        if (call.method !== 'presentation.clearAllHighlights' || call.sample === null) return undefined;
        box.rc?.host.sessions[0]?.presentation?.loseEvents(1);
        return { delayMs: 100 };
      } } } });
    box.rc = rc;
    const ran = await runIn(rc);
    expectCompleted(ran);
    expect(ran.log.warnings.map((w) => w.name)).toEqual(['presentation_events_dropped']);
    expect(ran.log.actions[4]?.live?.presentation?.status).toBe('completed');
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2));
  });

  it('clear_all_highlights with a covered highlight and one that shows: one entry', async () => {
    const ran = await run([act('highlight', POPUP), wait(400), ...litThenCovered(COVERED), CLEAR, wait(400)], {},
      { snapshot: snapshot() });
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4, 6));
  });

  it('a reset, which also collapses the panel: one entry', async () => {
    const ran = await run([...litThenCovered(COVERED), RESET, wait(400)], {}, { snapshot: snapshot() });
    expectCompleted(ran);
    expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4));
  });
});

describe('at the content\'s end', () => {
  it('a change issued up to 50 ms after it is entered at the end itself', async () => {
    // The poll looks every 10 ms, so it issues the action 5 ms after the final cursor.
    const ran = await run([wait(1005), act('open', POPUP)]);
    expectCompleted(ran);
    const { log, content, contentStart } = ran;
    expect(content.contentEndSample).toBe(contentStart + 1005 * PER_MS);
    expect(issueOf(log, 1)).toBeGreaterThan(content.contentEndSample);
    expect(content.visibleChanges).toEqual([{ sample: content.contentEndSample, label: pathOf(1) }]);
  });

  it('a highlight that waited longer for a selection there gives none', async () => {
    const ran = await run([wait(1000), act('select', 'page.filter'), act('highlight', 'filter.cutoff_control')],
      { select: { delayMs: 200 } });
    expectCompleted(ran);
    const { log, content } = ran;
    expect(issueOf(log, 2)).toBeGreaterThan(content.contentEndSample + 50 * PER_MS);
    expect(content.visibleChanges.map((v) => v.label)).toEqual([pathOf(1)]);
  });

  it('a marker after it moves the end, and with it what still counts', async () => {
    const ran = await run([wait(1000), act('select', 'page.filter'), { type: 'capture_marker', marker: 'filter_page' },
      act('highlight', 'filter.cutoff_control')], { select: { delayMs: 200 } });
    expectCompleted(ran);
    const { log, content } = ran;
    expect(content.visibleChanges.map((v) => v.label)).toEqual([pathOf(1), pathOf(3)]);
    expect(content.visibleChanges[0]?.sample).toBe(issueOf(log, 1));
    for (const { sample } of content.visibleChanges) expect(sample).toBeLessThanOrEqual(content.contentEndSample);
  });
});

describe('a recording whose picture does not follow', () => {
  /**
   * The capture's own check (src/capture/verify.ts) of `content` over a synthetic 60 fps take, whose content is as long as
   * the segment. Its picture changes at `changedAtMs` of the segment, or never.
   */
  async function checkPicture(content: TakeContent, contentStart: number, changedAtMs: number | null): Promise<CheckResult> {
    const sequence = takeSequence({ noise: { amplitude: 1, seed: 7 }, changes: changedAtMs === null ? []
      : [{ at: LAYOUT.contentFirst + Math.round((changedAtMs * TAKE.frameRate) / 1000), pixels: 1000 }] });
    const facts = takeFacts(sequence, await summariseFrames(frameStream(sequence.frames),
      { width: sequence.width, height: sequence.height }));
    const shift = facts.content.startSample - contentStart;
    const moved = { ...facts, visibleChanges: content.visibleChanges.map((v) => ({ ...v, sample: v.sample + shift })) };
    return verifyUiUpdates(moved, await measureUiChanges(moved, () => frameStream(sequence.frames)));
  }

  /** One popup, opened at 300 ms of a second, in a take whose end is decided by that check. */
  async function runWithPicture(changedAtMs: number | null): Promise<Ran> {
    const attempt: { fail?: NonNullable<AttemptScript['fail']> } = {};
    let contentStart = NaN;
    return run([wait(300), act('open', POPUP), wait(700)], {}, { capture: { attempts: [attempt] },
      wrapCapture: (capture) => ({ ...capture,
        start: async (take) => {
          const started = await capture.start(take);
          contentStart = started.contentStartSample;
          return started;
        },
        finish: async (content) => {
          const { category } = await checkPicture(content, contentStart, changedAtMs);
          if (category !== null) attempt.fail = { at: 'finish', category };
          return capture.finish(content);
        } }) });
  }

  it('fails with ui_not_updating', async () => {
    const { result, content } = await runWithPicture(null);
    expect(content.visibleChanges).toHaveLength(1);
    expect(result.outcome).toBe('failed');
    expect(result.failure).toMatchObject({ category: 'capture_failed', reason: 'ui_not_updating' });
  });

  it('passes when it changes after the action', async () => {
    expectCompleted(await runWithPicture(350));
  });
});
