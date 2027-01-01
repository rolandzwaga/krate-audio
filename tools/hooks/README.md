# Claude Code enforcement hooks

Hooks wired in [`.claude/settings.json`](../../.claude/settings.json). Each reads the tool-call JSON
envelope on stdin. **`PreToolUse` exit code 2 blocks the call**, surfacing the stderr message to the
agent; the `PostToolUse` reminder is non-blocking and surfaces context via `additionalContext`. All
hooks **fail open** (exit 0) on any parse/IO error — a hook must never wedge the session.

| Hook | Event | Fires on | Effect |
|------|-------|----------|--------|
| [`guard-version-h.js`](guard-version-h.js) | PreToolUse | `Edit` / `Write` / `MultiEdit` targeting `plugins/*/src/version.h` (generated) | **Blocks** — redirects to `version.json`, then rebuild |
| [`guard-changelog.js`](guard-changelog.js) | PreToolUse | `Bash` / `PowerShell` `git commit` whose message (`-m`, or the file of `-F` / `--file`) says `release X.Y.Z` for a plugin whose `CHANGELOG.md` has no `## [X.Y.Z]` | **Blocks** — add the CHANGELOG entry in the same commit |
| [`guard-ci-gates.js`](guard-ci-gates.js) | PreToolUse | `Bash` / `PowerShell` `git commit` | **Blocks** on stale generated artifacts, a failing CI lint, or a failing `node --test` suite of `feed-tools.yml` / `manager-ci.yml` (run only when a staged path matches that workflow's `on.push.paths`, ~25 s) |
| [`guard-portability.js`](guard-portability.js) | PreToolUse | `Bash` / `PowerShell` `git commit` with staged `.cpp` / `.cc` files | **Blocks** when a staged translation unit does not compile under GCC (`tools/check-portability.js --staged`, in WSL); skips when WSL / g++ is absent |
| [`guard-heredoc.js`](guard-heredoc.js) | PreToolUse | `Bash` command containing a heredoc (`<<WORD ... WORD`) | **Blocks** — write the file with the Write tool, a commit message with `git commit -F <file>` |
| [`guard-wsl-shutdown.js`](guard-wsl-shutdown.js) | PreToolUse | `Bash` / `PowerShell` running `wsl --shutdown` / `--terminate` / `-t` | **Blocks** — the user and parallel agents use WSL at the same time |
| [`guard-tidy-scope.js`](guard-tidy-scope.js) | PreToolUse | `Bash` / `PowerShell` running `run-clang-tidy.ps1 -Full` / `run-clang-tidy.sh --full` | **Blocks** unless the line carries `# tidy-full-ok: <reason>`: the runners analyze only changed files by default (`tools/tidy-changed-files.js`); CI twin `tools/lint-tidy-scope.js` |
| [`guard-test-scope.js`](guard-test-scope.js) | PreToolUse | `Bash` / `PowerShell` running `run-gate.js` / `run-cpu-tests.js --scope all`, `node tools/run-close-lanes.js`, or an unselected `ctest` | **Blocks** unless the line carries `# gate-all-ok: <reason>`: the runners run only the cases the change reaches by default (`tools/affected-tests.js`); CI twin `tools/lint-test-scope.js`. **Also blocks, with no override token**, any heavy run (`run-gate.js` keeping `[long]` or `--scope all`, `run-close-lanes.js`, `run-cpu-tests.js`, a `*_tests` run on `[long]`, unselected `ctest`) when the change set (working tree vs HEAD, else HEAD's own diff) has no executable line: only docs, specs, workflow text, or C/C++ comments / `static_assert`s / `#include`s. **And blocks every build, configure, generator run, render, pluginval and test run** when the change set changes nothing a compiler sees (only comments, blank lines, docs, specs, workflow text); a test run still passes when a test reads a changed doc file. A stale build dir after a docs-only commit: `# change-base: <ref>` judges the working tree against `<ref>`. Only the user can pass it (`KRATE_ALLOW_HEAVY_TESTS=1` in Claude Code's environment) |
| [`guard-pre-pr.js`](guard-pre-pr.js) | PreToolUse | `Bash` / `PowerShell` running `gh pr create`, or a push to `main`. A push to any other branch is never checked | **Blocks** unless `tools/pre-pr-check.js` wrote a green `krate-pre-pr.json` (git dir) for HEAD, measured from at or before the merge-base with origin/main. The check runs the commit-gate lints, builds CI's targets incrementally on Windows and in WSL with each tree's warning ledger checked, and runs the bundle validator (skill `pre-pr-check`; run only when the user asks to prepare a PR). Only the user can pass it (`KRATE_ALLOW_UNCHECKED_PUSH=1` in Claude Code's environment) |
| [`commit-target.js`](commit-target.js) | (helper) | used by the three `git commit` hooks above and `guard-pre-pr.js` (`commandDir`) | Picks the worktree a commit runs in, starting from the tool call's `cwd`: every `cd` / `pushd` / `Set-Location` before the commit (also inside `( )` or `{ }`, never inside `$( )`), then `git -C <dir>`, then `--work-tree` / `GIT_WORK_TREE=`; the hook's own checkout only when that is no git checkout. A commit in a second git worktree (a parallel fix lane of `.claude/workflows/innexus-fix.js`) is judged on that worktree's staged tree and tools. `--self-test` runs in CI |
| [`remind-rt-safety.js`](remind-rt-safety.js) | PostToolUse | `Edit` / `Write` / `MultiEdit` under `**/src/processor/**`, `**/src/engine/**`, or `dsp/` (excl. `dsp/tests/`) | **Reminds** (once per session, and once per subagent: each parallel implementer gets it) to apply the RT-safety review lens + layer rule; never blocks |

**Every hook script here is wired, and every hook that guards a shell command matches both shell tools**
(`Bash|PowerShell` in `.claude/settings.json`): a commit or a WSL shutdown issued through the PowerShell tool
must not slip past. Tests for all of the above:
`node --test tools/hooks/tests/commit-target.test.js tools/hooks/tests/hooks.test.js`.

Hooks **fail open on a timeout** too. With several lanes building, a slow gate can let a lane commit through;
the gates run again when the merged result is committed in the main checkout.

The RT-safety reminder deliberately does **not** grep for `new`/`malloc`/`lock` — those appear
legitimately in `prepare()`/ctors/member decls, so a content grep produces false-positive noise the
agent learns to ignore. It only nudges toward the review when an audio/DSP path is touched; the hard
gate for the layer rule is the CI lint (`tools/lint-layers.js`).

These mechanize three "remember to" rules (version bumps go through `version.json`; a release carries
its CHANGELOG entry; audio-path edits get the RT-safety lens). Test a hook by piping a synthetic
envelope:

```bash
node tools/hooks/guard-changelog.js <<'JSON'
{"tool_input":{"command":"git commit -m \"chore(membrum): release 9.9.9\""}}
JSON
# -> BLOCKED (no "## [9.9.9]" in plugins/membrum/CHANGELOG.md), exit 2
```

> **Not a clang-format hook.** The repo has no `.clang-format` and does not mandate clang-format; the
> "zero warnings" rule is about *compiler* warnings. If a lint gate is ever wanted, wire the existing
> `tools/run-clang-tidy.ps1` as a **non-blocking advisory**, not a blocking hook.

## Deferred: permission-allowlist curation (X15b)

`.claude/settings.local.json` has grown a large auto-accumulated allowlist. Consolidating it into a
curated `settings.json` allow-list is a separate, interactive cleanup (run the `fewer-permission-prompts`
flow) — not wired here.
