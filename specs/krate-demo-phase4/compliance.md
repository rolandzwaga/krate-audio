# Krate Demo Phase 4 (krate-demo-phase4) - Compliance Report

**Overall status: COMPLETE (PENDING-CI)**

Zero fail and zero partial items. Zero pending-lane items. One pending-ci item: SC-020 (the Demo CI run on the roadmap pull request). Nothing here was pushed.

## Compliance table

Evidence is condensed from the verified item records. Numbers, paths and output lines are as observed.

### Functional requirements

| ID | Verdict | Evidence |
|----|---------|----------|
| FR-001 | pass | apps/krate-demo/package.json:2-5 has name krate-demo, version 0.1.0, private true, type module. package-lock.json (lockfileVersion 3, line 4), tsconfig.json and eslint.config.mjs are on disk, still untracked until the phase commit. |
| FR-002 | pass | package.json:17-26 pins every dependency exactly: ajv 8.20.0, @eslint/js 10.0.1, @types/node 24.19.5, eslint 10.17.0, typescript 6.0.3, typescript-eslint 8.76.0, vite 8.4.4, vitest 5.1.2. No ranges. plan.md:1348 and :1354 justify ajv and vite. `node tools/lint-demo-no-ai.js` gives `OK (81 files)`. |
| FR-003 | pass | package.json:9-15 defines krate-demo, typecheck, lint, test, test:contracts, check:no-ai, check:plugin-names. All ran this session with exit 0. |
| FR-004 | pass | tsconfig.json:14-19 sets strict, noUnusedLocals, noUnusedParameters, noFallthroughCasesInSwitch, noUncheckedIndexedAccess, exactOptionalPropertyTypes. lib ES2024 (:4), types node (:7). `npm run typecheck` EXIT=0, no diagnostic. |
| FR-005 | pass | eslint.config.mjs:10 strictTypeChecked, :17 reportUnusedDisableDirectives "error". `npm run lint` EXIT=0. No eslint-disable, @ts-ignore, @ts-expect-error or ts-nocheck in src, tests, contracts/project. |
| FR-006 | pass | package.json:9 `"krate-demo": "node src/cli/main.ts"`. src/cli/usage.ts:64,:69 parseArgs strict true, allowPositionals true. `npm run krate-demo -- validate` printed `krate-demo validate: not implemented yet (roadmap Phase 7)`, EXIT=3. |
| FR-007 | pass | src/ holds exactly assembly, authoring, capture, cli, engine, host, metadata, narration, presentation, project, validator. source-scan.test.ts:183-196 asserts this and passed (395/395). No ingest, planner, prompts, mcp, tts, speech directory. |
| FR-008 | pass | package.json:7 `"engines": { "node": "^24.12.0" }`. |
| FR-009 | pass | Each component index.ts exports its interface (MetadataProvider, DemoFileValidator, ExecutionEngine, HostAdapter, PresentationAdapter, CaptureController, NarrationImporter, VideoCompositor, AuthoringPackExporter); project/index.ts:64 ProjectManager. Doc comments quote the roadmap table (Krate-demo-roadmap.md:255-265) and name the building phase. |
| FR-010 | pass | Each of the nine non-project interfaces has exactly one member `readonly component: '<dir>'`; nothing implements them. interfaces.test.ts:75 passed. ProjectManager complete (project/index.ts:64-72). |
| FR-011 | pass | source-scan.test.ts:119 FORBIDDEN_TOKENS (ingest, planner, prompt, llm, tts, speech, approval, approve, mcp); :165-181 checks every exported name and file/directory name; self-cases :198 cover TtsProvider and approvedPlan. 27 files, 395 tests passed. |
| FR-012 | pass | `node apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` printed `no v0 remnant`, EXIT=0. Wire suite 67/67 pass. |
| FR-013 | pass | src/cli/usage.ts:57 throws UsageError('missing <projectDir>'); init.ts:16 and status.ts:14 resolve only the user's argument. |
| FR-014 | pass | project-manager.ts:20-29 LAYOUT_DIRS (metadata, validation, execution, execution/segments, media, media/segments, voice, render); createProject (:91-117) writes only the empty manifest. init.test.ts SC-001 passed. |
| FR-015 | pass | project-manager.ts:98-99 E_PROJECT_NOT_DIR, :101-102 E_PROJECT_EXISTS, both before any mkdir/write. run.ts:34-36 maps ProjectError to exit 1. |
| FR-016 | pass | module-path.ts:86-91 E_MODULE_MISSING / E_MODULE_NOT_BUNDLE; :92 returns the real path. Only realpath and stat used. |
| FR-017 | pass | module-path.ts:16-20 three roots from LOCALAPPDATA, CommonProgramFiles, CommonProgramFiles(x86); :31-43 fails closed; checkModulePath :64-84 handles forward slashes, `..`, junctions; message :79 names root text and %variable%. refusals.test.ts seven P1-01 cases passed. |
| FR-018 | pass | record.ts:251-254 E_PATH_NOT_KIND_PATH; checkContained :86-101 E_PATH_ESCAPES; manifest.ts:80-81 re-checks on read. |
| FR-019 | pass | keys.ts:3 KEY_PATTERN `^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$`; :4 reserved names; :7-9 trailing '.' refused; schema :26; record.ts:59 E_KEY_UNSAFE. |
| FR-020 | pass | kinds.ts:3-6 twelve kinds; KIND_RULES :34-138 path templates exactly as the table; expectedPath :151-156. |
| FR-021 | pass | manifest.ts:40-47 Manifest; writeManifestAtomic (:276) stamps `tool: thisTool()`; project.schema.json:6,:13,:31 additionalProperties false; provenance (:16) the only open object. |
| FR-022 | pass | manifest.ts:27-38 ArtifactEntry; schema allOf (project.schema.json:69-74) requires key on keyed kinds and gatedBy on replay kinds; same (kind,key) replaced (record.ts:292); case-only duplicates refused (record.ts:60-69, manifest.ts:74-77). |
| FR-023 | pass | hash.ts:18-29 streams with 1 MiB highWaterMark and hash.update per chunk; record.ts:277,:274,:292. |
| FR-024 | pass | record.ts refusals in order (checkRef :43-54, checkKey :57-70, path :252, checkContained, checkRegularFile :104-112, kind checks :115-165, inputs :271-272, gate :273); all throw before writeManifestAtomic (:307). |
| FR-025 | pass | manifest.ts:214-223 normalizeManifest; compareEntries :155-162; compareInputs :177-183; serializeManifest :226-228 2-space indent, LF, final newline. |
| FR-026 | pass | manifest.ts:275-287 tmp file `project.json.<pid>.<8hex>.tmp` then rename (renameWithRetry :251-261); tmp removed on error (:283), E_WRITE_FAILED. |
| FR-027 | pass | manifest.ts:92-138 E_MANIFEST_NOT_JSON, E_MANIFEST_VERSION (before schema, names version found and `this build reads 1`), E_MANIFEST_SCHEMA; schema.ts:22. openProject (project-manager.ts:120-123) reads first. |
| FR-028 | pass | project/index.ts:64-72 ProjectManager members; writeManifestAtomic called only from record.ts:307, forget.ts:27, project-manager.ts:115; record.ts:303 copies manifest.plugin unchanged. |
| FR-029 | pass | Every write goes to path.join(projectDir, ...) (manifest.ts:277-278; project-manager.ts:106-107). |
| FR-030 | pass | grep for process.env finds only main.ts:7; manifest.ts:198-223 emit only schema members. |
| FR-031 | pass | No approval member in schema or src; judgedDemoSha256 (record.ts:183-188) plus gatedBy stand for the approved plan. |
| FR-032 | pass | kinds.ts:3-6 has no prompt, model, manual or documentation kind; provenance copied from demo.json (record.ts:293-298). |
| FR-033 | pass | project.schema.json:2-3 draft 2020-12, `$id` urn:krate-demo:project:v1; additionalProperties false on all but provenance; enum :20-21; key pattern :26; schemaVersion const 1 :9. Contract tests 26/26. |
| FR-034 | pass | contracts/project/fixtures/invalid holds the ten FR-034 cases; valid/full.json provenance has members the schema does not name. `npm run test:contracts`: `# tests 26 # pass 26 # fail 0`, e.g. `unknown-kind.json fails with enum at '/artifacts/0/kind'`. |
| FR-035 | pass | hash.ts:21 createHash('sha256'), :28 digest('hex'). |
| FR-036 | pass | canonical.ts:6-21 canonicalJson, code-unit key order, no whitespace; parts.ts:81 partFingerprint over the extracted part only; re-indent case passed. |
| FR-037 | pass | manifest.ts:22-25 InputRecord (whole, set, part); record.ts:213-234; canonical.ts:24-27 setFingerprint; gatedBy only for replay kinds. |
| FR-038 | pass | recordedBy (record.ts:285), formatVersion (record.ts:260-262), plugin-build file content hashed. |
| FR-039 | pass | plugin-build.schema.json: draft 2020-12, `$id` urn:krate-demo:plugin-build:v1, additionalProperties false, required schemaVersion/module/pluginVersion/bundleSha256, :10 module pattern `^(?:[A-Za-z]:[\\/]|[\\/]{2}[^\\/])` (absolute only). record.ts:123-150 version, schema, module-mismatch checks. `npx vitest run -t "refuses a plugin-build whose module is not an absolute path"` gave `Tests 1 passed \| 395 skipped`. `node --test contracts/project/project-contract.test.mjs`: tests 27, pass 27, fail 0 (incl. relative-module.json fails with pattern at '/module'). |
| FR-040 | pass | parts.ts:170-174 extractProvenance; checkProvenanceBounds :141-167 (32 members, depth 4, 16384 bytes); record.ts:157-163 E_PROVENANCE_BOUNDS; :293-298 replace or remove. |
| FR-041 | pass | trace.ts:22-81 reads manifest only; superseded nodes carry the recorded sha256 without descent; gatedBy included; provenance returned (:80); wired at project-manager.ts:82. |
| FR-042 | pass | final-video row (kinds.ts:128-134) leads to assembly-config, sets, narration-track, subtitles; replay rows (:31); entryNode (trace.ts:22-32). Trace-walk tests passed. |
| FR-043 | pass | staleness.ts:147-148 `missing` / `modified`; status.ts:50-53 ENOENT/ENOTDIR. |
| FR-044 | pass | staleness.ts wholeProblem :47-62, setProblem :64-83, partProblem :85-107; evaluate :134-158 memoised; demoFileSha256 and gatedBy never read. |
| FR-045 | pass | staleness.ts:147-151 one of missing/modified/stale/current; status.ts:99-105 `not-recorded` for keyed pairs without an entry. |
| FR-046 | pass | kinds.ts:34-138 KIND_RULES matches the FR-046 table; staleness.ts:150 reads only ruleOf(entry.kind).inputs. rules-table.test.ts passed. |
| FR-047 | pass | parts.ts:60-82 partFingerprint for segment-replay, narration-text, narration, titles, timeline; `unreadable` (:66), `absent` (:72). |
| FR-048 | pass | staleness.ts:104, :77-81, :61; evaluate.test.ts holds the four roadmap cases and passed (395/395). |
| FR-049 | pass | status.ts:80-108; reason strings from staleness.ts (:59, :44, :75, :101, :104); inputs in rule order, set members in key order. |
| FR-050 | pass | status.ts:69-77 compareLines; src/cli/format-status.ts:5-21 `project <dir>`, one line per entry, `summary: current N, modified N, missing N, stale N, not-recorded N`. status-format.test.ts passed. |
| FR-051 | pass | status.ts:80-111 only hashes files and reads demo.json (:40-57); cli/status.ts:13-17. FR-051 tests passed. |
| FR-052 | pass | cli/run.ts:32 returns 0 after statusCommand; :34-36 returns 1 for ProjectError; :27 returns 2 for UsageError. |
| FR-053 | pass | status.ts:40-57 hashFile; staleness.ts:148 content hashes only; only stat in record.ts:107 for isFile. |
| FR-054 | pass | staleness.ts:101 `part <name> absent`; forget.ts:17-27 the only removal path. |
| FR-055 | pass | record.ts:292 replace with fresh hash and inputs; staleness.ts:59 `<kind> changed`; regenerate.test.ts FR-055 cases passed. |
| FR-056 | pass | `node tools/lint-demo-plugin-names.js` over src: `OK (52 files, 9 plugin names)`, exit 0. |
| FR-057 | pass | init and status (cli/run.ts:59); seven stubs (cli/stubs.ts:4-6); other word is `unknown subcommand`, exit 2 (run.ts:61-66). |
| FR-058 | pass | cli/run.ts:30-31 dispatch; init.test.ts and status-cli.test.ts passed. |
| FR-059 | pass | stubs.ts:4-6 phases; stubLine :15-17; run.ts:55-58 stderr, return 3. Measured: `validate` printed the line, EXIT=3. |
| FR-060 | pass | cli/run.ts:46-53 help and version, exit 0; HELP_TEXT (help.ts:5-26) lists all nine subcommands. |
| FR-061 | pass | help.ts:6 "It contains no AI: it calls no model and no speech service."; :20-22 steps 2 to 5 outside the application. |
| FR-062 | pass | usage.ts strict parseArgs (:64,:69), messages :38-43, :57, :58, :72; run.ts :61-66, :36; exit codes typed 0|1|2|3 (:11). cli.test.ts passed. |
| FR-063 | pass | `lint-demo-no-ai: OK (81 files)`; source-scan.test.ts:212-228 no child_process or worker_threads in src. |
| FR-064 | pass | Only init output is `initialised ${dir} for ${pm.pluginModule}` (cli/init.ts:18); plugin-name lint exits 0. |
| FR-065 | pass | lint-demo-plugin-names.js:149 hit line format, :150-152 exit 1, :155 exit 0, :144-147,:161-162 exit 2. |
| FR-066 | pass | lint-demo-plugin-names.js:31-36 pluginNames from plugins/ except shared; findHits :70-79 lower-case substring; self-test cases pass. |
| FR-067 | pass | lint-demo-plugin-names.js:58-67 scan scope; SKIP_DIRS :28; *.test.* skipped :51. |
| FR-068 | pass | selfTest :89-139 uses os.tmpdir() mkdtemp, removed in finally (:133). `lint-demo-plugin-names self-test: 9 cases OK`, EXIT=0. |
| FR-069 | pass | `lint-demo-plugin-names: OK (52 files, 9 plugin names)`, EXIT=0. |
| FR-070 | pass | package.json:15; demo-ci.yml:145-161; guard-ci-gates.js:75-76. |
| FR-071 | pass | lint-demo-no-ai.js:650 hit format, :651-653 exit 1, :656 exit 0, :645-647,:662-663 exit 2. |
| FR-072 | pass | lint-demo-no-ai.js:46-59 DENY; packageJsonHits :373-387; lockfileHits :389-406; self-test :479-488, :532-536. |
| FR-073 | pass | Script scope :70-72, :409-430; tokenizer :147-250; MODULE_FORMS :278-283; GLOBAL_RE :285; native checks :63-65, :448-451. |
| FR-074 | pass | lint-demo-no-ai.js:67 `RECORDER_ALLOWANCE = []`; scanSource :325-343 allowance-non-loopback; self-test :555-568, :604-607. |
| FR-075 | pass | Self-test covers per-DENY, network rules, planted fetch/node:net, winsock2.h, WinHttpOpen(, comments, probes. `lint-demo-no-ai self-test: 165 cases OK`, EXIT=0. |
| FR-076 | pass | `lint-demo-no-ai: OK (81 files)`, EXIT=0. |
| FR-077 | pass | package.json:14; demo-ci.yml:127-143; guard-ci-gates.js:73-74. |
| FR-078 | pass | lint-demo-no-ai.js:444-451 whole package and host natives; probes/checks/no-ai-no-network.mjs unchanged. |
| FR-079 | pass | tests/ not in TOP_LEVEL_SKIP (:72); self-test :584-585. |
| FR-080 | pass | No secret read; only cli/main.ts:7 and module-path.ts:23-27 touch env. |
| FR-081 | pass | additionalProperties false everywhere but provenance; manifest.ts:198-223; provenance only from user's demo.json. |
| FR-082 | pass | init.ts:18; module-path.ts:79, :35-38; secrets.test.ts passed; refusals.test.ts:194 no stub value leaks. |
| FR-083 | pass | demo-ci.yml triggers :8-27, permissions :29-30, concurrency :32-34, job orchestrator-windows on windows-2022 :37-39, bash default :40-42. `lint-workflow-triggers: OK (15 workflows)`. |
| FR-084 | pass | demo-ci.yml:11-17 and :20-26 path lists. |
| FR-085 | pass | Steps in FR-085 order (:44-161); checkout/setup-node SHAs equal manager-ci.yml:45,:47. |
| FR-086 | pass | Pass and fail annotation paths per step (:62-160); no-test guards :87, :105, :121. Annotations on a real run are pending the roadmap PR's CI (see SC-020). |
| FR-087 | pass | No actions/cache step, no setup-node cache input; `lint-actions-cache-budget: OK`. |
| FR-088 | pass | demo-ci.yml has no cmake or C++ step; ci.yml unmodified. |
| FR-089 | pass | guard-ci-gates.js:73-76 LINTS, :123-126 NODE_SUITES. `lint-gate-mirrors-ci: OK (70 workflow checks, all mirrored)`; `--self-test` `19 cases OK`. |
| FR-090 | pass | `lint-workflow-triggers: OK (15 workflows)`; `lint-ci-runner-pins: OK (15 workflows)`; `lint-actions-cache-budget: OK`; all EXIT=0. |
| FR-091 | pass | tests/helpers/temp-dir.ts:55-70 useTempDir with afterEach cleanup, junctions unlinked first (:29-38). |
| FR-092 | pass | After all runs, `git status --short` shows exactly the start-of-session entries and nothing new. |
| FR-093 | pass | tests/helpers/vst3-stubs.ts:26-31 stub overrides; used by refusals, init, cli tests and fixture-project.ts:143. |
| FR-094 | pass | No pinned 64-hex digest in tests; hashes computed at run time. |
| FR-095 | pass | Tests spawn only `node src/cli/main.ts`; whole vitest suite headless in 19.8 s: `Test Files 27 passed (27)`, `Tests 395 passed (395)`. |
| FR-096 | pass | tools/lint-gate-mirrors-ci.js:73 regex now matches `.test.m?js`; two new self-test cases (:120, :121). Self-test `19 cases OK`; real tree OK. |
| FR-097 | pass | kinds.ts:60-83, :96, :115-117; regenerate.test.ts FR-097 cases passed. |
| FR-098 | pass | forget.ts:17-27 (E_FORGET_ROOT, E_FORGET_NO_ENTRY, atomic write); staleness.ts:75; forget.test.ts passed. |
| FR-099 | pass | kinds.ts:23 `narrowedBy: 'phase-6' \| null`; replay rows :66, :74, :82. rules-table.test.ts passed. |
| FR-100 | pass | record.ts:191-210 checkGate E_NOT_GATED; gatedBy = report.sha256 (:209, :288). |
| FR-101 | pass | status.ts:96-105; parts.ts:85-107 impliedKeys; not-recorded counted only in the summary (:108). |
| FR-102 | pass | record.ts:251-254 string comparison before any write; the CLI has no record command (usage.ts:23-27). |
| FR-103 | pass | record.ts:144-150 E_MODULE_MISMATCH; read-only pluginModule (project/index.ts:66); record.ts:303. |

### Success criteria

| ID | Verdict | Evidence |
|----|---------|----------|
| SC-001 | pass | vitest.log (F:/tmp/gate/krate-demo-phase4/comply1/vitest.log) `init.test.ts > SC-001 init > writes the eight layout directories and an empty manifest` and `a second init refuses and keeps project.json`, both passed. init.test.ts:86-114. |
| SC-002 | pass | manifest.test.ts:461-472, 16 hand-written entries covering every kind; `write, read, write gives the same bytes` and `the writer sorts entries and inputs` passed. |
| SC-003 | pass | record.test.ts SC-003, `records <kind>` for all 12 kinds plus the refusals passed. `npm run test:contracts`: `# pass 26 # fail 0 # skipped 0`. |
| SC-004 | pass | staleness.test.ts:152-226, all 12 `SC-004 one byte > <kind> flipped` passed. |
| SC-005 | pass | `SC-005 staleness table > case 1` to `case 11` plus extra `case 12` passed; staleness.test.ts:282-410 matches spec.md:860-901. |
| SC-006 | pass | regenerate.test.ts:150-196; `re-recording demo-file, report and s1's recordings makes those five current` and `recording screen-recording:s1 before demo-file is refused naming demo-file` passed. |
| SC-007 | pass | status-cli.test.ts SC-007, 10 cases passed (schemaVersion 2, not JSON, unknown member, missing project.json, six semantic refusals). |
| SC-008 | pass | status-cli.test.ts:192-209, listing (path, size, mtime, sha256) equal before and after; passed. |
| SC-009 | pass | manifest.test.ts:531-547, injected EIO rename gives E_WRITE_FAILED, project.json byte-identical, no *.tmp; passed. |
| SC-010 | pass | trace.test.ts:116-209, SC-010 cases 1-4 passed. |
| SC-011 | pass | cli.test.ts SC-011, 17 cases passed (FR-059 table :15-23, stubs :52-73, unknown :75-93, help :95-112, version :114-121). |
| SC-012 | pass | refusals.test.ts SC-012, 20 cases passed (seven P1-01 spellings :55-63, :146-153, plus :155, :161, :189, :208, :219). |
| SC-013 | pass | interfaces.test.ts SC-013, 29 cases; source-scan.test.ts names cases passed; type-level checks compile-checked by `npm run typecheck` EXIT=0. |
| SC-014 | pass | `npm run typecheck` exit 0; `npm run lint` exit 0; `npx vitest run` exit 0, `Test Files 27 passed (27)` / `Tests 395 passed (395)`; `npm run test:contracts` exit 0, `# tests 26 # pass 26 # fail 0 # cancelled 0 # skipped 0 # todo 0`. |
| SC-015 | pass | `lint-demo-plugin-names self-test: 9 cases OK`; `lint-demo-no-ai self-test: 165 cases OK`; `lint-demo-no-ai: OK (81 files)`; `lint-demo-plugin-names: OK (52 files, 9 plugin names)`; all exit 0. |
| SC-016 | pass | secrets.test.ts SC-016 two cases passed; contracts `ok 9 - invalid fixture project/password-entry-member.json fails with additionalProperties at '/artifacts/0'` and `ok 26 - project: the password fixture is refused for its password member (SC-016 schema half)`. |
| SC-017 | pass | closing.md rows 01-05 exit 0. `lint-gate-mirrors-ci: OK (70 workflow checks, all mirrored)`; self-test `19 cases OK`; `lint-workflow-triggers: OK (15 workflows)`; `lint-ci-runner-pins: OK (15 workflows)`; `lint-actions-cache-budget: OK`. |
| SC-018 | pass | closing.md rows 06-09; wire tests exit 0, 67 dots, 0 X; `no v0 remnant`. Re-run this session with the same result. |
| SC-019 | pass | closing.md log 15 `SC-019 offending: none; tools missing: none`. HEAD = a3e65137 (the phase base), so the diff is empty. Outside the phase areas, git status lists only the allowed tool, workflow and config files; no plugins/, dsp/, tests/, probes/, fixture-plugin/, CMake, .cpp/.h or ci.yml. |
| SC-020 | pending-ci | See PENDING-CI list. specs/krate-demo-phase4/evidence/records/ci.md does not exist yet. |
| SC-021 | pass | status-format.test.ts:15-60, pinned texts for case 7 (`summary: current 7, modified 1, missing 0, stale 8, not-recorded 0`) and case 11 (`summary: current 10, modified 1, missing 0, stale 5, not-recorded 3`) passed. |
| SC-022 | pass | hash.test.ts:15-42, `lengths` toEqual [64,64,64,1], digest equals createHash over 193 bytes; passed. |
| SC-023 | pass | package.test.ts:212-234 `pins` and `the pin rule's own cases` passed; package.json agrees. |
| SC-024 | pass | source-scan.test.ts:212-238 no child_process or worker_threads in src, passed; `lint-demo-no-ai: OK (81 files)`. |
| SC-025 | pass | closing.md §5 `SC-025 start lines missing: none` / `offending: none`; only ignored entries are the two node_modules directories; no new path after this session's runs. |
| SC-026 | pass | regenerate.test.ts `regenerates s1 only; the downstream kinds record with no full run` and three E_KEY_REQUIRED cases passed. |
| SC-027 | pass | forget.test.ts SC-027, 8 cases passed (forget.test.ts:132-202). |
| SC-028 | pass | record.test.ts SC-028, 18 cases passed. |
| SC-029 | pass | not-recorded.test.ts SC-029 five cases passed, including `a roots-only project reports eight not-recorded lines in manifest order and exits 0`. |
| SC-030 | pass | record.test.ts SC-030, 7 fixed-path cases plus the 12 success cases passed. |
| SC-031 | pass | record.test.ts:379-405; type-level, mismatch/upper-case/rebuild, and junction cases passed. |
| SC-032 | pass | rules-table.test.ts:120-129 (4 cases) and SC-005 case 4 passed. |

### Constraint checks

| ID | Verdict | Evidence |
|----|---------|----------|
| CC-coordinates | pass | Grep for coordinate and input-injection terms: only the kind name `screen-recording`, JSON helper `top`, and test locals. No screen coordinate, no input injection, no Presentation API or host protocol change. |
| CC-no-ai | pass | One runtime dependency (ajv 8.20.0); lockfile grep for AI/speech/MCP names returned 0; no CMake file changed. `lint-demo-no-ai: OK (81 files)`, `165 cases OK`. src/ has only a doc URL in a comment (usage.ts:2). |
| CC-validate | pass | No engine in this phase (engine/index.ts is marker-only). Project-side gate: replay kinds `replay: true` (kinds.ts:65,:73,:81); record.ts:273 `checkGate`; record.ts:199 binds to the demo-file sha256. `npx vitest run tests/unit/record.test.ts -t "SC-028"`: `Tests 18 passed \| 34 skipped (52)`. |
| CC-param-path | pass | No plugin or C++ file changed (count 0); `SC-019 offending: none`. |
| CC-threads | pass | Not applicable: no plugin source or plugins/shared/src/presentation file changed. |
| CC-generic | pass | `lint-demo-plugin-names: OK (52 files, 9 plugin names)`; self-test `9 cases OK`; rules table holds only generic kind names. |
| CC-contracts | pass | Both schemas carry schemaVersion const 1; version checks at manifest.ts:112-123 and record.ts:123-133. Contract tests 26/26 (later 27/27 with FR-039 fixture); `SC-007` `Tests 10 passed \| 1 skipped (11)`. Demo-file schema unchanged. |
| CC-state | pass | No plugin changed. `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left`; `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom`. |
| CC-real-setup | pass | Tests reach system VST3 roots only through stubs (vst3-stubs.ts:11-36); temp dirs under os.tmpdir(); junctions confined to temp; no plugin loaded. git status after runs: 103 lines (102 of closing.md log 14 plus closing.md itself). |
| CC-warnings | pass | `npm run typecheck` exit 0, `npm run lint` exit 0, no diagnostics. No C++ built. |
| CC-lints | pass | `lint-serial-test-runs: clean (76 files)`; `lint-test-scope: OK`; `lint-tidy-scope: OK`; `lint-float-bit-goldens: clean (2305 files scanned)`; lint-odr not run (no C++ changed). |
| CC-tidy | pass | Not applicable: no C++ file changed. |
| CC-lanes | pass | spec.md:1051-1058 names exactly one user lane (CI, SC-020); lanes.md has "## Lane CI: demo-ci.yml on the roadmap pull request" with command, record and pass rule; lane-ci-read.mjs:21-29 matches demo-ci.yml. |

## Lanes for the main loop

No pending-lane items. The only lane, Lane CI, is pending-ci and is handled below. After it has run, the main loop runs {phase: 4, stage: "verify"}.

- Entry: specs/krate-demo-phase4/evidence/lanes.md, "Lane CI: demo-ci.yml on the roadmap pull request".
- What the user does first: opens the single roadmap-wide pull request into main.
- Record it will write: specs/krate-demo-phase4/evidence/records/ci.md, via `node specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id>` (the run id of "Demo CI").

## PENDING-CI list

| Item | CI job | Assertion that will prove it |
|------|--------|------------------------------|
| SC-020 | `.github/workflows/demo-ci.yml`, job `orchestrator-windows` (windows-2022) | The job concludes success; its annotations hold exactly the nine FR-086 notice titles, compared as a sorted list (typecheck, lint, vitest, contract tests, presentation wire tests, no-ai self-test, no-ai check, plugin-names self-test, plugin-names check); no `::error`. |

Proved only by the one pull request into main that the user opens for the whole Krate Demo roadmap. A feature-branch push runs no CI. Nothing here was pushed.

## Implementation notes (deviations reported by task agents)

- T002: package.json already holds all seven scripts; check:no-ai and check:plugin-names depended on T008 and T007. The disable-directive scan reads .ts, .mts, .cts, .js, .mjs, .cjs, skipping node_modules.
- T004: temp-dir.ts also exports removeTempTree and TreeRemovalOps; cli.ts exports resolveCliEntry; withEnv filters instead of using `delete`; fixture-project.ts exports RECORD_ORDER and related types.
- T005: extra interfaces and source-scan checks beyond the plan's list.
- T006: project.schema.json deviates from plan section 4 in the two allOf `then` branches. They declare `"properties": { "key": true }` and `"properties": { "gatedBy": true }`, because Ajv 8.20.0 strict mode refused the plan's text with strictRequired. Plan section 4 should be updated to match.
- T008: module-form rules read the specifier from the code view (a string-embedded import is not a hit); the tokenizer reads code inside `${...}`; allowance paths are relative to apps/krate-demo/; hits are deduplicated per (file, line, rule).
- T009: partFingerprint throws a plain Error for an unknown part name; checkProvenanceBounds is exported for T020.
- T010: the `.vst3` suffix is checked on the real path's basename; the system-folder check precedes the missing-path check.
- T011: parseCommand has signature `(sub, args)` rather than the plan's `(argv, options)`; `--help`/`--version` followed by more words exits 2.
- T012: lane-ci-read.mjs has a seventh self-test case (unknown notice title fails) and writes the record on a fail as well.
- T013-T019: tests added extra assertions derived from the spec; test choices for correction 2 (re-record with new bytes) are documented in the T015 note. T018 removes the matched root, the --module argument and the prefix from stderr before checking that no other env value leaks.
- T020: writeManifestAtomic returns the normalized manifest.
- T021: a null `ctx.demo` makes every part `unreadable`.
- T023: the CLI resolves `<projectDir>` and `--module` against io.cwd, so refusal messages show the resolved module path; init prints the stored real path; not-recorded matching is by exact (kind, key). The placeholder not-implemented.ts was deleted.
- T026: the three repo lints (logs 10 to 12) were started together rather than one after another; they are read-only and sub-second.

## Remaining steps for the human loop

1. Review the phase artifacts (spec, plan, tasks, the untracked files in git status).
2. Run the lanes above: none needs the user before commit. Lane CI waits for the roadmap pull request.
3. Commit the phase.

CI runs only on the single roadmap-wide pull request into main, never per phase.
