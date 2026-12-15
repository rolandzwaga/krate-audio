# Wire test record: the full wire lane at the close (T062)

- **Date:** 2026-12-15 (about 17:42 UTC) · **Commit:** `a503386c49a9df2cfa2bc89b974eb3a012431fde` (`feat/krate-demo`;
  the phase's files are uncommitted) · **Machine:** Windows 11, Node v24.23.0, npm 12.2.3
- **FR / SC:** FR-055, FR-056, FR-061, SC-013 (first half: the full wire test green), SC-001, SC-002, SC-018 (the
  `document:` subtests). Lane: tasks.md "Lanes", wire lane; run alone, nothing else executing.

## 1. Setup (FR-061)

`npm ci --prefix apps/krate-demo/contracts`: exit 0.

```
added 5 packages, and audited 6 packages in 2s
found 0 vulnerabilities
```

## 2. Syntax check of the four `.mjs` files

| Command | Exit |
|---|---|
| `node --check apps/krate-demo/contracts/presentation/presentation-wire.test.mjs` | 0 |
| `node --check apps/krate-demo/contracts/presentation/lib/bound-table.mjs` | 0 |
| `node --check apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs` | 0 |
| `node --check apps/krate-demo/contracts/presentation/lib/wire-checks.mjs` | 0 |

## 3. The full wire test

`node --test "apps/krate-demo/contracts/presentation/*.test.mjs" > F:/tmp/krate-demo-phase2/wire-T062.log 2>&1`:
exit 0, wall about 1 s (`duration_ms 497.9308`), one process (the node test runner; the test is not sharded and needs
no shard: 20 subtests in half a second).

Node 24's default reporter writes `ℹ` lines, not TAP `#` lines, when its output is redirected to a file; these are
the summary lines verbatim:

```
ℹ tests 20
ℹ suites 0
ℹ pass 20
ℹ fail 0
ℹ cancelled 0
ℹ skipped 0
ℹ todo 0
ℹ duration_ms 497.9308
```

Subtest list (verbatim, in run order):

```
✔ schemas: exactly 15 files, each compiles in strict mode (210.5414ms)
✔ schemas: $schema, $id and closed objects (4.4092ms)
✔ addendum: fixtures equal the plan's JSON blocks (4.8812ms)
✔ addendum: fixtures validate (5.1765ms)
✔ addendum: the 21 mutations are rejected (4.5424ms)
✔ identifiers: pattern verdicts (1.7558ms)
✔ schemas: no forbidden property name (3.2658ms)
✔ header: includes, members, head comment and thread comments (11.177ms)
✔ valid fixtures: 29 documents validate and each mutation is rejected (25.1417ms)
✔ bounds: every bound keyword has a row; each holds at its limit and fails one past it (61.2999ms)
✔ teeth: planted inputs are reported (1.0347ms)
✔ document: title, status line and sections in order (2.2619ms)
✔ document: section phrases (2.5809ms)
✔ document: operations table (1.3607ms)
✔ document: errors and check-step tables (1.8947ms)
✔ document: initial-state table (1.1088ms)
✔ document: wire-form table matches the directory (1.0961ms)
✔ document: proved-by table (1.9851ms)
✔ document: R11 section (0.909ms)
✔ conditionals: tooltip parent, element state, events and error rules (8.2415ms)
```

**Verdict: GREEN, 20 of 20.** No subtest is expected red at the close.

## 4. No CI home in this phase (DS10)

This test has no CI job in Phase 2 (spec.md:234-236, DS10): `demo-ci.yml`, which Phase 4 creates, path-filtered to
`apps/krate-demo/**`, is its CI home. Until then this agent run is its record. The C++ side runs in `ci.yml` from this
phase on (FR-067).

## 5. Related runs at the close (each alone, after this one)

- SC-013 second half (the test without Ajv): `records/sc013-missing-ajv.md`, PASS; `node_modules/ajv/package.json`
  exists again afterwards (`ls` read it).
- SC-007 teeth (isolation plant): `records/sc007-isolation-plant.md`, PASS.
