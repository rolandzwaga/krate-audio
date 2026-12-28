# Commit ids after the rebase of 2026-12-28

`feat/krate-demo` was rebased onto `main` (299b7d72c) at the user's request. Its 197 commits got new ids and kept their content.
Records and documents written before that day name the old ids. Scripts that read a commit were changed to the new ones.

| Old id | New id | Subject |
|---|---|---|
| eb5ad2759 | 5ec3f35c4 | docs(krate-demo): roadmap for the demonstration replay application |
| 0355cdcee | dd2cf569f | chore(workflows): krate-demo-phase, the phase pipeline for Krate Demo |
| 1548204e0 | 8f7f76cf8 | docs(krate-demo): align the roadmap's workflow hand-off with krate-demo-phase.js |
| b30a93b92 | 43e23f6c5 | chore(workflows): krate-demo-phase build_tree and portability arguments |
| 16200e518 | cd30f517c | feat(krate-demo): phase 1 host-control spike, probes and lane records |
| 4a380a699 | 47ca8b95f | chore(krate-demo): L2 and L3b lane re-runs after the Common Controls v6 fix |
| 0c51f7f08 | 73ac6a795 | docs(krate-demo): phase 1 records close |
| bf4521943 | 09fb879ef | feat(krate-demo): ddagrab editor-rectangle capture for lane L3c |
| 95f0bb3c1 | c695c0e28 | chore(krate-demo): lane L3c records, ddagrab editor-rectangle capture |
| 3dfd350af | 4b392838b | chore(krate-demo): phase 1 verify remediation, Q12 open items reworded |
| 564a6f1e1 | 457ac00fc | docs(krate-demo): SC-022 closed by ruling, no further OBS run |
| 377d93c7e | dee0ec5af | chore(krate-demo): lane L1 re-run records (FR-006, FR-044, FR-046) |
| c2122d56c | ddf05e08f | docs(krate-demo): phase 1 COMPLETE (PENDING-CI) |
| 35b42d651 | e1cdc9004 | docs(krate-demo): phase 1 spec nits from the verify report |
| 1a41fd6a6 | 106e2b25b | docs(krate-demo): phase 2 spec, plan and tasks (Presentation API v0) |
| baba25642 | 239e686a1 | chore(krate-demo): CI proof waits for the one roadmap-wide PR |
| 70b7afb18 | ed33ed6d9 | test(shared): wait for the message thread in RequestsFromSecondThread |
| 9f326fb33 | 6b0f5518a | chore(krate-demo): the phase gate runs clang-tidy itself |
| 157a18dac | 58f825747 | feat(krate-demo): phase 2, Presentation API contract v0 (PENDING-CI) |
| 5e06f1800 | 8aaba9763 | docs(krate-demo): Windows only, every macOS/Linux/WSL plan removed |
| 8b1471334 | e6fe0b854 | docs(krate-demo): phase 3 spec, plan and tasks (VST3 proof of concept, contract v1) |
| 068478fc6 | 1934c9647 | docs(krate-demo): the Presentation API is an optional Windows-only build |
| 886bb6c33 | 8ad1f21e2 | docs(krate-demo): phase 3 plan revised for the optional Presentation API |
| 2d9e2b581 | bf10fec75 | fix(tools): run-gate refuses a filter still wrapped in single quotes |
| 2d4f22928 | 8a7ed926f | wip(krate-demo): phase 3 build, groups 1-16 (T161 tidy pass open) |
| 0ee7d89ea | e9c4c190c | fix(krate-demo): phase 3 clang-tidy to zero (SC-010, T161) |
| f64ed16a4 | 258552de4 | docs(krate-demo): phase 3 integration close records (T161) |
| b3a6fd4b9 | 5bf78132c | test(krate-demo): phase 3 lanes W, T and P (P3-06 to P3-11, P3-15) |
| 66bd12318 | 82a9c4903 | docs(krate-demo): phase 3 lane results into results.md (P3-06 to P3-11, P3-15) |
| 0663107ce | 3fcb2def8 | feat(krate-demo): phase 3, the v1 freeze and phase close (PENDING-CI) |
| 59b989184 | c6ee237f5 | docs(krate-demo): phase 4 spec draft (scaffold, project format, manifest, CI) |
| c8a1f28d2 | aa765d20d | chore(krate-demo): keep the whole-monitor frames and lane P listings local |
| 61b35d04a | 0d822510d | docs(krate-demo): phase 4 spec, the eight clarifications encoded |
| cc502ba50 | 0fc5efdb1 | docs(krate-demo): phase 4 plan and tasks |
| 34a8c0474 | dc1c9c7cc | docs(krate-demo): phase 4 plan rulings R-1 to R-5 into the spec |
| eb31394bb | 9c5620b36 | feat(krate-demo): phase 4, scaffold, project format, manifest and CI (PENDING-CI) |
| 006c9b23c | a198ca037 | test(shared): fix the rebase onto main's build-speed changes |
| 309fec997 | b3e5ff078 | docs(krate-demo): phase 5 spec draft (the dedicated host and its control protocol) |
| 9ce9b9df6 | bd1d7f4cc | docs(krate-demo): phase 5 plan, tasks and rulings |
| 4dcce7065 | 614eec1e4 | feat(krate-demo): phase 5 build, the dedicated host and its protocol (lanes pending) |
| 56dc998e0 | 5c981dc50 | test(krate-demo): SC-004 state readback skips hidden parameters (spec B-11) |
| edd999edb | 95ea98da1 | fix(krate-demo): host stores the editor view before attached() (spec B-12) |
| 663eb6774 | 4779ba5d9 | fix(krate-demo): window.focus no longer hides a host started hidden (spec B-13) |
| 004535ae8 | 62d9e91d1 | feat(krate-demo): editor window is topmost while open (spec B-14) |
| 0721b64de | 59f0d5ad8 | docs(krate-demo): phase 5 lane P5 and W5 records (both PASS) |
| 0072cd43a | f41d337bd | docs(krate-demo): phase 5 lane T5 record (PASS) and P5 re-run |
| c0a412da8 | 135b7dbd1 | fix(krate-demo): mirror hand-off follows the carrying process() (FR-035), lane socket sampler on a 50 ms schedule |
| bae5a83d8 | 05dc82b88 | fix(krate-demo): lane socket sampler reads the owner-PID tables, captures no longer block (spec B-16) |
| 23a9dbc84 | cbb59de02 | docs(krate-demo): phase 5 lanes P5, W5 and T5 re-run at bae5a83d8 (all PASS) |
| 146056c26 | f6643f838 | docs(krate-demo): phase 5 complete (pending CI) |
| 5f5a33116 | 2f060d59b | docs(krate-demo): phase 6 spec, plan and tasks (plugin metadata catalog) |
| d1a97a31d | a7ac01feb | feat(krate-demo): phase 6 plugin metadata catalog |
| da6c26f04 | 3812909c9 | docs(krate-demo): phase 6 lane P6 record (PASS 8/8) |
| 5e5dbec92 | 4bede99a9 | fix(krate-demo): list Profundum Portamento on SECTIONS (lane U6 ruling) |
| 58d417aa0 | d7f893d22 | docs(krate-demo): phase 6 lanes P6 and U6 records (both PASS) |
| 817719021 | 7b44a76ae | docs(krate-demo): phase 6 complete (pending CI) |
| 239305a51 | 5770758c9 | docs(krate-demo): phase 7 spec, plan and tasks (demo file format and validator) |
| fa0c2acc1 | cc44b8fd2 | feat(krate-demo): phase 7 demo file format and validator (pending CI) |
| 537303776 | 0763a937b | docs(krate-demo): phase 8 spec, plan and tasks (authoring pack and LLM trial) |
| 6d5648799 | b1d818884 | feat(krate-demo): phase 8 build, authoring pack and trial tooling (lanes pending) |
| 874be3562 | 8fd7ad0db | docs(krate-demo): phase 8 lane P8 record (PASS 24/24) |
| 42711569e | 289c2f0ec | docs(krate-demo): phase 8 lane U8 record (10 examples accepted) |
| 08a9c9168 | 7ddc94db0 | docs(krate-demo): phase 8 lane T8 trial record (valid in round 1, 0 paste-backs) |
| b9d264d36 | 8bc563c94 | docs(krate-demo): phase 8 complete (pending CI) |
| 3523c84b1 | 96b936b19 | docs(krate-demo): roadmap carries the Q12 ruling, ddagrab not OBS |
| b99b7473a | 43b65eeb9 | docs(krate-demo): phase 9 spec, plan and tasks (capture controller, ddagrab) |
| 94d99fde0 | 1af67d0cd | docs(krate-demo): phase 9 T001 name-check ruling (readWav test helper is harmless) |
| 0f1d9f781 | c8499f4a9 | feat(krate-demo): phase 9 capture controller (ddagrab), lanes pending |
| 8ef6e64c6 | 60184daa9 | fix(krate-demo): capture at 240 and pick the frame rate with fps (phase 9 FR-011 ruling) |
| 47a2147e4 | e380ae9dd | fix(krate-demo): FR-048 edges move back one frame period (phase 9, lane C9 run 2) |
| 750120bf3 | d638249fc | docs(krate-demo): phase 9 lanes B9, C9 and T9 passed |
| 56e0138ff | b64fd9c4b | docs(krate-demo): phase 9 complete (pending CI) |
| aade76f88 | e56bb20e8 | fix(krate-demo): drop the refuse notification policy (phase 9 FR-025 ruling) |
| bc26ea020 | 362eb8d3a | docs(krate-demo): phase 10 spec, plan and tasks (execution engine) |
| fc2b66d8e | 7b46ecf94 | docs(krate-demo): phase 10 T001 name-check ruling (openSession, audibleIntervals are module-scoped) |
| 707438cb0 | 55f3479e0 | feat(krate-demo): phase 10 execution engine (build, reverify pending) |
| b8b1679de | 370963645 | docs(krate-demo): phase 10 compliance report (awaiting lanes B10, C10) |
| e2d0e1e07 | 8649f8da4 | fix(krate-demo): demo content starts on a whole second (phase 10 lane C10 rulings) |
| 52b55cb69 | df927a5ab | fix(krate-demo): the video duration check runs to the recorder's exit (phase 9 FR-045, A-13) |
| 7de2bdfed | d484bb450 | docs(krate-demo): phase 10 lanes B10 and C10 passed |
| ed197b984 | e929f5e97 | fix(krate-demo): phase 10 compliance fixes (lanes B10 and C10 to be run again) |
| 79e48e401 | b0f1964fe | docs(krate-demo): phase 14 spec, plan and tasks; phase 11 spec draft |
| 71ac03fa2 | ce78c0e3f | docs(krate-demo): phase 11 spec, plan and tasks; optional gate prefix in the phase workflow |
| c91dfcbdb | 8545d27e8 | feat(krate-demo): narration import and timeline fitting (phase 14) |
| b7d49710e | 18c79b335 | feat(profundum): presentation API for Krate Demo, ON builds only (phase 11) |
| c414cc3b4 | 3a9fb9711 | docs(krate-demo): phase 11 lanes O11, A11 and B11 passed; phase 12 spec draft |
| 057371530 | 1bf66059a | docs(krate-demo): phase 12 spec, plan and tasks; phase 15 spec draft |
| d967cebd5 | 854be409d | docs(krate-demo): phase 15 spec, plan and tasks |
| b010e829d | 4cad4971a | feat(krate-demo): presentation actions in the recorder (phase 12) |
| 4c29cc47f | a7030f212 | fix(profundum): presentation menus and tab strips draw correctly (phase 11) |
| d4082fa34 | b77782988 | docs(krate-demo): phase 11 lanes B11 and W11 passed, U11 failed on its base |
| 6a7d3ad0f | 7250147a2 | fix(krate-demo): lane A11 reads the tree's state before it deletes its old record |
| 420ed8999 | 22b29a36a | docs(krate-demo): phase 11 lane A11 passed after the W11 fixes |
| 0de1ce6fa | 9ac8295f9 | fix(krate-demo): phase 10 compliance fixes; phase 11 base render replaced |
| 3bf063c49 | 84987c4c8 | fix(krate-demo): lane B12 asks compile lines only of the trees it builds |
| 83848c339 | 99764c440 | test(krate-demo): the editor-closed window case initialises VSTGUI (phase 12) |
| 62dcef7db | 19ada372a | docs(krate-demo): lanes B10, C10, B12 and C12 passed |
| 121c2479b | 12268cee6 | fix(krate-demo): the take poll no longer waits for a slow host answer (phase 10) |
| b6c79b32d | 2225609a1 | docs(krate-demo): lane C10 run 6 passed; the poll rule is 5 ms, 99 % within 10 ms |
| 4534b63e9 | c137a26c5 | docs(krate-demo): phase 10 complete, one item waits for CI |
| 7db47080d | 3c9b13506 | docs(krate-demo): phase 11 complete, one item waits for CI |
| b93fca667 | 7b31471a1 | docs(krate-demo): phase 12 complete, two items wait for CI |
| 4f2ef4d82 | 18bbd64dd | feat(krate-demo): preview and export assemble the finished video (phase 15) |
| af0351fc4 | 730444662 | fix(krate-demo): export works after a segment was removed (phase 15) |
| 17e9a0e72 | ad48bb314 | docs(krate-demo): phase 15 speed test passed |
| e908c9471 | b6ff04492 | chore(krate-demo): phase agents delete only their own scratch files |
| fcaf91854 | 28c7aeef5 | chore(krate-demo): phase workflow names only the capture tools in use |
| cc9928aec | e2ea40c3d | docs(krate-demo): phase 16 spec, plan and tasks |
| 4e25f83b8 | a9fff8e75 | feat(krate-demo): user guide, launcher and full-chain tests (phase 16) |
| 7999a48d6 | b1e0475ee | docs(krate-demo): the user's voice files are registered (phase 14) |
| d339c381d | c8d4db046 | fix(krate-demo): the recorded window has square corners |
| 63a83fa6a | 2f23cfbb4 | docs(krate-demo): phases 14 and 15 recorded and assembled with the user's voice |
| a7a3b8a8d | 3b0db5e1b | docs(krate-demo): Profundum's manual page for the phase 16 trial |
| 7c92c2aee | 76e41e37f | docs(krate-demo): phase 16 build record and trial started |
| 75aa32ef5 | 08dbf4be3 | docs(krate-demo): the voice files of phase 14 are AI-generated speech |
| 9e19253b9 | bcf3eefeb | docs(krate-demo): phases 14 and 15 complete |
| 2aae47aa1 | d4e3da82a | feat(krate-demo): the trial takes a demo file the LLM saved itself |
| f6869ef8b | 999bed3d1 | docs(krate-demo): the trial of the acceptance file passed (T16 of phase 16) |
| 0f7f965ef | d483dfc45 | feat(seraphis,krate-demo): presentation interface with a drawer panel (phase 13) |
| 67893e046 | 1f7127263 | test(seraphis): the close-during-requests case reaches every request in a slow build (phase 13) |
| 5910e5b2f | 928752e1a | docs(krate-demo): lanes O13, A13, B13, W13 and U13 of phase 13 passed |
| aaf96dbc7 | 3ac4c170b | docs(krate-demo): lanes B10 and C10 passed again for phase 13 |
| 15f14d954 | f3d0b97b9 | docs(krate-demo): lanes B11, B12 and C12 passed again for phase 13 |
| 283bd393a | f5b2b866d | docs(krate-demo): lane B16 passed on the build for the acceptance run |
| b9d52ede8 | 22bca8c5e | build(tests): Catch2 is the first header of every test file on MSVC, also without the precompiled header |
| a95ec9036 | 5c3dc4e4e | test(seraphis): the comment on the request order says only what the code does (phase 13) |
| 83653fb31 | 2ca4c151d | docs(krate-demo): phase 13 complete, two items wait for CI |
| 65f795865 | 35e8f2c53 | docs(krate-demo): lane B16 passed again for the acceptance run |
| edd7cdaa2 | 4776a650d | docs(krate-demo): phase 17 spec, plan and tasks |
| 9dcc58d6e | 6fd10075b | docs(krate-demo): lane V16 passed, the voice files of the acceptance demo are in (phase 16) |
| 580d0a95f | 1d133efd0 | docs(krate-demo): lane A16 passed, the acceptance demo is recorded and exported (phase 16) |
| 5a7bab88f | 24d984271 | docs(krate-demo): roadmap phases 22 and 23 carry the user's feedback on the first video |
| fadc9764b | 998e082fc | docs(krate-demo): lane U16 passed, all 30 acceptance rows have their evidence (phase 16) |
| 54852d58b | 07cc8ae66 | docs(krate-demo): phase 16 complete, one item waits for CI |
| 49a544f4e | 8572f8722 | docs(krate-demo): phase 25 spec, plan and tasks |
| 766d9eddb | d2440f705 | fix(tools): the test-scope hook lets changed scripts under specs/ run their own tests |
| 6e22748b1 | 30595a84d | docs(krate-demo): start record, evidence scripts and name search (phase 17) |
| 4ee029324 | 7f560df6d | fix(tools): lint-odr reads Outer::Inner as a nested name |
| 322bdeb9b | 1517efdc3 | feat(krate-demo): shared presentation helper, conformance probe and guide (phase 17) |
| 92f9248fb | d80c70ef1 | fix(krate-demo): the lanes read a process list with non-ASCII command lines (phase 17) |
| 51870870e | e92d36653 | docs(krate-demo): the five lanes passed, two items wait for CI (phase 17) |
| 7e4f1fcc4 | e4e8ec4b7 | docs(krate-demo): phase 22 spec, questions still open |
| 69311ba74 | 925791dcc | feat(krate-demo): the Seraphis demo data and the covered-elements relation (phase 18, half A) |
| 089fc1c0c | 539b3b2b3 | fix(plugins): editor windows act on their own views, plus the Seraphis and Profundum editor bugs |
| 2bf77e472 | 28fde2fdd | docs(krate-demo): the Seraphis snapshot, onsets and manual page, lanes W18, B18 and M18 passed (phase 18) |
| 7ffd2ef21 | 559aab00b | feat(krate-demo): the per-segment audible check, the Seraphis examples and the lane documents (phase 18, half B) |
| 1dc43ed35 | 65f6bee85 | fix(disrumpo,gradus): two editor windows no longer crash on the crossover drag and the Speed Curve bar |
| 4292afd3e | 6c8b66638 | docs(krate-demo): lane B18 repeated after the two-window fixes, statuses of W18, B18 and M18 (phase 18) |
| db78c0ae6 | 10b6d36d9 | docs(krate-demo): phase 22 plan and tasks, demo formats and publishing presets |
| 45789ff08 | c2cd56c26 | docs(krate-demo): phase 23 spec, questions still open |
| 327992412 | 2409159a7 | docs(krate-demo): phase 23 plan and tasks, visual emphasis |
| 47f75fba2 | 9d6eebd18 | docs(krate-demo): phase 19 spec, questions still open |
| 740fb33d2 | abf56ff4c | docs(krate-demo): phase 19 plan and tasks, rollout to the remaining instruments |
| 84b90fbc3 | 4b123f5f7 | docs(krate-demo): phase 20 spec, questions still open |
| 3d7a4f94e | a274a4d36 | docs(krate-demo): phase 20 plan and tasks, effect plugins and the audio input source |
| 5d38ff79a | ff3098d97 | docs(krate-demo): phase 26 spec, questions still open |
| 9eaa0416a | b59484e89 | docs(krate-demo): phase 26 plan and tasks, automated quality checks |
| 8a191dce9 | 9860c4f37 | docs(krate-demo): phase 24 spec, questions still open |
| cac7bf5c0 | 4bca9874a | docs(krate-demo): phase 24 plan and tasks, the graphical project editor |
| bc8af0d2f | 05432f818 | docs(krate-demo): roadmap phase 27, every editor window on its own; no length limits for demo types |
| 099c8ffe3 | 68035a624 | docs(krate-demo): the user rulings of 2026-12-27; Seraphis and Profundum manual errors fixed |
| 14502f541 | af69fcb54 | test(krate-demo): the Seraphis snapshot after the corrected sidecar; B18 and M18 repeated |
| 239cb3cb0 | d2692e7ca | docs(krate-demo): phase 27 spec, questions still open |
| 51689cb5d | 551003aab | docs(krate-demo): phase 18 lane H18 passed, the hand-written Seraphis video |
| c04a5e267 | 9a8bf0ba0 | docs(krate-demo): phase 18 lane T18 passed, the LLM trial with Seraphis |
| bbeb06b0e | e2b88a40d | docs(krate-demo): phase 27 plan and tasks, every editor window on its own |
| 1b2883168 | fc0c03994 | docs(krate-demo): phase 18 lanes V18, A18, P18, U18 and C18 passed |
| a183d87ae | ddb6d8d4d | docs(krate-demo): phase 18 complete, only CI is open |
| b632cafa2 | fb12b20f3 | docs(krate-demo): phase 25 tasks follow the code of phases 17 and 18 |
| edc2ff65f | 98875ad7d | feat(krate-demo): phase 25, pitch bend, mod wheel, pedal, aftertouch, control and program change |
| 8242bfc5f | 7476de8d2 | docs(krate-demo): phase 22 follows phase 25, controllers in the quiet rule and in the change list |
| 631982d51 | f53d55c3e | docs(krate-demo): phase 25 lanes B25 and W25 passed |
| fd80da752 | dc6af809c | docs(krate-demo): phase 25 complete, only CI is open; a program number is limited by the plugin only |
| 678dbb17a | f4f03b567 | feat(krate-demo): phase 22, eight demo types and publishing presets |
| 313e13a22 | 753ca2327 | docs(krate-demo): phase 22 lane B22 passed; phase 23 follows the code of phases 18, 25 and 22 |
| 34d8950c9 | 8ceef9533 | feat(krate-demo): phase 23 in progress, highlight looks and the shared surface of measuring |
| f7e68188c | ea791ee27 | chore(hooks): plain pushes of feat/krate-demo need no pre-PR check |
| 81ecb13c3 | db5955005 | feat(krate-demo): phase 23 first half, highlight looks and measuring where elements are |
| 40add1364 | 420f2198e | docs(krate-demo): phase 27 step 1, test profile, lane helpers and the base check |
| 98e0b7c0d | 59ff7d5eb | test(plugins): phase 27 step 2, state fingerprint cases of the nine plugins |
| 4757c4b92 | 185886546 | feat(shared): phase 27 step 3, ViewSlot, WindowWatcher and EditorWindows |
| 9ff56a654 | a96461c67 | test(shared): phase 27 step 4, the editor windows probe and the evidence scripts |
| 57f58ad32 | 126acfd28 | ci(tools): phase 27 step 6, the plugin editor windows lint and its first baseline |
| f458478c2 | fc6c08d63 | test(plugins): phase 27 step 5a, the frame of the red runs, tick seams and getters |
| d330a647f | 87586b146 | test(plugins): phase 27 step 5, the red runs of the seven plugins |
| 5858fcbc4 | 401b8c2ff | refactor(shared): phase 27, EditorWindows listeners say that they are never copied |
| a8838bd55 | a674414db | fix(vorago): phase 27 step 7, Vorago on the shared editor windows |
| 797ef511a | ba30c571e | fix(iterum): phase 27 step 8, Iterum on the shared editor windows |
| 6bfb0ae2b | 74e1d441d | fix(shared): phase 27 step 9, the arpeggiator lanes give Copy and Paste to their header |
| 0a51ab649 | 25fe137a4 | fix(gradus): phase 27 step 9, Gradus on the shared editor windows |
| 60248a780 | 6d88c830a | fix(innexus): phase 27 step 10, Innexus on the shared editor windows |
| 3737fabc3 | da5e6b7b6 | fix(membrum): phase 27 step 11, Membrum on the shared editor windows |
| 9c66e44d7 | f7d518d30 | test(shared): phase 27 step 12, the editor windows probe remembers failed casts |
| ef085d485 | a4856d89d | fix(disrumpo): phase 27 step 12, Disrumpo on the shared editor windows |
| e6bd72f42 | dd0b9995e | fix(ruinae): phase 27 step 13, Ruinae on the shared editor windows |
| 0fc8f2615 | 72673e40a | fix(seraphis): phase 27 step 14, Seraphis on the shared editor windows |
| e54313346 | 55b18dfd6 | fix(profundum): phase 27 step 15, Profundum on the shared editor windows |
