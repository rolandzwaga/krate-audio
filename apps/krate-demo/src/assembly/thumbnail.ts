// The thumbnail of a published video (specs/krate-demo-phase22/plan.md section 3.8; FR-060 to FR-063): a recorded frame
// with the demo's title above it. `planThumbnail` is pure; `renderThumbnail` works in the work folder of a render.

import * as path from 'node:path';

import { renameWithRetry } from '../project/manifest.ts';
import { BACKGROUND, FONT, WORK_DIR } from './constants.ts';
import { cleanText } from './cues.ts';
import type { RenderDeps } from './deps.ts';
import { AssemblyError } from './errors.ts';
import { requireEnded, requireSuccess } from './ffmpeg.ts';
import type { AssemblyInput, DrawnText, Placement, Size, ThumbnailJob, ThumbnailPlan } from './index.ts';
import { canvasPixels, fitWhole, layoutOf, nearestEven } from './layout.ts';
import type { RoleLimits } from './layout.ts';
import { assText, breakLines } from './text.ts';
import { contentFramesOf, recordingOf } from './timeline.ts';
import { changeFiles, ffmpeg, fromWorkFolder, requireInputs } from './work-folder.ts';
import type { WorkContext } from './work-folder.ts';

/** The last argument of the render call. */
const THUMBNAIL = 'thumbnail.jpg';
const LOCAL_IMAGE = ['-protocol_whitelist', 'file', '-f', 'image2'];

/** FR-062, in design pixels: the larger and the smaller title. */
type TitleSize = Pick<RoleLimits, 'size' | 'maxCharacters'>;
const WIDE_TITLES: readonly [TitleSize, TitleSize] = [{ size: 96, maxCharacters: 24 }, { size: 64, maxCharacters: 36 }];
const UPRIGHT_TITLES: readonly [TitleSize, TitleSize] = [{ size: 72, maxCharacters: 18 }, { size: 48, maxCharacters: 27 }];

/** In the middle of the top quarter; null for a title that is empty after cleaning. */
function layTitle(title: string, canvas: Size): DrawnText | null {
  const text = cleanText(title);
  if (text === '') return null;
  const [large, small] = layoutOf(canvas).upright ? UPRIGHT_TITLES : WIDE_TITLES;
  const maxLines = ({ size }: TitleSize): number => Math.floor(canvas.height / 4 / canvasPixels(size, canvas));
  // Without a limit of lines, `breakLines` never fills them (PD16).
  const fits = breakLines(text, large.maxCharacters, Infinity).length <= maxLines(large);
  const chosen = fits ? large : small;
  return {
    role: 'opening_title', size: canvasPixels(chosen.size, canvas), x: canvas.width / 2, y: canvas.height / 8,
    lines: breakLines(text, chosen.maxCharacters, maxLines(chosen)), fromFrame: 0, toFrame: 1, fadeMs: 0,
  };
}

/** Whole, in the middle of the lower three quarters. */
function placeBelowTitle(video: Size, canvas: Size): Placement {
  const top = canvas.height / 4;
  const area = { width: canvas.width, height: canvas.height - top };
  const { width, height } = fitWhole(video, area);
  return { x: nearestEven((area.width - width) / 2), y: top + nearestEven((area.height - height) / 2), width, height };
}

export function planThumbnail(input: AssemblyInput): ThumbnailPlan {
  const { demo, fit, settings: { output: { size: canvas } } } = input;
  const segments = fit.items.filter((item) => item.kind === 'segment');
  const contentMs = Math.max(...segments.map((segment) => segment.contentMs));
  const longest = segments.find((segment) => segment.contentMs === contentMs);
  if (longest === undefined) throw new Error('no segment');
  const recording = recordingOf(input, longest.segmentId);
  return {
    source: recording.video, sourceFrameRate: recording.frameRate,
    sourceFrame: contentFramesOf(recording, contentMs).shown(contentMs / 2),
    canvas, placement: placeBelowTitle(recording.videoSize, canvas), title: layTitle(demo.title, canvas),
    background: BACKGROUND, font: FONT,
  };
}

/** Numbers and fixed words only. A JPEG is BT.601 with full range, so the colours stay in the recording's matrix. */
function thumbnailGraph({ sourceFrameRate, sourceFrame, canvas, placement: at, title, background }: ThumbnailPlan): string {
  return `[0:v]${[
    `fps=${String(sourceFrameRate)}:start_time=0:round=near`,
    `trim=start_frame=${String(sourceFrame)}:end_frame=${String(sourceFrame + 1)}`,
    'setpts=0',
    `scale=${String(at.width)}:${String(at.height)}:flags=lanczos`
      + ':in_color_matrix=bt601:in_range=tv:out_color_matrix=bt601:out_range=tv',
    'format=yuv420p',
    `pad=${String(canvas.width)}:${String(canvas.height)}:${String(at.x)}:${String(at.y)}`
      + `:color=${background.replace('#', '0x')}`,
    'setsar=1',
    ...(title === null ? [] : ['ass=filename=text.ass']),
    'scale=in_range=tv:out_range=pc:in_color_matrix=bt601:out_color_matrix=bt601',
    'format=yuvj420p',
  ].join(',')}[v]\n`;
}

