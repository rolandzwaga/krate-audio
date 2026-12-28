# Lane T record: clang-tidy on the changed files (T021; plan §10 row T; SC-017)

- **Date:** 2026-12-15T20:08:38.174Z
- **Commit:** `6cba26e9e2f5b2e525f5e1c9ab6451544f6488e2`
- **Verdict:** PASS: both TUs analysed, 0 warnings

## Commands

1. `node specs/krate-demo-phase2/evidence/lane-t-tidy.js` (this lane, from the repo root)
2. `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja`
3. `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base dec15f20` (no `-Full`)

## Compile-database check (`build/windows-ninja/compile_commands.json`)

- `plugins/shared/tests/test_presentation_contract.cpp`: entry present (`f:/projects/iterum/plugins/shared/tests/test_presentation_contract.cpp`)
- `plugins/shared/tests/presentation_contract_isolation.cpp`: entry present (`f:/projects/iterum/plugins/shared/tests/presentation_contract_isolation.cpp`)
- 2326 entries in the database

## Analysed files (run-clang-tidy.ps1 progress lines)

- `plugins/shared/tests/presentation_contract_isolation.cpp`
- `plugins/shared/tests/test_block_slicer.cpp`
- `plugins/shared/tests/test_presentation_contract.cpp`

## Summary lines

```
Files analyzed: 3
[OK]   Errors: 0
[OK]   Warnings: 0
```
