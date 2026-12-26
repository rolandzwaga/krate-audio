# Krate Demo Phase 17: the plugin presentation lint on a copy of the tree (T140, SC-019, SC-020)

**Date:** 2026-12-26. **HEAD:** `4ee02932418415f0d0b23b2e522cdafbf4225248`, with this phase's uncommitted changes in the working tree.
**Verdict: PASS.**

## How it was run

A scratch script copied `plugins/*/tests`, each `plugins/*/CMakeLists.txt` and `tools/lint-plugin-presentation-baseline.json` from the
working tree into a scratch folder, once per row below, and ran `node tools/lint-plugin-presentation.js --root <copy>`. Only copies
were edited: `git status --short` gave the same output before and after the script.

## SC-019

| Tree | Change | Exit | Last line |
|---|---|---|---|
| Real tree (no `--root`) | none | 0 | `lint-plugin-presentation: OK (9 plugins, 7 listed)` |
| Copy 1 | none | 0 | `lint-plugin-presentation: OK (9 plugins, 7 listed)` |
| Copy 2 | Profundum's call removed | 1 | `lint-plugin-presentation: FAILED (1 problem(s), 9 plugins)` |
| Copy 3 | `profundum` added to the list | 1 | `lint-plugin-presentation: FAILED (1 problem(s), 9 plugins)` |

The problem each broken copy reported:

- **Copy 2.** The line removed from `plugins/profundum/tests/unit/presentation/presentation_conformance_test.cpp` was
  `TestSupport::checkPresentationConformance(hooks, report);`, its only call.
  `::error::no-call: plugins/profundum: no test calls Krate::TestSupport::checkPresentationConformance: its Presentation API is never checked against the contract`
- **Copy 3.** The rule is `entry-not-allowed`, not `stale-entry`: a name outside the seven is refused whether or not the plugin has
  the call. `stale-entry` is for one of the seven and is covered by the self-test.
  `::error::entry-not-allowed: tools/lint-plugin-presentation-baseline.json lists profundum; it can only hold disrumpo, gradus, innexus, iterum, membrum, ruinae, vorago. Give the plugin the probe call instead`

Self-test: `lint-plugin-presentation --self-test: OK - 35 cases`, exit 0.

## SC-020

`node tools/lint-gate-mirrors-ci.js`:

| State | Exit | Result |
|---|---|---|
| New step in `ci.yml`, no hook entries yet | 1 | names both new commands as run in CI but not in `tools/hooks/guard-ci-gates.js` |
| Both hook entries added | 0 | `lint-gate-mirrors-ci: OK (74 workflow checks, all mirrored)` |

The workflow changes are written and not pushed. Their CI run is SC-031, PENDING-CI.
