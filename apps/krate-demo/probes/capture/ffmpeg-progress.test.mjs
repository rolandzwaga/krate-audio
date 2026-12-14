// Tests for ffmpeg-progress.mjs: the FFmpeg -progress parser (specs/krate-demo-phase1, T030; plan §1.2, §3.6;
// FR-052, SC-023).
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { createProgressParser, parseProgress } from './ffmpeg-progress.mjs';

// Two -progress blocks in the format of FFmpeg n9.1 fftools/ffmpeg.c print_report (speed is "%4.3gx", so it can carry
// leading spaces; out_time_us is "N/A" before the first timestamp).
const SAMPLE = [
  'frame=0',
  'fps=0.00',
  'stream_0_0_q=0.0',
  'bitrate=N/A',
  'total_size=48',
  'out_time_us=N/A',
  'out_time=N/A',
  'dup_frames=0',
  'drop_frames=0',
  'speed=N/A',
  'progress=continue',
  'frame=120',
  'fps=59.94',
  'stream_0_0_q=-1.0',
  'bitrate=1234.5kbits/s',
  'total_size=308950',
  'out_time_us=2000000',
  'out_time=00:00:02.000000',
  'dup_frames=3',
  'drop_frames=1',
  'speed=   1x',
  'progress=end',
  '',
].join('\n');

function expectedRecords() {
  return [
    {
      frame: 0,
      fps: 0,
      stream_0_0_q: '0.0',
      bitrate: 'N/A',
      total_size: '48',
      out_time_us: null,
      out_time: 'N/A',
      dup_frames: 0,
      drop_frames: 0,
      speed: null,
      progress: 'continue',
    },
    {
      frame: 120,
      fps: 59.94,
      stream_0_0_q: '-1.0',
      bitrate: '1234.5kbits/s',
      total_size: '308950',
      out_time_us: 2_000_000,
      out_time: '00:00:02.000000',
      dup_frames: 3,
      drop_frames: 1,
      speed: 1,
      progress: 'end',
    },
  ];
}

test('parseProgress returns one record per block, numbers parsed, progress values in order', () => {
  const records = parseProgress(SAMPLE);

  assert.equal(records.length, 2);
  assert.deepEqual(records, expectedRecords());
  assert.deepEqual(
    records.map((r) => r.progress),
    ['continue', 'end'],
  );
  assert.equal(records[1].frame, 120);
  assert.equal(records[1].dup_frames, 3);
});

test('a block split across chunks, mid-line and mid-block, gives the same records', () => {
  const records = [];
  const parser = createProgressParser((r) => records.push(r));
  // Cut inside "frame=120" and inside "out_time_us=2000000", and send the rest byte by byte with CRLF endings.
  const crlf = SAMPLE.replaceAll('\n', '\r\n');
  const cutA = crlf.indexOf('frame=120') + 7;
  const cutB = crlf.indexOf('out_time_us=2000000') + 15;
  parser.push(crlf.slice(0, cutA));
  assert.equal(records.length, 1, 'the first block is emitted as soon as its progress line ends');
  parser.push(Buffer.from(crlf.slice(cutA, cutB)));
  for (const ch of crlf.slice(cutB)) parser.push(ch);
  parser.end();

  assert.deepEqual(records, expectedRecords());
});

test('end() completes a final progress line that has no line ending', () => {
  const records = [];
  const parser = createProgressParser((r) => records.push(r));
  parser.push('frame=5\nprogress=end');
  assert.equal(records.length, 0);
  parser.end();
  assert.deepEqual(records, [{ frame: 5, progress: 'end' }]);
});

test('an unknown key is kept as a string', () => {
  const [record] = parseProgress('frame=7\nsomething_new=42\nprogress=continue\n');

  assert.equal(record.frame, 7);
  assert.equal(record.something_new, '42');
  assert.equal(typeof record.something_new, 'string');
});
