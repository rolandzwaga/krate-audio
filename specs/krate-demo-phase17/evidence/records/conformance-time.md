# Krate Demo Phase 17: the time of the conformance cases (FR-038, SC-005)

2026-12-26, on the working tree of the compliance round. The limit is 21.3 s for the slowest shard (`start.md`). Lane S17 measures it again
at the commit, and only that result decides SC-005.

## The miss

Each case alone, through `test-profile.mjs`, with the executables as the build stage left them:

| Case | Wall | CPU |
|---|---|---|
| `Seraphis_PresentationConformance` | 53.6 s | 19.6 s |
| `Profundum_PresentationConformance` | 45.5 s | 14.6 s |

One case alone took more than twice the limit of a whole shard. About two thirds of it was waiting: each of the thousands of ticks waited until
the 10 ms timer of the helper was due.

## The remedy

No element, action or zoom step was dropped and no case was split.

1. The `tick` hook of both products dispatches the waiting messages and then runs the timer's own callback (`tickNow()`). The other cases
   still wait for the timer (`drain()`), so the timer itself stays proven.
2. A text that was searched for forbidden names is not searched again (`DocumentSearch`).
3. `shownRect` of both products reads the live views once for each call. Before, Profundum's read the state of all 275 elements.

## The result

| Case | Alone, before the second half of step 3 | In the run below |
|---|---|---|
| `Seraphis_PresentationConformance` | 11.8 s | 12.4 s |
| `Profundum_PresentationConformance` | 7.9 s | 9.9 s |

The run has the filter, the executables and the `--share 4` of the base run, but the scope that `run-gate.js` takes by itself:

```
GATE GREEN profundum_tests cases=54 assertions=6991104 | seraphis_tests cases=55 assertions=6117460 | shared_tests cases=33 assertions=15645 wall=60.5s workers=7 logs=F:\tmp\gate\krate-demo-phase17-remediate-e2
```

Slowest shard: **19.2 s** (`seraphis_tests`, shard 20), below 21.3 s. So SC-005's second remedy, one case per group, is not needed. Kept:
`remediate-shard-times.tsv` and `remediate-case-times.tsv`.

Both cases have 0 findings, all five groups, and the element types and actions that each case compares with the plugin's by hand.

## The other executables

The gate over all five executables, after the change of the probe:

```
GATE GREEN profundum_tests cases=301 assertions=13663595 | seraphis_tests cases=315 assertions=5730821 | shared_tests cases=668 assertions=77936 | krate_demo_fixture_tests cases=56 assertions=69505 | krate_demo_host_tests cases=100 assertions=11497 wall=560.4s workers=7 logs=F:\tmp\gate\krate-demo-phase17-remediate-e1
```

After it only test files of the two products changed (`tickNow() const`, and step 3 for Seraphis). The run above covers those.
