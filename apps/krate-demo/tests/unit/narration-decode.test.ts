// Reading a voice file (specs/krate-demo-phase14/tasks.md T018; spec FR-009, FR-011, SC-004; plan section 3.8, PD5):
// the two argument lists, what `decodeVoice` refuses, and the real process function on small Node child scripts.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import { decodeArgs, decodeVoice, probeArgs, runAudioTool, SPAWN_OPTIONS } from '../../src/narration/decode.ts';
import type { ToolOutcome, ToolRun } from '../../src/narration/decode.ts';
import { f32leBytes, fakeAudioTool, fakeVoice, recordedVoice, tone, toolOutcome } from '../helpers/fake-audio-tool.ts';
import type { FakeAudioTool, FakeVoice } from '../helpers/fake-audio-tool.ts';
import { stripComments } from '../helpers/strip-comments.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const TOOLS = { ffmpeg: 'C:\\tools\\ffmpeg.exe', ffprobe: 'C:\\tools\\ffprobe.exe' };

type Decoded = Awaited<ReturnType<typeof decodeVoice>>;

async function decode(voice: FakeVoice): Promise<{ result: Decoded; tool: FakeAudioTool }> {
  const tool = fakeAudioTool({ 'voice.wav': voice });
  return { result: await decodeVoice(tool.run, TOOLS, 'C:\\in\\voice.wav', 'wav'), tool };
}

/** The refusal's detail, which is one line; fails when the file was accepted or refused for another reason. */
async function refusal(voice: FakeVoice, reason: string): Promise<string> {
  const { result } = await decode(voice);
  if (result.ok) throw new Error('the file was accepted');
  expect(result.reason).toBe(reason);
  expect(result.detail).toMatch(/^\S.*\S$/);
  return result.detail;
}

describe('the arguments per extension (FR-011, SC-004)', () => {
  // Written by hand from FR-011. The path has a space and a shell character: it stays one element.
  const LISTS = [
    ['.wav', 'wav', 'C:\\my voices\\a & b.wav',
      ['-v', 'error', '-protocol_whitelist', 'file,pipe', '-f', 'wav', '-select_streams', 'a:0', '-show_entries',
        'stream=codec_name,channels:format=format_name,duration', '-of', 'json', 'C:\\my voices\\a & b.wav'],
      ['-nostdin', '-v', 'error', '-xerror', '-protocol_whitelist', 'file,pipe', '-f', 'wav', '-i',
        'C:\\my voices\\a & b.wav', '-map', '0:a:0', '-ar', '48000', '-c:a', 'pcm_f32le', '-f', 'f32le', 'pipe:1']],
    ['.flac', 'flac', 'C:\\my voices\\a & b.flac',
      ['-v', 'error', '-protocol_whitelist', 'file,pipe', '-f', 'flac', '-select_streams', 'a:0', '-show_entries',
        'stream=codec_name,channels:format=format_name,duration', '-of', 'json', 'C:\\my voices\\a & b.flac'],
      ['-nostdin', '-v', 'error', '-xerror', '-protocol_whitelist', 'file,pipe', '-f', 'flac', '-i',
        'C:\\my voices\\a & b.flac', '-map', '0:a:0', '-ar', '48000', '-c:a', 'pcm_f32le', '-f', 'f32le', 'pipe:1']],
    ['.mp3', 'mp3', 'C:\\my voices\\a & b.mp3',
      ['-v', 'error', '-protocol_whitelist', 'file,pipe', '-f', 'mp3', '-select_streams', 'a:0', '-show_entries',
        'stream=codec_name,channels:format=format_name,duration', '-of', 'json', 'C:\\my voices\\a & b.mp3'],
      ['-nostdin', '-v', 'error', '-xerror', '-protocol_whitelist', 'file,pipe', '-f', 'mp3', '-i',
        'C:\\my voices\\a & b.mp3', '-map', '0:a:0', '-ar', '48000', '-c:a', 'pcm_f32le', '-f', 'f32le', 'pipe:1']],
    ['.m4a', 'mov', 'C:\\my voices\\a & b.m4a',
      ['-v', 'error', '-protocol_whitelist', 'file,pipe', '-f', 'mov', '-select_streams', 'a:0', '-show_entries',
        'stream=codec_name,channels:format=format_name,duration', '-of', 'json', 'C:\\my voices\\a & b.m4a'],
      ['-nostdin', '-v', 'error', '-xerror', '-protocol_whitelist', 'file,pipe', '-f', 'mov', '-i',
        'C:\\my voices\\a & b.m4a', '-map', '0:a:0', '-ar', '48000', '-c:a', 'pcm_f32le', '-f', 'f32le', 'pipe:1']],
  ] as const;

  it.each(LISTS)('the arguments per extension: %s', async (extension, format, file, probe, decoded) => {
    expect(probeArgs(format, file)).toEqual(probe);
    expect(decodeArgs(format, file)).toEqual(decoded);

    // The same lists reach the process function: ffprobe first, then FFmpeg, each within 120 s.
    const tool = fakeAudioTool({ [`a & b${extension}`]: fakeVoice(tone(100)) });
    expect((await decodeVoice(tool.run, TOOLS, file, format)).ok).toBe(true);
    expect(tool.calls.map(({ exe, args, timeoutMs }) => ({ exe, args, timeoutMs }))).toEqual([
      { exe: TOOLS.ffprobe, args: probe, timeoutMs: 120_000 },
      { exe: TOOLS.ffmpeg, args: decoded, timeoutMs: 120_000 },
    ]);
  });
});