function streamsOf(probe: string): readonly Readonly<Record<string, unknown>>[] {
  try {
    return (JSON.parse(probe) as { readonly streams?: readonly Readonly<Record<string, unknown>>[] }).streams ?? [];
  } catch (error) {
    throw new AssemblyError('tool_failed', 'the answer of ffprobe is no JSON object', { cause: error });
  }
}

/** Rejects with AssemblyError `check_failed`, which names the measured and the expected value of every wrong fact. */
async function checkThumbnail({ width, height }: Size, ctx: WorkContext): Promise<void> {
  const { run, clock, tools, work: cwd, env, signal } = ctx;
  const probe = await run({ exe: tools.ffprobe, cwd, env, signal,
    args: ['-v', 'error', ...LOCAL_IMAGE, '-show_streams', '-of', 'json', THUMBNAIL] }, clock);
  requireSuccess(probe, 'ffprobe');
  const streams = streamsOf(probe.stdout);
  const decode = await run({ exe: tools.ffmpeg, cwd, env, signal,
    args: ['-hide_banner', '-nostdin', '-v', 'error', '-xerror', '-progress', 'pipe:1', ...LOCAL_IMAGE, '-i', THUMBNAIL,
      '-f', 'null', '-'] }, clock);
  requireEnded(decode, 'the decode of the thumbnail');

  const facts: readonly (readonly [string, unknown, string | number])[] = [
    ['the number of streams', streams.length, 1],
    ['the codec', streams[0]?.['codec_name'], 'mjpeg'],
    ['the width', streams[0]?.['width'], width],
    ['the height', streams[0]?.['height'], height],
    ['the exit status of the decode', decode.exitCode, 0],
    ['the error output of the decode', decode.stderrTail.trim() || 'none', 'none'],
  ];
  const wrong = facts.filter(([, measured, expected]) => measured !== expected)
    .map(([what, measured, expected]) => `${what} is ${String(measured)}, expected ${String(expected)}`);
  if (wrong.length > 0) throw new AssemblyError('check_failed', `the thumbnail failed its check:\n${wrong.join('\n')}`);
}

async function renderInWorkFolder({ plan, outputPath }: ThumbnailJob, ctx: WorkContext): Promise<void> {
  const { projectDir, work } = ctx;
  const { source, sourceFrameRate, canvas, title, font } = plan;
  // Only the holder of the project's lock renders, so a folder that exists is a dead process's.
  await changeFiles(`${WORK_DIR} of an earlier render could not be removed`, ctx.fs.rm(work));
  await requireInputs(projectDir, [source]);
  await changeFiles(`${WORK_DIR} could not be made`, ctx.fs.mkdir(work));

  const write = (name: string, text: string): Promise<void> =>
    changeFiles(`${WORK_DIR}/${name} could not be written`, ctx.fs.writeFile(path.join(work, name), text));
  await write('graph.txt', thumbnailGraph(plan));
  if (title !== null) {
    await write('text.ass', assText({ format: { ...canvas, frameRate: sourceFrameRate }, font, texts: [title] }));
  }
  await ffmpeg('the render of the thumbnail', { args: [
    '-hide_banner', '-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1',
    '-protocol_whitelist', 'file', '-f', 'matroska', '-i', fromWorkFolder(ctx, source.path),
    '-/filter_complex', 'graph.txt', '-map', '[v]', '-frames:v', '1', '-c:v', 'mjpeg', '-q:v', '2',
    '-f', 'image2', '-update', '1', THUMBNAIL,
  ] }, ctx);
  await checkThumbnail(canvas, ctx);

  await requireInputs(projectDir, [source]);
  if (ctx.signal.aborted) throw new AssemblyError('stopped', 'the render of the thumbnail was stopped');
  await changeFiles(`${outputPath} could not be replaced`,
    renameWithRetry(ctx.fs, path.join(work, THUMBNAIL), path.join(projectDir, outputPath)));
}

export async function renderThumbnail(job: ThumbnailJob, deps: RenderDeps): Promise<void> {
  const { projectDir, tools, env, signal } = job;
  const work = path.resolve(projectDir, WORK_DIR);
  try {
    await renderInWorkFolder(job, { ...deps, projectDir, tools, env, signal, work });
  } finally {
    // The result of the render counts; the next render removes the folder, or says why it cannot.
    await deps.fs.rm(work).catch(() => undefined);
  }
}
