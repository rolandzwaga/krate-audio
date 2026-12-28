// The ten steps of the workflow as a chain of commands, then a change to the finished project and an error in the demo file
// (specs/krate-demo-phase16/tasks.md T021, T030; spec SC-001 to SC-005; FR-001 to FR-005, DS4), on the fixture plugin with
// a fake host, recorder and FFmpeg. The finished project is built once and copied per case (PD5). A red case here is a
// defect of the application (DS1).

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterAll, beforeAll, describe, expect, it, onTestFinished } from 'vitest';

import type { CommandName } from '../../src/cli/usage.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { ArtifactKind } from '../../src/project/kinds.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import type { DemoFile, DemoFileAction, DemoFileSegment } from '../../src/validator/types.ts';
import { fakeVoice, tone } from '../helpers/fake-audio-tool.ts';
import type { FakeVoice } from '../helpers/fake-audio-tool.ts';
import { listTree } from '../helpers/listing.ts';
import type { ListingEntry } from '../helpers/listing.ts';
import { removeTempTree, useTempDir } from '../helpers/temp-dir.ts';
import { openChain } from '../helpers/workflow-chain.ts';
import type { Chain, CommandEnd } from '../helpers/workflow-chain.ts';

const APP_DIR = fileURLToPath(new URL('../..', import.meta.url));
const temp = useTempDir('krate-demo-p16-chain-');

/** The twelve kinds, the test's own copy (src/project/kinds.ts:5-8). */
const KINDS = ['demo-file', 'plugin-metadata', 'plugin-build', 'validation-report', 'execution-log', 'screen-recording',
  'plugin-audio', 'voice-audio', 'narration-track', 'subtitles', 'assembly-config', 'final-video'] as const;
const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'] as const;

/** Two segments of 4000 ms. The target is so far from their sum that `validate` warns. */
function chainDemo(snapshot: Snapshot): DemoFile {
  return {
    schemaVersion: 1, pluginId: snapshot.plugin.id, pluginVersion: snapshot.build.pluginVersion,
    title: 'The fixture from its text to its gain', targetDurationMs: 12_000,
    segments: [
      {
        id: 'notes', title: 'Where the notes are', purpose: 'Show the page with the text about the fixture.',
        documentationReferences: [{ manual: 'about-page' }], startTimeMs: 0, narrationSegmentId: 'notes_voice',
        actions: [
          { type: 'select_page', pageId: 'main.about_tab' },
          { type: 'wait', durationMs: 1000 },
          { type: 'presentation', action: 'highlight', elementId: 'about.notes_region' },
          { type: 'wait', durationMs: 2000 },
          { type: 'presentation', action: 'clear_highlight', elementId: 'about.notes_region' },
          { type: 'wait', durationMs: 1000 },
        ],
      },
      {
        id: 'gain', title: 'The gain', purpose: 'Lower the gain while a note sounds.',
        documentationReferences: [{ catalog: 'feature.output' }], startTimeMs: 4000, narrationSegmentId: 'gain_voice',
        featureIds: ['feature.output'], entry: { parameters: [{ parameterId: 'output.gain', value: 0.9 }] },
        actions: [
          { type: 'select_page', pageId: 'main.controls_tab' },
          { type: 'wait', durationMs: 400 },
          { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 1500 },
          { type: 'wait', durationMs: 600 },
          { type: 'set_parameter', parameterId: 'output.gain', value: 0.3 },
          { type: 'wait', durationMs: 3000 },
        ],
      },
    ],
    narration: [
      { id: 'notes_voice', demoSegmentId: 'notes', text: 'The second page holds the notes.', estimatedDurationMs: 2500,
        references: [{ manual: 'about-page' }] },
      { id: 'gain_voice', demoSegmentId: 'gain', text: 'Gain sets the output level.', estimatedDurationMs: 2000,
        references: [{ catalog: 'output.gain' }], needsReview: { reason: 'Is it the level before the bypass?' } },
    ],
  };
}

