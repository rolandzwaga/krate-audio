# Krate Demo Phase 8: start record (T001)

## Phase base: 5373037766c82a51c631584c2d7929f82cf55a81

The parent of Phase 8's first build commit: `git rev-parse HEAD` on branch `feat/krate-demo` before any build-stage
change (commit `537303776 docs(krate-demo): phase 8 spec, plan and tasks (authoring pack and LLM trial)`). The line form
is the one `phaseBase()` reads (`specs/krate-demo-phase6/evidence/lane-common.mjs:23-28`, regex
`/Phase base:\s*`?([0-9a-f]{7,40})`?/`).

## Starting status

Command: `git status --porcelain=v1 --untracked-files=all` (from the repository root). Output (empty: the working tree
is clean; `specs/krate-demo-phase8/` was committed in the phase base, so nothing is untracked):

```
```

Planned stop check (tasks.md T001 step 1): passed, no line outside `specs/krate-demo-phase8/`.

## Spec amendments

Plan §14's three amendments, checked in `specs/krate-demo-phase8/spec.md`:

1. FR-002 reads the snapshot through `parseSnapshot`: present, `spec.md:323-325` ("It reads the snapshot through
   `parseSnapshot` (the body of `readSnapshot`, with its version and schema checks) over the bytes of the `readFile`
   dependency (plan PD2; ...)"), inside the FR-002 paragraph (`spec.md:321-328`).
2. The review note "Changes to an earlier phase's code" (`spec.md:926-933`) names `src/metadata/snapshot.ts`
   (:929), `src/cli/validation-inputs.ts` (:930), `.gitattributes` (:931) and `tests/unit/cli.test.ts`'s help
   assertion (:933): present.
3. FR-004 names the pack schema's own `$id` `urn:krate-demo:authoring-pack:demo-file:v1` and a `$comment` naming
   `urn:krate-demo:demo-file:v1` as its source: present, `spec.md:337-339`.

The amendment log line is at `spec.md:982`. All three present: no stop.

## Tools

| Tool | Command | Output |
|---|---|---|
| Node | `node --version` | `v24.23.0` |
| npm | `npm --version` | `12.2.3` |
| Ajv | `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` | `8.20.0` (plan §5 requires 8.20.0: no stop) |
| pandoc | `pandoc --version` (first line) | `pandoc 3.14` (used only by lane T8 through `tools/gen-site.js`) |

## Name check

Plan §12, extended by tasks.md correction 7. Command, from `apps/krate-demo`:

```
grep -rnwE "PackFile|BuildPackInput|ExportPackOptions|ExportPackResult|PackFileFacts|ExportPackDeps|PackFsOps|nodePackFsOps|PackError|PackErrorCode|AuthoringCatalog|CatalogDifference|ExampleFile|checkCatalogComplete|buildCatalog|serializeCatalog|validateCatalogShape|CATALOG_SCHEMA_ID|bundleSchema|bundleDemoFileSchema|loadExamples|checkExamples|DEFAULT_EXAMPLES_ROOT|writePack|exportPack|buildPack|createAuthoringPackExporter|exportPackCommand|EXPORT_PACK_USAGE|parseSnapshot|AUTHORING_EXAMPLES_DIR|writeExampleTree|examplePackInput" src tests
```

Output: none (grep exit status 1, no match). No name collision: no stop.

## Date

2026-12-18 (recorded 2026-12-18T14:46:42Z).
