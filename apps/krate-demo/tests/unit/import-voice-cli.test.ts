// `krate-demo import-voice` (specs/krate-demo-phase14/tasks.md T051; plan sections 3.9 "beginWrite" and 3.13; spec FR-007,
// FR-010, FR-013, FR-015, FR-035, the command halves of SC-003 to SC-005): the exit status, the printed lines, the lock,
// `--from`, the report, `--confirm-text` and the track. What the importer alone proves is in narration-import.test.ts and
// narration-import-refusals.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeEach, describe, expect, it } from 'vitest';

import { importVoiceCommand } from '../../src/cli/import-voice.ts';
import { IMPORT_VOICE_USAGE } from '../../src/cli/usage.ts';
import type { RunLock } from '../../src/engine/jobs.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { voiceStates } from '../../src/narration/voice-asset.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import type { NarrationFs } from '../../src/narration/wav-writer.ts';
import { TEST_RUN_ID } from '../helpers/engine-run-context.ts';
import { fakeAudioTool, fakeVoice, tone } from '../helpers/fake-audio-tool.ts';
import type { FakeAudioTool, FakeVoice } from '../helpers/fake-audio-tool.ts';
import { listTree } from '../helpers/listing.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationSegmentOptions, NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-import-cli-');

/** A pid no process has (engine-run-events.test.ts uses the same one). */
const DEAD_PID = 2147483644;
const NO_VOICE = { state: 'missing' } as const;

let toolsDir: string;
let recordings: string;

beforeEach(() => {
  // tasks.md correction 11: the tools exist and are never started.
  toolsDir = path.join(temp.path, 'tools');
  recordings = path.join(temp.path, 'recordings');
  for (const dir of [toolsDir, recordings]) fs.mkdirSync(dir);
  for (const name of ['ffmpeg.exe', 'ffprobe.exe']) fs.writeFileSync(path.join(toolsDir, name), '');
});

type Voices = Readonly<Record<string, FakeVoice>>;

/** Puts one source file per voice into the user's folder. */
function addSources(voices: Voices): Voices {
  for (const name of Object.keys(voices)) fs.writeFileSync(path.join(recordings, name), `source ${name}`);
  return voices;
}

interface Outcome { readonly code: number; readonly stdout: string; readonly stderr: string }

interface CommandOptions {
  /** Default: the folder with the test's sources. */
  readonly from?: string;
  readonly extra?: readonly string[];
  readonly fs?: NarrationFs;
}

async function importWith(project: NarrationTestProject, tool: FakeAudioTool, options: CommandOptions = {}): Promise<Outcome> {
  let stdout = '';
  let stderr = '';
  const code = await importVoiceCommand([project.dir, '--from', options.from ?? recordings, ...(options.extra ?? [])], {
    cwd: temp.path,
    env: { ...project.env, KRATE_DEMO_FFMPEG: toolsDir },
    stdout: (t) => {
      stdout += t;
    },
    stderr: (t) => {
      stderr += t;
    },
  }, { createNarration: () => createNarrationImporter({ runTool: tool.run, fs: options.fs ?? nodeNarrationFs }) });
  return { code, stdout, stderr };
}

const lockFile = (project: NarrationTestProject): string => path.join(project.dir, 'execution', 'run.lock');

function writeLock(project: NarrationTestProject, pid: number): void {
  const lock: RunLock = { schemaVersion: 1, runId: TEST_RUN_ID, pid, startedAt: '2026-12-20T10:00:00.000Z',
    commandLine: ['krate-demo', 'run'] };
  fs.writeFileSync(lockFile(project), JSON.stringify(lock));
}

/** Names and bytes, without the times: taking and removing the lock touches its folder. */
const contents = (): readonly unknown[] => listTree(temp.path).map((e) => [e.path, e.kind, e.sha256]);

const states = async (project: NarrationTestProject): Promise<readonly string[]> =>
  [...(await voiceStates(await project.open())).values()].map((s) => s.state);

/** Runs `act` once, while the first file is decoded; `after` is the tree as `act` left it. */
function whileDecoding(voices: Voices, act: () => void | Promise<void>): { readonly tool: FakeAudioTool; readonly after: () => readonly unknown[] } {
  let seen: readonly unknown[] | undefined;
  const tool = fakeAudioTool(voices, async (_run, kind) => {
    if (kind !== 'decode' || seen !== undefined) return;
    await act();
    seen = contents();
  });
  return {
    tool,
    after: () => {
      if (seen === undefined) throw new Error('no file was decoded');
      return seen;
    },
  };
}