const VOICES: Record<string, FakeVoice> = { 'notes_voice.wav': fakeVoice(tone(2600)), 'gain_voice.wav': fakeVoice(tone(1900)) };

const open = (root: string): Promise<Chain> => openChain(root, { demo: chainDemo, voices: VOICES });

/** The ten steps in the plan's order, with the voice before the recording (DS4). */
const STEPS = ['init', 'metadata', 'export-pack', 'validate', 'narration-script', 'import-voice', 'run', 'preview', 'export',
  'status'] as const satisfies readonly CommandName[];
type Step = (typeof STEPS)[number];
type Ends = readonly (readonly [Step, CommandEnd])[];

async function runSteps(chain: Chain, steps: readonly Step[]): Promise<Ends> {
  const ends: (readonly [Step, CommandEnd])[] = [];
  for (const step of steps) {
    const end = await chain.command(step);
    ends.push([step, end]);
    if (end.exitCode !== 0) break; // the steps after it would only repeat its failure
  }
  return ends;
}

function expectAllDone(ends: Ends, steps: readonly Step[]): void {
  const failed = ends.flatMap(([step, end]) => (end.exitCode === 0 ? [] : [`${step}: ${end.stderr}${end.stdout}`]));
  expect(failed).toEqual([]);
  expect(ends.map(([step]) => step)).toEqual(steps);
}

/** The artifact lines of `status`: all that is printed between the project and the summary. */
function expectAllCurrent(status: string): void {
  const lines = status.trimEnd().split('\n').slice(1, -1);
  const expected = KINDS.flatMap((kind) => {
    if (kind === 'voice-audio') return ['notes_voice', 'gain_voice'].map((key) => `${kind}:${key}`);
    return REPLAY_KINDS.some((k) => k === kind) ? ['notes', 'gain'].map((key) => `${kind}:${key}`) : [kind];
  });
  expect(lines.map((line) => line.split(' ')[1]).sort()).toEqual(expected.sort());
  expect(lines.filter((line) => !line.startsWith('current '))).toEqual([]);
}

/** Path, size and modification time of everything in the application's folder. `listTree` would hash node_modules too. */
function listApplication(dir = APP_DIR): readonly string[] {
  return fs.readdirSync(dir).filter((name) => name !== 'node_modules').flatMap((name) => {
    const file = path.join(dir, name);
    const { size, mtimeMs } = fs.lstatSync(file);
    const isFolder = fs.lstatSync(file).isDirectory();
    return [`${path.relative(APP_DIR, file)} ${String(size)} ${String(mtimeMs)}`, ...(isFolder ? listApplication(file) : [])];
  });
}

function expectEmptySettings(chain: Chain): void {
  for (const name of ['APPDATA', 'LOCALAPPDATA', 'ProgramData']) {
    expect(fs.readdirSync(chain.env[name] ?? ''), name).toEqual([]);
  }
}

const demoFile = (chain: Chain): string => path.join(chain.dir, 'demo.json');
const readDemo = (chain: Chain): DemoFile => JSON.parse(fs.readFileSync(demoFile(chain), 'utf8')) as DemoFile;
const writeDemo = (chain: Chain, demo: unknown): void => {
  fs.writeFileSync(demoFile(chain), `${JSON.stringify(demo, null, 2)}\n`);
};
const readReport = (chain: Chain): ValidationReport =>
  JSON.parse(fs.readFileSync(path.join(chain.dir, 'validation', 'validation-report.json'), 'utf8')) as ValidationReport;

/** The demo with the actions of one segment changed. */
function withActions(demo: DemoFile, id: string, change: (actions: readonly DemoFileAction[]) => readonly DemoFileAction[]): DemoFile {
  return { ...demo, segments: demo.segments.map((s): DemoFileSegment =>
    (s.id === id ? { ...s, actions: change(s.actions) } : s)) };
}

