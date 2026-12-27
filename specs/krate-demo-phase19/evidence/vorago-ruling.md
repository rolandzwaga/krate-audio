# Krate Demo Phase 19: the user's ruling on Vorago (FR-059)

- **Date:** 2026-12-27
- **Question put to the user:** "Vorago's controller interfaces have been locked since 1.0.0 unless you decide otherwise. May I add the
  presentation interface, only in the special build that is never installed or published?"
- **The user's answer:** "Yes, special build only"
- **What it allows:** Vorago's build with `KRATE_PRESENTATION_API` ON may add the presentation interface to its controller.
- **What it does not allow:** any change to the interface set of the published build (`KRATE_PRESENTATION_API` OFF), which stays exactly the
  set shipped at 1.0.0 (`plugins/vorago/CLAUDE.md`, "Closed at 1.0.0").

This is a specific answer to this question and does not rest on the blanket approval of 2026-12-25.
