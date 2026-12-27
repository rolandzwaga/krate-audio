# Krate Demo Phase 22: closing checks (T102)

- **Date:** 2026-12-27. **Phase base:** `fd80da752b9dcdaea664595a4652da3d19719210` (`start.md`). HEAD is still the phase base: nothing
  of the build stage is committed.
- Every check below was run for this record, from the repository root, unless it names another record. No source file was changed.
- **Result:** checks 1 to 4 pass. SC-030 is `pending-ci`; B22, T22, E22 and L22 are open. The closing gate (ORCH) is not part of this record.

## 1. Evidence tests

| Command | Exit | Last lines |
|---|---|---|
| `node --test "specs/krate-demo-phase22/evidence/*.test.mjs"` | 0 | `tests 98`, `pass 98`, `fail 0`, `cancelled 0`, `skipped 0`, `todo 0` |
| `node --test specs/krate-demo-phase16/evidence/trial-rules.test.mjs` | 0 | `tests 40`, `pass 40`, `fail 0`, `cancelled 0`, `skipped 0`, `todo 0` |

`git diff --stat <phase base> -- specs/krate-demo-phase16` prints nothing: Phase 16's rules and their test are unchanged.

## 2. Scope fence

- `git diff --stat <phase base> -- plugins dsp tools .github apps/krate-demo/host apps/krate-demo/package.json
  apps/krate-demo/package-lock.json apps/krate-demo/contracts/assembly/render-configuration.schema.json` prints **nothing**, and none of
  these folders has an untracked file. `start.md` names no file that was changed before, so none is set apart.
- No changed or new file lies on a path of rule 1's "Never" list. No file was deleted or renamed.
- `git diff --name-only <phase base>` has 163 files. With this record there are 137 untracked files. **287 of the 300 lie on a `Files` line of
  `tasks.md`.** The other 13:

| File | Why it changed |
|---|---|
| `apps/krate-demo/tests/helpers/{workflow-chain,fixture-project}.ts`, `apps/krate-demo/tests/unit/{record,assembly-cli}.test.ts` | the main loop, correction 11 |
| `apps/krate-demo/tests/unit/{engine-narration-plan,engine-narration,narration-readiness}.test.ts` | T030, whose `Files` line allows "any other test that pins 600 000 as the longest run" |
| `apps/krate-demo/tests/unit/authoring-pack-seraphis.test.ts` | T056 (FR-007), under the "same rule for later tasks" of correction 11 |
| `apps/krate-demo/tests/unit/reports-before.test.ts` | the fixer of gate G4 (FR-003), under the same rule |
| `apps/krate-demo/tests/fixtures/demo-files/rules/{narration_wait_not_quiet,narration_wait_too_short,narration_wait_missing}/reject.txt` | T031, correction 12 |
| `specs/krate-demo-phase22/tasks.md` | the main loop: corrections 11 and 12, and the expected reds of G3 |

The nine test files have their reasons in `test-edits.md`.

## 3. The two fixtures of the phase base

They have the bytes of G2. Both writers ran again in a scratch clone of the phase base, with its unchanged code; beside them only
`start.md` and `default-export/projects.ts` came from this phase.

| Fixture | Writer's last line | Compared with the working tree |
|---|---|---|
| `apps/krate-demo/tests/fixtures/validation/phase22-base-findings.json` | `write-base-findings: PASS 316/316 checks` | same SHA-256, `4136cf46f144bba238a9fca36493ceeb85b81c2f99583598a3a9dbc118cf5c66` |
| `apps/krate-demo/tests/fixtures/assembly/default-export/` | `write-default-export: PASS 20/20 checks (files written from fd80da752)` | `diff -r`: no difference, 21 files each |

`render-configuration.schema.json` in that folder equals both the blob of the phase base and today's contract (`cmp`).

## 4. Private data

Read: every line of the new files, and every added line of the changed ones, 27 618 lines without this record, which was read too. Searched for: the account name, the machine
name, the names and the address in the Git configuration, and the path of a user folder or of a voice folder. A planted name and a planted path are found.

- **No name, no address and no such path.** One line matched the path pattern and is none: `trial.test.mjs:21` lists the names of
  environment variables (`APPDATA`, `LOCALAPPDATA`, ...) that the test points to its own temporary folder.

## 5. Open: PENDING-CI and the lanes

Copied from `lanes.md`, which has the full entries.

**PENDING-CI, SC-030.** `demo-ci.yml` on the roadmap's one pull request, which the user opens:

| Job | What proves it | Result |
|---|---|---|
| `orchestrator-windows` | green; its steps "vitest" and "contract tests" run SC-001 to SC-022 and SC-033 to SC-036 | pending |
| `native-windows` | green without a change of this phase | pending |

**Deferred lanes, run by no agent:**

| Lane | SC | Command |
|---|---|---|
| B22 | none of its own | `node specs/krate-demo-phase22/evidence/lane-b22.mjs`, after the user has closed every host that has Profundum loaded |
| T22, the user | SC-027 | `node specs/krate-demo-phase22/evidence/trial.mjs start <demoType>`, `... round <record> <reply file>`, `... --check <record>`, for each of the seven types |
| E22 | SC-028 | `node specs/krate-demo-phase22/evidence/lane-e22.mjs run <kept project>`, then `... judge` |
| L22 | SC-029 | `node specs/krate-demo-phase22/evidence/lane-l22.mjs prepare`, `... run --voices <voices>`, then `... judge` |

**L22 has to run before E22, unless the user kept a copy of the Profundum project:** `F:/tmp/krate-demo-phase16/profundum/` is gone (section 7).

## 6. What the main loop commits together (FR-071, PD27)

One commit holds G3 and G4 (correction 1 of `tasks.md`), and with them these files, which the tests compare with each other:

- `apps/krate-demo/contracts/demo-file/demo-file.schema.json` and `demo-file-contract.test.mjs`;
- `apps/krate-demo/src/validator/demo-types.ts`;
- the rules: `apps/krate-demo/src/validator/{rules,limits,quality,timeline,types}.ts`, and the three new folders below
  `apps/krate-demo/tests/fixtures/demo-files/rules/`;
- `apps/krate-demo/authoring/FORMAT.md` and `apps/krate-demo/authoring/AUTHORING.md`.

`.gitattributes` goes in before or with the fixtures of section 3, because it keeps their line ends. The 137 untracked files need `git add`.

## 7. Scratch folders

- `F:/tmp/krate-demo-phase22/` was empty before this task. This task's own folder there, with the clone of section 3, is deleted by its full name.
- `F:/tmp/krate-demo-phase16/` **was touched once, without a loss.** A planted fault of T040 made an empty folder `tmp` in it at 18:26, and T040
  removed that folder with `rmdir` at 18:27. T040's listings before and after show `seraphis/` as the only other entry. No file in it is newer than
  the start of the build stage.
- **`F:/tmp/krate-demo-phase16/profundum/` was not lost in this build stage.** The main loop deleted it in a clean-up at 12:43 on 2026-12-27, before
  the phase base was committed (17:27).