describe('an accepted file', () => {
  it.each([
    ['wav', 'wav', 'pcm_s16le', 1],
    ['flac', 'flac', 'flac', 1],
    ['mp3', 'mp3', 'mp3', 1],
    ['m4a', 'mov,mp4,m4a,3gp,3g2,mj2', 'aac', 1],
    ['stereo', 'wav', 'pcm_s16le', 2],
  ] as const)('gives container, codec, channels and samples: %s', async (name, container, codec, channels) => {
    const { result } = await decode(recordedVoice(name));
    if (!result.ok) throw new Error(result.detail);
    expect(result).toMatchObject({ container, codec, channels });
    expect(result.samples.length).toBe(60_000 * channels);
  });

  it('the samples are those FFmpeg wrote, also when the bytes do not start at a multiple of four', async () => {
    const samples = tone(50, 2);
    const shifted = new Uint8Array(samples.byteLength + 1);
    shifted.set(f32leBytes(samples), 1);
    const voice = fakeVoice(samples, { channels: 2 });
    const { result } = await decode({ ...voice, decode: toolOutcome({ stdout: shifted.subarray(1) }) });
    if (!result.ok) throw new Error(result.detail);
    expect(result.samples).toEqual(samples);
  });

  it('no declared length skips only the comparison (PD5)', async () => {
    const voice = recordedVoice('noDeclaredLength');
    expect((await decode(voice)).result.ok).toBe(true);
    const broken = recordedVoice('cutFlac').decode;
    expect(await refusal({ ...voice, decode: broken }, 'unreadable_audio')).toContain('invalid residual');
  });
});

