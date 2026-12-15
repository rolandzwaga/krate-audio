# SC-002 record: the R11 greps re-run at the close (T062; FR-090 to FR-092)

- **Date:** 2026-12-15 · **HEAD:** `a503386c49a9df2cfa2bc89b974eb3a012431fde`. Both grepped files are unchanged in the
  working tree (`git status --porcelain` on them prints nothing); their last commit is `3f683508` (2026-12-01).
- **Files:** `U = plugins/profundum/resources/editor.uidesc`, `C = plugins/profundum/src/controller/controller.cpp`.
- **Document:** `specs/krate-demo/contracts/presentation-api.md`, section "Profundum: which actions truly require GUI
  control" (line 755), counts stated at lines 759-763. The same figures are in `plan.md:84` (the §1.1 row) and
  `spec.md:120` (Existing repo pieces).
- The wire test's `document: R11 section` subtest is green at the close (`records/wire-test.md`): every
  `R11_REQUIREMENTS` phrase (`apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs:313`) is in that section.

## The five greps of T032 (tasks.md:1086-1089)

| Command | Count now | Document states (presentation-api.md) | Equal |
|---|---|---|---|
| `grep -c 'class="COptionMenu"' U` | 13 | 13, line 759: "Counts from a grep of 2026-12-15 at `a503386c`: 13 `class="COptionMenu"`" | yes |
| `grep -o 'tooltip="' U \| wc -l` | 129 | 129, line 759: "129 `tooltip="`" | yes |
| `grep -c 'CScrollView' U` | 0 | 0, line 760: "0 scroll containers (0 `CScrollView`)" | yes |
| `grep -ciE 'theme\|help\|overlay' U` | 0 | 0, lines 761-762: "a case-insensitive grep for `theme`, `help` and `overlay` in the uidesc finds no hit" | yes |
| `grep -ci 'theme' C` (case-sensitive `grep -c 'theme' C` also 0) | 0 | 0, lines 762-763: "one for `theme` in `plugins/profundum/src/controller/controller.cpp` finds no hit" | yes |

## The other counts the same document lines state (lines 760-761)

T032 named only the five above; the document states eight more, so they were re-read too.

| Command | Count now | Document states | Equal |
|---|---|---|---|
| `grep -c 'class="ArcKnob"' U` | 46 | 46 `ArcKnob` | yes |
| `grep -c 'class="OffsetRingKnob"' U` | 19 | 19 `OffsetRingKnob` | yes |
| `grep -c 'class="CSegmentButton"' U` | 26 | 26 `CSegmentButton` | yes |
| `grep -c 'class="CParamDisplay"' U` | 3 | 3 `CParamDisplay` | yes |
| `grep -c 'class="ADSRDisplay"' U` | 1 | 1 `ADSRDisplay` | yes |
| `grep -c 'class="MorphIndicatorSlider"' U` | 1 | 1 `MorphIndicatorSlider` | yes |
| `grep -c 'HarmonicBarView' U` | 2 | 2 `HarmonicBarView` | yes |
| `grep -c 'SpreadCurveView' U` | 1 | 1 `SpreadCurveView` | yes |

`HarmonicBarView` and `SpreadCurveView` are custom views (`class="CView" custom-view-name="..."`, `editor.uidesc:151`,
`:212`, `:287`), so `grep -c 'class="HarmonicBarView"'` reads 0; the plain-name grep is the one that matches the
document and `spec.md:120` ("custom views `HarmonicBarView` (:151, :212), `SpreadCurveView` (:287)").

## Verdict: PASS

Every count equals the figure the document states. No figure is stale.