/** The finding blocks of the printed report: the first line of each and the four after it. */
function findingBlocks(stdout: string): readonly (readonly string[])[] {
  const lines = stdout.split('\n');
  return lines.flatMap((line, i) => (/^(ERROR|WARNING) \S+ at /.test(line) ? [lines.slice(i, i + 5)] : []));
}

// ---- The finished project ----------------------------------------------------------------------------------------------

let root = '';
let finished: { readonly chain: Chain; readonly ends: Ends; readonly before: readonly string[]; readonly after: readonly string[] };

// `useTempDir` makes a folder per case, and this project has to outlive them.
beforeAll(async () => {
  root = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p16-finished-')));
  const before = listApplication();
  const chain = await open(root);
  const ends = await runSteps(chain, STEPS);
  finished = { chain, ends, before, after: listApplication() };
}, 30_000);

afterAll(() => {
  if (root !== '') removeTempTree(root, []);
});

describe('the ten steps (SC-001)', () => {
  it('init to export', async () => {
    const { chain, ends, before, after } = finished;
    expectAllDone(ends, STEPS);
    expectAllCurrent(ends.at(-1)?.[1].stdout ?? '');
    expect(chain.starts).toMatchObject({ host: 3, recorder: 2 }); // two sessions of `metadata`, one of `run`; two takes
    expect(chain.starts.ffmpeg).toBeGreaterThan(0);
    expect([...(await chain.replayHashes()).keys()].sort())
      .toEqual(REPLAY_KINDS.flatMap((kind) => [`${kind}/gain`, `${kind}/notes`]).sort());
    expectEmptySettings(chain);
    expect(after).toEqual(before);
  });

  it('run before import-voice', async () => {
    const order = STEPS.filter((step) => step !== 'import-voice')
      .flatMap((step): readonly Step[] => (step === 'run' ? ['run', 'import-voice'] : [step]));
    const chain = await open(temp.path);
    const ends = await runSteps(chain, order);
    expectAllDone(ends, order);
    expectAllCurrent(ends.at(-1)?.[1].stdout ?? '');
    expectEmptySettings(chain);
  });
});

describe('what the helper promises its cases', () => {
  it('a copy is a project of its own', async () => {
    const copy = finished.chain.copyTo(temp.path);
    expect(copy.dir.startsWith(temp.path)).toBe(true);
    expect(copy.starts).toEqual({ host: 0, recorder: 0, ffmpeg: 0 });
    expectAllCurrent((await copy.command('status')).stdout);
    expect(await copy.replayHashes()).toEqual(await finished.chain.replayHashes());

    fs.appendFileSync(path.join(copy.dir, 'media', 'segments', 'gain', 'plugin-audio.wav'), 'changed');
    await expect(copy.replayHashes()).rejects.toThrow('plugin-audio/gain');
    await expect(finished.chain.replayHashes()).resolves.toHaveProperty('size', 6);
  });

  it('a command changes the variables of the process only while it runs', async () => {
    const names = ['TEMP', 'TMP', 'APPDATA', 'LOCALAPPDATA', 'ProgramData'];
    const before = names.map((name) => process.env[name]);
    const copy = finished.chain.copyTo(temp.path);
    const running = copy.command('status');
    expect(names.map((name) => process.env[name])).toEqual(names.map((name) => copy.env[name]));
    await running;
    expect(names.map((name) => process.env[name])).toEqual(before);
    for (const name of names) expect(copy.env[name]?.startsWith(temp.path), name).toBe(true);
  });
});

