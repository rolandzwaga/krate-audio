// Tests for run-headless.mjs's IPC record rows (specs/krate-demo-phase1 SC-017: every headless run's record states the
// redirected APPDATA it used, also for the probe roots a killed or crashed spike left in ipc-probe.mjs's private TEMP).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';

import { analyzeNotesOf, leftoverProbeRootRows, tailReadings } from './run-headless.mjs';

test('leftoverProbeRootRows: each leftover root gets its full probe root and APPDATA under the private TEMP', () => {
  const privateTemp = path.join('X:', 'tmp', 'krate-demo-ipc-abc');
  const rows = leftoverProbeRootRows({
    privateTemp, leftoverProbeRoots: ['krate-demo-appdata-DLpfU3'], privateTempRemoved: true,
  }, false);
  assert.deepEqual(rows, [{
    probeRoot: path.join(privateTemp, 'krate-demo-appdata-DLpfU3'),
    appData: path.join(privateTemp, 'krate-demo-appdata-DLpfU3', 'appdata'),
    removedBySpike: false, removedByLauncher: true, checkRemoved: true, spikeOwnsRemoval: false,
  }]);
});

test('leftoverProbeRootRows: a record without privateTemp (older ipc-probe) keeps the name and no APPDATA', () => {
  const rows = leftoverProbeRootRows({ leftoverProbeRoots: ['krate-demo-appdata-X'], privateTempRemoved: false }, true);
  assert.deepEqual(rows, [{
    probeRoot: 'krate-demo-appdata-X', appData: null,
    removedBySpike: false, removedByLauncher: false, checkRemoved: false, spikeOwnsRemoval: true,
  }]);
  assert.deepEqual(leftoverProbeRootRows(null, true), []);
});

// FR-036: the driver reads getTailSamples() after setupProcessing (load) and again after the step file's parameter
// sets; the record carries both readings, and the release is the RMS of the 100 ms that start getTailSamples() after
// the note off.
test('tailReadings: one reading after setupProcessing, one after the last parameter set', () => {
  const calls = [
    { method: 'load', result: {} },
    { method: 'get_tail_samples', result: { tailSamples: 64870 } },
    { method: 'process_start', result: {} },
    { method: 'set_parameter', params: { id: 420, value: 0 }, result: {} },
    { method: 'get_tail_samples', result: { tailSamples: 64000 } },
    { method: 'upload_schedule', result: { baseSample: 96000 } },
  ];
  assert.deepEqual(tailReadings(calls), { afterSetup: 64870, afterParams: 64000 });
});

test('tailReadings: a log with only the post-set reading has no post-setup reading', () => {
  const calls = [
    { method: 'load', result: {} },
    { method: 'set_parameter', params: { id: 420, value: 0 }, result: {} },
    { method: 'get_tail_samples', result: { tailSamples: 64870 } },
  ];
  assert.deepEqual(tailReadings(calls), { afterSetup: null, afterParams: 64870 });
});

test('analyzeNotesOf: the release is the RMS of the 100 ms that start getTailSamples() after the note off', () => {
  const tail = 9600; // samples
  const frames = 96000;
  const base = 4800;
  const offAt = base + 4800; // the note off, absolute
  const x = new Float32Array(frames);
  for (let i = base; i < offAt + 4800; i++) x[i] = 0.5; // loud from the note on to 100 ms past the note off
  for (let i = offAt + tail; i < offAt + tail + 4800; i++) x[i] = 0.01; // quiet in the window tail samples later
  const upload = {
    baseSample: base,
    entries: [
      { op: 'note_on', pitch: 36, channel: 0, offset: 0 },
      { op: 'note_off', pitch: 36, channel: 0, offset: 4800 },
    ],
  };
  const r = analyzeNotesOf(upload, { ch: [x], frames }, tail);
  assert.equal(r.notes[0].releaseSample, offAt + tail);
  const db = r.notes[0].channels[0].releaseDb;
  assert.ok(Math.abs(db - 20 * Math.log10(0.01)) < 1e-3, `releaseDb ${db}`);
});
