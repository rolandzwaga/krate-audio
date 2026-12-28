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

## After the second fix (2026-12-25): questions that do not wait for the last answer

In run 5 the poll waited for each answer before it asked again, so a slow answer delayed the next question. The poll now
asks every 5 ms whatever is still to come (`TakePoll`, `src/engine/segment.ts`).

Measured on the real `krate_demo_host.exe` with the fixture plugin (48 kHz, block 256, realtime, no editor and no
recorder), with a throwaway script that asks through the repo's `openHostSession`, `stats` and `waitUntil` in both ways,
50 s each, twice, in turn:

| Poll | Time between two questions | Gaps | p99 | Longest | Over 10 ms |
|---|---|---|---|---|---|
| Waits for the answer (run 5) | first run | 9943 | 5.37 ms | 27.30 ms | 10 |
| Waits for the answer (run 5) | second run | 9965 | 5.27 ms | 13.07 ms | 5 |
| Does not wait | first run | 9980 | 5.22 ms | 6.07 ms | 0 |
| Does not wait | second run | 9980 | 5.22 ms | 6.32 ms | 0 |

An answer of the host can still be late: between two answers the longest times were 16.05 and 14.95 ms, with 10 and 13
over 10 ms. Not measured: the period in a real take, with the editor and the recorder. That is lane C10, run 6.

## In real takes, after the second fix (2026-12-25)

`poll-times.mjs` times each question of the take poll from outside the app, by its call stack, so the capture's own
polls are told apart. One run each of the two reference projects, editor open, recorder running, before lane C10 run 6:

| Project | Takes | Gaps | Median | Over 10 ms | Longest |
|---|---|---|---|---|---|
| Fixture | 3 | 2981 | 5.0 ms | 1 | 15.91 ms |
| Profundum | 3 | 4359 | 5.0 ms | 8 | 16.51 ms |

What runs in such a gap: one more `the_mass` take under Node's CPU profiler had 4 gaps over 9 ms in 1338 questions
(9.5, 9.6, 11.5 and 14.3 ms). In the 14.3 ms one Node's garbage collector ran for 11.4 ms. In the other three no
JavaScript ran and the profiler itself got no sample for 6 to 11 ms: Windows did not run the thread. No code of the app
was on the stack in any of the four, and no message was sent in them.

So a poll every 5 ms gives a median of 5 ms and does not guarantee that no gap passes 10 ms. FR-025 said "at least every
10 ms"; by the user ruling of 2026-12-25 it asks for a question every 5 ms and at least 99 % of each take's gaps at 10 ms
or less. Lane C10 from run 6 on writes the reading of every take
to `lane-c10/poll-period.json`.

## Lane C10, run 6 (2026-12-25, at `121c2479b`)

31660 gaps in 26 takes (every run but the killed one, which leaves no reading): 16 over 10 ms, the longest 19.34 ms. In
the worst take 0.40 % of the gaps are over 10 ms; the bar of FR-025 is 1 % per take. Every take meets it.