describe('refusals before any tool runs', () => {
  const TWO: readonly NarrationSegmentOptions[] = [
    { id: 'first', recording: false }, { id: 'second', voice: NO_VOICE, recording: false },
  ];

  /** The command refuses with `code`, calls no tool and leaves every file, date included, as it was. */
  async function refused(project: NarrationTestProject, code: number, options: CommandOptions = {}): Promise<string> {
    const tool = fakeAudioTool(addSources({ 'second_voice.wav': fakeVoice(tone(800)) }));
    const before = listTree(temp.path);
    const outcome = await importWith(project, tool, options);
    expect(outcome.code, outcome.stderr).toBe(code);
    expect(outcome.stdout).toBe('');
    expect(tool.calls).toEqual([]);
    expect(listTree(temp.path)).toEqual(before);
    return outcome.stderr;
  }

  it.each(['the voice folder', 'another letter case', 'a junction'])('refuses --from inside the project: %s', async (how) => {
    const project = await buildNarrationProject(temp.path, TWO);
    const voice = path.join(project.dir, 'voice');
    const link = path.join(temp.path, 'link');
    if (how === 'a junction') temp.junction(link, voice);
    const from = how === 'a junction' ? link : how === 'another letter case' ? voice.toUpperCase() : voice;
    expect(await refused(project, 1, { from }))
      .toBe('krate-demo import-voice: the --from folder is inside the project; choose a folder outside it\n');
  });

  it.each(['missing', 'stale', 'invalid'])('refuses without a current valid report: %s', async (how) => {
    const project = await buildNarrationProject(temp.path, TWO);
    if (how === 'missing') {
      fs.rmSync(path.join(project.dir, 'validation', 'validation-report.json'));
    } else if (how === 'stale') {
      fs.appendFileSync(project.paths.demo, '\n');
    } else {
      await expect(project.editDemo((d) => ({ ...d, targetDurationMs: -1 }))).rejects.toThrow('validate exited 1');
    }
    expect(await refused(project, 1)).toMatch(/^krate-demo import-voice: E_\w+: .*krate-demo validate.*\n$/);
  });

  it('live lock exits 6', async () => {
    const project = await buildNarrationProject(temp.path, TWO);
    writeLock(project, process.pid);
    const stderr = await refused(project, 6);
    expect(stderr).toContain('krate-demo import-voice: precondition_failed: lock_held: ');
    expect(stderr).toContain(`pid ${String(process.pid)}`);
  });

  it('an unreadable lock exits 6', async () => {
    const project = await buildNarrationProject(temp.path, TWO);
    fs.writeFileSync(lockFile(project), 'not JSON');
    expect(await refused(project, 6)).toContain('lock_held');
  });

  it('unknown --confirm-text exits 2', async () => {
    const project = await buildNarrationProject(temp.path, TWO);
    // A segment's own ID is not its narration's ID.
    const stderr = await refused(project, 2, { extra: ['--confirm-text', 'second_voice', '--confirm-text', 'second'] });
    expect(stderr).toMatch(/^krate-demo import-voice: .*'second'/);
    expect(stderr).not.toContain("'second_voice'");
    expect(stderr.endsWith(`${IMPORT_VOICE_USAGE}\n`)).toBe(true);
  });
});

