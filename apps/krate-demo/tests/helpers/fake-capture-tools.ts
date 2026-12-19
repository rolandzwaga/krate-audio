// The fake capture tools for the controller cases (specs/krate-demo-phase9/tasks.md T035; plan section 7.2
// "Helpers"): a `ToolRunner` answering FFmpeg's `-hide_banner -h filter=ddagrab` and `-version` of both tools, and the
// PowerShell queries of `src/capture/win32-query.ts` from per-case data; a `MediaProbe` returning given stream facts and
// timestamps; a `FrameSource` yielding given frames. Typed against `src/capture/seams.ts:14-52`. Nothing here starts a
// process or touches a file. Every answer resolves at once: a "timeout" is the result shape production gives after
// its timeout (`seams.ts:268-275`), not a wait on the clock.
//
// The FFmpeg texts are the dev box's FFmpeg 9.1 (`ffmpeg version 9.1-full_build-www.gyan.dev`,
// specs/krate-demo/probes/results.md:469), read 2026-12-19 for this task with `ffmpeg -hide_banner -h filter=ddagrab`
// (exit 0; everything on stdout, CRLF line ends, unknown filters print `Unknown filter '<name>'.` and still exit 0)
// and `ffmpeg -version` / `ffprobe -version`.

import type { FrameSource, MediaProbe, StreamFacts, ToolResult, ToolRunner } from '../../src/capture/seams.ts';
import type { NotificationState } from '../../src/capture/types.ts';

/** A scripted answer that is not a success: a non-zero exit, or the shape of a run killed past its timeout. */
export type Fault = 'fail' | 'timeout';

export const FFMPEG_VERSION_LINE =
  'ffmpeg version 9.1-full_build-www.gyan.dev Copyright (c) 2000-2026 the FFmpeg developers';
export const FFPROBE_VERSION_LINE =
  'ffprobe version 9.1-full_build-www.gyan.dev Copyright (c) 2007-2026 the FFmpeg developers';

/** The option lines of `ffmpeg -hide_banner -h filter=ddagrab` on the dev box, in printed order; `output_fmt` carries
 *  its constant lines. */
const DDAGRAB_OPTION_LINES: readonly (readonly [string, readonly string[]])[] = [
  ['output_idx', ['   output_idx        <int>        ..FV....... dda output index to capture (from 0 to INT_MAX) (default 0)']],
  ['draw_mouse', ['   draw_mouse        <boolean>    ..FV....... draw the mouse pointer (default true)']],
  ['framerate', ['   framerate         <video_rate> ..FV....... set video frame rate (default "30")']],
  ['video_size', ['   video_size        <image_size> ..FV....... set video frame size']],
  ['offset_x', ['   offset_x          <int>        ..FV....... capture area x offset (from INT_MIN to INT_MAX) (default 0)']],
  ['offset_y', ['   offset_y          <int>        ..FV....... capture area y offset (from INT_MIN to INT_MAX) (default 0)']],
  ['output_fmt', [
    '   output_fmt        <int>        ..FV....... desired output format (from 0 to INT_MAX) (default 8bit)',
    '     auto            0            ..FV....... let dda pick its preferred format',
    '     8bit            87           ..FV....... only output default 8 Bit format',
    '     bgra            87           ..FV....... only output 8 Bit BGRA',
    '     10bit           24           ..FV....... only output default 10 Bit format',
    '     x2bgr10         24           ..FV....... only output 10 Bit X2BGR10',
    '     16bit           10           ..FV....... only output default 16 Bit format',
    '     rgbaf16         10           ..FV....... only output 16 Bit RGBAF16',
  ]],
  ['allow_fallback', ["   allow_fallback    <boolean>    ..FV....... don't error on fallback to default 8 Bit format (default false)"]],
  ['force_fmt', ['   force_fmt         <boolean>    ..FV....... exclude BGRA from format list (experimental, discouraged by Microsoft) (default false)']],
  ['dup_frames', ['   dup_frames        <boolean>    ..FV....... duplicate frames to maintain framerate (default true)']],
];

