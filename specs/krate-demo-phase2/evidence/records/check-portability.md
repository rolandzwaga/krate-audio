# `tools/check-portability.js` (FR-068, SC-006 second half)

## Native close run (T061)

Date: 2026-12-15, Windows dev box, WSL `g++` (`g++ -std=c++20 -fsyntax-only` per TU), after the T061 build of
`shared_tests` (`records/native-close.md` step 2). No file arguments: the script picks the changed TUs itself.

```
node tools/check-portability.js
```

Exit 0, wall 20 s. Log `F:/tmp/krate-demo-phase2/check-portability.log`, whole file:

```
check-portability: 3 translation unit(s) with g++

  OK      plugins/shared/tests/presentation_contract_isolation.cpp
  OK      plugins/shared/tests/test_presentation_contract.cpp
  OK      plugins/shared/tests/test_block_slicer.cpp

check-portability: all clear -- 3 compiled.
```

Both new TUs are `OK` (neither `skipped` nor `failed`), so SC-006's second half holds. The third TU,
`test_block_slicer.cpp`, is a working-tree change outside phase 2's file list (see `records/native-close.md` step 1).

## History: T003's wire-directory flag

T003 (same date) ran `node tools/check-portability.js plugins/shared/tests/test_presentation_contract.cpp plugins/shared/tests/presentation_contract_isolation.cpp`
before and after adding plan §3.8's block to `pluginFlagsFor` (`tools/check-portability.js:192-196`):

```js
    // Krate Demo Phase 2 (FR-068): shared_tests defines the wire-schema directory for
    // test_presentation_contract.cpp; same token-only rule as the directory macros above.
    if (file.startsWith('plugins/shared/tests/')) {
        flags.push('-DKRATE_PRESENTATION_WIRE_DIR=\\"/tmp\\"');
    }
```

- Before: `FAILED  plugins/shared/tests/test_presentation_contract.cpp` on the TU's own `#error
  "KRATE_PRESENTATION_WIRE_DIR must come from plugins/shared/tests/CMakeLists.txt"` guard
  (`test_presentation_contract.cpp:14-15`); `presentation_contract_isolation.cpp` `OK`.
- After: both `OK`, `check-portability: all clear -- 2 compiled.`, exit 0; `node --check tools/check-portability.js`
  exit 0.
- `git diff --stat tools/check-portability.js`: `1 file changed, 5 insertions(+)`, one hunk.
- The script has no `--self-test` mode (`main()` reads only `--staged` and explicit file arguments); the runs are its
  proof.