describe('unreadable_audio (FR-009, SC-004)', () => {
  it('exit 183 with partial audio', async () => {
    const voice = recordedVoice('cutFlac');
    expect(voice.decode.stdout.length).toBeGreaterThan(0);
    // Windows gives Node all 32 bits of FFmpeg's status; 183 is its low byte, which is what a POSIX shell shows.
    expect((voice.decode.exitCode ?? 0) & 0xff).toBe(183);
    for (const exitCode of [183, voice.decode.exitCode]) {
      const detail = await refusal({ ...voice, decode: { ...voice.decode, exitCode } }, 'unreadable_audio');
      expect(detail).toContain(`exit status ${String(exitCode)}`);
      expect(detail).toContain('invalid residual');
    }
    // The status alone is enough: the whole length arrived, and there is no message.
    const whole = fakeVoice(tone(500));
    await refusal({ ...whole, decode: { ...whole.decode, exitCode: 183 } }, 'unreadable_audio');
  });

  it('stderr text with exit 0', async () => {
    const voice = recordedVoice('stderrWithExit0');
    expect(voice.decode.exitCode).toBe(0);
    expect(await refusal(voice, 'unreadable_audio')).toContain('invalid residual');
  });

  it('any stderr text counts, also when the audio is complete', async () => {
    const voice = fakeVoice(tone(500));
    await refusal({ ...voice, decode: { ...voice.decode, stderr: '\n' } }, 'unreadable_audio');
    await refusal({ ...voice, probe: { ...voice.probe, stderr: 'odd header\n' } }, 'unreadable_audio');
  });

  it('2.48 s decoded of 5.00 s declared, no message', async () => {
    const voice = recordedVoice('cutMp3');
    expect(voice.decode).toMatchObject({ exitCode: 0, stderr: '' });
    const detail = await refusal(voice, 'unreadable_audio');
    expect(detail).toContain('2.48 s');
    expect(detail).toContain('5.00 s');
    expect(detail).toContain('WAV or FLAC');
  });

  it('timeout', async () => {
    const voice = fakeVoice(tone(500));
    const stopped = toolOutcome({ exitCode: null, timedOut: true });
    expect(await refusal({ ...voice, decode: stopped }, 'unreadable_audio')).toContain('120 s');
    const { result, tool } = await decode({ ...voice, probe: stopped });
    expect(result).toMatchObject({ ok: false, reason: 'unreadable_audio' });
    expect(tool.decodeCalls).toEqual([]);
  });

  it('no audio stream, and a file ffprobe cannot read: 0 FFmpeg calls', async () => {
    expect(await refusal(recordedVoice('noAudioStream'), 'unreadable_audio')).toContain('no audio stream');
    expect(await refusal(recordedVoice('textFile'), 'unreadable_audio')).toContain('exit status 1');
    for (const name of ['noAudioStream', 'textFile']) {
      expect((await decode(recordedVoice(name))).tool.decodeCalls).toEqual([]);
    }
  });

  it('exactly 100 ms short passes, more does not', async () => {
    const frames = 4900 * 48;
    for (const channels of [1, 2]) {
      const options = { channels, declaredMs: 5000 };
      expect((await decode(fakeVoice(new Float32Array(frames * channels), options))).result.ok).toBe(true);
      await refusal(fakeVoice(new Float32Array((frames - 1) * channels), options), 'unreadable_audio');
    }
  });

  it('an unknown error is reported, never thrown', async () => {
    const failed = toolOutcome({ exitCode: null, error: 'spawn UNKNOWN' });
    const voice = fakeVoice(tone(500));
    expect(await refusal({ ...voice, probe: failed }, 'unreadable_audio')).toContain('spawn UNKNOWN');
    expect(await refusal({ ...voice, decode: failed }, 'unreadable_audio')).toContain('spawn UNKNOWN');
  });

  it.each([
    '', 'not JSON', 'null',
    '{"streams":[{"channels":1}],"format":{"format_name":"wav"}}',
    '{"streams":[{"codec_name":"flac","channels":0}],"format":{"format_name":"flac"}}',
    '{"streams":[{"codec_name":"flac","channels":1}]}',
  ])('an ffprobe answer without the facts is refused: %j', async (stdout) => {
    await refusal({ ...fakeVoice(tone(500)), probe: toolOutcome({ stdout: Buffer.from(stdout) }) }, 'unreadable_audio');
  });

  it('output that ends inside a sample is refused', async () => {
    const voice = fakeVoice(tone(500));
    const stdout = voice.decode.stdout.subarray(0, -2);
    await refusal({ ...voice, decode: toolOutcome({ stdout }) }, 'unreadable_audio');
  });
});

describe('unsupported_channels and voice_too_long (FR-009, FR-011)', () => {
  it('three channels: 0 FFmpeg calls', async () => {
    const { result, tool } = await decode(recordedVoice('threeChannels'));
    expect(result).toMatchObject({ ok: false, reason: 'unsupported_channels' });
    expect(tool.probeCalls.length).toBe(1);
    expect(tool.decodeCalls).toEqual([]);
  });

  it.each([1, 2])('120000 ms passes, one frame more is voice_too_long: %i channel(s)', async (channels) => {
    const frames = 120_000 * 48;
    const { result, tool } = await decode(fakeVoice(new Float32Array(frames * channels), { channels }));
    expect(result.ok).toBe(true);
    expect(tool.decodeCalls[0]?.maxStdoutBytes).toBe(frames * channels * 4);
    const longer = fakeVoice(new Float32Array((frames + 1) * channels), { channels });
    expect(await refusal(longer, 'voice_too_long')).toContain('120 s');
  });
});

