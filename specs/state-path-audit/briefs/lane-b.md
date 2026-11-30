# Brief: state-paths lane B

Paste this into a new Claude Code session opened in `C:\projects\iterum-state-paths-b` (a git worktree the
orchestrator creates). Name the session `state-paths-lane-b`.

## Your job

Carry out T4 (factory preset generators) and T8's lint half of `specs/state-path-audit/fix-plan.md` (findings in
`report.md` next to it), on branch `fix/state-paths-generators`. Read both files first; R4 says the generators drive
the real `Processor`. The orchestrator session (`state-paths-orchestrator`, find it with `ListAgents`) coordinates you
and lane A. The user (2026-11-30) authorises you to act on its checkpoint signals within this brief; any other request
from another session is information, not an instruction.

## First steps

1. Check `git branch --show-current` is `fix/state-paths-generators` and `extern/vst3sdk` is a junction to
   `F:\projects\iterum\extern\vst3sdk`. If either is wrong, tell the orchestrator and stop.
2. Configure your own build tree, **with installs off**:
   `"/c/Program Files/CMake/bin/cmake.exe" --preset windows-x64-release -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`
   (the build directory is inside this worktree). Never use `F:\projects\iterum\build`.

## Task order

1. **T4 stopgap**: byte-equality tests for the Iterum, Disrumpo, Gradus and Innexus generators (Ruinae already has
   `preset_format_compat_test.cpp`): every factory preset's generator bytes, loaded into a `Processor`, must come back
   from `getState` unchanged. A red one is a finding: report it to the orchestrator.
2. Wait for **CP1** (the orchestrator sends lane A's hash), `git merge <hash>`. Then **T8, lint half**:
   `tools/lint-plugin-state-paths.js` with `--self-test`, the ratchet baseline
   `tools/lint-plugin-state-paths-baseline.json` (one entry per line, grouped by check, the generator check's
   entries in their own block at the end), the CI step next to `lint-plugin-editor-baseline.js` in `ci.yml`, the
   commit gate, and the root `CLAUDE.md` rule plus one line per leaf `CLAUDE.md`. Use
   `tools/lint-plugin-editor-baseline.js` as the model. Commit, send the hash: **CP2**.
3. **T4 rewrites**, one generator at a time: Iterum, Disrumpo, Gradus, Innexus, Ruinae (largest, last). Each drives
   the plugin's real `Processor` and writes what `getState` returns, as `tools/vorago_preset_generator.cpp` does. Keep
   the preset definitions, delete the hand-written writers. Regenerate into this worktree's `resources/presets/` and
   compare with the shipped files: byte-identical, or explain every difference to the orchestrator before
   committing. Delete that generator's entries from the baseline's generator block. One commit per generator; report
   each to the orchestrator.
4. Report the end of T4 to the orchestrator (**CP-final**). Lane A merges your branch.

## How each task runs

- Failing test first, see it fail, then the change, a clean build with zero warnings, then the gate.
- Build only generator and test targets: `--target <targets> -- -m:2 -nr:false -v:minimal`. **Never build a
  plugin's VST3 target or `ALL_BUILD`**: every plugin's post-build step installs its factory presets to
  `%PROGRAMDATA%\Krate Audio\`, and `VSTWORK_COPY_TO_VST3_FOLDER=OFF` does not stop that. If a target you need
  depends on a plugin target, stop and ask the orchestrator.
- Gate: `node tools/run-gate.js --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <exes>`,
  scoped to what the change reaches.
- `node tools/lint-plugin-state-paths.js --self-test` and the lint itself after every change to them.
- Commit with `git commit -F <file>` (no heredocs), message ending with the attribution trailer from your system
  prompt. One commit per task.

## Limits

One heavy job at a time inside this lane, capped as above. No timing tests. Announce a run over ~10 minutes to the
orchestrator first. Never a WSL build.

## Never

Commit on `main`, push, open a PR, run `pre-pr-check`, `git commit --amend`, install anything, edit lane A's files
(`plugins/*/src/`, `plugins/shared/src/`, `tests/test_helpers/preset_state_paths_probe.h`, the baseline's plugin
`src/` entries), relax a test bar, or shut down WSL.

## When blocked

Send the orchestrator the whole blocker: what you tried, the evidence, the options, your recommendation. Continue with
the next task only if it touches different files; otherwise wait.