const DDAGRAB_HEADER = [
  'Filter ddagrab',
  '  Grab Windows Desktop images using Desktop Duplication API',
  '    Inputs:',
  '        none (source filter)',
  '    Outputs:',
  '       #0: default (video)',
  'ddagrab AVOptions:',
];
const EXIT_TRAILER = ['', '', 'Exiting with exit code 0', ''];

const crlf = (lines: readonly string[]): string => lines.join('\r\n');

function ddagrabHelp(options: readonly string[] | undefined): string {
  const known = new Map(DDAGRAB_OPTION_LINES);
  const names = options ?? DDAGRAB_OPTION_LINES.map(([name]) => name);
  const lines = names.flatMap((name) => known.get(name) ?? [`   ${name.padEnd(17)} <int>        ..FV....... (fake)`]);
  return crlf([...DDAGRAB_HEADER, ...lines, ...EXIT_TRAILER]);
}

function versionText(firstLine: string): string {
  return crlf([firstLine, 'built with gcc 16.2.0 (Rev6, Built by MSYS2 project)',
    'libavutil      61. 19.100 / 61. 19.100', '']);
}

/** One answer of the measure script (`win32-query.ts:222-235`). Members left out take the defaults: `matches` 1,
 *  primary monitor 1920 × 1080 at the origin, on the primary monitor, 96 dpi, the runner's `primaryOutput`. */
export type WindowAnswer =
  | {
    readonly found: true;
    readonly client: { readonly x: number; readonly y: number; readonly w: number; readonly h: number };
    readonly matches?: number;
    readonly primary?: { readonly left: number; readonly top: number; readonly right: number; readonly bottom: number };
    readonly windowOnPrimaryMonitor?: boolean;
    readonly dpi?: number;
    readonly dxgiPrimaryOutput?: number | null;
  }
  | { readonly found: false; readonly matches?: number }
  | Fault;

export interface OutputEntry { readonly index: number; readonly deviceName: string; readonly width: number;
  readonly height: number; readonly primary: boolean }

export type VersionAnswer = { readonly firstLine: string } | Fault;

export interface ToolScript {
  /** `-hide_banner -h filter=ddagrab`: the option names listed (default: all eleven the dev box prints); `present:
   *  false` prints FFmpeg's unknown-filter text; a fault fails or times out the run. */
  readonly ddagrab?: { readonly options?: readonly string[]; readonly present?: boolean; readonly fault?: Fault };
  /** `-version`: the first line printed (default the dev box's), or a fault. */
  readonly versions?: { readonly ffmpeg?: VersionAnswer; readonly ffprobe?: VersionAnswer };
  /** Per window title, the measure answers in call order; the last repeats. A title not listed is not found. */
  readonly windows?: Readonly<Record<string, WindowAnswer | readonly WindowAnswer[]>>;
  /** The DXGI primary output index (default 0); a fault makes the standalone query fail and the measure print null. */
  readonly primaryOutput?: number | null | Fault;
  /** By name, or by `SHQueryUserNotificationState` code (any integer, so 0 and 8 can be tried); default quiet time. */
  readonly notification?: Exclude<NotificationState, 'unknown'> | number | Fault;
  /** Adapter 0's outputs (default one 1920 × 1080 primary output). */
  readonly outputs?: readonly OutputEntry[] | Fault;
}

export type ToolCallKind = 'ddagrabHelp' | 'ffmpegVersion' | 'ffprobeVersion' | 'measureWindow' | 'primaryOutputIndex'
  | 'notificationState' | 'outputs' | 'unscripted';

export interface ToolCall {
  readonly exe: string;
  readonly args: readonly string[];
  /** The environment's keys, sorted; never the values. */
  readonly envKeys: readonly string[];
  readonly timeoutMs: number;
  readonly kind: ToolCallKind;
  /** `measureWindow` only: the title from the environment. */
  readonly title?: string;
}

