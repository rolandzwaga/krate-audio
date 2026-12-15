// Tests for run-headless.mjs's IPC record rows (specs/krate-demo-phase1 SC-017: every headless run's record states the
// redirected APPDATA it used, also for the probe roots a killed or crashed spike left in ipc-probe.mjs's private TEMP).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';

import { leftoverProbeRootRows } from './run-headless.mjs';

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
