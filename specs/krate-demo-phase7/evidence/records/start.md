# Krate Demo Phase 7: start record (task T001)

## Phase base: 239305a51576ff8aafb0ec026d5114613feb3a11

`git rev-parse HEAD` on branch `feat/krate-demo` before any Phase 7 change (HEAD commit `239305a51`,
"docs(krate-demo): phase 7 spec, plan and tasks (demo file format and validator)"). It is the parent of Phase 7's first
build commit. tasks.md's header names `817719021` as HEAD at writing with `specs/krate-demo-phase7/` untracked; the
main loop has since committed those three documents as `239305a51`, so the base is that commit.

Planned stop check (tasks.md T001 step 1): `git status --porcelain=v1 --untracked-files=all` must print only lines
under `specs/krate-demo-phase7/`. It printed nothing (see below). No stop.

## Starting status

`git status --porcelain=v1 --untracked-files=all`, from the repository root, verbatim (empty: the tree was clean):

```
```

## Tools

- `node --version`: `v24.23.0`
- `npm --version`: `12.2.3`
- `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"`: `8.20.0` (plan §5 requires `8.20.0`;
  matches, no stop)

## Name check

From `apps/krate-demo` (plan §12, extended by tasks.md corrections 1 to 6):

```
$ grep -rn "ValidationReport\|ValidatedDemo\|interface Finding\|EngineError\|CompiledDemo\|RunConfiguration\|ValidationContext\|PresentationIntake\|ResolvedContext\|FamilyInput\|ACTION_KINDS\|AuthoringTables\|HostProfile\|CatalogIndex" src tests
```

Output: empty (grep exit 1). No collision. Plan §12: no C++ in this phase, so no ODR record.

## Date

2026-12-18