export interface FakeToolRunner {
  readonly run: ToolRunner;
  /** Every invocation, in order. */
  readonly calls: readonly ToolCall[];
  /** The answer given to each call, index for index. */
  readonly answers: readonly ToolResult[];
  /** How many window measurements named this title. */
  measurementsOf(title: string): number;
  unscripted(): readonly ToolCall[];
}

/** `win32-query.ts:24`: the measure script reads the title from this variable. */
const TITLE_VARIABLE = 'KRATE_DEMO_WINDOW_TITLE';

/** `SHQueryUserNotificationState`'s states 1 to 7, in the order of `win32-query.ts:309-317`. */
const NOTIFICATION_CODES: readonly Exclude<NotificationState, 'unknown'>[] = [
  'QUNS_NOT_PRESENT', 'QUNS_BUSY', 'QUNS_RUNNING_D3D_FULL_SCREEN', 'QUNS_PRESENTATION_MODE',
  'QUNS_ACCEPTS_NOTIFICATIONS', 'QUNS_QUIET_TIME', 'QUNS_APP',
];

const DEFAULT_OUTPUTS: readonly OutputEntry[] = [
  { index: 0, deviceName: '\\\\.\\DISPLAY1', width: 1920, height: 1080, primary: true },
];

function isFault(value: unknown): value is Fault {
  return value === 'fail' || value === 'timeout';
}

function faultResult(fault: Fault, exe: string, timeoutMs: number): ToolResult {
  return fault === 'timeout'
    ? { status: null, stdout: '', stderr: '', error: `killed by SIGTERM (timeout ${String(timeoutMs)} ms)` }
    : { status: 1, stdout: '', stderr: `${exe}: scripted failure (fake-capture-tools)` };
}

const ok = (stdout: string): ToolResult => ({ status: 0, stdout, stderr: '' });
/** PowerShell's `ConvertTo-Json -Compress` line, as the scripts print it. */
const json = (value: unknown): ToolResult => ok(`${JSON.stringify(value)}\r\n`);

function toolName(exe: string): string {
  return (exe.split(/[\\/]/u).pop() ?? '').toLowerCase().replace(/\.exe$/u, '');
}

/** Which of `win32-query.ts`'s scripts this is, from the part after the C# here-string (`win32-query.ts:215-249`). */
function queryKind(args: readonly string[]): ToolCallKind {
  const at = args.indexOf('-EncodedCommand');
  const encoded = at < 0 ? undefined : args[at + 1];
  if (encoded === undefined) return 'unscripted';
  const script = Buffer.from(encoded, 'base64').toString('utf16le');
  const end = script.lastIndexOf("\n'@\n");
  if (end < 0) return 'unscripted';
  const tail = script.slice(end);
  if (tail.includes('::MeasureWindow(')) return 'measureWindow';
  if (tail.includes('::NotificationState()')) return 'notificationState';
  if (tail.includes('::Outputs()')) return 'outputs';
  if (tail.includes('::PrimaryOutputIndex()')) return 'primaryOutputIndex';
  return 'unscripted';
}

function classify(exe: string, args: readonly string[]): ToolCallKind {
  const tool = toolName(exe);
  const helpAt = args.indexOf('-h');
  if (tool === 'ffmpeg' && helpAt >= 0 && args[helpAt + 1] === 'filter=ddagrab') return 'ddagrabHelp';
  if (args.includes('-version') && helpAt < 0) {
    if (tool === 'ffmpeg') return 'ffmpegVersion';
    if (tool === 'ffprobe') return 'ffprobeVersion';
  }
  if (tool === 'powershell') return queryKind(args);
  return 'unscripted';
}