describe('what validate prints (SC-002)', () => {
  it('the outline and the report', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const { exitCode, stdout } = await chain.command('validate');
    expect(exitCode, stdout).toBe(0);
    expect(stdout).toBe(renderReportText(readReport(chain)));

    const demo = readDemo(chain);
    for (const { id, title, purpose, startTimeMs, actions } of demo.segments) {
      const durationMs = actions.reduce((sum, a) => (a.type === 'wait' ? sum + a.durationMs : sum), 0);
      expect(stdout).toContain(
        `segment ${id} "${title}": starts ${String(startTimeMs)} ms, lasts ${String(durationMs)} ms\n  purpose: ${purpose}\n`);
    }
    const review = demo.narration.filter((n) => n.needsReview !== undefined);
    expect(review).toHaveLength(1);
    expect(stdout.split('\n').filter((line) => line.startsWith('REVIEW '))).toEqual(review.map((n) =>
      `REVIEW needs_review at /narration/${String(demo.narration.indexOf(n))}/needsReview/reason (narration ${n.id}): ` +
      (n.needsReview?.reason ?? '')));
    expect(findingBlocks(stdout).map((block) => block.slice(0, 2))).toEqual([[
      'WARNING run_differs_from_target at /targetDurationMs', `  value: ${String(demo.targetDurationMs)}`]]);
  });

  it('an invalid file', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const planted = withActions(withActions(readDemo(chain),
      'notes', (actions) => actions.map((a) => (a.type === 'select_page' ? { ...a, pageId: 'main.abuot_tab' } : a))),
    'gain', (actions) => actions.map((a) => (a.type === 'set_parameter' ? { ...a, parameterId: 'output.gian' } : a)));
    writeDemo(chain, planted);
    const { exitCode, stdout } = await chain.command('validate');
    expect(exitCode).toBe(1);
    const report = readReport(chain);
    expect(stdout).toBe(renderReportText(report));

    const blocks = findingBlocks(stdout);
    expect(blocks).toHaveLength(report.findings.length);
    for (const [i, [first, value, allowed, fix]] of blocks.entries()) {
      const finding = report.findings[i];
      expect(first).toBe(`${finding?.severity.toUpperCase() ?? ''} ${finding?.ruleId ?? ''} at ${finding?.path ?? ''}`);
      expect(value).toMatch(/^ {2}value: \S/);
      expect(allowed).toMatch(/^ {2}allowed: \S/);
      expect(fix).toBe(`  fix: ${finding?.fixHint ?? ''}`);
      expect(finding?.fixHint).not.toBe('');
    }
    const blockAt = (at: string): string => blocks.find(([first]) => first?.endsWith(` at ${at}`))?.join('\n') ?? '';
    expect(blockAt('/segments/0/actions/0/pageId')).toMatch(/ {2}value: "main\.abuot_tab"\n {2}allowed: .*main\.about_tab/);
    expect(blockAt('/segments/1/actions/4/parameterId')).toMatch(/ {2}value: "output\.gian"\n {2}allowed: .*output\.gain/);
  });

  it('more than 200 findings', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const unknown: DemoFileAction = { type: 'set_parameter', parameterId: 'output.gian', value: 0.5 };
    writeDemo(chain, withActions(readDemo(chain), 'gain', (actions) => [...Array.from({ length: 230 }, () => unknown), ...actions]));
    const { exitCode, stdout } = await chain.command('validate');
    expect(exitCode).toBe(1);
    expect(stdout).toBe(renderReportText(readReport(chain)));
    expect(findingBlocks(stdout)).toHaveLength(200);
    // The 230 planted ones and the warning about the target that the file has anyway.
    expect(stdout.split('\n').filter((line) => line.includes('not listed'))).toEqual(['(31 more findings not listed)']);
  });
});

// ---- The finished project, changed -------------------------------------------------------------------------------------

/** What the finished picture may freeze and what a new recording may add at one hold point (Phase 14 FR-032, DS8). */
const FREEZE_MS = 3000;
const LIVE_MS = 10_000;

const readArtifact = (chain: Chain, kind: ArtifactKind, key?: string): Buffer =>
  fs.readFileSync(path.join(chain.dir, ...expectedPath(kind, key).split('/')));
const videoHash = (chain: Chain): string => sha256Hex(readArtifact(chain, 'final-video'));

async function expectDone(chain: Chain, name: CommandName, ...args: readonly string[]): Promise<string> {
  const { exitCode, stdout, stderr } = await chain.command(name, ...args);
  expect(exitCode, `${name}: ${stderr}${stdout}`).toBe(0);
  return stdout;
}

