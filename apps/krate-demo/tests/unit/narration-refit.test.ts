// Replacing one voice file and changing one text, from the user's folder to the finished fit (specs/krate-demo-phase14/
// spec.md SC-010 and SC-011, FR-016, FR-029, FR-035; tasks.md T062): the real `import-voice` over the fake audio tool,
// `status`, and a run on the fake engine host. Expected times are written out here: segments of 5000 ms, 300 ms after
// each narration but the last, 3000 ms per freeze hold point and 10000 ms per live one. Every segment is a single wait, so
// its end is its one hold point of either sort. The exact text of `status` is pinned in narration-status.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it } from 'vitest';

import { importVoiceCommand } from '../../src/cli/import-voice.ts';
import { runCli } from '../../src/cli/run.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import { systemClock } from '../../src/host/clock.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { FitSegment, NarrationFit } from '../../src/narration/index.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeAudioTool, fakeVoice, tone } from '../helpers/fake-audio-tool.ts';
import type { FakeAudioTool } from '../helpers/fake-audio-tool.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost } from '../helpers/fake-engine-host.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationSegmentOptions, NarrationTestProject } from '../helpers/narration-project.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-refit-');

const RECORDING_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'] as const;
const TRACK = 'media/narration.wav';

/** Recorded, and the second voice fills its segment exactly: 4700 + 300 ms in 5000 ms. */
const RECORDED: readonly NarrationSegmentOptions[] = [{ id: 'first' }, { id: 'second', voice: { durationMs: 4700 } }, { id: 'third' }];

let toolsDir: string;
let recordings: string;

beforeEach(() => {
  // tasks.md correction 11: the tools exist and are never started.
  toolsDir = path.join(temp.path, 'tools');
  recordings = path.join(temp.path, 'recordings');
  for (const dir of [toolsDir, recordings]) fs.mkdirSync(dir);
  for (const name of ['ffmpeg.exe', 'ffprobe.exe']) fs.writeFileSync(path.join(toolsDir, name), '');
});

// ---- The user's steps ----------------------------------------------------------------------------------------------------

/** Puts a recording of each length into the user's folder; the tool answers for exactly these. */
function supply(durations: Readonly<Record<string, number>>): FakeAudioTool {
  return fakeAudioTool(Object.fromEntries(Object.entries(durations).map(([id, ms]) => {
    const name = `${id}_voice.wav`;
    fs.writeFileSync(path.join(recordings, name), `a recording of ${String(ms)} ms`);
    return [name, fakeVoice(tone(ms))];
  })));
}

/** The lines `import-voice` prints; it exits 0 and prints no error. */
async function importVoices(project: NarrationTestProject, tool: FakeAudioTool): Promise<readonly string[]> {
  let stdout = '';
  let stderr = '';
  const code = await importVoiceCommand([project.dir, '--from', recordings], {
    cwd: temp.path,
    env: { ...project.env, KRATE_DEMO_FFMPEG: toolsDir },
    stdout: (text) => {
      stdout += text;
    },
    stderr: (text) => {
      stderr += text;
    },
  }, { createNarration: () => createNarrationImporter({ runTool: tool.run }) });
  expect({ code, stderr }).toEqual({ code: 0, stderr: '' });
  return stdout.trimEnd().split('\n');
}

/** The lines of `krate-demo status` about a voice the recording has no room for. */
async function misfitLines(project: NarrationTestProject): Promise<readonly string[]> {
  let stdout = '';
  const code = await runCli(['status', project.dir], { cwd: temp.path, env: project.env, stderr: () => undefined,
    stdout: (text) => {
      stdout += text;
    } });
  expect(code).toBe(0);
  return stdout.split('\n').filter((line) => /^(needs_rerecording|does_not_fit) /.test(line));
}

// ---- What is looked at -----------------------------------------------------------------------------------------------------

async function stateOf(project: NarrationTestProject, kind: string, key?: string): Promise<string | undefined> {
  const { lines } = await (await project.open()).pm.status();
  return lines.find((l) => l.kind === kind && l.key === key)?.state;
}

/** State and SHA-256 of the three recorded files of each segment. */
async function recordingsOf(project: NarrationTestProject, ids: readonly string[]): Promise<Readonly<Record<string, string>>> {
  const files: Record<string, string> = {};
  for (const id of ids) {
    for (const kind of RECORDING_KINDS) {
      const bytes = fs.readFileSync(path.join(project.dir, ...expectedPath(kind, id).split('/')));
      files[`${kind}:${id}`] = `${String(await stateOf(project, kind, id))} ${sha256Hex(bytes)}`;
    }
  }
  return files;
}

const fitOf = async (project: NarrationTestProject): Promise<NarrationFit> =>
  createNarrationImporter().fit(await project.open());