export function fakeToolRunner(script: ToolScript = {}): FakeToolRunner {
  const calls: ToolCall[] = [];
  const answers: ToolResult[] = [];
  const windowCalls = new Map<string, number>();
  const primaryOutput = script.primaryOutput === undefined ? 0 : script.primaryOutput;

  const measure = (title: string, exe: string, timeoutMs: number): ToolResult => {
    const scripted = script.windows?.[title];
    const n = windowCalls.get(title) ?? 0;
    windowCalls.set(title, n + 1);
    const list: readonly WindowAnswer[] = scripted === undefined ? [{ found: false }]
      : Array.isArray(scripted) ? scripted : [scripted as WindowAnswer];
    const answer = list[Math.min(n, list.length - 1)] ?? { found: false };
    if (isFault(answer)) return faultResult(answer, exe, timeoutMs);
    if (!answer.found) return json({ found: false, matches: answer.matches ?? 0 });
    return json({
      found: true,
      matches: answer.matches ?? 1,
      client: { x: answer.client.x, y: answer.client.y, w: answer.client.w, h: answer.client.h },
      primary: answer.primary ?? { left: 0, top: 0, right: 1920, bottom: 1080 },
      windowOnPrimaryMonitor: answer.windowOnPrimaryMonitor ?? true,
      dpi: answer.dpi ?? 96,
      // The script catches a failed DXGI query and prints null (`win32-query.ts:224-225`).
      dxgiPrimaryOutput: answer.dxgiPrimaryOutput !== undefined ? answer.dxgiPrimaryOutput
        : isFault(primaryOutput) ? null : primaryOutput,
    });
  };

  const answer = (kind: ToolCallKind, exe: string, title: string, timeoutMs: number): ToolResult => {
    switch (kind) {
      case 'ddagrabHelp': {
        const d = script.ddagrab ?? {};
        if (d.fault !== undefined) return faultResult(d.fault, exe, timeoutMs);
        return ok(d.present === false ? crlf(["Unknown filter 'ddagrab'.", ...EXIT_TRAILER]) : ddagrabHelp(d.options));
      }
      case 'ffmpegVersion':
      case 'ffprobeVersion': {
        const given = kind === 'ffmpegVersion' ? script.versions?.ffmpeg : script.versions?.ffprobe;
        if (isFault(given)) return faultResult(given, exe, timeoutMs);
        return ok(versionText(given?.firstLine
          ?? (kind === 'ffmpegVersion' ? FFMPEG_VERSION_LINE : FFPROBE_VERSION_LINE)));
      }
      case 'measureWindow':
        return measure(title, exe, timeoutMs);
      case 'primaryOutputIndex':
        if (isFault(primaryOutput)) return faultResult(primaryOutput, exe, timeoutMs);
        return primaryOutput === null ? ok('{"index":null}\r\n') : json({ index: primaryOutput });
      case 'notificationState': {
        const given = script.notification ?? 'QUNS_QUIET_TIME';
        if (isFault(given)) return faultResult(given, exe, timeoutMs);
        return json({ state: typeof given === 'number' ? given : NOTIFICATION_CODES.indexOf(given) + 1 });
      }
      case 'outputs': {
        const given = script.outputs ?? DEFAULT_OUTPUTS;
        if (isFault(given)) return faultResult(given, exe, timeoutMs);
        return ok(`{"outputs":[${given.map((o) => JSON.stringify(o)).join(',')}]}\r\n`);
      }
      case 'unscripted':
        return { status: 1, stdout: '', stderr: `fake-capture-tools: unscripted invocation of ${exe}` };
    }
  };

  const run: ToolRunner = (exe, args, options) => {
    const kind = classify(exe, args);
    const title = options.env[TITLE_VARIABLE] ?? '';
    calls.push({
      exe, args: [...args], envKeys: Object.keys(options.env).sort(), timeoutMs: options.timeoutMs, kind,
      ...(kind === 'measureWindow' ? { title } : {}),
    });
    const result = answer(kind, exe, title, options.timeoutMs);
    answers.push(result);
    return Promise.resolve(result);
  };

  return {
    run,
    calls,
    answers,
    measurementsOf: (title) => calls.filter((c) => c.kind === 'measureWindow' && c.title === title).length,
    unscripted: () => calls.filter((c) => c.kind === 'unscripted'),
  };
}