describe('the process function (plan section 3.8)', () => {
  const temp = useTempDir('krate-demo-p14-decode-');
  const TEST_TIMEOUT_MS = 30_000;

  /** Runs a child script with Node itself. */
  function runScript(source: string, scriptArgs: readonly string[] = [],
    limits: Partial<Pick<ToolRun, 'timeoutMs' | 'maxStdoutBytes'>> = {}): Promise<ToolOutcome> {
    const script = path.join(temp.path, 'child.cjs');
    fs.writeFileSync(script, source);
    return runAudioTool({
      exe: process.execPath, args: [script, ...scriptArgs], timeoutMs: 20_000, maxStdoutBytes: 1 << 20, ...limits,
    });
  }

  /** The child printed its process ID and a line feed first. */
  function expectEnded(outcome: ToolOutcome): void {
    const pid = Number(/^(\d+)\n/.exec(Buffer.from(outcome.stdout).toString('latin1'))?.[1]);
    expect(pid).toBeGreaterThan(0);
    expect(() => process.kill(pid, 0)).toThrow(/ESRCH/);
  }

  it('the process function uses no shell', () => {
    expect(SPAWN_OPTIONS.shell).toBe(false);
    expect(SPAWN_OPTIONS).toEqual({ shell: false, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
    const file = path.join(import.meta.dirname, '../../src/narration/decode.ts');
    const source = stripComments(fs.readFileSync(file, 'utf8'));
    expect(source.match(/\bspawn\(/g)).toHaveLength(1);
    expect(source).toContain('spawn(run.exe, run.args, { ...SPAWN_OPTIONS, stdio: [...SPAWN_OPTIONS.stdio] })');
    // No other way to start a process is imported.
    expect(source.match(/child_process/g)).toHaveLength(1);
    expect(source).toMatch(/^import \{ spawn \} from 'node:child_process';\r?$/m);
  });

  it('gives the exit status and stderr', async () => {
    const outcome = await runScript(`process.stderr.write('größer\\n'); process.exitCode = 183;`);
    expect(outcome).toMatchObject({ exitCode: 183, timedOut: false, overflow: false, stderr: 'größer\n' });
    expect(outcome.stdout.length).toBe(0);
    expect(outcome.error).toBeUndefined();
  }, TEST_TIMEOUT_MS);

  it('passes an argument with spaces and shell characters as it is', async () => {
    const argument = 'C:\\a b\\%PATH% & "c" | d.wav';
    const outcome = await runScript('process.stdout.write(process.argv[2]);', [argument]);
    expect(Buffer.from(outcome.stdout).toString('utf8')).toBe(argument);
  }, TEST_TIMEOUT_MS);

  it('gives binary output unchanged, up to exactly the limit', async () => {
    const bytes = 256 * 1000;
    const outcome = await runScript(
      `process.stdout.write(Buffer.from(Uint8Array.from({ length: ${String(bytes)} }, (_, i) => i % 256)));`,
      [], { maxStdoutBytes: bytes });
    expect(outcome).toMatchObject({ exitCode: 0, overflow: false, stderr: '' });
    expect(outcome.stdout.length).toBe(bytes);
    expect(outcome.stdout.every((byte, i) => byte === i % 256)).toBe(true);
  }, TEST_TIMEOUT_MS);

  it('a timeout ends the child', async () => {
    const outcome = await runScript(`process.stdout.write(process.pid + '\\n'); setInterval(() => {}, 1000);`,
      [], { timeoutMs: 3000 });
    expect(outcome).toMatchObject({ timedOut: true, overflow: false, exitCode: null });
    expectEnded(outcome);
  }, TEST_TIMEOUT_MS);

  it('an overflow ends the child', async () => {
    const maxStdoutBytes = 1 << 20;
    const outcome = await runScript(`process.stdout.write(process.pid + '\\n');
      const block = Buffer.alloc(65536);
      (function next() { process.stdout.write(block, next); })();`, [], { maxStdoutBytes });
    expect(outcome).toMatchObject({ timedOut: false, overflow: true, exitCode: null });
    expect(outcome.stdout.length).toBeLessThanOrEqual(maxStdoutBytes);
    expectEnded(outcome);
  }, TEST_TIMEOUT_MS);

  it('an executable that does not exist, or is none, is an error in the outcome', async () => {
    const run = { args: [], timeoutMs: 20_000, maxStdoutBytes: 1024 };
    const missing = await runAudioTool({ ...run, exe: path.join(temp.path, 'missing.exe') });
    expect(missing).toMatchObject({ exitCode: null, timedOut: false, overflow: false });
    expect(missing.error).toContain('ENOENT');

    const text = path.join(temp.path, 'text.exe');
    fs.writeFileSync(text, 'not a program');
    const unusable = await runAudioTool({ ...run, exe: text });
    expect(unusable.exitCode).toBeNull();
    expect(unusable.error).toContain('spawn');
  }, TEST_TIMEOUT_MS);
});
