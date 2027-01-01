---
name: pre-pr-check
description: ONLY when the user EXPLICITLY asks to prepare a PR (e.g. "prepare a PR", "get this ready for a PR", "run the pre-PR check"). Never on your own initiative, never as a side effect of another request (rebase, commit, push, merge, a fix), never "to be safe". Runs tools/pre-pr-check.js - the commit-gate lints, an incremental build of CI's targets on Windows and on Linux (WSL, GCC) whose warnings go into a per-tree warning ledger (so warnings from earlier builds are not lost), and the bundle validator. A hook (guard-pre-pr.js) blocks PR creation (and a push to main) until the record is green for HEAD; pushes to a feature branch never need it.
---

# Pre-PR check

> **Run this ONLY when the user explicitly asks you to prepare a PR.** Not on your own initiative, not before or
> after another request (rebase, commit, push, merge, a fix), not "just to be safe". A push to a feature branch never needs it.
> When the hook blocks a `gh pr create`, tell the user it is blocked and wait for them to ask; do not start the check yourself. When the user
> asks for anything else while a check is running (a rebase, say), stop the check and do what they asked, at once.

A PR went up from a branch with compiler warnings nobody had checked. CI's Windows leg ran for about an hour and then
failed on `tools/check-build-warnings.js` (2026-11-29). The cause is structural: **an incremental build prints a
file's warnings only in the run that compiles that file.** Build twice and the second log is clean. CI builds from
scratch, so it sees every warning. The warning most often missed is GCC's, on the Linux leg.

`tools/pre-pr-check.js` never forces a rebuild. Each build tree keeps a **warning ledger** (`krate-warnings.json` in
`build/windows-x64-release` and in `~/lin-verify`): the warnings of every object on disk. An incremental build updates
it; a warning stays red until the code that printed it is recompiled without it.

| Step | What runs | CI twin |
|---|---|---|
| lints | `guard-ci-gates.js --branch <base>`: generators, every lint, workflow node suites, rustfmt | the lint jobs |
| windows build + warnings | incremental build of CI's target set (parsed from `ci.yml`), ledger checked | Windows build + check-build-warnings |
| bundles | `check-bundle.js` + the SDK `validator` on each plugin built | "Validate + resource-check built bundles" |
| linux build + warnings | the same targets in `~/lin-verify` (WSL, GCC, 8 jobs), after Windows, ledger checked | Linux build + check-build-warnings |

Not covered: tests and clang-tidy (CI runs the tests), and the macOS leg (Apple clang, fast-math, AU targets).

How the ledger stays honest:
- **Linux:** Ninja prints each build step's output under its `[n/m]` line, so warnings are keyed by object. A rebuilt
  object replaces its entry; an object that no longer exists drops it.
- **Windows:** MSBuild names no translation unit, so warnings are keyed by project + location. An entry is dropped
  when its source file or its `.vcxproj` changed (both force the recompile that would print it again), unless the run
  printed it again.
- **Builds outside the check** (your normal dev builds) leave no log: objects newer than the ledger are deleted first
  and recompiled under the check's log.
- **No ledger yet** (first run, a wiped build dir) or `--full`: a clean rebuild records the baseline. Slow, once.

## Procedure

0. **The user explicitly asked to prepare a PR.** If not, stop here.
1. **Everything committed.** The script refuses a tracked tree with uncommitted changes: a PR carries commits. Commit
   only with the user's approval, as always.
2. **Plan:** `node tools/pre-pr-check.js --plan`. Show the user the `windows`, `linux` (incremental or baseline) and
   `installs` lines.
3. **Ask the user to unload every plugin under `installs`** (remove it from every host, or close the host).
   Building a plugin target can relink and install it; a loaded plugin locks the bundle and the install deletes
   `Resources/` (white 200 px editor). Wait for "go" / "install" / "unloaded".
4. **Run:** `node tools/pre-pr-check.js --unloaded` with `run_in_background: true`; without plugins to install,
   plain `node tools/pre-pr-check.js`. When the user says Windows is already good, `--linux-only` runs just the
   Linux build + ledger (no lints, no Windows build, no bundles, nothing installed, no unload needed). A run that builds plugins refuses to start without `--unloaded`, so never
   pass it before the user has confirmed. Do not run another build or WSL job beside it. Its last line is
   `PRE-PR GREEN <sha>` or `PRE-PR RED <sha>: <steps> (logs: <dir>)`.
5. **Red:** read the named step's detail (the ledger lists each warning, marked "from an earlier build" when this
   run did not print it), fix every finding at its source, commit, run again.
6. **Green:** say so with the summary lines. Open the PR **only when the user asks**; the hook then lets it
   through for that exact commit.

## Rules

- **Never call a branch "ready for PR" or "CI will pass" without a green run covering its current HEAD.** A green run
  covers later commits that change no build input (C/C++ sources, CMake files, `extern/`); docs, presets, data,
  tool and workflow commits need no rerun. A commit that does change one makes the record stale: the hook blocks again
  and lists the inputs.
- **Never weaken a step to get green:** no `--base HEAD~1` to shrink the range (the hook rejects a record whose base
  is after the merge-base with origin/main), no editing or deleting a ledger, no global warning suppression.
  Third-party warnings are silenced per target in `CMakeLists.txt` (CLAUDE.md "Compiler Warnings").
- **"Pre-existing" is not an excuse.** A warning in the ledger is CI-red, whoever wrote it.
- A ledger entry that is certainly gone (the code that caused it changed in a translation unit, not at the warned
  line) clears with `--full`; never hand-edit the ledger.
- The override `KRATE_ALLOW_UNCHECKED_PUSH=1` belongs to the user (set in Claude Code's environment). Never set it,
  never suggest working around the hook.

## When a step itself breaks

| Symptom | Fix |
|---|---|
| `build/windows-x64-release is not configured` | configure with the preset; pass `-DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"` if CMake complains about git |
| windows build red on a copy / permission error | a plugin was still loaded: ask the user to unload it, rerun |
| linux build red with "unknown target" or no `cmake` | `~/lin-verify` needs reconfiguring (linux-editor-test skill, step 1); never shut down or restart WSL |

## Where things are

- Script: `tools/pre-pr-check.js` (`--self-test` covers the ci.yml parsing, the target selection and both ledger
  merges).
- Ledgers: `build/windows-x64-release/krate-warnings.json`, `~/lin-verify/krate-warnings.json` (WSL).
- Record: `.git/krate-pre-pr.json` (per worktree: `git rev-parse --git-path krate-pre-pr.json`).
- Hook: `tools/hooks/guard-pre-pr.js` (`--self-test`); both self-tests run in CI.