describe('refusals after a file was read', () => {
  const FIRST_NEW: readonly NarrationSegmentOptions[] = [
    { id: 'first', voice: NO_VOICE, recording: false }, { id: 'second', recording: false },
  ];
  const oneVoice = (): Voices => addSources({ 'first_voice.wav': fakeVoice(tone(800)) });

  it('a refused file exits 1 with file name and reason on one line each', async () => {
    const project = await buildNarrationProject(temp.path, FIRST_NEW);
    const voices = addSources({ 'first_voice.wav': fakeVoice(new Float32Array(480)), 'second_voice.ogg': fakeVoice(tone(800)) });
    const before = contents();
    const { code, stdout, stderr } = await importWith(project, fakeAudioTool(voices));
    expect(code).toBe(1);
    expect(stdout).toBe('');
    const lines = stderr.trimEnd().split('\n');
    expect(lines).toHaveLength(2);
    expect(lines[0]).toMatch(/^krate-demo import-voice: first_voice\.wav: voice_empty: ./);
    expect(lines[1]).toMatch(/^krate-demo import-voice: second_voice\.ogg: unsupported_format: ./);
    expect(contents()).toEqual(before);
  });

  it('a refused import lists the ignored files after the refusals', async () => {
    const project = await buildNarrationProject(temp.path, FIRST_NEW);
    const voices = addSources({ 'first_voice.wav': fakeVoice(new Float32Array(480)) });
    for (const name of ['notes.md', 'cover.png']) fs.writeFileSync(path.join(recordings, name), 'x');
    const { code, stdout, stderr } = await importWith(project, fakeAudioTool(voices));
    expect({ code, stdout }).toEqual({ code: 1, stdout: '' });
    const lines = stderr.trimEnd().split('\n');
    expect(lines[0]).toMatch(/^krate-demo import-voice: first_voice\.wav: voice_empty: ./);
    expect(lines.slice(1)).toEqual(['krate-demo import-voice: ignored cover.png', 'krate-demo import-voice: ignored notes.md']);
  });

  it('missing tools exit 1 with the install hint', async () => {
    const project = await buildNarrationProject(temp.path, FIRST_NEW);
    fs.rmSync(path.join(toolsDir, 'ffprobe.exe'));
    const tool = fakeAudioTool(oneVoice());
    const before = contents();
    const { code, stderr } = await importWith(project, tool);
    expect(code).toBe(1);
    expect(stderr).toMatch(/^krate-demo import-voice: .*ffprobe/i);
    expect(tool.calls).toEqual([]);
    expect(contents()).toEqual(before);
  });

  it('a lock that appears while a file is decoded exits 6', async () => {
    const project = await buildNarrationProject(temp.path, FIRST_NEW);
    const { tool, after } = whileDecoding(oneVoice(), () => {
      writeLock(project, process.pid);
    });
    const { code, stdout, stderr } = await importWith(project, tool);
    expect(code).toBe(6);
    expect(stdout).toBe('');
    expect(stderr).toContain('krate-demo import-voice: precondition_failed: lock_held: ');
    expect(contents()).toEqual(after()); // the other command's lock included
  });

  const CHANGED = 'krate-demo import-voice: the project changed while the files were converted; run import-voice again\n';

  it('demo.json changed while a file was decoded: exit 1', async () => {
    const project = await buildNarrationProject(temp.path, FIRST_NEW);
    const { tool, after } = whileDecoding(oneVoice(), () => project.editText('first', 'Another sentence.'));
    const { code, stdout, stderr } = await importWith(project, tool);
    expect({ code, stdout, stderr }).toEqual({ code: 1, stdout: '', stderr: CHANGED });
    expect(contents()).toEqual(after());
  });

  it('a voice recorded by another import while a file was decoded: exit 1', async () => {
    const project = await buildNarrationProject(temp.path, FIRST_NEW);
    const { tool, after } = whileDecoding(oneVoice(), () => project.replaceVoice('second', 2000));
    const { code, stderr } = await importWith(project, tool);
    expect({ code, stderr }).toEqual({ code: 1, stderr: CHANGED });
    expect(contents()).toEqual(after());
  });
});

