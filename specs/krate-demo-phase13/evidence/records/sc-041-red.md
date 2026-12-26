# SC-041: the red run on the unchanged engine (T010)

Date: 2026-12-25. HEAD `7c92c2aeec4136b05fb9b148c6cefb29d1102e47` with only the two test files changed.
`apps/krate-demo/src/engine/presentation-tracker.ts` was the committed file: `git hash-object` and
`git rev-parse HEAD:apps/krate-demo/src/engine/presentation-tracker.ts` both gave `5ab2ed2ecc100e01b47094b2d626c64791b7b722`.

Command, from `apps/krate-demo/`:
`npx vitest run --reporter=verbose tests/unit/engine-presentation-tracker.test.ts tests/unit/engine-presentation-visible-changes.test.ts`

Exit code 1. `Test Files  2 failed (2)`, `Tests  6 failed | 84 passed (90)`.

## Failing cases

`tests/unit/engine-presentation-tracker.test.ts`, "a highlight that goes in a collapsed panel":

| Case | Assertion line | Output |
|---|---|---|
| is no visible change: directly in the panel, by an event | :258 | `AssertionError: expected true to be false // Object.is equality` |
| is no visible change: two levels below the panel, by an event | :258 | the same |
| is no visible change: directly in the panel, by a resync | :264 | `AssertionError: expected true to be false // Object.is equality` |
| is no visible change: two levels below the panel, by a resync | :264 | the same |

- :258 `expect(byEvents({ 'main.panel': COLLAPSED, [id]: lit(state) }, [id, state])).toBe(false);`
- :264 `expect(byResync({ 'main.panel': COLLAPSED, [id]: lit(state) }, { 'main.panel': COLLAPSED, [id]: state })).toBe(false);`

`tests/unit/engine-presentation-visible-changes.test.ts`, "an action that removes a highlight in a panel":

| Case | Assertion line |
|---|---|
| clear_all_highlights with only a hidden highlight: no entry | :153 |
| reset_presentation_state with only a hidden highlight: no entry | :153 |

- :153 `expect(ran.content.visibleChanges).toEqual(at(ran.log, 0, 2, 4));`

Both cases share one report, in which the removal (action 6) has an entry:

```
AssertionError: expected [ { sample: 72000, …(1) }, …(3) ] to deeply equal [ { sample: 72000, …(1) }, …(2) ]

- Expected
+ Received

@@ -9,6 +9,10 @@
    },
    {
      "label": "/segments/0/actions/4",
      "sample": 110400,
    },
+   {
+     "label": "/segments/0/actions/6",
+     "sample": 129600,
+   },
  ]
```

## Counter-cases, green in this run

Tracker ("still counts when ..."; each is checked by events and by a resync):
- the panel is expanded
- the highlight is the panel's own
- the element is outside any panel
- the highlight is added
- the element also changes its selection
- the operation also changes `open` of another element
- the operation also changes `selected` of another element
- a reset removes it in the expanded panel and then collapses the panel

Through the engine (each gives one entry for the removal; the first three for `clear_all_highlights` and for
`reset_presentation_state`):
- with the panel expanded
- with the highlight of the collapsed panel itself
- with a hidden highlight and one outside the panel
- a reset with a hidden highlight and a popup that shows

An earlier run on the same unchanged engine also had the two cases "with the highlight of the collapsed panel itself" red.
That was a fault of the test: its segment lasted 800 ms, under the validator's 1000 ms. The waits were lengthened before the
run recorded here.

## After the change

The same two files with `onlyHiddenHighlightRemoved` in the tracker: exit code 0, `Test Files  2 passed (2)`,
`Tests  90 passed (90)`. `npx tsc --noEmit -p tsconfig.json` exits 0, and eslint with `--max-warnings 0` on the three
changed files exits 0. The ORCH gate is the build agent's.
