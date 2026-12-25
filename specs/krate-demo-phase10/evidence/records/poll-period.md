# FR-025: the poll period in real takes (lane C10, run 5, 2026-12-25)

Read by the main loop from the `process.stats` answers in the 17 `protocol.jsonl` files of run 5 (Profundum and the
fixture, editor open, recorder running, 48 kHz, block 256). The log has no times, so the clock is the loop's sample
position in the answers. It moves in blocks of 5.33 ms: a difference of n blocks is a time between n - 1 and n + 1
blocks. The capture's own polls are in the same log and cannot be told apart.

Between two answers after a `schedule.upload` and before the clear, panic or stop:

| Blocks | Nominal | Gaps |
|---|---|---|
| 0 | 0 ms | 3392 |
| 1 | 5.33 ms | 28900 |
| 2 | 10.67 ms | 1194 |
| 3 to 10 | 16 to 53 ms | 22: 18 with a `schedule.upload` between the two answers, 4 with no other message |
| more than 12 | over 64 ms | 116: 114 of them with a `schedule.upload`, a `slate.drawn` or a `schedule.applied` between the two answers, 2 with no other message |

What this shows: the poll asks about every 5 ms, where run 3 and 4 had about 15 ms.

What it does not show: that no gap of a take is over 10 ms. The 4 gaps of 3 blocks were longer than 10.6 ms. The 18
around an upload may be the upload of a later piece inside a take. The gaps over 64 ms were not placed: the phases before
the first look and after the last one (post-roll, slates) are in the same span of the log.

No live action of run 5 failed for lateness (bar: 50 ms).