function segmentIn(fit: NarrationFit, id: string): FitSegment {
  const item = fit.items.find((i) => i.kind === 'segment' && i.segmentId === id);
  if (item?.kind !== 'segment') throw new Error(`the fit has no segment ${id}`);
  return item;
}

// ---- SC-010 ----------------------------------------------------------------------------------------------------------------

describe('SC-010: replacing one voice file', () => {
  it("1200 ms more changes one segment's holds", async () => {
    const project = await buildNarrationProject(temp.path, RECORDED);
    const before = await fitOf(project);
    expect(before.items.map((i) => [i.kind, i.startMs])).toEqual([['segment', 0], ['segment', 5000], ['segment', 10_000]]);
    expect(segmentIn(before, 'second')).toMatchObject({ holds: [], result: 'fits', missingMs: 0 });

    await importVoices(project, supply({ second: 5900 }));

    const after = await fitOf(project);
    const [second, third] = [segmentIn(before, 'second'), segmentIn(before, 'third')];
    expect(after).toEqual({
      durationMs: before.durationMs + 1200,
      items: [
        segmentIn(before, 'first'),
        { ...second, holds: [{ marker: null, atContentMs: 5000, holdMs: 1200 }], missingMs: 1200,
          narration: { ...second.narration, endMs: second.startMs + 5900 } },
        { ...third, startMs: 11_200, narration: { ...third.narration, startMs: 11_200, endMs: 11_200 + 4000 } },
      ],
    });
  });

  it('no recording hash changes', async () => {
    const project = await buildNarrationProject(temp.path, RECORDED);
    const ids = ['first', 'second', 'third'];
    const before = await recordingsOf(project, ids);
    expect(Object.values(before).map((v) => v.split(' ')[0])).toEqual(Array<string>(9).fill('current'));
    const voice = path.join(project.dir, 'voice', 'second_voice.wav');
    const voiceBefore = sha256Hex(fs.readFileSync(voice));

    await importVoices(project, supply({ second: 5900 }));
    expect(sha256Hex(fs.readFileSync(voice))).not.toBe(voiceBefore);
    expect(await recordingsOf(project, ids)).toEqual(before);
  });

  it('import-voice builds the track', async () => {
    const project = await buildNarrationProject(temp.path, RECORDED);
    expect(await importVoices(project, supply({ second: 5900 }))).toEqual([
      'imported second_voice from second_voice.wav: 5900 ms, estimated 3000 ms',
      'segment first: starts at 0 ms; no holds; fits',
      'segment second: starts at 5000 ms; holds 1200 ms at the end; fits',
      'segment third: starts at 11200 ms; no holds; fits',
      `narration track ${TRACK}: 16200 ms`,
    ]);
    expect(await stateOf(project, 'narration-track')).toBe('current');
  });

  it('only unchanged files after a new recording: the track is built and the fit printed', async () => {
    const project = await buildNarrationProject(temp.path,
      ['first', 'second', 'third'].map((id) => ({ id, voice: { state: 'missing' } })));
    const tool = supply({ first: 4000, second: 5900, third: 4000 });
    await importVoices(project, tool);
    expect(await stateOf(project, 'narration-track')).toBe('current');
    const read = tool.calls.length;
    const voicesBefore = fs.readFileSync(path.join(project.dir, 'voice', 'second_voice.json'), 'utf8');

    // Recorded again, now with the time the voice needs.
    await project.recordSegment('second', { holds: [{ actionIndex: null, holdMs: 1200 }] });
    expect(await stateOf(project, 'narration-track')).toBe('stale');

    expect(await importVoices(project, tool)).toEqual([
      'unchanged first_voice (first_voice.wav)',
      'unchanged second_voice (second_voice.wav)',
      'unchanged third_voice (third_voice.wav)',
      'segment first: starts at 0 ms; no holds; fits',
      'segment second: starts at 5000 ms; no holds; fits',
      'segment third: starts at 11200 ms; no holds; fits',
      `narration track ${TRACK}: 16200 ms`,
    ]);
    expect(tool.calls).toHaveLength(read);
    expect(fs.readFileSync(path.join(project.dir, 'voice', 'second_voice.json'), 'utf8')).toBe(voicesBefore);
    expect(await stateOf(project, 'narration-track')).toBe('current');
  });

  it('one recording missing: no track', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'first' }, { id: 'second', voice: { durationMs: 4700 } }, { id: 'third', recording: false },
    ]);
    expect(await importVoices(project, supply({ second: 5900 }))).toEqual([
      'imported second_voice from second_voice.wav: 5900 ms, estimated 3000 ms',
      'no narration track yet:',
      '  no current recording: third; run krate-demo run <projectDir> --host <exe> --segment third, ' +
        'then import the same folder again',
    ]);
    expect(fs.existsSync(path.join(project.dir, ...TRACK.split('/')))).toBe(false);
    expect((await project.open()).pm.entries().some((e) => e.kind === 'narration-track')).toBe(false);
  });
});

