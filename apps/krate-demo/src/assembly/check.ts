// The check of a finished video against its assembly (specs/krate-demo-phase15/plan.md section 3.7 `checkVideo`; FR-053).

import * as path from 'node:path';

import type { RenderContext } from './deps.ts';
import { AssemblyError } from './errors.ts';
import { requireEnded, requireSuccess } from './ffmpeg.ts';
import type { ToolEnd } from './ffmpeg.ts';
import type { Assembly } from './index.ts';
import { readMp4Facts } from './mp4-boxes.ts';

const LOCAL_MP4 = ['-protocol_whitelist', 'file', '-f', 'mov'];
/** Sorted. The chapters are also a text track, which ffprobe calls `data`. */
const STREAM_KINDS = 'audio, data, video';
const CHAPTER_TOLERANCE_MS = 1;

type Stream = Readonly<Record<string, unknown>>;
/** What is read of ffprobe's JSON (https://ffmpeg.org/ffprobe.html). Its times are seconds, as text. */
interface Probe {
  readonly streams: readonly Stream[];
  readonly chapters: readonly {
    readonly start_time?: unknown; readonly end_time?: unknown; readonly tags?: { readonly title?: unknown };
  }[];
}

/** The wrong facts, one line each. */
class Findings {
  readonly #lines: string[] = [];
  readonly #file: string;

  constructor(file: string) {
    this.#file = file;
  }

  add(what: string, measured: unknown, expected: string): void {
    this.#lines.push(`${what} is ${String(measured)}, expected ${expected}`);
  }

  equal(what: string, measured: unknown, expected: string | number): void {
    if (String(measured) !== String(expected)) this.add(what, measured, String(expected));
  }

  /** `measured` is in seconds. Compared in whole microseconds, which is ffprobe's precision. */
  time(what: string, measured: unknown, expectedMs: number, toleranceMs: number): void {
    const differenceUs = Math.abs(Math.round(Number(measured) * 1e6) - Math.round(expectedMs * 1000));
    // A missing time gives NaN, which is not within the tolerance either.
    if (differenceUs <= toleranceMs * 1000) return;
    this.add(what, measured, `${(expectedMs / 1000).toFixed(6)} (seconds, within ${toleranceMs.toFixed(1)} ms)`);
  }

  throwIfAny(): void {
    if (this.#lines.length === 0) return;
    throw new AssemblyError('check_failed', `the finished video ${this.#file} failed its check:\n${this.#lines.join('\n')}`);
  }
}

function readProbe(end: ToolEnd): Probe {
  requireSuccess(end, 'ffprobe');
  try {
    const { streams = [], chapters = [] } = JSON.parse(end.stdout) as Partial<Probe>;
    return { streams, chapters };
  } catch (error) {
    throw new AssemblyError('tool_failed', 'the answer of ffprobe is no JSON object', { cause: error });
  }
}

function checkStreams(streams: readonly Stream[], { format, totalFrames }: Assembly, findings: Findings): void {
  findings.equal('the list of streams', streams.map((s) => String(s['codec_type'])).sort().join(', '), STREAM_KINDS);
  findings.throwIfAny(); // the facts below need one stream of each kind
  const only = (kind: string): Stream => streams.find((s) => s['codec_type'] === kind) ?? {};
  const video = only('video');
  const audio = only('audio');
  const frameRate = `${String(format.frameRate)}/1`;
  const frameMs = 1000 / format.frameRate;

  findings.equal('the video codec', video['codec_name'], format.videoCodec);
  findings.equal('the width', video['width'], format.width);
  findings.equal('the height', video['height'], format.height);
  findings.equal('the pixel format', video['pix_fmt'], 'yuv420p');
  findings.equal('the frame rate', video['r_frame_rate'], frameRate);
  findings.equal('the average frame rate', video['avg_frame_rate'], frameRate);
  findings.equal('the colour space', video['color_space'], 'bt709');
  findings.equal('the colour range', video['color_range'], 'tv');
  findings.time('the duration of the video stream', video['duration'], totalFrames * frameMs, frameMs);

  findings.equal('the audio codec', audio['codec_name'], format.audioCodec);
  findings.equal('the audio sample rate', audio['sample_rate'], format.audioRate);
  findings.equal('the number of audio channels', audio['channels'], 2);
  findings.time('the duration of the audio stream', audio['duration'], totalFrames * frameMs, frameMs);
}

function checkChapters(chapters: Probe['chapters'], expected: Assembly['chapters'], findings: Findings): void {
  findings.equal('the number of chapters', chapters.length, expected.length);
  if (chapters.length !== expected.length) return; // a missing one would make every later one wrong
  for (const [i, { title, startMs, endMs }] of expected.entries()) {
    const chapter = chapters[i];
    const name = `chapter ${String(i + 1)}`;
    findings.equal(`the title of ${name}`, JSON.stringify(chapter?.tags?.title), JSON.stringify(title));
    findings.time(`the start of ${name}`, chapter?.start_time, startMs, CHAPTER_TOLERANCE_MS);
    findings.time(`the end of ${name}`, chapter?.end_time, endMs, CHAPTER_TOLERANCE_MS);
  }
}

/** FR-051 of phase 22. `file` is absolute. */
async function checkBoxes(file: string, findings: Findings): Promise<void> {
  const { editLists, indexBeforeMedia } = await readMp4Facts(file);
  findings.equal('the number of edit lists', editLists, 0);
  findings.equal('the index', `${indexBeforeMedia ? 'before' : 'after'} the media data`, 'before the media data');
}

/**
 * `file` is as seen from the work folder. Rejects with AssemblyError `check_failed`, which names the measured and the
 * expected value of every wrong fact. A file whose streams or chapters are wrong is not decoded.
 */
export async function checkVideo(file: string, assembly: Assembly, ctx: RenderContext): Promise<void> {
  const findings = new Findings(file);
  const start = (exe: string, args: readonly string[]): Promise<ToolEnd> =>
    ctx.run({ exe, args, cwd: ctx.work, env: ctx.env, signal: ctx.signal }, ctx.clock);

  const { streams, chapters } = readProbe(await start(ctx.tools.ffprobe,
    ['-v', 'error', ...LOCAL_MP4, '-show_streams', '-show_format', '-show_chapters', '-of', 'json', file]));
  checkStreams(streams, assembly, findings);
  checkChapters(chapters, assembly.chapters, findings);
  if (assembly.format.editList === false) await checkBoxes(path.join(ctx.work, file), findings);
  findings.throwIfAny();

  const decode = await start(ctx.tools.ffmpeg, ['-hide_banner', '-nostdin', '-v', 'error', '-xerror',
    '-progress', 'pipe:1', ...LOCAL_MP4, '-i', file, '-f', 'null', '-']);
  requireEnded(decode, 'the full decode of the finished video');
  findings.equal('the exit status of the full decode', decode.exitCode, 0);
  if (decode.stderrTail !== '') findings.add('the error output of the full decode', decode.stderrTail.trim(), 'none');
  findings.equal('the number of decoded frames', decode.lastFrame, assembly.totalFrames);
  findings.throwIfAny();
}
