# SC-019: the presentation gate at `--scope all`

Date: 2026-12-15, Windows dev box, after the step-2 build of `records/native-close.md` (same `shared_tests.exe`).

Command, typed directly on the Bash line (not wrapped in a script), so `tools/hooks/guard-test-scope.js` saw the
reason. The hook did not block it.

```
node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' --out F:/tmp/gate/krate-demo-phase2-sc019 shared_tests > F:/tmp/krate-demo-phase2/sc019.log 2>&1   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS
```

Two differences from the task's command, neither touching the scope or the reason:
- the filter carries the timing exclusions, because `run-gate.js` refuses `'[presentation]~[long]~[.]'` with
  `GATE RED usage: every comma (OR) term of the filter must exclude timing tests (~[performance] missing)` (seen in
  the FR-065 run, `records/native-close.md` step 3);
- `--out F:/tmp/gate/krate-demo-phase2-sc019` keeps this run's shard logs apart from the FR-065 run's.

## Log (`F:/tmp/krate-demo-phase2/sc019.log`, whole file)

```
scope: all (every case of the filter)
crash dumps: a crashing shard writes a minidump to f:/tmp/crashdumps
pass 1 (~[wallclock], 7 workers): 1.0s | pass 2 ([wallclock], 4 workers): 0.0s, 0 case(s)
shared_tests: cases=13 assertions=1374 failed_cases=0 shards=13 slowest_shard=0.5s median_shard=0.4s sharding=pass1 interleaved, pass2 interleaved
GATE GREEN shared_tests cases=13 assertions=1374 wall=1.0s workers=7 logs=F:\tmp\gate\krate-demo-phase2-sc019
```

- The scope line is `scope: all (every case of the filter)`.
- `nothing to run` does not appear: `grep -c "nothing to run" sc019.log` = `0`.
- Last line: `GATE GREEN shared_tests cases=13 assertions=1374 wall=1.0s workers=7 logs=F:\tmp\gate\krate-demo-phase2-sc019`.

## The 13 cases (shard logs `F:/tmp/gate/krate-demo-phase2-sc019/shared_tests-<n>.log`)

| Case | Result line |
|---|---|
| `Presentation_IdentifierGrammar` | All tests passed (54 assertions in 1 test case) |
| `Presentation_SizeBounds` | All tests passed (216 assertions in 1 test case) |
| `Presentation_SchemaDocumentRules` | All tests passed (247 assertions in 1 test case) |
| `Presentation_VersionNegotiation` | All tests passed (40 assertions in 1 test case) |
| `Presentation_OperationStatusMachine` | All tests passed (31 assertions in 1 test case) |
| `Presentation_TypeActionTable` | All tests passed (193 assertions in 1 test case) |
| `Presentation_NameTables` | All tests passed (213 assertions in 1 test case) |
| `Presentation_ErrorDispositions` | All tests passed (10 assertions in 1 test case) |
| `Presentation_ErrorPrecedence` | All tests passed (268 assertions in 1 test case) |
| `Presentation_TooltipParent` | All tests passed (7 assertions in 1 test case) |
| `Presentation_HelpersAllocateNothing` | All tests passed (59 assertions in 1 test case) |
| `Presentation_ContractMatchesWireSchema` | All tests passed (16 assertions in 1 test case) |
| `Presentation_ContractComparisonDetectsMismatch` | All tests passed (20 assertions in 1 test case) |