// ---- SC-011 ----------------------------------------------------------------------------------------------------------------

/** Changes the second text; its voice is stale until a recording of the new text is imported. */
async function changeText(project: NarrationTestProject): Promise<void> {
  await project.editText('second', 'A longer text for the second segment.');
  expect(await stateOf(project, 'voice-audio', 'second_voice')).toBe('stale');
}

describe('SC-011: changing one text', () => {
  it('needs_rerecording line', async () => {
    const project = await buildNarrationProject(temp.path, RECORDED);
    await changeText(project);
    // 9700 + 300 ms in 5000 ms: 5000 ms are missing.
    expect(await importVoices(project, supply({ second: 9700 }))).toEqual([
      'imported second_voice from second_voice.wav: 9700 ms, estimated 3000 ms',
      'segment first: starts at 0 ms; no holds; fits',
      'segment second: starts at 5000 ms; holds 5000 ms at the end; needs_rerecording, 5000 ms missing: ' +
        'run krate-demo run <projectDir> --host <exe> --segment second',
      'segment third: starts at 15000 ms; no holds; fits',
      `narration track ${TRACK}: 20000 ms`,
    ]);
    expect(await misfitLines(project)).toEqual([
      `needs_rerecording segment second: 5000 ms missing; krate-demo run "${project.dir}" --host <exe> --segment second`,
    ]);
  });

  it('does_not_fit line', async () => {
    const project = await buildNarrationProject(temp.path, RECORDED);
    await changeText(project);
    // 15700 + 300 ms in 5000 ms: 11000 ms are missing.
    const lines = await importVoices(project, supply({ second: 15_700 }));
    expect(lines.filter((line) => line.startsWith('segment '))).toEqual([
      'segment first: starts at 0 ms; no holds; fits',
      'segment second: starts at 5000 ms; holds 11000 ms at the end; does_not_fit, 11000 ms missing: ' +
        'shorten the text or lengthen the demonstration',
      'segment third: starts at 21000 ms; no holds; fits',
    ]);
    expect(await misfitLines(project)).toEqual([
      'does_not_fit segment second: 11000 ms missing; shorten the text or lengthen the demonstration',
    ]);
  });
});

describe('SC-011: the run that repairs the segment', () => {
  useEngineHarness();
  let host: FakeEngineHost | undefined;

  afterEach(async () => {
    for (const session of host?.sessions ?? []) if (!session.exited) session.process.exitWith(1, null);
    host = undefined;
    await settleEngine();
  });

  it('run --segment on the fake host then gives fits', async () => {
    const project = await buildNarrationProject(temp.path, RECORDED);
    await changeText(project);
    const tool = supply({ second: 9700 });
    await importVoices(project, tool);
    expect(segmentIn(await fitOf(project), 'second').result).toBe('needs_rerecording');
    const others = await recordingsOf(project, ['first', 'third']);

    const fake = fakeEngineHost({ clock: systemClock });
    host = fake;
    const engine = createExecutionEngine({ openHost: fake.openHost, clock: systemClock,
      createCapture: () => scriptedCapture({}, { clock: systemClock }), createNarration: () => createNarrationImporter() });
    const result = await driveEngine(engine.run({ projectDir: project.dir, hostExe: project.hostExe, mode: 'segments',
      segmentIds: ['second'], dryRun: false, env: project.env,
      commandLine: ['krate-demo', 'run', project.dir, '--segment', 'second'] }));
    if (result.kind !== 'ran') throw new Error(`expected a run, got ${JSON.stringify(result).slice(0, 2000)}`);
    expect(result.exitCode, JSON.stringify(result.record.segments)).toBe(0);
    expect(result.record.warnings).toEqual([]);

    const log = readExecutionLog(
      fs.readFileSync(path.join(project.dir, ...expectedPath('execution-log', 'second').split('/')), 'utf8'));
    expect(log.narrationTiming).toMatchObject({ source: 'voice', voiceDurationMs: 9700,
      holds: [{ actionIndex: null, holdMs: 5000 }] });
    expect(segmentIn(await fitOf(project), 'second')).toMatchObject({ contentMs: 10_000, holds: [], result: 'fits', missingMs: 0 });
    expect(await recordingsOf(project, ['first', 'third'])).toEqual(others);
    expect(await misfitLines(project)).toEqual([]);

    // The same folder again: nothing to convert, and the track follows the new recording.
    expect(await stateOf(project, 'narration-track')).toBe('stale');
    expect(await importVoices(project, tool)).toEqual([
      'unchanged second_voice (second_voice.wav)',
      'segment first: starts at 0 ms; no holds; fits',
      'segment second: starts at 5000 ms; no holds; fits',
      'segment third: starts at 15000 ms; no holds; fits',
      `narration track ${TRACK}: 20000 ms`,
    ]);
    expect(await stateOf(project, 'narration-track')).toBe('current');
  });
});
