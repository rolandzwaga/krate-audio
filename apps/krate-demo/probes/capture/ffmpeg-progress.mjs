// FFmpeg -progress parser (specs/krate-demo-phase1, T030; plan §1.2 and §3.6 row ffmpeg-probe.mjs; FR-052, SC-023).
//
// `-progress url` writes `key=value` lines every `-stats_period` and ends each report with `progress=continue`, or
// `progress=end` for the last one (https://ffmpeg.org/ffmpeg.html, `-progress`, `-stats_period`). The line formats are
// those of print_report in FFmpeg n9.1 fftools/ffmpeg.c
// (https://raw.githubusercontent.com/FFmpeg/FFmpeg/n9.1/fftools/ffmpeg.c):
//   frame=%PRId64, fps=%.2f, dup_frames=%PRId64, drop_frames=%PRId64 (always numeric);
//   out_time_us=%PRId64 or N/A; speed=%4.3gx or N/A (so it can carry leading spaces).
// Those keys become numbers (N/A becomes null). `progress` and every other key stay strings.

const NUMBER_KEYS = new Set(['frame', 'fps', 'dup_frames', 'drop_frames', 'out_time_us']);

function parseValue(key, value) {
  if (key === 'speed') return value === 'N/A' ? null : Number(value.replace(/x$/, ''));
  if (NUMBER_KEYS.has(key)) return value === 'N/A' ? null : Number(value);
  return value;
}

/**
 * A streaming parser: push stdout chunks as they arrive; onRecord gets one object per report, when its `progress=`
 * line is complete.
 * @param {(record: Record<string, number | string | null>) => void} onRecord
 * @returns {{push: (chunk: string | Uint8Array) => void, end: () => void}}
 */
export function createProgressParser(onRecord) {
  const decoder = new TextDecoder();
  let pending = '';
  let record = {};

  function line(text) {
    const eq = text.indexOf('=');
    if (eq < 0) return;
    const key = text.slice(0, eq).trim();
    record[key] = parseValue(key, text.slice(eq + 1).trim());
    if (key === 'progress') {
      onRecord(record);
      record = {};
    }
  }

  return {
    push(chunk) {
      pending += typeof chunk === 'string' ? chunk : decoder.decode(chunk, { stream: true });
      let nl;
      while ((nl = pending.indexOf('\n')) >= 0) {
        line(pending.slice(0, nl).replace(/\r$/, ''));
        pending = pending.slice(nl + 1);
      }
    },
    // Completes a final line without a line ending. A report with no `progress=` line (FFmpeg killed mid-write) is
    // not emitted.
    end() {
      pending += decoder.decode();
      if (pending.length > 0) line(pending.replace(/\r$/, ''));
      pending = '';
    },
  };
}

/**
 * @param {string} text the whole -progress output
 * @returns {Record<string, number | string | null>[]}
 */
export function parseProgress(text) {
  const records = [];
  const parser = createProgressParser((r) => records.push(r));
  parser.push(text);
  parser.end();
  return records;
}
