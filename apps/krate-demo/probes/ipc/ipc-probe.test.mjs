// Tests for ipc-probe.mjs's FR-062 case 2 verdict (specs/krate-demo-phase1 FR-062, SC-015): the client's rejection
// of a "probe": 2 ready, with its error message, is part of the record and of the pass.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { judgeClientRejects } from './ipc-probe.mjs';

const ready2 = JSON.stringify({ jsonrpc: '2.0', probe: 2, method: 'ready', params: { pid: 1 } });
const passing = () => ({
  timeout: true,
  launchError: { message: 'timeout after 5000 ms waiting for ready' },
  logStartProbeVersion: 2,
  logReady: true,
  strayBytes: 0,
  clientRejections: [{ error: 'probe version mismatch: expected 1, got 2', raw: ready2 }],
});

test('case 2 passes with the ready timeout, the spike log lines and the client\'s rejection of the probe-2 ready', () => {
  assert.equal(judgeClientRejects(passing()), true);
});

test('case 2 fails without a recorded client rejection of the ready (a timeout alone is indirect)', () => {
  assert.equal(judgeClientRejects({ ...passing(), clientRejections: [] }), false);
  assert.equal(judgeClientRejects({ ...passing(), clientRejections: undefined }), false);
  const other = JSON.stringify({ jsonrpc: '2.0', probe: 2, method: 'log', params: {} });
  assert.equal(judgeClientRejects({ ...passing(), clientRejections: [{ error: 'probe version mismatch: expected 1, got 2', raw: other }] }), false);
  assert.equal(judgeClientRejects({ ...passing(), clientRejections: [{ error: '', raw: ready2 }] }), false);
});

test('case 2 still needs the timeout, the spike log\'s probe version 2 and ready, and zero stray bytes', () => {
  assert.equal(judgeClientRejects({ ...passing(), timeout: false }), false);
  assert.equal(judgeClientRejects({ ...passing(), logStartProbeVersion: 1 }), false);
  assert.equal(judgeClientRejects({ ...passing(), logReady: false }), false);
  assert.equal(judgeClientRejects({ ...passing(), strayBytes: 3 }), false);
});
