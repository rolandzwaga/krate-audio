# Compliance report: phase 2 (krate-demo-phase2)

**Overall status: COMPLETE (PENDING-CI)** (status token: COMPLETE_PENDING_CI)

No item fails or is partial, and no item is pending-lane. The only open items are pending-ci: FR-062, SC-010, SC-011, SC-012, CC-warnings. Clang-tidy (lane T) is closed: it is agent-run, and `records/tidy.md` reads PASS (3 files, 0 warnings). The user's earlier "LANE T FAIL: step 3: 44 clang-tidy warning(s)" was fixed in `test_presentation_contract.cpp` before the passing run.

## Compliance table

| ID | Verdict | Evidence (verbatim where quoted) |
|---|---|---|
| FR-001 | pass | `specs/krate-demo/contracts/presentation-api.md:3` '**Status:** v0 proposal (API 0.1); frozen as v1 by Phase 3.'; headings run in FR-001 order (:14 Purpose ... :755 Profundum R11); principle 9 at :60-63. Node test 'document: title, status line and sections in order' ok (21/21). |
| FR-002 | pass | `presentation_contract.h:512-580` presentationSegmentPasses (rules 1-4 at :531, :547, :551, :561-577); `isValidElementId` :584-605. Presentation_IdentifierGrammar: 'All tests passed (54 assertions in 1 test case)'. |
| FR-003 | pass | `presentation-api.md:143-162`; :158 'Phase 12's cross-run revision comparison relies on these two rules'. |
| FR-004 | pass | `presentation-api.md:733-753` Review checklist, one good and one bad example per item. |
| FR-005 | pass | `presentation_contract.h:45-47` ElementType (8 values); validateElementDefinition :811-813. Presentation_TooltipParent: 'All tests passed (7 assertions in 1 test case)'. |
| FR-006 | pass | `presentation_contract.h:613-635` isActionAllowedForType; Presentation_TypeActionTable: 'All tests passed (193 assertions in 1 test case)'; ContractMatchesWireSchema 16 assertions passed. |
| FR-007 | pass | `presentation_contract.h:255-269` ElementDefinition; validateSchemaDocument :929-957, :910-927. Presentation_SchemaDocumentRules: 'All tests passed (247 assertions in 1 test case)'. |
| FR-008 | pass | `presentation-api.md:226-228`; `presentation_contract.h:266`, :831-835, StateChange :342-346. |
| FR-009 | pass | `presentation_contract.h:53-56` Capability (10), capabilityForAction :638-661, :978-987 'missing_for_action'. |
| FR-010 | pass | `presentation_contract.h:299-305`, :404-409; get-presentation-capabilities.schema.json; doc :277-279. |
| FR-011 | pass | `presentation_contract.h:306-314`, :868-873, :988-997 'not_union'; get-presentation-schema.schema.json. |
| FR-012 | pass | `presentation_contract.h:293-297`, :321-325; state.schema.json; doc :283-288. |
| FR-013 | pass | `presentation_contract.h:725-749` negotiateVersion; Presentation_VersionNegotiation: 'All tests passed (40 assertions in 1 test case)'. |
| FR-014 | pass | `presentation_contract.h:330-341`, :1085-1088 ('arguments','not_allowed'); perform-presentation-action.schema.json. |
| FR-015 | pass | `presentation_contract.h:72-82`, :370-375, :423-429, :1112-1127; set-presentation-state.schema.json; R-1 at doc :321-325. |
| FR-016 | pass | `presentation_contract.h:76-78`, :376-384, kMaxKeptOperationRecords = 256 (:233); get-operation-status.schema.json; doc :302-305, :438-439. |
| FR-017 | pass | `presentation_contract.h:385-389`, :471; cancel-operation.schema.json; doc :441-446. |
| FR-018 | pass | `presentation_contract.h:473` clearAllHighlights; doc :307-308. |
| FR-019 | pass | `presentation_contract.h:84-88`, :454-475 (one pure virtual per operation); doc :241-258; reset clauses :327-330. |
| FR-020 | pass | `presentation_contract.h:279-288` ElementState; common.schema.json elementState; doc :334-347. |
| FR-021 | pass | `presentation_contract.h:58-61`, :391-401; event.schema.json one if/then per type; doc :377-387. |
| FR-022 | pass | `presentation_contract.h:1-16`: '#pragma once'; :2 'Presentation API contract, v0 proposal (API 0.1). Frozen as v1 by Krate Demo Phase 3. ...'; std-only includes. Node 'header: includes, members, head comment and thread comments' ok. |
| FR-023 | pass | All nine items present in order (:24-27, :29-39, :45, :49, :53/:187-209, :255-429, :58/:391, :67/:357/:97-100, :63/:247/:664). |
| FR-024 | pass | `presentation_contract.h:435-442`, :449-480; `presentation_contract_isolation.cpp:19-31` 13 static_assert(noexcept(...)); WSL g++ -fsyntax-only 'OK plugins/shared/tests/presentation_contract_isolation.cpp'. |
| FR-025 | pass | `presentation_contract.h:106-161`, :164-181 toWireName/parseWireName; lint 'OK - 0 hit(s), all in the baseline'; Presentation_NameTables: 'All tests passed (213 assertions in 1 test case)'. |
| FR-026 | pass | `presentation_contract.h:584-1168` every listed helper; Presentation_HelpersAllocateNothing: 'All tests passed (59 assertions in 1 test case)'. Nit, not a failure: validateHighlightArguments reports field 'style' (:1066) but 'arguments.durationMs' (:1069), an inconsistent prefix. |
| FR-027 | pass | `presentation_contract.h:215-240` namespace PresentationLimits, one constant per FR-050 row. |
| FR-028 | pass | `presentation-api.md:389-405` 'Emission rules (Q3, FR-028)', seven rules; behaviour deferred to Phase 3/11/17 (:844). |
| FR-029 | pass | `presentation_contract.h:97-100`, :687-716; doc :606-626. Presentation_ErrorPrecedence: 'All tests passed (268 assertions in 1 test case)'. |
| FR-030 | pass | `presentation_contract.h:63-65`, :664-684; Presentation_OperationStatusMachine: 'All tests passed (31 assertions in 1 test case)' (25 pairs, allowedCount 7). |
| FR-031 | pass | `presentation-api.md:424-426`, :268-270; deferred to Phase 3/17 (:846). |
| FR-032 | pass | `presentation_contract.h:247` 'using OperationId = std::uint64_t; // >= 1, strictly increasing per plugin instance, never reused (FR-032)'; doc :428-430. |
| FR-033 | pass | `presentation_contract.h:340`, :351, :354, :1101-1103, :1137-1139, :1146-1148; doc :432-433. |
| FR-034 | pass | `presentation_contract.h:232` kMaxNonTerminalOperations = 256; doc :435-436; deferred to Phase 3/17 (:849). |
| FR-035 | pass | `presentation-api.md:476-497`; header :974-976, :1023-1025, :1068. |
| FR-036 | pass | `presentation-api.md:499-526`; plugin_ids.h:57 'kModeId = 2, // 0-9 (DelayMode enum) - selects active delay mode'. |
| FR-037 | pass | `presentation-api.md:349-359`; proved later per :852. |
| FR-038 | pass | `presentation-api.md:361-365`. |
| FR-039 | pass | `presentation-api.md:367-373`. |
| FR-040 | pass | `presentation-api.md:448-463`; ivsteditcontroller.h:468, :530, :537; probes/results.md:73 '6 controller calls, 0 off the ui thread'. |
| FR-041 | pass | Header included only by the two shared test TUs; lint-audio-thread-allocations 'OK - 0 hit(s), all in the baseline'; no plugin changed. |
| FR-042 | pass | `presentation-api.md:468-474` 'What Phase 3 must prove (FR-042; roadmap lines 851-860)'. |
| FR-043 | pass | `presentation_contract.h:315-320`, :453-475; get-lifecycle-status.schema.json; doc :530-534, :246-258. |
| FR-044 | pass | `presentation-api.md:536-540`; fixture get-operation-status.response.cancelled.json validates (29 documents). |
| FR-045 | pass | `presentation-api.md:542-543`; header :476-477. |
| FR-046 | pass | `presentation-api.md:545-557`; Node 'document: initial-state table' ok. |
| FR-047 | pass | `presentation_contract.h:67-70`, :357-369, :1153-1168; doc :578-584. |
| FR-048 | pass | `presentation_contract.h:760-781`; Presentation_ErrorDispositions: 'All tests passed (10 assertions in 1 test case)'. |
| FR-049 | pass | `presentation-api.md:559-574`; proved later per :860. |
| FR-050 | pass | Bounds enforced in header (:585/:597, :513, :795-801, :1158, :875, :828, :836, :959/:1008, :1026, :1049, :1112-1116, :1068, :1101/:1137/:1146); Presentation_SizeBounds: 'All tests passed (216 assertions in 1 test case)'. |
| FR-051 | pass | `presentation_contract.h:449-480` eleven named methods, no generic dispatch; doc :659-661. |
| FR-052 | pass | No forbidden field names in header structures; Node 'schemas: no forbidden property name' ok, 'teeth: planted inputs are reported' ok. |
| FR-053 | pass | `presentation-api.md:668-671`. |
| FR-055 | pass | 15 *.schema.json in `apps/krate-demo/contracts/presentation/`; Node 'schemas: exactly 15 files, each compiles in strict mode' ok. |
| FR-056 | pass | `presentation-api.md:683-702` 15-row wire-form table; Node 'document: wire-form table matches the directory' ok. |
| FR-057 | pass | contracts/package.json private, devDependencies exactly {"ajv": "8.20.0"}; package-lock.json:12-13 ajv 8.20.0. |
| FR-060 | pass | spec.md:883-885 lists cycle and self-parent; header :809 `ValidationFailure{kCode, "parent", "self_parent"}`, :920 `"elements[].parent", "cycle"`. `shared_tests.exe "[presentation]"`: 'All tests passed (1374 assertions in 13 test cases)'. |
| FR-061 | pass | presentation-wire.test.mjs:18-24 Ajv-missing message; `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` exit 0, 'tests 21 / pass 21 / fail 0'. |
| FR-062 | pending-ci | CMake adds OBJECT library presentation_contract_isolation with shared_tests flags; Windows compile and WSL g++ -fsyntax-only OK; plant record sc007 shows planted funknown.h include fails. Pending: ci.yml shared_tests build on ubuntu and macOS compiles it through the non-MSVC flag branch with 0 warnings. |
| FR-063 | pass | fixtures/identifiers.json; read by C++ test (:450) and node 'identifiers: pattern verdicts' ok. |
| FR-064 | pass | test_presentation_contract.cpp:87-299; ContractMatchesWireSchema passed; ContractComparisonDetectsMismatch (20 assertions) plants 'dropdown' and maxLength 127 and requires exactly 2 mismatches. |
| FR-065 | pass | native-close.md step 3: 'GATE GREEN shared_tests cases=13 assertions=1374 wall=1.1s workers=7'; 13 cases re-run by name on exe built 21:01:57 give 1374 assertions. |
| FR-066 | pass | Header :4-7 and doc :721-728 give the covering command with 'gate-all-ok:'; Node timing-check test ok. |
| FR-067 | pass | ci.yml adds 'apps/krate-demo/contracts/presentation/**' to push paths, pull_request paths and the 'shared:' filter (3 insertions); no CI triggered. |
| FR-068 | pass | tools/check-portability.js adds the KRATE_PRESENTATION_WIRE_DIR token flag for plugins/shared/tests/; 'OK' for both TUs, 'all clear -- 2 compiled'. |
| FR-080 | pass | No product plugin modified; only plugins/shared/tests/CMakeLists.txt in plugins/; R-2: test_block_slicer.cpp is its own commit 8caeb1f3. |
| FR-081 | pass | Only apps/krate-demo/contracts/ is new under apps/; only tools/check-portability.js changed under tools/. |
| FR-082 | pass | presentation-wire.test.mjs:6-10 imports node: built-ins only; records/no-ai-no-network.md PASS (5 lockfile packages). |
| FR-090 | pass | `presentation-api.md:765-796`; cites verified (editor.uidesc:142, :208; panel_sub_controller.h:69-71; counts COptionMenu 13, tooltip=" 129, CScrollView 0). |
| FR-091 | pass | `presentation-api.md:798-810`; controller.cpp:283-293, :295-304, :309-315 verified. |
| FR-092 | pass | `presentation-api.md:812-825`; editor.uidesc:133 size="960, 600"; theme/help/overlay greps = 0. |
| FR-093 | pass | `presentation-api.md:262-273`; header :451-453, :465; QueryResult has no operationId. |
| SC-001 | pass | `node --test` exit 0; 'tests 21 ... pass 21 ... fail 0'; 20 '## ' sections at presentation-api.md:14-827. |
| SC-002 | pass | Live greps of Profundum editor.uidesc: 'COptionMenu: 13', 'tooltip=: 129', 'CScrollView: 0', 'theme: 0', 'help: 0'; match presentation-api.md:759-763; 'document: R11 section' passed. Minor: records/sc002-r11-grep.md names 3f683508 as last commit; actual is 9761125e; counts unaffected. |
| SC-003 | pass | NameTables 213, ContractMatchesWireSchema 16, ContractComparisonDetectsMismatch 20 assertions, all passed; native-close.md 'GATE GREEN shared_tests cases=13 assertions=1374'. |
| SC-004 | pass | Presentation_IdentifierGrammar: 'All tests passed (54 assertions in 1 test case)'; node 'identifiers: pattern verdicts' ok. |
| SC-005 | pass | SizeBounds 216, VersionNegotiation 40, OperationStatusMachine 31 (25 pairs), TypeActionTable 193 (80 pairs), ErrorDispositions 10, ErrorPrecedence 268, TooltipParent 7, SchemaDocumentRules 247, HelpersAllocateNothing 59; 13 noexcept static_asserts compiled. |
| SC-006 | pass | `cmake --build ... --target shared_tests` exit 0; 'check-build-warnings: OK (no warnings in F:/tmp/krate-demo-phase2/comply-e1-build-shared_tests.log)'; current-code portability 'check-portability: all clear -- 3 compiled.' |
| SC-007 | pass | Node header and teeth tests ok; sc007-isolation-plant.md: 'Exit code: 1 (non-zero required: yes)', 'fatal error: pluginterfaces/base/funknown.h: No such file or directory', 'Verdict: PASS'. |
| SC-008 | pass | 'lint-odr: OK — 1153 definitions scanned, no cross-file name collisions.' |
| SC-009 | pass | 'lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline'; 'SC-009 GREEN: 41 names, lint exit 0, baseline diff exit 0'. |
| SC-010 | pending-ci | CI job `build-linux` (ci.yml:1343), warning step ci.yml:1463 clean on a log that compiled both new TUs; job `test-linux` (ci.yml:1743) passes all 13 [presentation] cases. Today: WSL g++ -fsyntax-only OK, 'all clear -- 3 compiled.' |
| SC-011 | pending-ci | CI job `build-macos` (ci.yml:816), warning step ci.yml:933 clean (Apple clang, fast-math); job `test-macos` (ci.yml:1706) passes the 13 cases. |
| SC-012 | pending-ci | CI job `build-windows` (ci.yml:471), warning step ci.yml:625 clean on VS 2022; job `test-windows` (ci.yml:1666) passes the 13 cases. Local: 54+216+247+40+31+193+213+10+268+7+59+16+20 = 1374 assertions, 0 warnings. |
| SC-013 | pass | '✔ schemas: exactly 15 files, each compiles in strict mode' ... 'ℹ tests 21 ℹ pass 21 ℹ fail 0'; sc013-missing-ajv.md 'Exit code | non-zero | 1', 'Result: PASS'. |
| SC-014 | pass | Single dependency ajv 8.20.0; node_modules git-ignored; 0 node_modules paths tracked or untracked. |
| SC-015 | pass | 94 changed paths filtered: exactly 3 remain ('.claude/workflows/krate-demo-phase.js', 'plugins/shared/tests/test_block_slicer.cpp', 'specs/INDEX.md'), all excluded by ruling R-2. records/sc015-scope.md still says 'FAIL'; it predates R-2. |
| SC-016 | pass | records/odr-search.md 'Close-out (T062, SC-016)': all 52 type names and 13 file-scope test names recorded; no other definition in the tree. |
| SC-017 | pass | records/tidy.md: 'Verdict: PASS: both TUs analysed, 0 warnings'; 'Files analyzed: 3 / [OK] Errors: 0 / [OK] Warnings: 0'; F:/tmp/kd2-lane-t.log 'LANE T PASS'. Follows the user's earlier 44-warning run; test TU fixed (mtime 20:55:18), record is of the fixed code. |
| SC-018 | pass | Node subtests green: operations table, errors and check-step tables, initial-state table, wire-form table, proved-by table (27 FR rows), section phrases. |
| SC-019 | pass | records/sc019-scope-all.md: 'scope: all (every case of the filter)', 'GATE GREEN shared_tests cases=13 assertions=1374 wall=1.0s workers=7'; verify rerun identical. |
| SC-020 | pass | ErrorPrecedence 268, TooltipParent 7, SizeBounds 216; '✔ conditionals: tooltip parent, element state, events and error rules' (31 mutations). |
| SC-021 | pass | '✔ document: section phrases' (never reset, schemaGeneration, state_restoration, default state, published snapshot, never returns accepted); proved-by table includes FR-049 and FR-093. |
| CC-warnings | pending-ci | Windows: 'check-build-warnings: OK (no warnings in F:/tmp/krate-demo-phase2/comply-e1-build-shared_tests.log)' and F:/tmp/kd2-tidyfix-build.log OK on the post-tidy code; Linux syntax 'all clear -- 3 compiled.'; no TS this phase. Pending CI: build-macos (ci.yml:933) and build-linux (ci.yml:1463) `node tools/check-build-warnings.js build-output.log` clean. |
| CC-tidy | pass | records/tidy.md 'Files analyzed: 3', '[OK] Errors: 0', '[OK] Warnings: 0'; header reached through test_presentation_contract.cpp ('[tidy-changed] ... (includes changed plugins/shared/src/presentation/presentation_contract.h)'); command had no -Full; record is newer than every changed C++ file. |
| CC-coordinates | pass | No positional property in the 15 schemas or fixtures; scrollFraction is a 0..1 normalised fraction; hits for SendInput/CPoint/etc. are prohibitions only; 'schemas: no forbidden property name' passed. |
| CC-no-ai | pass | 5 lockfile packages (ajv, fast-deep-equal, fast-uri, json-schema-traverse, require-from-string); no http/https/net/tls/dgram import, no `fetch(`; check-no-ai-no-network.js `SELF-TEST GREEN`; record `**Overall:** PASS`. |
| CC-validate | pass | Not applicable: apps/krate-demo has only contracts/ and probes/; no *.ts, no engine or validator. |
| CC-param-path | pass | Header std-only; relatedParameters is metadata only; no performEdit/setParamNormalized; no plugin source changed. |
| CC-threads | pass | `presentation_contract.h:437`, :444-446, :465 and per-method Thread comments; header unreachable from process(); lint OK. |
| CC-generic | pass | Single hit: doc-requirements.mjs:197 `heading: 'Profundum: which actions truly require GUI control'`, test data about a document, not host logic. |
| CC-contracts | pass | All 15 schemas carry `urn:krate-demo:presentation:v0:<name>` $id; kApiVersion{0, 1}; `tests 21 / pass 21 / fail 0`; VersionNegotiation 40 and ContractMatchesWireSchema 16 passed in gate F:/tmp/gate/20261215-195559. |
| CC-state | pass | No plugin changed; 'lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left'; 'lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom'. |
| CC-real-setup | pass | Only a read-only std::ifstream of KRATE_PRESENTATION_WIRE_DIR (source tree, `#error` if undefined); no ProgramData, VST3 folder or settings access; no plugin loaded. |
| CC-lints | pass | 'lint-serial-test-runs: clean (76 files)', 'lint-test-scope: OK', 'lint-tidy-scope: OK', 'lint-float-bit-goldens: clean (2293 files scanned)', 'lint-odr: OK', 'check-portability: all clear -- 3 compiled.', 'lint-workflow-triggers: OK (14 workflows)', 'lint-gate-mirrors-ci: OK (62 workflow checks, all mirrored)'. |
| CC-lanes | pass | lanes.md :6, :14, :20 ('PASS. Agent-run 2026-12-15T20:08:38Z at `6cba26e9` ... Files analyzed: 3, Errors: 0, Warnings: 0'), :100, :117 updated. Nit: lanes.md :31 'Not run. `compliance.md` does not exist yet.' is out of date on its second sentence. |

## Lanes for the main loop

None. No item is pending-lane. Lane T (clang-tidy) is closed and agent-run (`records/tidy.md`, PASS), so it needs nothing from the user. Because no lane is outstanding, the main loop needs no `{phase: 2, stage: "verify"}` run for lanes.

## PENDING-CI list

Proved only by the one pull request into main that the user opens for the whole Krate Demo roadmap. A feature-branch push runs no CI. Nothing here was pushed.

- FR-062: ci.yml `build-linux` and `build-macos` compile `presentation_contract_isolation` through the non-MSVC flag branch with 0 warnings.
- SC-010: `build-linux` (ci.yml:1343) warning step ci.yml:1463 clean; `test-linux` (ci.yml:1743) passes the 13 [presentation] cases.
- SC-011: `build-macos` (ci.yml:816) warning step ci.yml:933 clean; `test-macos` (ci.yml:1706) passes the 13 cases.
- SC-012: `build-windows` (ci.yml:471) warning step ci.yml:625 clean; `test-windows` (ci.yml:1666) passes the 13 cases.
- CC-warnings: `node tools/check-build-warnings.js build-output.log` clean in `build-macos` (ci.yml:933) and `build-linux` (ci.yml:1463).

## Implementation notes

- Lane T failed once for the user with 44 clang-tidy warnings in `test_presentation_contract.cpp`; the test TU was fixed (20:55:18) and the agent-run lane then passed (3 files, 0 warnings).
- FR-026 nit: validateHighlightArguments reports field 'style' (:1066) but 'arguments.durationMs' (:1069).
- SC-002 nit: records/sc002-r11-grep.md names 3f683508 as the file's last commit; the actual last commit is 9761125e. Counts are unaffected.
- SC-015: records/sc015-scope.md still says FAIL; it predates ruling R-2, which excludes the 3 remaining paths.
- SC-006: records/native-close.md and records/check-portability.md predate the tidy fix; the current-code runs are cited above.
- lanes.md :31 contains a stale sentence that compliance.md does not exist.
- Ruling R-2: the test_block_slicer.cpp start-wait is its own commit 8caeb1f3, outside this change set.

## Remaining steps for the human loop

1. Review the phase artifacts (spec, plan, tasks, this report).
2. Lanes: none outstanding.
3. Commit. CI runs only on the single roadmap-wide pull request into main, never per phase.