/**
 * `export` exits 1, starts no process and leaves every file as it was. Gives what it prints. Taking and removing the
 * project's lock changes the date of the lock's folder, so only a refusal before it leaves that one too.
 */
async function expectExportRefused(chain: Chain, lock: 'before the lock' | 'under the lock'): Promise<string> {
  const listing = (): readonly ListingEntry[] => listTree(chain.dir)
    .map((entry) => (lock === 'under the lock' && entry.path === 'execution' ? { ...entry, mtimeMs: 0 } : entry));
  const files = listing();
  const starts = { ...chain.starts };
  const { exitCode, stdout, stderr } = await chain.command('export');
  expect(exitCode, stdout + stderr).toBe(1);
  expect(chain.starts).toEqual(starts);
  expect(listing()).toEqual(files);
  return stdout + stderr;
}

/** What the recording of the last segment, `gain`, can take. No pause and no gap follow the last narration. */
function roomOfGain(chain: Chain): { readonly contentMs: number; readonly freezeMs: number; readonly liveMs: number } {
  const { capture, narrationTiming } = readExecutionLog(readArtifact(chain, 'execution-log', 'gain').toString('utf8'));
  if (capture?.content == null || capture.audio === null || narrationTiming === undefined) {
    throw new Error('the log of segment gain has no recorded content or no hold points');
  }
  const { content, audio } = capture;
  const { holdPoints } = narrationTiming;
  return {
    contentMs: ((content.endSample - content.startSample) * 1000) / audio.sampleRate,
    freezeMs: (holdPoints.filter((p) => p.marker !== null).length + 1) * FREEZE_MS, // the markers and the end
    liveMs: holdPoints.length * LIVE_MS,
  };
}

/** Puts another recording of `gain` into the user's folder until the case ends, and imports it. Gives its segment's line. */
async function replaceGainVoice(chain: Chain, durationMs: number): Promise<string> {
  const before = VOICES['gain_voice.wav'];
  if (before === undefined) throw new Error('there is no voice for segment gain');
  onTestFinished(() => {
    VOICES['gain_voice.wav'] = before;
  });
  VOICES['gain_voice.wav'] = fakeVoice(tone(durationMs));
  const stdout = await expectDone(chain, 'import-voice');
  return stdout.split('\n').find((line) => line.startsWith('segment gain: ')) ?? '';
}

describe('only the narration changes (SC-003)', () => {
  it('a longer voice', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const [replay, video] = [await chain.replayHashes(), videoHash(chain)];
    const { contentMs, freezeMs } = roomOfGain(chain);
    expect(await replaceGainVoice(chain, contentMs + freezeMs)).toMatch(/; holds .*; fits$/);
    await expectDone(chain, 'export');
    expect(chain.starts).toMatchObject({ host: 0, recorder: 0 });
    expect(await chain.replayHashes()).toEqual(replay);
    expect(videoHash(chain)).not.toBe(video);
    expectAllCurrent(await expectDone(chain, 'status'));
  });

  it('a changed text', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const [replay, video] = [await chain.replayHashes(), videoHash(chain)];
    const text = 'This page is about the notes.';
    expect(readArtifact(chain, 'subtitles').toString('utf8')).not.toContain(text);
    const demo = readDemo(chain);
    writeDemo(chain, { ...demo, narration: demo.narration.map((n) => (n.id === 'notes_voice' ? { ...n, text } : n)) });
    await expectDone(chain, 'validate');
    await expectDone(chain, 'import-voice', '--confirm-text', 'notes_voice');
    await expectDone(chain, 'export');
    expect(chain.starts).toMatchObject({ host: 0, recorder: 0 });
    expect(await chain.replayHashes()).toEqual(replay);
    expect(videoHash(chain)).not.toBe(video);
    expect(readArtifact(chain, 'subtitles').toString('utf8')).toContain(text);
    expectAllCurrent(await expectDone(chain, 'status'));
  });

  it('needs_rerecording', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const replay = await chain.replayHashes();
    const { contentMs, freezeMs } = roomOfGain(chain);
    expect(await replaceGainVoice(chain, contentMs + freezeMs + 1)).toContain('; needs_rerecording, ');
    expect(await expectExportRefused(chain, 'under the lock')).toMatch(/^segment gain: .*krate-demo run .*--segment gain$/m);
    expect(chain.starts).toMatchObject({ host: 0, recorder: 0 });
    expect(await chain.replayHashes()).toEqual(replay);
  });

  it('does_not_fit', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const replay = await chain.replayHashes();
    const { contentMs, liveMs } = roomOfGain(chain);
    expect(await replaceGainVoice(chain, contentMs + liveMs + 1)).toContain('; does_not_fit, ');
    expect(await expectExportRefused(chain, 'under the lock')).toMatch(/^segment gain: .*shorten the text or lengthen the demonstration$/m);
    expect(chain.starts).toMatchObject({ host: 0, recorder: 0 });
    expect(await chain.replayHashes()).toEqual(replay);
  });
});