describe('the import', () => {
  it('prints duration beside estimate', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'first', voice: NO_VOICE, estimatedDurationMs: 1500 }, { id: 'second', voice: NO_VOICE, estimatedDurationMs: 2700 },
    ]);
    const voices = addSources({ 'first_voice.wav': fakeVoice(tone(1250)), 'second_voice.flac': fakeVoice(tone(3000)) });
    fs.writeFileSync(path.join(recordings, 'notes.md'), 'x');
    const { code, stdout, stderr } = await importWith(project, fakeAudioTool(voices));
    expect({ code, stderr }).toEqual({ code: 0, stderr: '' });
    const lines = stdout.split('\n');
    expect(lines).toContain('imported first_voice from first_voice.wav: 1250 ms, estimated 1500 ms');
    expect(lines).toContain('imported second_voice from second_voice.flac: 3000 ms, estimated 2700 ms');
    expect(lines).toContain('ignored notes.md');
    expect(stdout).not.toContain(temp.path);
    expect(await states(project)).toEqual(['current', 'current']);
  });

  it('prints the warnings and the forgotten voices, and exits 0', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }, { id: 'second' }]);
    await project.editDemo((d) => ({ ...d, segments: d.segments.slice(0, 1), narration: d.narration.slice(0, 1),
      targetDurationMs: 5000 }));
    const late = new Float32Array(48 * 1600);
    late.set(tone(800, 1, 1), 48 * 800);
    late[48 * 1000] = 1;
    const { code, stdout, stderr } = await importWith(project, fakeAudioTool(addSources({ 'first_voice.wav': fakeVoice(late) })));
    expect({ code, stderr }).toEqual({ code: 0, stderr: '' });
    expect(stdout).toMatch(/^warning first_voice: voice_at_full_scale: ./m);
    expect(stdout).toMatch(/^warning first_voice: voice_starts_late: ./m);
    expect(stdout).toMatch(/^forgotten second_voice\b/m);
    expect(fs.existsSync(path.join(project.dir, 'voice', 'second_voice.wav'))).toBe(true);
    // The removed segment's execution log would block the track; only a run forgets it.
    expect(stdout).toMatch(/still recorded: second; run krate-demo run <projectDir> --host <exe> --segment first\b/);
  });

  it('only an old recording exits 0, and --confirm-text accepts it', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }]);
    const voices = addSources({ 'first_voice.wav': fakeVoice(tone(800)) });
    expect((await importWith(project, fakeAudioTool(voices))).code).toBe(0);
    await project.editText('first', 'Another sentence.');

    const skipped = await importWith(project, fakeAudioTool(voices));
    expect({ code: skipped.code, stderr: skipped.stderr }).toEqual({ code: 0, stderr: '' });
    expect(skipped.stdout).toMatch(/^skipped first_voice \(first_voice\.wav\): voice_recorded_for_old_text: .*--confirm-text first_voice/m);
    expect(skipped.stdout).toContain('first_voice (stale)');
    expect(await states(project)).toEqual(['stale']);

    const confirmed = await importWith(project, fakeAudioTool(voices), { extra: ['--confirm-text', 'first_voice'] });
    expect(confirmed.code).toBe(0);
    expect(await states(project)).toEqual(['current']);
  });

  it('a failed step names replaced and not replaced assets, exit 1, and the lock is gone', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'first', voice: NO_VOICE }, { id: 'second', voice: NO_VOICE }, { id: 'third', voice: NO_VOICE },
    ]);
    const voices = addSources({ 'first_voice.wav': fakeVoice(tone(800)), 'second_voice.wav': fakeVoice(tone(900)),
      'third_voice.wav': fakeVoice(tone(1000)) });
    let lockedDuringWrite = false;
    const failing: NarrationFs = {
      ...nodeNarrationFs,
      rename: (from, to) => {
        if (path.basename(to) !== 'second_voice.wav') return nodeNarrationFs.rename(from, to);
        lockedDuringWrite = fs.existsSync(lockFile(project));
        return Promise.reject(Object.assign(new Error('EIO: injected'), { code: 'EIO' }));
      },
    };
    const { code, stdout, stderr } = await importWith(project, fakeAudioTool(voices), { fs: failing });
    expect({ code, stdout }).toEqual({ code: 1, stdout: '' });
    expect(stderr).toMatch(/^krate-demo import-voice: voice_write_failed: .*second_voice\.wav.*EIO: injected$/m);
    expect(stderr).toMatch(/^replaced: first_voice$/m);
    expect(stderr).toMatch(/^not replaced: second_voice, third_voice$/m);
    expect(await states(project)).toEqual(['current', 'missing', 'missing']);
    expect(lockedDuringWrite).toBe(true);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });

  it('a recording made while a file is decoded keeps its entries', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }, { id: 'second', recording: false }]);
    const { tool } = whileDecoding(addSources({ 'first_voice.wav': fakeVoice(tone(800)) }), () => project.recordSegment('second'));
    const { code, stderr } = await importWith(project, tool);
    expect({ code, stderr }).toEqual({ code: 0, stderr: '' });
    const { pm } = await project.open();
    const ids = pm.entries().map((e) => `${e.kind}:${e.key ?? ''}`);
    for (const id of ['execution-log:second', 'screen-recording:second', 'plugin-audio:second', 'voice-audio:first_voice']) {
      expect(ids).toContain(id);
    }
  });

  it('a stale lock is recovered and the import goes on', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }]);
    writeLock(project, DEAD_PID);
    const { code, stderr } = await importWith(project, fakeAudioTool(addSources({ 'first_voice.wav': fakeVoice(tone(800)) })));
    expect(code, stderr).toBe(0);
    // The dead run left no record, which `recoverStale` warns about.
    expect(stderr).toMatch(/^krate-demo import-voice: warning: recovered_lock_without_record: .*\n$/);
    expect(await states(project)).toEqual(['current']);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });
});

