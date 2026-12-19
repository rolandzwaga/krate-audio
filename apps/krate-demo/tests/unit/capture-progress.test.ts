// FFmpeg `-progress` report parser (specs/krate-demo-phase9/tasks.md T013; plan.md section 3.5 "Progress"; FR-012,
// FR-013): the TypeScript rewrite of `probes/capture/ffmpeg-progress.mjs:11-58`.
//
// The report text is hand-written: specs/krate-demo/probes/results.md P1-15 quotes no report. Its lines follow the
// formats of print_report in FFmpeg n9.1 fftools/ffmpeg.c as the probe records them (`ffmpeg-progress.mjs:3-9`):
// `frame`, `fps`, `dup_frames`, `drop_frames` always numeric; `out_time_us` and `speed` may be `N/A`; `speed` is
// `%4.3gx`, so it can carry leading spaces; each report ends with `progress=continue` or `progress=end`.

import { describe, expect, it } from 'vitest';

import { createProgressParser } from '../../src/capture/progress.ts';
import type { ProgressReport } from '../../src/capture/progress.ts';

const REPORT_1 = [
  'frame=58',
  'fps=57.93',
  'stream_0_0_q=-1.0',
  'bitrate=N/A',
  'total_size=1048624',
  'out_time_us=966667',
  'out_time_ms=966667',
  'out_time=00:00:00.966667',
  'dup_frames=0',
  'drop_frames=0',
  'speed=0.966x',
  'progress=continue',
  '',
].join('\n');

const REPORT_2 = [
  'frame=120',
  'fps=59.87',
  'stream_0_0_q=-1.0',
  'bitrate=8679.4kbits/s',
  'total_size=2170880',
  'out_time_us=2000000',
  'out_time_ms=2000000',
  'out_time=00:00:02.000000',
  'dup_frames=3',
  'drop_frames=1',
  'speed=   1x',
  'progress=end',
  '',
].join('\n');

function collect(): { reports: ProgressReport[]; parser: ReturnType<typeof createProgressParser> } {
  const reports: ProgressReport[] = [];
  return { reports, parser: createProgressParser((r) => reports.push(r)) };
}

describe('T013 createProgressParser', () => {
  it('two reports split mid-line yield two reports with numeric keys, speed as text, continue then end', () => {
    const { reports, parser } = collect();
    const text = REPORT_1 + REPORT_2;
    // Cuts inside "out_time_us=96|6667", inside "progress=con|tinue" (report 1) and inside "drop_fr|ames=1" (report 2).
    const cuts = [text.indexOf('out_time_us=96') + 14, text.indexOf('progress=con') + 12,
      text.indexOf('drop_frames=1') + 7];
    expect(cuts).toStrictEqual([...cuts].sort((a, b) => a - b));
    let at = 0;
    for (const cut of cuts) {
      parser.push(text.slice(at, cut));
      at = cut;
    }
    parser.push(text.slice(at));
    parser.end();

    expect(reports).toStrictEqual([
      { frame: 58, fps: 57.93, dupFrames: 0, dropFrames: 0, outTimeUs: 966667, speed: '0.966x', progress: 'continue' },
      { frame: 120, fps: 59.87, dupFrames: 3, dropFrames: 1, outTimeUs: 2000000, speed: '1x', progress: 'end' },
    ]);
  });

  it('N/A becomes null for out_time_us and speed', () => {
    const { reports, parser } = collect();
    parser.push('frame=0\nfps=0.00\nout_time_us=N/A\ndup_frames=0\ndrop_frames=0\nspeed=N/A\nprogress=continue\n');
    expect(reports).toStrictEqual([
      { frame: 0, fps: 0, dupFrames: 0, dropFrames: 0, outTimeUs: null, speed: null, progress: 'continue' },
    ]);
  });

  it('unknown keys are ignored, CRLF line endings are accepted', () => {
    const { reports, parser } = collect();
    parser.push(REPORT_1.replace(/\n/g, '\r\n').replace('progress=', 'some_future_key=42\r\nprogress='));
    expect(reports).toHaveLength(1);
    expect(Object.keys(reports[0] ?? {}).sort()).toStrictEqual(
      ['dropFrames', 'dupFrames', 'fps', 'frame', 'outTimeUs', 'progress', 'speed']);
  });

  it('a report is emitted only at its progress= line', () => {
    const { reports, parser } = collect();
    const head = REPORT_1.slice(0, REPORT_1.indexOf('progress='));
    parser.push(head);
    expect(reports).toHaveLength(0);
    parser.push('progress=continue');
    expect(reports).toHaveLength(0); // the line is not complete yet
    parser.push('\n');
    expect(reports).toHaveLength(1);
  });

  it('end() completes a final progress= line without a line ending', () => {
    const { reports, parser } = collect();
    parser.push(REPORT_2.trimEnd());
    expect(reports).toHaveLength(0);
    parser.end();
    expect(reports).toHaveLength(1);
    expect(reports[0]?.progress).toBe('end');
  });

  it('end() with a partial report emits nothing', () => {
    const { reports, parser } = collect();
    parser.push(REPORT_1);
    parser.push(REPORT_2.slice(0, REPORT_2.indexOf('speed=')) + 'speed=   1');
    parser.end();
    expect(reports).toHaveLength(1);
    expect(reports[0]?.progress).toBe('continue');
  });

  it('a report missing a numeric key or with an unknown progress value is not emitted', () => {
    const { reports, parser } = collect();
    parser.push(REPORT_1.replace('frame=58\n', ''));
    parser.push(REPORT_1.replace('fps=57.93', 'fps=abc'));
    parser.push(REPORT_1.replace('progress=continue', 'progress=paused'));
    parser.push(REPORT_1);
    expect(reports).toHaveLength(1);
    expect(reports[0]?.frame).toBe(58);
  });
});
