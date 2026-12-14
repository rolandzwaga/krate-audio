// Node-to-spike clock calibration (specs/krate-demo-phase1, T021; plan §3.7 row clock.mjs, FR-008).
//
// Each exchange is one clock_sync round trip: t0 = Node ns before the request, s = the spike's steady_clock ns,
// t1 = Node ns after the reply. All three are BigInt nanoseconds.
//
// The exchange with the smallest round trip t1 - t0 is used. Its offset (spike minus Node) is s - (t0 + t1) / 2,
// which is exact when both legs take the same time; whatever the asymmetry, the true offset is within half that
// round trip, which is the reported bound.

/**
 * @param {{t0: bigint, s: bigint, t1: bigint}[]} exchanges
 * @returns {{offsetNs: bigint, boundNs: bigint, minRttNs: bigint, index: number}}
 */
export function calibrate(exchanges) {
  if (exchanges.length === 0) throw new Error('calibrate: no exchange');
  let index = 0;
  let minRttNs = exchanges[0].t1 - exchanges[0].t0;
  for (let i = 1; i < exchanges.length; ++i) {
    const rtt = exchanges[i].t1 - exchanges[i].t0;
    if (rtt < minRttNs) {
      minRttNs = rtt;
      index = i;
    }
  }
  const { t0, s, t1 } = exchanges[index];
  return { offsetNs: s - (t0 + t1) / 2n, boundNs: minRttNs / 2n, minRttNs, index };
}
