// The filter graph and the arguments of the render call (specs/krate-demo-phase15/plan.md section 3.7; FR-030, FR-051,
// FR-052, FR-070). Numbers, fixed words and paths only: no text of the video reaches either.

import { AAC_PRIMING_SAMPLES } from './constants.ts';
import type { Assembly, Format, Piece } from './index.ts';

type Picture = Exclude<Piece, { readonly kind: 'card' }>;

const picturesOf = ({ pieces }: Assembly): readonly Picture[] => pieces.filter((piece) => piece.kind !== 'card');

/** The recordings of the pieces, each once, in the order of their `-i`. */
export function recordingFiles(assembly: Assembly): readonly string[] {
  return [...new Set(picturesOf(assembly).map(({ file }) => file))];
}

/** The source frames a piece may show; `to` is not included. */
function sourceRange(piece: Picture): { readonly from: number; readonly to: number } {
  return piece.kind === 'held'
    ? { from: piece.sourceFrame, to: piece.sourceFrame + 1 }
    : { from: piece.sourceFrom, to: piece.sourceFrom + piece.sourceFrames };
}

const onGrid = (rate: number): string => `fps=${String(rate)}:start_time=0:round=near`;
const trim = (from: number, to: number): string => `trim=start_frame=${String(from)}:end_frame=${String(to)}`;
/** Exactly `frames` frames, from time 0. */
const exactly = (frames: number, rate: number): string => `trim=end_frame=${String(frames)},${retime(rate)}`;
const retime = (rate: number): string => `setpts=N/(${String(rate)}*TB)`;

/** The recorder's files are BT.601, limited range, and carry no colour tag (spec, "Checked while writing"). */
const TO_BT709 = 'in_color_matrix=bt601:in_range=tv:out_color_matrix=bt709:out_range=tv';
const TAG_BT709 = 'setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709';

export function filterGraph(assembly: Assembly): string {
  const { format: { width, height, frameRate }, pieces } = assembly;
  const background = assembly.background.replace('#', '0x');
  const pictures = picturesOf(assembly);

  /** The first frame each recording is read from. */
  const readFrom = new Map<string, number>();
  const inputs = recordingFiles(assembly).map((file, i) => {
    const used = pictures.filter((piece) => piece.file === file);
    const ranges = used.map(sourceRange);
    const from = Math.min(...ranges.map((range) => range.from));
    readFrom.set(file, from);
    const rate = used[0]?.sourceFrameRate ?? frameRate;
    // The first `fps` puts the frames on their grid, so a dropped frame cannot shift the rest.
    return `[${String(i)}:v]${onGrid(rate)},${trim(from, Math.max(...ranges.map((range) => range.to)))},${retime(rate)},`
      + `split=${String(used.length)}${used.map((piece) => `[s${String(pictures.indexOf(piece))}]`).join('')}`;
  });

  const chains = pieces.map((piece, i) => {
    const end = `${exactly(piece.frames, frameRate)}[p${String(i)}]`;
    if (piece.kind === 'card') {
      return `color=c=${background}:s=${String(width)}x${String(height)}:r=${String(frameRate)},format=yuv420p,${end}`;
    }
    const { placement: at, sourceFrameRate } = piece;
    const { from, to } = sourceRange(piece);
    const start = readFrom.get(piece.file) ?? 0;
    // The rate is converted before the size: 2.4 times faster for a preview than the other order (plan section 1.1).
    return `[s${String(pictures.indexOf(piece))}]${trim(from - start, to - start)},${retime(sourceFrameRate)},${onGrid(frameRate)},`
      + `scale=${String(at.width)}:${String(at.height)}:flags=lanczos:${TO_BT709},format=yuv420p,`
      + `pad=${String(width)}:${String(height)}:${String(at.x)}:${String(at.y)}:color=${background},setsar=1,`
      + `tpad=stop_mode=clone:stop=${String(piece.frames)},${end}`;
  });

  const joined = `${pieces.map((_, i) => `[p${String(i)}]`).join('')}concat=n=${String(pieces.length)}:v=1:a=0,`
    + `${retime(frameRate)},ass=filename=text.ass,${TAG_BT709}[v]`;
  return `${[...inputs, ...chains, joined].join(';\n')}\n`;
}

/** Software encoders only (FR-070). */
const ENCODERS: Readonly<Record<Format['videoCodec'], readonly string[]>> = {
  h264: ['-c:v', 'libx264'],
  hevc: ['-c:v', 'libx265', '-tag:v', 'hvc1', '-x265-params', 'log-level=error'],
};

/**
 * No edit list takes all of this and the cut in `prepareAudio` (specs/krate-demo-phase22/plan.md PD13): the times that
 * the list would correct are written right, and the last audio packet ends with the assembly's last sample.
 */
function withoutEditList({ totalSamples }: Assembly['audio']): readonly string[] {
  return ['-bsf:a', `setts=duration=min(DURATION\\,${String(totalSamples - AAC_PRIMING_SAMPLES)}-PTS)`, '-use_editlist', '0',
    '-movflags', '+faststart+negative_cts_offsets'];
}

/** `inputs` are the paths of `recordingFiles`, as seen from the work folder. */
export function renderArguments({ format, audio }: Assembly, inputs: readonly string[]): readonly string[] {
  const input = (kind: string, file: string, ...options: readonly string[]): readonly string[] =>
    ['-protocol_whitelist', 'file', '-f', kind, ...options, '-i', file];
  return [
    '-hide_banner', '-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1',
    ...inputs.flatMap((file) => input('matroska', file, '-threads', '4')),
    ...input('mov', 'audio.m4a'), ...input('ffmetadata', 'chapters.txt'),
    '-/filter_complex', 'graph.txt', '-map', '[v]', '-map', `${String(inputs.length)}:a:0`,
    // Without `:g` the chapters would lose their titles.
    '-map_metadata:g', '-1', '-map_chapters', String(inputs.length + 1),
    ...ENCODERS[format.videoCodec], '-preset', format.videoPreset, '-crf', String(format.crf), '-pix_fmt', 'yuv420p',
    '-fps_mode', 'cfr', '-r', String(format.frameRate), '-c:a', 'copy',
    ...(format.editList === false ? withoutEditList(audio) : ['-movflags', '+faststart']), 'video.mp4',
  ];
}
