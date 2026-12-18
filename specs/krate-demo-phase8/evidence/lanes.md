# Krate Demo Phase 8: the lane register

- **Task:** T031 (header and "Trial counting"; `specs/krate-demo-phase8/tasks.md`, T031 step 3); T051 adds the lane
  entries and the PENDING-CI list. **Date:** 2026-12-18.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" and DS8, FR-050 to FR-058, FR-056a, SC-014 to SC-018
  and SC-024 to SC-029 (`specs/krate-demo-phase8/spec.md`); plan PD11, PD12 and section 10 "Lanes that need the user or
  the main loop" (`specs/krate-demo-phase8/plan.md`); Phase 6's form (`specs/krate-demo-phase6/evidence/lanes.md`).
- **Phase base:** `5373037766c82a51c631584c2d7929f82cf55a81` (commit `537303776`, "docs(krate-demo): phase 8 spec, plan
  and tasks (authoring pack and LLM trial)"), as T001 recorded it (`specs/krate-demo-phase8/evidence/records/start.md`,
  "## Phase base"). The lane scripts read the same base through `phaseBase()` (`lane-common.mjs`).
- **Order:** P8, then U8, then T8, then CI. Lane T8's `start` refuses until lane U6's, lane P8's and lane U8's `--check`
  pass, so a change to the sidecar, an example, `AUTHORING.md` or `FORMAT.md` means those lanes run again first.
- No build-stage agent runs any of these lanes, and none is in a gate. Each script reads no stdin it does not need,
  asks nothing and opens no socket; a failed precondition ends it with exit 2 and the reason named, before anything is
  launched or written.

## Trial counting

The counting rule of lane T8 (DS8, FR-058), computed only by `countTrial` in `lane-common.mjs`. Phases 18 and 22 reuse
this section.

- A round is one validation of a file the LLM returned.
- Round 1 is the LLM's first file and is not a paste-back.
- A trial that is valid in round n used n - 1 paste-backs.
- The bar is at most five paste-backs: the file must have 0 errors by round 6.
- Rounds after the first round with 0 errors are polish rounds, outside the count.

Any message to the LLM other than the round's `message.txt` voids the trial, and so does any edit of a reply or of a
file. The one exception is the fixed format reminder after a refused extraction (zero or several fenced `json` blocks),
"Return the whole file in one fenced code block marked json, and no other json block." (FR-056a, plan §13 ruling (a)):
it is neither a paste-back nor a round, and `record.md` counts it in `Format reminders sent:`.

## Lane P8: the Profundum pack