/** One video's probe answers; `'fail'` rejects as production's `probeJson` does (`seams.ts:107-121`). */
export interface MediaAnswer {
  readonly facts: StreamFacts | 'fail';
  readonly timesMs: readonly number[] | 'fail';
}

export interface MediaCall { readonly exe: string; readonly method: 'streamFacts' | 'frameTimesMs';
  readonly video: string }

export interface FakeMediaProbe {
  /** The `CaptureSeams.mediaProbe` factory. */
  readonly seam: (ffprobeExe: string) => MediaProbe;
  readonly calls: readonly MediaCall[];
}

/** A `MediaProbe` answering every video alike, or per video through a function. */
export function fakeMediaProbe(spec: MediaAnswer | ((video: string) => MediaAnswer)): FakeMediaProbe {
  const calls: MediaCall[] = [];
  const answerFor = (video: string): MediaAnswer => (typeof spec === 'function' ? spec(video) : spec);
  const seam = (exe: string): MediaProbe => ({
    streamFacts(video) {
      calls.push({ exe, method: 'streamFacts', video });
      const { facts } = answerFor(video);
      return facts === 'fail'
        ? Promise.reject(new Error(`ffprobe stream facts of ${video} failed (exit status 1)`))
        : Promise.resolve(facts);
    },
    frameTimesMs(video) {
      calls.push({ exe, method: 'frameTimesMs', video });
      const { timesMs } = answerFor(video);
      return timesMs === 'fail'
        ? Promise.reject(new Error(`ffprobe timestamps of ${video} failed (exit status 1)`))
        : Promise.resolve([...timesMs]);
    },
  });
  return { seam, calls };
}

export interface FrameSourceSpec {
  /** Luma frames of width × height bytes each, for every video or per video. */
  readonly frames: readonly Uint8Array[] | ((video: string) => readonly Uint8Array[]);
  /** Yield one frame fewer than given (FR-037's short decode against the probe's timestamps). */
  readonly withholdLast?: boolean;
}

export interface FrameCall { readonly exe: string; readonly video: string;
  readonly size: { readonly width: number; readonly height: number } }

export interface FakeFrameSource {
  /** The `CaptureSeams.frameSource` factory. */
  readonly seam: (ffmpegExe: string) => FrameSource;
  readonly calls: readonly FrameCall[];
  /** Decodes started and neither finished nor left by their reader. */
  openDecodes(): number;
}

export function fakeFrameSource(spec: FrameSourceSpec): FakeFrameSource {
  const calls: FrameCall[] = [];
  let open = 0;
  const seam = (exe: string): FrameSource => ({
    async *frames(video, size) {
      calls.push({ exe, video, size: { width: size.width, height: size.height } });
      const given = typeof spec.frames === 'function' ? spec.frames(video) : spec.frames;
      const count = spec.withholdLast === true ? Math.max(0, given.length - 1) : given.length;
      const frameBytes = size.width * size.height;
      open += 1;
      try {
        await Promise.resolve();
        for (let i = 0; i < count; i += 1) {
          const frame = given[i];
          if (frame?.length !== frameBytes) {
            throw new Error(`decode of ${video} failed (frame ${String(i)} holds ${String(frame?.length ?? 0)} bytes, `
              + `not ${String(size.width)} x ${String(size.height)})`);
          }
          yield frame.slice(); // each frame its own buffer, as `framesFromStream` gives (`seams.ts:183`)
        }
      } finally {
        open -= 1;
      }
    },
  });
  return { seam, calls, openDecodes: () => open };
}
