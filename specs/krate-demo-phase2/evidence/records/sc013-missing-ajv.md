# SC-013 record: the wire test without Ajv (T020)

**Date:** 2026-12-15T17:42:10.911Z · **Commit:** `a503386c49a9df2cfa2bc89b974eb3a012431fde` · **Node:** v24.23.0
**FR / SC:** FR-061 (module-top Ajv check, PD14), SC-013 (second half) · **Script:**
`specs/krate-demo-phase2/evidence/sc013-missing-ajv.js`

## Procedure

1. Refused if `apps/krate-demo/contracts/node_modules.sc013` existed (it did not).
2. Renamed `apps/krate-demo/contracts/node_modules` to `node_modules.sc013`.
3. Ran `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` from the repo root (test files: `presentation-wire.test.mjs`).
4. Renamed `node_modules.sc013` back in `finally`; `node_modules/ajv/package.json` exists again: yes.

## Result: PASS

| Check | Required | Observed |
|---|---|---|
| Exit code | non-zero | 1 |
| FR-061 message `Ajv 8.20.0 is not installed` in the output | present | present |

## Output (the lines naming the message)

```
Error: Ajv 8.20.0 is not installed: run `npm ci --prefix apps/krate-demo/contracts` (or `npm ci --offline --prefix apps/krate-demo/contracts` from a warm cache)
```

## No network request

The test makes no network request by construction: `presentation-wire.test.mjs` imports only `node:test`,
`node:assert/strict`, `node:fs`, `node:path` and `node:module` (plan §3.6), and its module-top check (T016) throws
the FR-061 error when `node_modules/ajv/package.json` is absent or not 8.20.0, before any test is declared and before
Ajv or any schema is loaded. Schema `$id`s are URNs and are never fetched.
