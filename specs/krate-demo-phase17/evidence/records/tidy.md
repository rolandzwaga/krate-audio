# Krate Demo Phase 17: clang-tidy (SC-028)

2026-12-26, on the working tree of the compliance round, after its last change of a C++ file. LLVM's clang-tidy over
`build/windows-ninja` (the configure of `closing.md`, section 6), one target after the other, each against the phase base:

```
pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target <target> -Base 766d9eddb97e0118595ad98303daa044806a3430 -BuildDir build/windows-ninja -Jobs 4
```

Every run ended with exit 0, 0 errors and 0 warnings.

## shared

```
[INFO] Clang-Tidy Analysis Complete
  Files analyzed: 14
[OK]   Errors: 0
[OK]   Warnings: 0
```

## profundum

```
[INFO] Clang-Tidy Analysis Complete
  Files analyzed: 18
[OK]   Errors: 0
[OK]   Warnings: 0
```

## seraphis

```
[INFO] Clang-Tidy Analysis Complete
  Files analyzed: 20
[OK]   Errors: 0
[OK]   Warnings: 0
```

## krate-demo

```
[INFO] Clang-Tidy Analysis Complete
  Files analyzed: 16
[OK]   Errors: 0
[OK]   Warnings: 0
```

The first run over Profundum in this round had one warning (`readability-make-member-function-const` on the new `tickNow()`). The function is
`const` now in both products; the result above is the run after that. The closing gate's own run, before this round, had 14, 17, 19 and
16 files with 0 errors and 0 warnings.
