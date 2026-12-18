# Krate Demo Phase 7: the lane register

- **Task:** T081 (`specs/krate-demo-phase7/tasks.md:1214-1234`). **Date:** 2026-12-18.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:1096-1109`; the task cites it as
  `:1090-1103`, the section has since moved down six lines); SC-020's row (`spec.md:1054-1055`); plan §7.5 "SC map"
  (`plan.md:1200-1227`, SC-020 at `:1221`) and §10 "Lanes that need the user or the main loop" (`plan.md:1270-1281`);
  Phase 6's form (`specs/krate-demo-phase6/evidence/lanes.md`).
- **Phase base:** `239305a51576ff8aafb0ec026d5114613feb3a11` (commit `239305a51`, "docs(krate-demo): phase 7 spec,
  plan and tasks (demo file format and validator)"), HEAD on `feat/krate-demo` before any Phase 7 change and so the
  parent of Phase 7's first build commit, as T001 recorded it (`specs/krate-demo-phase7/evidence/records/start.md`,
  "## Phase base").
- This phase executes nothing (roadmap "Does NOT: execute anything", `specs/Krate-demo-roadmap.md:1155`): no plugin is
  built or loaded and no host session is opened, so it has **no main-loop lane** and no lane script. Its one lane, CI,
  needs the user. No build-stage agent runs it and it is in no gate.
- A compliance row an SC below proves stays `pending-lane` until its lane's record exists (`spec.md:1098-1099`); its
  status in this file is `pending: CI` until the user's pull request has run and the job log lines are quoted.

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-020 (`spec.md:1054-1055`), and the CI re-run of every ORCH case (plan §7.5, `plan.md:1225-1227`) |
| Why a lane | Only the user triggers CI (their account). CI runs only on the single roadmap-wide pull request into `main`, which the user opens; the main loop commits, and nothing in this phase pushes or triggers a workflow (T080 writes the workflow change, not pushed). |
| What the user does first | Opens the roadmap-wide pull request into `main`. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | `demo-ci.yml` job `orchestrator-windows` (`demo-ci.yml:49-210`): `typecheck` (:69-77), `lint` (:79-87, `--max-warnings 0`), `vitest` with its none-skipped count (:89-104), `contract tests` (:106-121) over the seven globs `contracts/project`, `contracts/host-protocol`, `contracts/host-session`, `contracts/plugin-metadata`, `contracts/midi-pattern`, `contracts/demo-file` and `contracts/validation-report` (`*.test.mjs`, :110) with its none-skipped count (:113-121), the no-ai and plugin-names checks with their self-tests (:172-210). `ci.yml` step "Commit gate mirrors CI lint" (`ci.yml:467-470`): `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js`, which require every node check a workflow runs to run in the commit gate too (`ci.yml:464-466`); for `demo-ci.yml`'s `node --test` line that is the `NODE_SUITES` entry in `tools/hooks/guard-ci-gates.js` (:124-128), which T080 extended with the two new globs. `native-windows` (`demo-ci.yml:212`) runs too but is unaffected by this phase (`plan.md:1225-1227`). |
| Record | The job log lines quoted in `specs/krate-demo-phase7/compliance.md` (written by the comply step) |
| Pass | `orchestrator-windows` "contract tests" prints `::notice title=contract tests::project, host-protocol, host-session, plugin-metadata, midi-pattern, demo-file and validation-report schema fixtures passed (<n> tests, none skipped)` (`demo-ci.yml:113`, `:120`): the two new globs run, 0 failures, none skipped or todo; and the `ci.yml` step "Commit gate mirrors CI lint" (`ci.yml:467-470`) is green. Every other `orchestrator-windows` step prints its `::notice`. A bar is never relaxed. |
| Status | pending: CI |

## PENDING-CI list

The SC below is proved only by the Windows CI run on the roadmap-wide pull request into `main`; the user opens it and
nothing in this phase triggers CI. The row closes when its jobs are green in that run, with the job log lines quoted in
`specs/krate-demo-phase7/compliance.md`.

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-020 | `demo-ci.yml` `orchestrator-windows`; `ci.yml` "Commit gate mirrors CI lint" | `orchestrator-windows` step `contract tests` (`demo-ci.yml:106-121`) runs `contracts/demo-file/*.test.mjs` and `contracts/validation-report/*.test.mjs` with 0 failures and its notice counts the tests with none skipped; `ci.yml`'s gate-mirror step (`ci.yml:469-470`) passes (`spec.md:1054-1055`, `plan.md:1221`) |

Not pending on CI: every other SC (SC-001 to SC-018, SC-021 to SC-028) is proved in the gate on the dev box (plan §7.5,
`plan.md:1200-1227`); CI only re-runs their ORCH cases. SC-019 is withdrawn (`spec.md:1053`).

## Not in this phase

No plugin build and no real-host session (the phase executes nothing, `specs/Krate-demo-roadmap.md:1155`; its
Profundum outcome is met against the committed lane-P6 snapshot copy, FR-071), no pluginval, no
`tools/gen-screenshots.js` and no CPU lane (no product plugin code, no editor, no audio path; plan §9,
`plan.md:1262-1268`), no window or recording, no voice files, and no authoring trial with an LLM (Phase 8)
(`spec.md:1104-1109`, `plan.md:1279-1280`).