describe('the actions of one segment change (SC-004)', () => {
  it('one segment', async () => {
    const chain = finished.chain.copyTo(temp.path);
    const othersOf = async (): Promise<readonly (readonly [string, string])[]> =>
      [...await chain.replayHashes()].filter(([name]) => !name.endsWith('/gain'));
    const others = await othersOf();
    expect(others).toHaveLength(3);

    writeDemo(chain, withActions(readDemo(chain), 'gain',
      (actions) => actions.map((a) => (a.type === 'set_parameter' ? { ...a, value: 0.4 } : a))));
    await expectDone(chain, 'validate');
    const notCurrent = (await expectDone(chain, 'status')).split('\n').map((line) => line.split(' ').slice(0, 2).join(' '))
      .filter((line) => REPLAY_KINDS.some((kind) => line.includes(` ${kind}:`)) && !line.startsWith('current '));
    expect(notCurrent.sort()).toEqual(REPLAY_KINDS.map((kind) => `stale ${kind}:gain`).sort());
    await expectExportRefused(chain, 'under the lock');

    await expectDone(chain, 'run', '--segment', 'gain');
    expect(chain.starts).toEqual({ host: 1, recorder: 1, ffmpeg: 0 });
    await expectDone(chain, 'export');
    expect(await othersOf()).toEqual(others);
    expectAllCurrent(await expectDone(chain, 'status'));
  });
});

describe('an error in the demo file (SC-005)', () => {
  /** Plants an unknown parameter ID, sees every command refuse it, and puts the original bytes back. */
  async function expectGate(chain: Chain): Promise<void> {
    const original = fs.readFileSync(demoFile(chain));
    const starts = { ...chain.starts };
    writeDemo(chain, withActions(readDemo(chain), 'gain',
      (actions) => actions.map((a) => (a.type === 'set_parameter' ? { ...a, parameterId: 'output.gian' } : a))));
    for (const name of ['validate', 'run'] as const) {
      const { exitCode, stdout, stderr } = await chain.command(name);
      expect(exitCode, name).toBe(1);
      expect(stdout + stderr, name).toMatch(/output\.gian|krate-demo validate/);
    }
    expect(await expectExportRefused(chain, 'before the lock')).toMatch(/output\.gian|krate-demo validate/);
    expect(chain.starts).toEqual(starts);

    fs.writeFileSync(demoFile(chain), original);
    for (const name of ['validate', 'run', 'export'] as const) await expectDone(chain, name);
    expect(chain.starts).toMatchObject({ host: starts.host + 1, recorder: starts.recorder + 2 });
    expectAllCurrent(await expectDone(chain, 'status'));
  }

  it('a planted error before the first run', async () => {
    const chain = await open(temp.path);
    const steps = STEPS.slice(0, STEPS.indexOf('run'));
    expectAllDone(await runSteps(chain, steps), steps);
    await expectGate(chain);
  });

  it('and after the export', async () => {
    await expectGate(finished.chain.copyTo(temp.path));
  });
});
