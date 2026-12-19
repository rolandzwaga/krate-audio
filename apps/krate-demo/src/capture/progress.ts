// FFmpeg `-progress` report parser (specs/krate-demo-phase9/plan.md section 3.5 "Progress"; FR-012, FR-013): the
// TypeScript rewrite of `probes/capture/ffmpeg-progress.mjs:11-58`.
//
// `-progress pipe:1` writes `key=value` lines and ends each report with `progress=continue`, or `progress=end` for the
// last one. The value formats are print_report's in FFmpeg n9.1 fftools/ffmpeg.c (`ffmpeg-progress.mjs:3-9`):
// `frame`, `fps`, `dup_frames`, `drop_frames` always numeric; `out_time_us` and `speed` may be `N/A`; `speed` is
// `%4.3gx`, so it can carry leading spaces.

/**
 * One report, emitted at its `progress=` line. `frame`, `fps`, `dup_frames` and `drop_frames` are always numeric in
 * FFmpeg's report; `out_time_us` may be `N/A` (`ffmpeg-progress.mjs:5-8`), which is `null` here, as `speed` is.
 */
export interface ProgressReport {
  readonly frame: number;
  readonly fps: number;
  readonly dupFrames: number;
  readonly dropFrames: number;
  readonly outTimeUs: number | null;
  readonly speed: string | null;
  readonly progress: 'continue' | 'end';
}

/** A finite number from a report value, or `undefined` (missing, empty or not a number). */
function numeric(value: string | undefined): number | undefined {
  if (value === undefined || value === '') return undefined;
  const n = Number(value);
  return Number.isFinite(n) ? n : undefined;
}

/**
 * The report a completed `progress=` line closes, or `null` when a key FFmpeg always writes is missing or not a
 * number, or the `progress` value is neither `continue` nor `end`: such a report is not emitted.
 */
function toReport(fields: ReadonlyMap<string, string>): ProgressReport | null {
  const progress = fields.get('progress');
  if (progress !== 'continue' && progress !== 'end') return null;
  const frame = numeric(fields.get('frame'));
  const fps = numeric(fields.get('fps'));
  const dupFrames = numeric(fields.get('dup_frames'));
  const dropFrames = numeric(fields.get('drop_frames'));
  if (frame === undefined || fps === undefined || dupFrames === undefined || dropFrames === undefined) return null;
  const outTime = fields.get('out_time_us');
  const outTimeUs = outTime === undefined || outTime === 'N/A' ? null : numeric(outTime);
  if (outTimeUs === undefined) return null;
  const speed = fields.get('speed');
  return {
    frame, fps, dupFrames, dropFrames, outTimeUs,
    speed: speed === undefined || speed === 'N/A' ? null : speed,
    progress,
  };
}

/** A streaming parser: push stdout chunks as they arrive; `onReport` gets one report per completed `progress=` line. */
export function createProgressParser(onReport: (report: ProgressReport) => void): {
  push(chunk: string): void;
  end(): void;
} {
  let pending = '';
  let fields = new Map<string, string>();

  function line(text: string): void {
    const eq = text.indexOf('=');
    if (eq < 0) return;
    const key = text.slice(0, eq).trim();
    fields.set(key, text.slice(eq + 1).trim());
    if (key === 'progress') {
      const report = toReport(fields);
      fields = new Map<string, string>();
      if (report !== null) onReport(report);
    }
  }

  return {
    push(chunk: string): void {
      pending += chunk;
      let nl: number;
      while ((nl = pending.indexOf('\n')) >= 0) {
        line(pending.slice(0, nl).replace(/\r$/, ''));
        pending = pending.slice(nl + 1);
      }
    },
    // Completes a final line without a line ending. A report with no `progress=` line (FFmpeg killed mid-write) is
    // not emitted.
    end(): void {
      if (pending.length > 0) line(pending.replace(/\r$/, ''));
      pending = '';
      fields = new Map<string, string>();
    },
  };
}
