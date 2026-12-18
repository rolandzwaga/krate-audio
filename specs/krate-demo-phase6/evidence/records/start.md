# Krate Demo Phase 6: start record (task T001)

## Phase base: 5f5a3311697640d66105cd81307da2247ed5b5d0

`git rev-parse HEAD` on branch `feat/krate-demo` before any Phase 6 change (HEAD commit `5f5a33116`,
"docs(krate-demo): phase 6 spec, plan and tasks (plugin metadata catalog)"). SC-019 diffs `<base>..HEAD` against it.

Planned stop check (tasks.md T001 step 1):

```
$ git status --porcelain=v1 --untracked-files=all -- apps/krate-demo/src/project apps/krate-demo/tests/fixtures
```

Output: empty. `apps/krate-demo/tests/fixtures/` did not exist. No stop.

## Starting status

`git status --porcelain=v1 --untracked-files=all`, verbatim (empty: the tree was clean):

```
```

## Tools

- `node --version`: `v24.23.0`
- `npm --version`: `12.2.3`

## Golden

Capture command, from the repository root, before any Phase 6 change under `apps/krate-demo/src/project`:

```
node specs/krate-demo-phase6/evidence/records/capture-init-manifest.mjs
```

It calls `createProject(<tmp>/p, <tmp>/X.vst3, { env, now: () => new Date('2026-01-01T00:00:00.000Z') })`
(`apps/krate-demo/src/project/index.ts:74`, defined at `project-manager.ts:91`) with `env` = `process.env` plus
`stubVst3Roots(<tmp>).overrides` (`apps/krate-demo/tests/helpers/vst3-stubs.ts:20`), in a temp root
`krate-demo-p6-golden-*` under `os.tmpdir()`, which it removes afterwards (checked: no leftover). The recorded module is
the stub's real path (`module-path.ts:92` returns `realPathOf`); the script asserts it equals the stub before replacing.

Script output (the two token lines, each token asserted to occur exactly once):

```
token <MODULE>: "module": "<MODULE>"
token <VERSION>: "version": "<VERSION>"
replaced tool.version 0.1.0
wrote apps/krate-demo/tests/fixtures/metadata/init-manifest.phase4.json
```

Golden: `apps/krate-demo/tests/fixtures/metadata/init-manifest.phase4.json` (LF, final newline, key order as written by
`serializeManifest`, `manifest.ts:225-227`).

- SHA-256: `893c613299f27972ae2b88d0340f6274291974e6b87a1d86c640cebcd1e21296`
- Parses: `node -e "JSON.parse(require('fs').readFileSync(process.argv[1],'utf8'))" apps/krate-demo/tests/fixtures/metadata/init-manifest.phase4.json` exit 0.

## Name check

```
$ grep -rn "MetadataError\|MetadataProvider\b.*=\|PluginInfo\|ParameterDisplay\|interface Snapshot\|interface Sidecar\|SidecarParameter\|SidecarPreset" apps/krate-demo/src
```

Output: empty (grep exit 1). No collision. The only `MetadataProvider` in `apps/krate-demo/src` is the marker interface
`apps/krate-demo/src/metadata/index.ts:5` (`export interface MetadataProvider {`), which the pattern does not match (no
`=`). Plan §12: no C++ in this phase, so no ODR record.

## Date

2026-12-18
