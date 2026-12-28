# Krate Demo Phase 27: names that moved, for Phases 19 and 20 (FR-058)

| old name | plugin | named in (P19 or P20 file) | replacement |
|---|---|---|---|
| `Controller::setActivePage(int)` | Vorago | `specs/krate-demo-phase19/plan.md` | `Controller::setActivePage(VSTGUI::VST3Editor*, int)`: the page belongs to the window, `pageOf(editor)` reads it; `activePage()` is the page chosen last, in whichever window |
