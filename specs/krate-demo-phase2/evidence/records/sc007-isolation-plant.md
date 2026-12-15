# SC-007 isolation plant record (T018 script, run by T062)

- **Date:** 2026-12-15T17:42:18.310Z
- **Plant dir:** `F:/tmp/krate-demo-phase2/isolation-plant/` (deleted after the run: yes)
- **Planted:** `#include "pluginterfaces/base/funknown.h"` directly after `#pragma once` in the copy `presentation/presentation_contract.h`; the real header is unchanged.
- **Command:** `wsl -e bash -c "cd /mnt/f/tmp/krate-demo-phase2/isolation-plant && g++ -std=c++20 -fsyntax-only -I . presentation_contract_isolation.cpp"`
- **Exit code:** 1 (non-zero required: yes)
- **Required line:** `fatal error: pluginterfaces/base/funknown.h: No such file or directory`
- **Quoted line:** `presentation/presentation_contract.h:2:10: fatal error: pluginterfaces/base/funknown.h: No such file or directory`

## Verdict: PASS

## Output (stdout + stderr)

```text
In file included from presentation_contract_isolation.cpp:9:
presentation/presentation_contract.h:2:10: fatal error: pluginterfaces/base/funknown.h: No such file or directory
    2 | #include "pluginterfaces/base/funknown.h"
      |          ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
compilation terminated.
```
