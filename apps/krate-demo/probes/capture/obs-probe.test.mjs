// Tests for obs-probe.mjs's removal check (specs/krate-demo-phase1 SC-022: "the probe profile removed"). RemoveProfile
// is answered before OBS has finished removing the profile, so the probe re-reads GetProfileList until the probe
// profile is gone or a bound passes, and records the list it last read. No OBS is needed: `req` is a fake.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { waitUntilProfileGone } from './obs-probe.mjs';

const fakeReq = (lists) => {
  const calls = [];
  const req = async (step, type) => {
    calls.push([step, type]);
    return lists[Math.min(calls.length - 1, lists.length - 1)];
  };
  return { req, calls };
};
const noSleep = async () => {};

test('waitUntilProfileGone: confirmed once a GetProfileList no longer names the probe profile', async () => {
  const { req, calls } = fakeReq([
    { currentProfileName: 'Untitled', profiles: ['Untitled', 'krate-demo-probe'] },
    { currentProfileName: 'Untitled', profiles: ['Untitled', 'krate-demo-probe'] },
    { currentProfileName: 'Untitled', profiles: ['Untitled'] },
  ]);
  const r = await waitUntilProfileGone(req, { step: '10-remove', profile: 'krate-demo-probe', timeoutMs: 1000, intervalMs: 10, sleepFn: noSleep });
  assert.equal(r.confirmed, true);
  assert.equal(r.reads, 3);
  assert.deepEqual(r.lastList.profiles, ['Untitled']);
  assert.ok(calls.every(([step, type]) => step === '10-remove' && type === 'GetProfileList'));
});

test('waitUntilProfileGone: not confirmed when every read within the bound still names it', async () => {
  const { req } = fakeReq([{ currentProfileName: 'Untitled', profiles: ['Untitled', 'krate-demo-probe'] }]);
  let t = 0;
  const r = await waitUntilProfileGone(req, {
    step: '10-remove', profile: 'krate-demo-probe', timeoutMs: 100, intervalMs: 10,
    sleepFn: async (ms) => { t += ms; }, nowMs: () => t,
  });
  assert.equal(r.confirmed, false);
  assert.ok(r.reads >= 10 && r.reads <= 12, `reads ${r.reads}`);
  assert.deepEqual(r.lastList.profiles, ['Untitled', 'krate-demo-probe']);
});