describe('the narration track (FR-035)', () => {
  const trackFile = (project: NarrationTestProject): string => path.join(project.dir, 'media', 'narration.wav');

  it('builds the track and prints each start, hold and result; the lock is gone after success', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }, { id: 'second' }]);
    let lockedDuringTrack = false;
    const watching: NarrationFs = {
      ...nodeNarrationFs,
      rename: (from, to) => {
        if (path.basename(to) === 'narration.wav') lockedDuringTrack = fs.existsSync(lockFile(project));
        return nodeNarrationFs.rename(from, to);
      },
    };
    // 5900 ms of speech and the 300 ms pause in 5000 ms of content: 1200 ms are missing.
    const voices = addSources({ 'first_voice.wav': fakeVoice(tone(5900)) });
    const { code, stdout, stderr } = await importWith(project, fakeAudioTool(voices), { fs: watching });
    expect({ code, stderr }).toEqual({ code: 0, stderr: '' });
    const lines = stdout.split('\n');
    expect(lines).toContain('segment first: starts at 0 ms; holds 1200 ms at the end; fits');
    expect(lines).toContain('segment second: starts at 6200 ms; no holds; fits');
    expect(lines).toContain('narration track media/narration.wav: 11200 ms');
    const status = await (await project.open()).pm.status();
    expect(status.lines.find((l) => l.kind === 'narration-track')?.state).toBe('current');
    expect(lockedDuringTrack).toBe(true);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });

  it('a freeze at a narration wait is named there (specs/krate-demo-phase22 FR-018)', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE, actions: [
      { type: 'wait', durationMs: 3000, untilNarrationEnds: true },
      { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 },
      { type: 'wait', durationMs: 4000 },
    ] }, { id: 'second', voice: { durationMs: 5200 } }]);
    // 4000 ms of speech and the 300 ms pause in the 3000 ms of the wait; the second voice is 200 ms longer than its segment.
    const { code, stdout } = await importWith(project, fakeAudioTool(addSources({ 'first_voice.wav': fakeVoice(tone(4000)) })));
    expect(code).toBe(0);
    const lines = stdout.split('\n');
    expect(lines).toContain('segment first: starts at 0 ms; holds 1300 ms at the narration wait; fits');
    expect(lines).toContain('segment second: starts at 8300 ms; holds 200 ms at the end; fits');
  });

  it('one recording missing: no track', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }, { id: 'second', recording: false }]);
    const { code, stdout } = await importWith(project, fakeAudioTool(addSources({ 'first_voice.wav': fakeVoice(tone(800)) })));
    expect(code).toBe(0);
    expect(stdout).toContain('no narration track yet');
    expect(stdout).toMatch(/no current recording: second; run krate-demo run <projectDir> --host <exe> --segment second\b/);
    expect(stdout).not.toMatch(/^segment /m);
    expect(fs.existsSync(trackFile(project))).toBe(false);
  });

  it('one voice missing: no track, exit 0', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }, { id: 'second', voice: NO_VOICE }]);
    const { code, stdout } = await importWith(project, fakeAudioTool(addSources({ 'first_voice.wav': fakeVoice(tone(800)) })));
    expect(code).toBe(0);
    expect(stdout).toMatch(/no current voice file: second_voice \(missing\); .*krate-demo import-voice <projectDir> --from <dir>/);
    expect(fs.existsSync(trackFile(project))).toBe(false);
  });

  it('a narration that does not fit is named with its missing time, exit 0', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }]);
    // One hold point: 4000 ms more than a freeze allows and live holds do not, then more than both allow.
    addSources({ 'first_voice.wav': fakeVoice(tone(9000)) });
    const again = await importWith(project, fakeAudioTool({ 'first_voice.wav': fakeVoice(tone(9000)) }));
    expect(again.code).toBe(0);
    expect(again.stdout).toMatch(/^segment first: .*; needs_rerecording, 4000 ms missing: run krate-demo run <projectDir> --host <exe> --segment first$/m);

    fs.writeFileSync(path.join(recordings, 'first_voice.wav'), 'another take');
    const never = await importWith(project, fakeAudioTool({ 'first_voice.wav': fakeVoice(tone(16_000)) }));
    expect(never.code).toBe(0);
    expect(never.stdout).toMatch(/^segment first: .*; does_not_fit, 11000 ms missing: shorten the text or lengthen the demonstration$/m);
  });

  it('a track that cannot be written exits 1 after the import is printed, and the lock is gone', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'first', voice: NO_VOICE }]);
    const failing: NarrationFs = {
      ...nodeNarrationFs,
      rename: (from, to) => path.basename(to) === 'narration.wav'
        ? Promise.reject(Object.assign(new Error('EIO: injected'), { code: 'EIO' }))
        : nodeNarrationFs.rename(from, to),
    };
    const voices = addSources({ 'first_voice.wav': fakeVoice(tone(800)) });
    const { code, stdout, stderr } = await importWith(project, fakeAudioTool(voices), { fs: failing });
    expect(code).toBe(1);
    expect(stdout).toMatch(/^imported first_voice /m);
    expect(stderr).toMatch(/^krate-demo import-voice: .*narration\.wav.*EIO: injected\n$/);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });
});
