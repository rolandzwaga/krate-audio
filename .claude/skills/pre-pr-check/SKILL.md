---
name: pre-pr-check
description: ONLY when the user EXPLICITLY asks to prepare a PR (e.g. "prepare a PR", "get this ready for a PR", "run the pre-PR check"). Never on your own initiative, never as a side effect of another request (rebase, commit, push, merge, a fix), never "to be safe". Runs tools/pre-pr-check.js - rebuilds every C/C++ file the branch changed on Windows and on Linux (WSL, GCC) and fails on any compiler warning exactly as CI's check-build-warnings.js does, plus the commit-gate lints, the bundle validator, the affected test cases and clang-tidy. A hook (guard-pre-pr.js) blocks push and PR creation until the record is green for HEAD.
---

# Pre-PR check

> **Run this ONLY when the user explicitly asks you to prepare a PR.** Not on your own initiative, not before or
> after another request (rebase, commit, push, merge, a fix), not "just to be safe". When the hook blocks a push or a
> `gh pr create`, tell the user it is blocked and wait for them to ask; do not start the check yourself. When the user
> asks for anything else while a check is running (a rebase, say), stop the check and do what they asked, at once.

A PR went up from a branch with compiler warnings nobody had checked. CI's Windows leg ran for about an hour and then
failed on `tools/check-build-warnings.js` (2026-11-29). The cause is structural, not carelessness:
**an incremental build prints a file's warnings only in the run that compiles that file.** Build twice and the second
log is clean, whatever the code says. CI builds from scratch, so it sees every warning.

`tools/pre-pr-check.js` closes that gap and checks everything else CI judges, in one pass, one heavy job at a time.

| Step | What runs | CI twin |
|---|---|---|
| lints | `guard-ci-gates.js --branch <base>`: generators, every lint, workflow node suites, rustfmt | the lint jobs |
| windows build + warnings | touch the branch's C/C++ files, build CI's target set (parsed from `ci.yml`), check the log | Windows build + check-build-warnings |
| bundles | `check-bundle.js` + the SDK `validator` on each plugin built | "Validate + resource-check built bundles" |
| tests | `run-gate.js --base <ref>`, CI's per-push filter, affected cases only | test-windows shards |
| clang-tidy | `run-clang-tidy.ps1 -Base <ref>` per changed area; any warning is red | none (CLAUDE.md rule) |
| linux build + warnings | the same targets in `~/lin-verify` (WSL, GCC), after the Windows build | Linux build + check-build-warnings |

Not covered: the macOS leg (Apple clang, fast-math, AU targets). For a change that is risky there, also run
`tools/macos-fastmath-repro.sh` (see CLAUDE.md "The macOS leg builds with -ffast-math").

## Procedure

0. **The user explicitly asked to prepare a PR.** If not, stop here.
1. **Everything committed.** The script refuses a tracked tree with uncommitted changes: a PR carries commits. Commit
   only with the user's approval, as always.
2. **Plan:** `node tools/pre-pr-check.js --plan`. Show the user the `targets`, `recompile`, `tests` and `installs`
   lines.
3. **Ask the user to unload every plugin under `installs`** (remove it from every host, or close the host).
   Building a plugin target installs it; a loaded plugin locks the bundle and the install deletes `Resources/` (white
   200 px editor). Wait for "go" / "install" / "unloaded".
4. **Run:** `node tools/pre-pr-check.js --unloaded` with `run_in_background: true`; without plugins to install,
   plain `node tools/pre-pr-check.js`. A run that builds plugins refuses to start without `--unloaded`, so never
   pass it before the user has confirmed: it is the user's answer, not a formality. Do not run another build, test run, tidy or
   WSL job beside it. Its last line is `PRE-PR GREEN <sha>` or `PRE-PR RED <sha>: <steps> (logs: <dir>)`.
5. **Red:** read the named step's detail and its log in the logs directory, fix every finding at its source, commit,
   and run it again. **The rerun resumes:**
   - each build leg recompiles only what changed since its last complete build, plus the files that warned then;
   - tests and clang-tidy measure from the commit they last went green on;
   - lints always run in full (about 1 min).
6. **Green:** say so with the summary lines. Push or open the PR **only when the user asks**; the hook then lets it
   through for that exact commit.

## Rules

- **Never call a branch "ready for PR" or "CI will pass" without a green run on its current HEAD.** A new commit
  makes the record stale: the hook blocks again and the check resumes from where it was green.
- **Never weaken a step to get green:** no `--base HEAD~1` to shrink the range (the hook rejects a record whose base
  is after the merge-base with origin/main), no global warning suppression, no `[!mayfail]`. Third-party warnings
  are silenced per target in `CMakeLists.txt` (CLAUDE.md "Compiler Warnings").
- **"Pre-existing" is not an excuse.** A warning in a file the branch touched is the branch's to fix.
- `--full` discards what earlier runs proved and starts from the base. Use it after a rebase, a toolchain update, or
  when a record looks wrong.
- The override `KRATE_ALLOW_UNCHECKED_PUSH=1` belongs to the user (set in Claude Code's environment). Never set it,
  never suggest working around the hook.

## When a step itself breaks

| Symptom | Fix |
|---|---|
| `build/windows-x64-release is not configured` | configure with the preset; pass `-DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"` if CMake complains about git |
| windows build red on a copy / permission error | a plugin was still loaded: ask the user to unload it, rerun |
| `compile_commands.json missing` or "not analysed" | regenerate `build/windows-ninja` (clang-tidy-setup skill) |
| linux build red with "unknown target" or no `cmake` | `~/lin-verify` needs reconfiguring (linux-editor-test skill, step 1); never shut down or restart WSL |

## Where things are

- Script: `tools/pre-pr-check.js` (`--self-test` covers the ci.yml parsing, the target selection and the warned-file
  mapping).
- Record: `.git/krate-pre-pr.json` (per worktree: `git rev-parse --git-path krate-pre-pr.json`).
- Hook: `tools/hooks/guard-pre-pr.js` (`--self-test`); both self-tests run in CI.
