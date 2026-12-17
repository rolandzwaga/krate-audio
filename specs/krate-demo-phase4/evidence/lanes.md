# Krate Demo Phase 4: the lane register

- **Task:** T025 (`specs/krate-demo-phase4/tasks.md`, "T025"). **Date:** 2026-12-17.
- Platform: Windows only (user ruling 2026-12-15).
- **Sources:** spec "Lanes that need the user" (`spec.md:1051-1058`) and SC-020 (`spec.md:978-980`), with FR-083 to
  FR-086 (`spec.md:677-718`); plan §3.16 (`plan.md:1194-1208`), §7 "CI-only proof" (`plan.md:1463-1464`) and §10
  (`plan.md:1498-1505`); Phase 3's format (`specs/krate-demo-phase3/evidence/lanes.md`).
- No plugin bundle is built, no pluginval, no screenshots, no recording, no authoring trial, no voice files and no CPU
  lane in this phase (spec `spec.md:1053-1054`, plan `plan.md:1504-1505`). The CI lane is the only one. It needs the
  user (their account); no build-stage agent runs it, and nothing in this phase pushes or triggers CI.

## Lane CI: demo-ci.yml on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-020 (FR-083 to FR-086) |
| Why a lane | Only the Windows CI run of `.github/workflows/demo-ci.yml` on the roadmap-wide pull request into `main` proves it, and only the user pushes and opens that pull request. |
| What the user does first | Opens the single roadmap-wide pull request into `main` (the main loop has committed; nothing in this workflow pushes). |
| Exact command | After the run finishes: `node specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id>` (the run id of `Demo CI`, `demo-ci.yml:1`, on that pull request). The main loop runs it. It reads the jobs and check-run annotations endpoints through `gh api`, because the token on this box reads no logs. |
| What it runs | Plan §3.16 (`plan.md:1199-1208`): `gh api "repos/{owner}/{repo}/actions/runs/<run id>/jobs"`, picks the job named `orchestrator-windows` (`demo-ci.yml:37`, `windows-2022` :39), then `gh api --paginate "repos/{owner}/{repo}/check-runs/<job id>/annotations"`; writes the run URL, the job conclusion and every annotation as `level title: message` into the record. Warnings are recorded, never judged. Endpoint documentation: GitHub REST "List jobs for a workflow run", https://docs.github.com/en/rest/actions/workflow-jobs, and "List check run annotations", https://docs.github.com/en/rest/checks/runs#list-check-run-annotations (both read 2026-12-17, plan `plan.md:1200-1203`). |
| Record | `specs/krate-demo-phase4/evidence/records/ci.md` |
| Pass | Job `orchestrator-windows` concluded `success`; its notice titles are exactly `typecheck`, `lint`, `vitest`, `contract tests`, `presentation wire tests`, `no-ai self-test`, `no-ai check`, `plugin-names self-test`, `plugin-names check` (FR-086, `spec.md:714-716`; each once, compared as a sorted list); and no `failure` annotation. The script exits 0 only then (`lane-ci-read.mjs:5`, `TITLES` :26). |
| Status | pending: lane CI |

## PENDING-CI

SC-020 is proved only by the Windows CI run on the roadmap-wide pull request into `main`, which the user opens. No other
SC of this phase needs CI (plan §7 "CI-only proof", `plan.md:1463-1464`); no `ci.yml` job proves anything here.

| SC | Workflow | Job | Assertion that proves it | Closes when |
|---|---|---|---|---|
| SC-020 | `.github/workflows/demo-ci.yml` | `orchestrator-windows` | The job is green on the roadmap pull request: its annotations hold exactly the nine FR-086 notice titles, compared as a sorted list, and no `failure` annotation | `records/ci.md` exists from a passing `lane-ci-read.mjs` run; until then the compliance row stays `pending-ci` |
