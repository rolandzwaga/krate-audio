// Tests for clock.mjs: the Node-to-spike clock calibration (specs/krate-demo-phase1, T021; plan §3.7, FR-008).
import { test } from 'node:test';
import assert from 'node:assert/strict';

import { calibrate } from './clock.mjs';

const OFFSET = 12_345n;
const MIN_INDEX = 17;
const MIN_RTT = 800n;

// 30 round trips that vary, all larger than MIN_RTT except the one at MIN_INDEX.
function roundTrips() {
  const rtts = [];
  for (let i = 0; i < 30; ++i) rtts.push(i === MIN_INDEX ? MIN_RTT : 1_000n + BigInt(((i * 7919) % 97) * 20));
  return rtts;
}

const absBig = (v) => (v < 0n ? -v : v);

test('calibrate picks the smallest round trip and recovers the offset within its bound', () => {
  const exchanges = roundTrips().map((rtt, i) => {
    const t0 = 1_000_000_000n + BigInt(i) * 5_000_000n;
    return { t0, s: t0 + rtt / 2n + OFFSET, t1: t0 + rtt };
  });

  const r = calibrate(exchanges);

  assert.equal(r.index, MIN_INDEX);
  assert.equal(r.minRttNs, 800n);
  assert.equal(r.boundNs, 400n);
  assert.equal(typeof r.offsetNs, 'bigint');
  assert.ok(absBig(r.offsetNs - OFFSET) <= 400n, `offset ${r.offsetNs} not within 400 ns of ${OFFSET}`);
});

test('an asymmetric smallest round trip is off by exactly half the round trip, still within the bound', () => {
  const exchanges = roundTrips().map((rtt, i) => {
    const t0 = 1_000_000_000n + BigInt(i) * 5_000_000n;
    // The smallest exchange: send leg 0, return leg 800. The others stay symmetric.
    const sendLeg = i === MIN_INDEX ? 0n : rtt / 2n;
    return { t0, s: t0 + sendLeg + OFFSET, t1: t0 + rtt };
  });

  const r = calibrate(exchanges);

  assert.equal(r.index, MIN_INDEX);
  assert.equal(r.minRttNs, 800n);
  assert.equal(r.boundNs, 400n);
  assert.equal(absBig(r.offsetNs - OFFSET), 400n);
  assert.ok(absBig(r.offsetNs - OFFSET) <= r.boundNs);
});

test('calibrate refuses an empty exchange list', () => {
  assert.throws(() => calibrate([]), /no exchange/);
});