| Field | Value |
|---|---|
| SC | SC-014 (`spec.md:687-698`); spec "Lanes", lane P8 (`spec.md:778-790`); plan §10 row P8 (`plan.md:934`) |
| Why a lane | A product plugin (`Profundum`) is built and loaded only here, never in a gate or by an agent (rule 3, `tasks.md:101-104`). The build runs in the phase tree `build/krate-demo-probes`, lane P6's tree, whose cache holds `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` and `VSTWORK_INSTALL_PRESETS:BOOL=OFF`, so the build installs nothing and the user unloads nothing (`specs/krate-demo-phase6/evidence/lanes.md:35`). The main loop runs it, unattended and alone; an agent runs only `--check`. |
| What the runner does first | Read-only, in the script's order (`lane-p8-pack.mjs:11-15`, `:165-190`): nothing else running (`busyMachine()` null, re-exported from Phase 6 by `lane-common.mjs:35-39`); `C:/Program Files/CMake/bin/cmake.exe` answers (`requireTool`); `build/krate-demo-probes/CMakeCache.txt` exists and `checkInstallsOff` passes (both install lines OFF), else exit 2 "configure the tree as lane P6 did" (`:174-179`; the lane never configures); `apps/krate-demo/node_modules` exists (`:180`); `tools/check-build-warnings.js`, the CLI, `plugins/profundum/demo/metadata.json`, the fixture snapshot copy, `FORMAT.md`, `AUTHORING.md` and the example directory exist (`:181-184`); HEAD and the phase base resolve (`:185-186`). The user unloads nothing: nothing installs. |
| Exact command | `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs`, then `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs --check` |
| What it runs | `lane-p8-pack.mjs:16-31`, `:164-394`: (1) the system-location listing before (`listing()`, `:217-220`); (2) one capped build `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host -- -m:2 /nr:false` to `build.log` (`:63-64`, `:224-231`), then `node tools/check-build-warnings.js <log>` (exit 0 required, `:233-237`); (3) in a fresh `mkdtemp` scratch directory under `os.tmpdir()`, `TEMP` / `TMP` pointed into it, through `node apps/krate-demo/src/cli/main.ts`: `init <scratch>/project --module <build-tree Profundum.vst3>`, `metadata --host <build-tree krate_demo_host.exe> --sidecar plugins/profundum/demo/metadata.json`, `export-pack --out <scratch>`, their output to `export.txt` and `export-pack`'s stdout to `pack-listing.txt` (`:282-308`); (4) in-process: `validateCatalogShape` on the pack's `catalog.json`; every pack example `validateDemo` with 0 findings, 0 omitted, 0 review items against the fresh snapshot; `checkCatalogComplete(catalog, tables(<fresh snapshot>))` with no difference; `canonicalJson(fresh.authoring)` equal to the committed fixture copy's (`apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata.json`); the pack's `FORMAT.md`, `AUTHORING.md` and examples equal to the working-tree sources; no pack file holds a CR byte (PD14) (`:310-393`); (5) the listing after and `compareListings` (`:273-279`); (6) the scratch directory removed (`:252-253`). Profundum is loaded only from the build tree by explicit path (`:66`). `--check` is `checkLaneP8Record(result.json, committedBytes)` (`:139-160`; `lane-common.mjs:274-309`). If the fresh authoring view differs from the fixture copy, the lane fails; the main loop refreshes the fixture copy (a new byte copy of the lane-P6 snapshot, a new hash in SC-002 (`spec.md:632-638`) and in the fixture's `README.md`, the gate green on it, FR-053 `spec.md:549-552`) and runs P8 again before U8 or T8 may run (SC-014). |
| Record | `specs/krate-demo-phase8/evidence/records/lane-p8/` (replaced by each run that passes the preconditions, `lane-p8-pack.mjs:32-36`, `:192-193`): `build.log`, `export.txt`, `pack-listing.txt`, `checks.json`, `listing-before.json`, `listing-after.json` and `result.json` (HEAD, phase base, `pass`, `lastLine`, `pluginId`, the bundle's SHA-256, the fresh snapshot's SHA-256 and `packFiles`, every pack file's SHA-256 by its pack path). Lane U8 and lane T8 read it. |
| Pass | The lane exits 0 with the last line `lane-p8-pack: PASS <n>/<n> checks` (`lane-p8-pack.mjs:263-269`), and `--check` exits 0 with `lane-p8-pack --check: PASS (record ..., HEAD ...; every recorded source hash equals the committed file's)` (`:158`): `pass` is true and the recorded SHA-256 of `FORMAT.md`, `AUTHORING.md` and each example equals the committed file's, exactly (`git cat-file --filters HEAD:<path>`, lane U6's form, `lane-common.mjs:272-279`). A `pluginVersion`-only edit of an example fails it, so P8 runs again after a version edit (FR-059, `spec.md:596-603`). A bar is never relaxed. |
| Status | passed 2026-12-18: `lane-p8-pack: PASS 24/24 checks`, record `records/lane-p8/` (commit 874be3562) |

## Lane U8: the example review

| Field | Value |
|---|---|
| SC | SC-015 (`spec.md:699-705`); spec "Lanes", lane U8 (`spec.md:791-799`); plan §10 row U8 (`plan.md:935`) |
| Why a lane | The judgement of the Profundum examples against the manual is the user's; no agent or gate can give it. An agent never runs the script once lane P8's record exists (rule 3, `tasks.md:103-104`). |
| What the runner does first | Lane P8's `--check` passes (`lane-u8-review.mjs:10-12`, `:58-68`, `:103-109`), so the record names the current examples, `AUTHORING.md` and `FORMAT.md` by SHA-256; else exit 2 "run lane P8 first" with nothing written. Both forms of the command check it. |
| Exact command | `node specs/krate-demo-phase8/evidence/lane-u8-review.mjs`, then, once every verdict is filled, `node specs/krate-demo-phase8/evidence/lane-u8-review.mjs --check` |
| What it runs | `lane-u8-review.mjs:14-25`, `:96-147`: the first form writes `records/lane-u8/judgement.md` holding the SHA-256 of `apps/krate-demo/authoring/AUTHORING.md` and `FORMAT.md` (exact bytes), lane P8's HEAD, and one section per example of `apps/krate-demo/authoring/examples/profundum/` with its version-neutral SHA-256 (FR-059: `pluginVersion` ignored, `lane-common.mjs:86-88`) and an empty `Verdict: ` (`:70-94`); a judgement with any verdict filled is never overwritten (exit 2, `:115-118`). The user reads each example beside `plugins/profundum/MANUAL.md` and writes `accepted` or the corrections wanted. Corrections go into the examples; then lane P8 runs again and U8 restarts (move the filled judgement aside first). `--check` is `checkLaneU8Judgement` (`:139`; `lane-common.mjs:311-351`): every committed example has a section, no section names another file, every `Verdict:` reads exactly `accepted`, every recorded version-neutral hash equals the committed example's and the recorded `AUTHORING.md` and `FORMAT.md` SHA-256 equal the committed files' (exact). An empty or corrections verdict fails it, so lane T8 cannot start on examples the user has not accepted. |
| Record | `specs/krate-demo-phase8/evidence/records/lane-u8/judgement.md` (the two exact SHA-256, lane P8's HEAD, per example its version-neutral SHA-256 and verdict) |
| Pass | `--check` exits 0 with the last line `lane-u8-review: PASS (<n> examples accepted; their version-neutral SHA-256 and the AUTHORING.md and FORMAT.md SHA-256 equal the committed files')` (`lane-u8-review.mjs:145`) (SC-015). |
| Status | passed 2026-12-18: `lane-u8-review: PASS (10 examples accepted)`, record `records/lane-u8/` (commit 42711569e) |

## Lane T8: the authoring trial

| Field | Value |
|---|---|
| SC | SC-016 (`spec.md:706-716`), SC-017 (`spec.md:717-718`), SC-018 (`spec.md:719-721`); spec "Lanes", lane T8 (`spec.md:800-819`); plan §10 row T8 (`plan.md:936`) and PD11 (`plan.md:377`); FR-050 to FR-054 (`spec.md:494-558`), FR-056 to FR-058 (`spec.md:566-595`) |
| Why a lane | The trial needs the user's LLM, outside the application (the application contains no AI, FR-055 `spec.md:559-565`), and the user's judgement of Milestones 3 and 4. An agent runs only `--self-test` (rule 3, `tasks.md:103-104`; `lane-t8-trial.mjs:3-5`). |
| What the runner does first | Lanes U6, P8 and U8 `--check` pass (`lane-t8-trial.mjs:721-723`): `specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check`, `lane-p8-pack.mjs --check`, `lane-u8-review.mjs --check`; nothing else running (`busyMachine()` null, `:714-720`); the P8 build-tree `Profundum.vst3` and `krate_demo_host.exe` exist (`:724`); `pandoc` answers (`:725-729`); `git remote get-url origin` gives `<owner>/<name>` (`:730-731`); the record directory does not exist (`:732-734`). A failed one exits 2 naming the lane or the reason, before anything is written (`:15-22`). The user picks an LLM. |
| Exact command | `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs start`; per reply `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs round <replyFile> [--with-sentence]`; for polish rounds `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs continue [--with-sentence]`; then `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs finish`; then `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --check` (usage `lane-t8-trial.mjs:7-13`, dispatch `:1222-1270`) |
| What it runs | `start` (`lane-t8-trial.mjs:708-807`): takes the next attempt number `<n>` and creates `specs/krate-demo/trials/<YYYY-MM-DD>-profundum-phase8-<n>/`, never overwriting; in a scratch project under `os.tmpdir()` from P8's build tree (no build) runs `init`, `metadata`, copies the snapshot and build files, runs `export-pack --out <record>` so the pack is `<record>/profundum-authoring-pack/` and checks it equals lane P8's `packFiles` (`:762-780`); generates the manual with `tools/gen-site.js` and copies it whole as `manual.html` with its SHA-256 (`:781-788`, `:286-296`); writes `request.md` from FR-050's fixed template (`:789`). The user fills only `request.md`'s field values (only the plan §9.1 user inputs; no catalog ID, no multi-word catalog name, FR-050 `spec.md:504-513`) and gives the LLM the pack directory, the whole `manual.html` in one piece and `request.md`. Per reply the user saves the whole reply unchanged and runs `round` (`:203-264`), which stores `reply.txt`, extracts the single fenced `json` block as `demo.json`, validates it through `krate-demo validate` and in-process, stores the round with DS8's counts and, when it has errors, writes `message.txt`; the user pastes back only that `message.txt`, unchanged. The user stops at the first round with 0 errors or goes on with `continue` (`:267-278`) into polish rounds (FR-057). `finish` (`:388-397`) writes `record.md` with the measured part and the user's fields empty (`:318-373`) and removes the scratch project; the user fills `record.md`'s fields: model, how the pack and the manual were supplied (`whole`), the token figure and its source, `Format reminders sent:`, the per-round attestations, R19, the Milestone 3 and 4 judgements and the lessons. When `round` refuses a reply (zero or several `json` blocks, exit 2, nothing stored, no round consumed, `:218-227`), the user may send exactly "Return the whole file in one fenced code block marked json, and no other json block." and nothing else; it is not a paste-back and not a round, and `record.md`'s `Format reminders sent:` counts it (FR-056a, `spec.md:575-581`). `--check` (`:651-666`, `checkRecord` `:430`) checks every SC-016 condition and FR-056a's field and computes the verdict only through `countTrial` (`lane-common.mjs:73-82`). |
| The lessons (main loop) | FR-053 (`spec.md:540-554`), FR-054 (`spec.md:555-558`), plan §10 (`plan.md:939-946`): each lesson changes `FORMAT.md`, `AUTHORING.md`, a fix hint in `apps/krate-demo/src/validator/rules.ts` or the sidecar's content (`plugins/profundum/demo/metadata.json`), committed with ORCH green, and its resolution line is written in `record.md`. A demo-file schema change goes with `FORMAT.md` in one commit (FR-064, `spec.md:618-619`). A sidecar change runs, in this order: lane P6 (`specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`), lane U6, the fixture refresh (a new byte copy at `apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata.json`, its new hash in that `README.md` and SC-002), lane P8 and lane U8. A trial over the bar is followed by a new trial (attempt `<n> + 1`). After the last change: one vitest and one contract run, quoted in `compliance.md` (SC-018). |
| Record | `specs/krate-demo/trials/<YYYY-MM-DD>-profundum-phase8-<n>/` (FR-051, `spec.md:514-535`): `request.md`, `profundum-authoring-pack/`, `pack-listing.txt`, `manual.html`, `plugin-metadata.json`, `plugin-build.json`, `trial.json`, `rounds/<k>/` (`reply.txt`, `demo.json`, `round.json`, `validation-report.json`, `report.txt`, `message.txt`), `record.md` |
| Pass | `--check` exits 0 (`lane-t8-trial.mjs:657-665`) printing `record complete: yes`, `meets the bar: yes (<k> paste-backs)` with at most five paste-backs, `milestone 3: met` and `milestone 4: met` (SC-016, SC-017), and both milestone lines are worded by the user as the user's own judgement (SC-017 `spec.md:717-718`, FR-051 `spec.md:532-534`): a judgement the main loop or an agent wrote, even at the user's request, does not count, and `--check` cannot tell who wrote a line (it reads only the `met` / `not met` prefix, `lane-t8-trial.mjs:610-614`); every lesson has a resolution whose commit exists on the branch, and the vitest and contract runs after the last change are green (SC-018). A bar is never relaxed. |
| Status | passed 2026-12-18: attempt 1 (`specs/krate-demo/trials/2026-12-18-profundum-phase8-1/record.md`), Claude Opus 5.5, valid in round 1 with 0 paste-backs, pack 133601 tokens (Anthropic count_tokens); milestones 3 and 4 are the user's judgement ("Met" to each), `--check` prints `record complete: yes`, `meets the bar: yes (0 paste-backs)`, `milestone 3: met`, `milestone 4: met`; one lesson, resolved with no change |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-023 (`spec.md:735-737`; FR-060 `spec.md:607-610`) |
| Why a lane | Only the user triggers CI (their account). CI runs only on the single roadmap-wide pull request into `main`, which the user opens; the main loop commits, and nothing in this phase pushes or triggers a workflow (T050 writes the workflow, not pushed, `tasks.md:1027`). |
| What the runner does first | The user opens the roadmap-wide pull request into `main`. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | See the PENDING-CI list below. |
| Record | The job log lines quoted in `specs/krate-demo-phase8/compliance.md` |
| Pass | See the PENDING-CI list below. |
| Status | pending: CI |

## PENDING-CI

SC-023 only (`spec.md:735-737`). Every case below runs locally first (the ORCH gates, `tasks.md:141-144`, and the
TOOL lane's `node tools/lint-gate-mirrors-ci.js`, T050); only CI proves the CI notices. The row closes when its jobs are
green in the run on the roadmap-wide pull request, with the job log lines quoted in
`specs/krate-demo-phase8/compliance.md`.

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-023 | `demo-ci.yml` `orchestrator-windows` (`demo-ci.yml:49`) | "typecheck" (`:69-77`), "lint" (`:79-87`) and "vitest" (`:89-104`, none skipped) print their `::notice`; "contract tests" (`:106-121`) runs the `contracts/catalog/*.test.mjs` glob (`:110`) and its notice names `catalog` with 0 failures, none skipped; "no-ai self-test" (`:172-179`), "no-ai check" (`:181-188`), "plugin-names self-test" (`:190-197`) and "plugin-names check" (`:199-206`) print their `::notice` |
| SC-023 | `ci.yml` `generated-artifacts` (`ci.yml:174`) | "Commit gate mirrors CI lint" (`ci.yml:467-470`) green: `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js` |

## Not needed by this phase

pluginval, `tools/gen-screenshots.js`, the CPU lane, a real-window recording and voice files: no product plugin code,
no editor and no audio path change in this phase (`spec.md:823-824`, `plan.md:948`).
