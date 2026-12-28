# Krate Demo Phase 8: closing record (T052)

**Date:** 2026-12-18. **HEAD:** `5373037766c82a51c631584c2d7929f82cf55a81` (no build-stage commit yet: the main loop
commits after this task). **Phase base:** `5373037766c82a51c631584c2d7929f82cf55a81` (`records/start.md`, "## Phase
base"). Every command was run once from the repository root, `F:/projects/iterum`; each row quotes the exit status and the
command's last line exactly. The runs' full output went to `F:/tmp/krate-demo-phase8-t052*.log` (scratch, not
committed). Proves SC-019, SC-020, SC-021's working-tree half and the scope fence (`tasks.md` rule 1); task section
`tasks.md:1077-1098`.

## 1. Repo-wide test and tidy scope lints

| Command | Exit | Last line |
|---|---|---|
| `node tools/lint-serial-test-runs.js` | 0 | `lint-serial-test-runs: clean (76 files)` |
| `node tools/lint-test-scope.js` | 0 | `lint-test-scope: OK` |
| `node tools/lint-tidy-scope.js` | 0 | `lint-tidy-scope: OK` |

## 2. SC-019: no AI inside, no new dependency

| Command | Exit | Last line |
|---|---|---|
| `node tools/lint-demo-no-ai.js --self-test` | 0 | `lint-demo-no-ai self-test: 167 cases OK` |
| `node tools/lint-demo-no-ai.js` | 0 | `lint-demo-no-ai: OK (343 files)` |
| `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase8/evidence` | 0 | `lint-demo-no-ai: OK (347 files)` |

The `--root` run scans the default roots plus `specs/krate-demo-phase8/evidence`: 347 - 343 = 4 more files, the four lane
scripts (`lane-common.mjs`, `lane-p8-pack.mjs`, `lane-t8-trial.mjs`, `lane-u8-review.mjs`).

### Dependency maps (tasks.md correction 11)

A scratch script (`F:/tmp/krate-demo-phase8/t052-depmaps.mjs`, never committed) parses each file at the phase base
(`git show <base>:<path>`) and in the working tree and prints the `dependencies`, `devDependencies`,
`optionalDependencies` and `peerDependencies` members (`null` = absent). Command:
`node F:/tmp/krate-demo-phase8/t052-depmaps.mjs 5373037766c82a51c631584c2d7929f82cf55a81`, exit 0, output:

```
apps/krate-demo/package.json @base: {"dependencies":{"ajv":"8.20.0"},"devDependencies":{"@eslint/js":"10.0.1","@types/node":"24.19.5","eslint":"10.17.0","typescript":"6.0.3","typescript-eslint":"8.76.0","vite":"8.4.4","vitest":"5.1.2"},"optionalDependencies":null,"peerDependencies":null}
apps/krate-demo/package.json @tree: {"dependencies":{"ajv":"8.20.0"},"devDependencies":{"@eslint/js":"10.0.1","@types/node":"24.19.5","eslint":"10.17.0","typescript":"6.0.3","typescript-eslint":"8.76.0","vite":"8.4.4","vitest":"5.1.2"},"optionalDependencies":null,"peerDependencies":null}
apps/krate-demo/package.json: equal
apps/krate-demo/contracts/package.json @base: {"dependencies":null,"devDependencies":{"ajv":"8.20.0"},"optionalDependencies":null,"peerDependencies":null}
apps/krate-demo/contracts/package.json @tree: {"dependencies":null,"devDependencies":{"ajv":"8.20.0"},"optionalDependencies":null,"peerDependencies":null}
apps/krate-demo/contracts/package.json: equal
dependency maps: equal
```

Lock files: `git diff 5373037766c82a51c631584c2d7929f82cf55a81 -- apps/krate-demo/package-lock.json
apps/krate-demo/contracts/package-lock.json` printed nothing (0 bytes), and `git status --porcelain=v1` on the two lock
files and `apps/krate-demo/contracts/package.json` printed nothing. SC-019's dependency half: no new dependency.

## 3. SC-020: no plugin name outside the plugin-fact locations

| Command | Exit | Last line |
|---|---|---|
| `node tools/lint-demo-plugin-names.js --self-test` | 0 | `lint-demo-plugin-names self-test: 11 cases OK` |
| `node tools/lint-demo-plugin-names.js` | 0 | `lint-demo-plugin-names: OK (229 files, 9 plugin names)` |

## 4. Lints not applicable to this phase

- `tools/lint-odr.js`: not applicable. No C++ file changed: neither listing in section 5 holds a `.cpp`, `.h`, `.hpp`,
  `.cc`, `.cmake` or `CMakeLists` path (`grep -cE '\.(cpp|h|hpp|cc|cmake)$|CMakeLists'` over both listings: 0 and 0),
  so no class or struct was added or changed.
- The plugin lints `tools/lint-plugin-editor-baseline.js`, `tools/lint-plugin-state-paths.js` and
  `tools/lint-audio-thread-allocations.js`: not applicable. No file under `plugins/` changed (section 5: 0 paths under
  `plugins/`), and those three read only `plugins/` (and, for the allocation lint, `dsp/include`, also unchanged). The
  NATIVE lane was not reached in any group (`tasks.md:62-64`, `:145-146`).

## 5. Scope fence (rule 1, SC-021's working-tree half)

A scratch script (`F:/tmp/krate-demo-phase8/t052-fence.mjs`, never committed) holds rule 1's allowed paths
(`tasks.md:81-94`) as patterns and the forbidden roots `plugins/`, `dsp/`, root `tests/` and `apps/krate-demo/host/`,
and checks every path of both listings below. Command: `node F:/tmp/krate-demo-phase8/t052-fence.mjs <status listing>
<diff listing>`, exit 0, last line (run after this record was written, so the status listing includes it):

```
fence: 132 paths checked, 0 outside rule 1's fence or under plugins/, dsp/, tests/, apps/krate-demo/host/
```

Every path is inside the fence; none is under `plugins/`, `dsp/`, root `tests/` or `apps/krate-demo/host/`. The
modified `apps/krate-demo/package.json` carries only the `test:contracts` script change of T002 (correction 11; its
dependency maps are equal, section 2).

### `git status --porcelain=v1 --untracked-files=all` (113 lines)

```
 M .gitattributes
 M .github/workflows/demo-ci.yml
 M apps/krate-demo/package.json
 M apps/krate-demo/src/authoring/index.ts
 M apps/krate-demo/src/cli/help.ts
 M apps/krate-demo/src/cli/run.ts
 M apps/krate-demo/src/cli/stubs.ts
 M apps/krate-demo/src/cli/usage.ts
 M apps/krate-demo/src/cli/validation-inputs.ts
 M apps/krate-demo/src/metadata/snapshot.ts
 M apps/krate-demo/src/validator/tables.ts
 M apps/krate-demo/tests/unit/cli.test.ts
 M apps/krate-demo/tests/unit/interfaces.test.ts
 M apps/krate-demo/tests/unit/metadata-cli.test.ts
 M apps/krate-demo/tests/unit/metadata-snapshot.test.ts
 M apps/krate-demo/tests/unit/validator-tables.test.ts
 M specs/krate-demo-phase8/spec.md
 M tools/hooks/guard-ci-gates.js
 M tools/lint-demo-no-ai.js
?? apps/krate-demo/authoring/AUTHORING.md
?? apps/krate-demo/authoring/examples/profundum/action-capture_marker.json
?? apps/krate-demo/authoring/examples/profundum/action-load_preset.json
?? apps/krate-demo/authoring/examples/profundum/action-midi-play_chord.json
?? apps/krate-demo/authoring/examples/profundum/action-midi-play_events.json
?? apps/krate-demo/authoring/examples/profundum/action-midi-play_note.json
?? apps/krate-demo/authoring/examples/profundum/action-midi-play_pattern.json
?? apps/krate-demo/authoring/examples/profundum/action-set_parameter.json
?? apps/krate-demo/authoring/examples/profundum/action-sweep_parameter.json
?? apps/krate-demo/authoring/examples/profundum/action-wait.json
?? apps/krate-demo/authoring/examples/profundum/walkthrough.json
?? apps/krate-demo/contracts/catalog/catalog-contract.test.mjs
?? apps/krate-demo/contracts/catalog/catalog.schema.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/index.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-actions.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-features.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-formatVersion.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-generatedBy.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-limits.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-midiEventTypes.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-pages.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-parameters.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-patterns.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-plugin.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-pluginBuild.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-presets.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-scenarioHints.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-schemaVersion.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/missing-snapshot.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-height-parameter.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-height-preset.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-height-top.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-index-parameter.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-index-preset.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-index-top.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-path-parameter.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-path-preset.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-path-top.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-vstId-parameter.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-vstId-preset.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-vstId-top.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-width-parameter.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-width-preset.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-width-top.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-x-parameter.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-x-preset.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-x-top.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-y-parameter.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-y-preset.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/planted-y-top.json
?? apps/krate-demo/contracts/catalog/fixtures/invalid/schema-version-2.json
?? apps/krate-demo/contracts/catalog/fixtures/valid/example-catalog.json
?? apps/krate-demo/src/authoring/build-pack.ts
?? apps/krate-demo/src/authoring/bundle-schema.ts
?? apps/krate-demo/src/authoring/catalog-schema.ts
?? apps/krate-demo/src/authoring/catalog.ts
?? apps/krate-demo/src/authoring/complete.ts
?? apps/krate-demo/src/authoring/errors.ts
?? apps/krate-demo/src/authoring/examples.ts
?? apps/krate-demo/src/authoring/export.ts
?? apps/krate-demo/src/authoring/write-pack.ts
?? apps/krate-demo/src/cli/export-pack.ts
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-capture_marker.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-load_preset.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-midi-play_chord.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-midi-play_events.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-midi-play_note.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-midi-play_pattern.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-set_parameter.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-sweep_parameter.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/action-wait.json
?? apps/krate-demo/tests/fixtures/authoring/examples/example_synth/walkthrough.json
?? apps/krate-demo/tests/helpers/authoring-fixtures.ts
?? apps/krate-demo/tests/unit/authoring-catalog.test.ts
?? apps/krate-demo/tests/unit/authoring-doc.test.ts
?? apps/krate-demo/tests/unit/authoring-examples-profundum.test.ts
?? apps/krate-demo/tests/unit/authoring-examples.test.ts
?? apps/krate-demo/tests/unit/authoring-fixtures.test.ts
?? apps/krate-demo/tests/unit/authoring-pack-profundum.test.ts
?? apps/krate-demo/tests/unit/authoring-pack-refusals.test.ts
?? apps/krate-demo/tests/unit/authoring-pack.test.ts
?? apps/krate-demo/tests/unit/catalog-complete.test.ts
?? apps/krate-demo/tests/unit/export-pack-cli.test.ts
?? apps/krate-demo/tests/unit/export-pack-usage.test.ts
?? apps/krate-demo/tests/unit/pack-schema.test.ts
?? apps/krate-demo/tests/unit/validation-inputs-export.test.ts
?? apps/krate-demo/tests/unit/write-pack.test.ts
?? specs/krate-demo-phase8/evidence/lane-common.mjs
?? specs/krate-demo-phase8/evidence/lane-p8-pack.mjs
?? specs/krate-demo-phase8/evidence/lane-t8-trial.mjs
?? specs/krate-demo-phase8/evidence/lane-u8-review.mjs
?? specs/krate-demo-phase8/evidence/lanes.md
?? specs/krate-demo-phase8/evidence/records/closing.md
?? specs/krate-demo-phase8/evidence/records/start.md
```

### `git diff --name-only 5373037766c82a51c631584c2d7929f82cf55a81` (19 paths)

Tracked files only (the untracked files above are the new ones). Git also printed nine `LF will be replaced by CRLF`
warnings on stderr for modified files outside rule 11's new-file directories; they are not paths and change nothing.

```
.gitattributes
.github/workflows/demo-ci.yml
apps/krate-demo/package.json
apps/krate-demo/src/authoring/index.ts
apps/krate-demo/src/cli/help.ts
apps/krate-demo/src/cli/run.ts
apps/krate-demo/src/cli/stubs.ts
apps/krate-demo/src/cli/usage.ts
apps/krate-demo/src/cli/validation-inputs.ts
apps/krate-demo/src/metadata/snapshot.ts
apps/krate-demo/src/validator/tables.ts
apps/krate-demo/tests/unit/cli.test.ts
apps/krate-demo/tests/unit/interfaces.test.ts
apps/krate-demo/tests/unit/metadata-cli.test.ts
apps/krate-demo/tests/unit/metadata-snapshot.test.ts
apps/krate-demo/tests/unit/validator-tables.test.ts
specs/krate-demo-phase8/spec.md
tools/hooks/guard-ci-gates.js
tools/lint-demo-no-ai.js
```

SC-021's commit-range half (`git diff --name-only <phase base>..HEAD`) is run by the comply step after the main loop
commits (`tasks.md:1106-1107`).

## Reds

None. Every command above exited 0; nothing in this task needed a fix.

## Deferred to the main loop at close

In this order (`lanes.md`, "Order"):

1. **Lane P8** (main loop, SC-014): `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs`, then
   `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs --check` (`lanes.md`, "Lane P8"). It builds `Profundum` and
   `krate_demo_host` in `build/krate-demo-probes` (install lines OFF), so no agent runs it.
2. **Lane U8** (the user, SC-015): `node specs/krate-demo-phase8/evidence/lane-u8-review.mjs`, the user's verdicts in
   `records/lane-u8/judgement.md`, then `lane-u8-review.mjs --check` (`lanes.md`, "Lane U8").
3. **Lane T8** (the user, SC-016 to SC-018): `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs start`, one
   `round <replyFile> [--with-sentence]` per reply (polish rounds through `continue`), `finish`, then `--check`
   (`lanes.md`, "Lane T8"). Each lesson is resolved per FR-053 / FR-054 (`spec.md:540-558`): it changes `FORMAT.md`,
   `AUTHORING.md`, a fix hint in `src/validator/rules.ts` or the Profundum sidecar, committed with ORCH green, its
   resolution line in `record.md`; a demo-file schema change goes with `FORMAT.md` in one commit (FR-064); a sidecar
   change re-runs lanes P6, U6, the fixture refresh, P8 and U8. After the last change, one vitest and one contract run
   quoted in `compliance.md` (SC-018).
4. **Lane CI** (the user, SC-023): the roadmap-wide pull request into `main`, which the user opens; the jobs and
   assertions are `lanes.md`'s PENDING-CI list.

Plan §13 is no longer open: the user ruled (a) on 2026-12-18, encoded as FR-056a (`spec.md:575-581`) and the
clarification log line (`spec.md:981`), and implemented by T031 and T051 (`tasks.md:47-49`; `lanes.md`, "Trial
counting").
