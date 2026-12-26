# Krate Demo Phase 13: statements that `compliance.md` holds word for word (T081)

## Acceptance items of the addendum (add. §14.6)

- Item 5 ("the demo host can expand and collapse panels") is closed on Seraphis, with the drawer: in the gate by
  `Seraphis_PresentationPanel` (SC-008), and from the real demo host by lane W13 (SC-029). It counts as closed only when
  the rows of both criteria say `pass`.
- Item 1 ("at least one Krate plugin implements the complete initial Presentation API") is closed for every element type
  that the two plugins have. Profundum and Seraphis together have seven of the contract's eight types: tab, popup, panel,
  section, control, tooltip and region. No product plugin has a `scroll_container` yet.
- `scroll_to` on a product plugin stays open until Phase 19 (Gradus) or Phase 20 (Disrumpo). Until then it is proven on
  the fixture plugin only.
- Item 10 (documented versioning, errors, lifecycle behaviour and conformance tests) is not closed here. It belongs to
  Phase 17.

## Deviations, amendments and known limits

- DS7 departs from roadmap :1370, "Page and tab selection runs the editor's own selection path (the code a user's click
  reaches)". On Seraphis, `select` on a drawer page changes only the page and does not open the drawer; a user's click on a
  tab does both. The reason: the contract restores a state by a sequence that ends with the captured selections. If
  `select` also opened the drawer, a collapsed drawer on any page but the default could never be restored, and `select`
  would report a change that no one asked for. Decided in the spec's Clarifications, Q5, which is the main loop's
  recommended option under the user's blanket approval of 2026-12-25. The roadmap line carries a note (FR-062).
- FR-063 amends Phase 12 FR-046. The recording engine no longer expects the picture to change when all that an operation's
  state event reports is that the highlight of an element inside a collapsed panel or section was removed. Such a
  highlight was not drawn, so no pixel moves. Every other change counts as before.
- Known limit of DS10: removing a highlight can still fail a take with `ui_not_updating`. It happens when the highlight is
  on one of the six controls that the open drawer covers (Gravity, Dissolve, Entropy, EDIT, Blend A to B, Tilt dB/oct) and
  is removed while the drawer is open. Those controls are not inside a collapsed panel, and the engine cannot know what the
  drawer covers. The drawer's description tells the author to clear such a highlight before the drawer moves.

## Follow-ups outside this phase (FR-060), not fixed here

- Bug of the published editor, the chevron: after a click on a tab has opened the drawer, the chevron of the DEEP handle
  still points up.
- Bug of the published editor, the Presets button: after the preset browser was closed by its own close button, the
  Presets button needs two clicks to open it again.
- Bug of the published editor, two editors: after one of two editors on the same controller closes, the drawer's handle and
  tabs, the Presets button and the EDIT toggle of the other one do nothing.
- These three bugs are suggested to the user as a separate task. A fix changes the published plugin, so it needs a version
  and a changelog entry, and that decision is the user's.
- Note beside the three bugs, also about the published plugin: with two editors open, the Presets button of the first one
  can remove the preset browser of the second while the browser's Import dialog is open, with one of the browser's own
  functions still on the stack. No code of this phase removes a browser.
- The existing headless Seraphis editor cases do not redirect the settings folder themselves. In this phase the whole test
  process runs in a redirected profile instead (`evidence/test-profile.mjs`).
- For Phase 18, the remaining limit of DS10 (the six covered controls): a validator rule, or a `visibleChanges` rule that
  knows covered elements.
- For Phase 18, the run-time refusal of a covered element: a demo file that highlights one of the six controls while the
  drawer is open passes validation, and the plugin refuses the action during the run with `element_not_shown`. A validator
  rule would report it beforehand.
