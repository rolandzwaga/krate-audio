# PD17 ASCII record (T022 script, plan.md PD17)

**Date:** 2026-12-15T17:42:43.723Z · **Commit:** `a503386c49a9df2cfa2bc89b974eb3a012431fde` · **Script:** `specs/krate-demo-phase2/evidence/check-pd17-ascii.js`

## Files read as bytes

| File | Bytes |
|---|---|
| `plugins/shared/src/presentation/presentation_contract.h` | 52534 |
| `plugins/shared/tests/test_presentation_contract.cpp` | 70338 |
| `plugins/shared/tests/presentation_contract_isolation.cpp` | 7063 |

## Verdicts

| Rule | Hits | Verdict |
|---|---|---|
| No byte above `0x7F` | 0 | PASS |
| No `\u` / `\U` followed by a hex digit | 0 | PASS |
| No `u8"` literal | 0 | PASS |

**Overall:** PASS
