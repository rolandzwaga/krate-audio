// Tests for lane-l2-obs-capture.js (specs/krate-demo-phase1 FR-035, FR-055, SC-022). Requiring the script runs nothing:
// only `node lane-l2-obs-capture.js` starts the lane.
'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');

const { fr055TargetSample } = require('./lane-l2-obs-capture.js');

// SC-022 asks for the delay over at least 20 changes. In the first L2 run the FR-055 interaction (option menu and
// tooltip) began 2 s after the FIRST change and overlapped changes 1 to 10, and change 6 was never detected
// (results.md P1-05). FR-055 only asks for the interaction "during the OBS run", so it starts 2 s after the LAST change.
test('fr055TargetSample: the FR-055 prompt waits until 2 s after the last change of the series', () => {
  const plan = { sampleRate: 48000, changes: { offset: 192000, everySamples: 96000, values: new Array(20).fill(0) } };
  const base = 25600;
  const lastChange = base + 192000 + 19 * 96000;
  assert.equal(fr055TargetSample(plan, base), lastChange + 2 * 48000);
  assert.ok(fr055TargetSample(plan, base) > lastChange, 'no change of the series falls after the interaction starts');
});
