# Implementation Plan: Krate Demo Phase 4, Scaffold, Project Format, Manifest and CI

**Spec:** `specs/krate-demo-phase4/spec.md` (DS1 to DS11, FR-001 to FR-103, SC-001 to SC-032, Clarifications Q1 to
Q8 of 2026-12-17).
**Branch:** `feat/krate-demo`. HEAD at writing: `06360ab7` (docs-only on top of the spec's verified `e347c44b`). The
build stage records its own phase base (SC-019) and its starting `git status` (SC-025).
**Status:** plan, not implemented. Windows only (user ruling 2026-12-15). No C++, no CMake change, no plugin change.
Nothing in this plan installs anything, loads a plugin, opens a window or calls a network service; the only lane no
agent runs is CI (SC-020). Five decisions are the user's (section 13, R-1 to R-5); the plan is written to each
recommendation.
**Date:** 2026-12-17.

Read in full for this plan: the spec; roadmap Phase 4 (`specs/Krate-demo-roadmap.md:883-936`), its Decisions
(:46-99), Core Philosophy (:146-199), component table (:249-265), Technology direction (:420-436), Repository Layout
(:523-595), Workflow Hand-off lanes (:597-624), Removed or Moved by Ruling (:2054-2093), Cross-Cutting Constraints
(:2095-2166), Plan Coverage rows §4, §15, §16 (:2191, :2226, :2227); plan §4 (`specs/ai_vst_demo_production_system_plan.md:62-157`),
§15 (:821-838), §16 (:842-889); `specs/krate-demo/probes/results.md` P1-01 (:15-36), P1-14 (:403-410), P1-20 (:634),
P1-22 (:693), P1-25 (:742); `specs/krate-demo/decisions/hosting.md` Q12 (:199-203), D1 (:217); the repo files cited
below, each re-opened this session.

---

## 1. Build order

No C++ anywhere, so every group runs the orchestrator lane and, where it touches `tools/` or `.github/`, the tooling
lane (`.claude/workflows/krate-demo-phase.js`, `ORCH_LANE` and `TOOLING_LANE`). No native lane runs in this phase. Each
group writes its failing tests first.

| Group | Files | Lanes | Proves |
|---|---|---|---|
| G1 scaffold | `apps/krate-demo/{package.json,package-lock.json,tsconfig.json,eslint.config.mjs,vitest.config.ts}`, the eleven `src/<dir>/index.ts` entry modules (§3.10), `tests/unit/{package,interfaces,source-scan}.test.ts` | orchestrator | SC-013, SC-023, SC-024 (FR-001 to FR-012) |
| G2 contracts | `apps/krate-demo/contracts/project/{project.schema.json,plugin-build.schema.json,project-contract.test.mjs}`, `contracts/project/fixtures/**`; the `FR-086 the node test globs match files` case in `tests/unit/package.test.ts` | orchestrator | FR-033, FR-034, FR-039 schema half; the schema halves of SC-003, SC-016 |
| G3 project core | `src/project/{errors,kinds,hash,canonical,fs-ops,schema,manifest,keys,module-path,parts,record}.ts`, `tests/helpers/*.ts`, `tests/unit/{manifest,record,hash}.test.ts` | orchestrator | SC-002, SC-003, SC-009, SC-022, SC-028, SC-030, SC-031 |
| G4 staleness | `src/project/{staleness,status,trace,forget,project-manager}.ts`, `tests/unit/{staleness,regenerate,forget,trace,not-recorded,rules-table}.test.ts` | orchestrator | SC-004, SC-005, SC-006, SC-010, SC-026, SC-027, SC-029, SC-032 |
| G5 CLI | `src/cli/{main,run,usage,help,init,status,stubs,format-status}.ts`, `tests/unit/{cli,init,refusals,status-cli,status-format,secrets}.test.ts`; the `FR-006 the krate-demo script` case in `tests/unit/package.test.ts` (its target `src/cli/main.ts` exists from G5) | orchestrator | SC-001, SC-007, SC-008, SC-011, SC-012, SC-016, SC-021 |
| G6 checks | `tools/lint-demo-plugin-names.js`, `tools/lint-demo-no-ai.js`; the `check:no-ai` and `check:plugin-names` scripts added to `apps/krate-demo/package.json` | tooling, then orchestrator (`npm run check:*`) | SC-015 (FR-065 to FR-079) |
| G7 CI and gate | `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js`, `tools/lint-gate-mirrors-ci.js` | tooling | FR-083 to FR-090, FR-096 (SC-017 is closed in G9) |
| G8 lane register | `specs/krate-demo-phase4/evidence/{lanes.md,lane-ci-read.mjs}` | tooling (`node --check`) | SC-020's record path |
| G9 closing | none (logs under `F:/tmp/gate/krate-demo-phase4/closing/`) | closing checks, one at a time | SC-017, SC-018, SC-019, SC-025 |

G1 precedes every other orchestrator group (it creates `node_modules`). G2 precedes G3 (G3's reader compiles the
schema files). G3 precedes G4, G4 precedes G5. G6 needs G1's `package-lock.json` for its real-tree run only; its
`--self-test` builds its own trees, so G6 can run beside G2 to G5 (file-disjoint: G2 to G5 never edit `package.json`).
G1 writes `package.json` with `typecheck`, `lint`, `test`, `test:contracts` and `krate-demo` only; G6, the group that
creates the two tools, adds `check:no-ai` and `check:plugin-names` in the same step. So no orchestrator lane before G6
finds a `check:*` script whose tool does not exist (`krate-demo-phase.js` ORCH_LANE runs the checks "through the
scripts Phase 4 defines for them, once they exist", :641); from G6 on, every orchestrator lane runs them. G7 must commit `demo-ci.yml` and the
two gate changes together (the commit gate runs `lint-gate-mirrors-ci.js`, `guard-ci-gates.js:91-92`), and after G6 so
the lints the workflow names exist when the commit gate runs them.

---

## 2. Plan decisions (PD)

- **PD1 (DS1), the `.ts` files run directly under Node 24 type stripping; there is no build step and no build output.**
  Node v24 documents type stripping as stable ("v24.12.0 | Type stripping is now stable"), erasable syntax only, `.ts`
  extensions mandatory in imports, `tsconfig.json` ignored, and TypeScript refused under `node_modules`
  (https://nodejs.org/docs/latest-v24.x/api/typescript.html, page for v24.24.0, read 2026-12-17). Measured on the dev
  box this session (`node v24.23.0`, scratch package with `"type": "module"`): `node src/a.ts` importing `./b.ts` with
  `import { b, type B }` ran with exit 0 and no warning; a file with `export enum E { A }` failed with
  `ERR_UNSUPPORTED_TYPESCRIPT_SYNTAX ... TypeScript enum is not supported in strip-only mode`; `tsc` with
  `erasableSyntaxOnly` reported `TS1294: This syntax is not allowed when 'erasableSyntaxOnly' is enabled` for the enum
  (TypeScript 7.0.2 and 6.0.2 alike). So `tsc --noEmit` refuses at type-check time everything Node would refuse at run
  time. Consequences: `engines.node` is `^24.12.0` (FR-008); the code uses no `enum`, `namespace`, parameter property
  or `import =` (string-literal unions and `as const` arrays instead); every relative import names its `.ts` file;
  type-only imports use `import type` (`verbatimModuleSyntax`). No `build/` directory exists, so FR-012's "a build
  output directory is named `build`" is vacuous. The Vitest cases and the CLI child-process cases (SC-011, SC-012) run
  the same sources, the latter through Node's own stripping, so the run route the user takes is the one tested.
  Rejected: `tsc` emit to `build/` (a second artifact to keep in step, a build step before `npm run krate-demo`).
- **PD2 (DS2), Ajv 8.20.0 is the runtime JSON Schema validator, as a `dependency` of the package.** It is already pinned
  twice in the repo (`tools/feed-contract/package.json`, `apps/krate-demo/contracts/package.json:5-6`), it implements
  draft 2020-12 through `Ajv2020` (https://ajv.js.org/json-schema.html, section "draft-2020-12": a separate class is
  needed for draft 2020-12; read 2026-12-17), and the existing wire tests construct it as
  `new Ajv2020({ strict: true, allErrors: true })` (`apps/krate-demo/contracts/presentation/invalid-fixtures.test.mjs:73-75`,
  `presentation-wire.test.mjs:89-91`; `tools/feed-contract/contract.js:12-13`). Verified this session against the
  installed 8.20.0: `ajv/package.json` has no `exports` field (`main` `dist/ajv.js`), `dist/2020.js:38-39` sets both
  `module.exports` and `module.exports.Ajv2020`, so `import { Ajv2020 } from 'ajv/dist/2020.js'` works from an ES module
  (measured: `typeof Ajv2020 === 'function'`) and `dist/2020.d.ts:3` declares the class. Two measured constraints the
  schemas follow: under `strict: true` an unknown `format` throws ("unknown format "date-time" ignored in schema"), so
  timestamps are a `pattern`, not `format` (Ajv ships no formats, same page); and a `$id` must be a well-formed URN
  (`urn:x` threw "URN without nid cannot be serialized"; `urn:krate-demo:project:v1` compiles, like the existing
  `urn:krate-demo:presentation:v1:common`, `common.schema.json:3`). Phase 7 reuses the same validator for the demo
  file. Rejected: a hand-written checker (Phase 7 needs a full 2020-12 validator anyway).
- **PD3 (DS3), the contracts-local Ajv package stays.** The orchestrator's own Ajv lives in
  `apps/krate-demo/node_modules`. Node resolves a bare `ajv` from `contracts/project/*.test.mjs` upward and would find
  `apps/krate-demo/contracts/node_modules/ajv` first; so the project contract test loads Ajv with
  `createRequire(<apps/krate-demo/package.json URL>)('ajv/dist/2020.js')`, which resolves inside the orchestrator package
  only, in the checkout and in the commit gate's exported tree (where only `deps: ['apps/krate-demo']` is linked,
  `guard-ci-gates.js:143-157`). The runtime code under `src/` resolves from `apps/krate-demo/src/...`, which reaches
  `apps/krate-demo/node_modules` directly.
- **PD4, one TypeScript package, `typescript@6.0.3`.** `typescript-eslint@8.76.0` declares the peer
  `typescript: '>=4.8.4 <6.1.0'` (`npm view typescript-eslint@8.76.0 peerDependencies`, 2026-12-17), so its type-aware
  lint needs TypeScript 6. Krate Manager pairs `@typescript/native` (`npm:typescript@7.0.2`, giving `tsc`) with
  `typescript` aliased to `npm:@typescript/typescript6@6.0.2` (bin `tsc6`) (`apps/krate-manager/package.json:19`, :22;
  commit `38301170` "TypeScript 7 ships no programmatic compiler API, and typescript-eslint 8.72 only accepts typescript
  <6.1"). This package is small; one TypeScript (`typescript@6.0.3`, published under the main name, `npm view
  typescript@6 version` lists 6.0.2 and 6.0.3) gives both `tsc` and the API typescript-eslint loads, with one version to
  keep in step. `tsc` 6 supports `erasableSyntaxOnly` (PD1 measurement). Moving to the side-by-side layout later is a
  `package.json` edit only.
- **PD5, test layout.** Vitest cases in `apps/krate-demo/tests/unit/*.test.ts`, shared helpers in
  `apps/krate-demo/tests/helpers/*.ts`, nothing under `src/` but product code. Reason: SC-024's scan of `src/` forbids
  `child_process`, which the CLI tests need to start the command (SC-011, SC-012); and the FR-011 word scan reads only
  product names. `tests/` is skipped by the plugin-name check (FR-067) and read by the "no AI inside" check (FR-073).
  Fixture projects are built in code by `tests/helpers/fixture-project.ts` (JSON objects written with
  `JSON.stringify`, media files as small byte buffers), so no checked-in fixture is compared by digest and FR-094 needs
  no `.gitattributes` line. The contract fixtures under `contracts/project/fixtures/` are validated, never digested.
- **PD6, record checks run in one fixed order** (FR-024's list, with FR-102 before the containment check because the
  expected path is always relative, forward-slash and key-safe, so the only way left to escape is a link):
  1. kind is one of the twelve (`E_KIND_UNKNOWN`); 2. key present exactly for a keyed kind (`E_KEY_REQUIRED`,
  `E_KEY_FORBIDDEN`); 3. key grammar FR-019 (`E_KEY_UNSAFE`), then no other entry of the kind whose key differs only
  in letter case (`E_KEY_COLLIDES`, PD13); 4. path equals the kind's FR-020 path with the key
  substituted, compared as a string (`E_PATH_NOT_KIND_PATH`, message names the expected path; absolute, `..`,
  backslash and wrong-case paths all end here); 5. the real path of the file and of every directory on the way lies
  inside the real path of the project directory (`E_PATH_ESCAPES`, FR-018: a junction out); 6. the file exists and is a
  regular file (`E_FILE_MISSING`); 7. the kind's own check: `plugin-build` schema, version and module (FR-039,
  FR-103), `demo-file` provenance bounds (FR-040); 8. every input of the rules table, in FR-046 order (FR-049
  wording; `E_INPUT_NOT_RECORDED`, `E_INPUT_NOT_CURRENT`, `E_PART_UNUSABLE`); 9. the replay gate (FR-100,
  `E_NOT_GATED`); then the streamed hash and the atomic manifest write. The record-time input check and the status
  evaluation share one function (`firstProblem`, §3.6), so the input a refusal names is the input `status` would
  name.
- **PD7, a stub parses nothing.** The seven stubs accept any arguments and exit 3 (FR-059); their options are their
  phases' to define. FR-062's unknown-option rule applies to the top level, `init` and `status`. (R-3.)
- **PD8, `formatVersion` is `integer | null`.** `plugin-build` records its `schemaVersion`; `ProjectManager.record`
  takes an optional `formatVersion` integer from the producing phase for every other kind; Phase 4 records none. Every
  Krate Demo contract carries an integer `schemaVersion` (FR-021, FR-039).
- **PD9, a part input must be usable at record time** (R-1). A keyed part whose element does not exist (`absent`) or
  any part of an unreadable `demo.json` (`unreadable`) refuses the record with `E_PART_UNUSABLE`, naming
  `part <name> absent|unreadable`. So a recorded part fingerprint is always 64 hex digits, and the schema says so.
- **PD10, a whole input whose entry is gone reads `<kind> changed`.** `forget` (FR-098) can remove an unkeyed non-root
  entry that is some row's whole input (`plugin-metadata`, `narration-track`, `subtitles`, `assembly-config`; no row
  takes `validation-report` as an input, it is only `gatedBy`); a dependent then has no current entry to compare and
  reports `<kind> changed` (the input's identity differs from what was recorded), the FR-049 reason closest to the
  case. Pinned by the PD10 case of `forget.test.ts` (§7): after `forget` of `narration-track`, `subtitles` reports
  `narration-track changed`.
- **PD11, the manifest is held in memory per `ProjectManager`.** `openProject` reads and validates it once (FR-027);
  each successful write replaces the in-memory copy. Two processes on one project are out of scope (spec Edge cases).
- **PD12, `fs.rename` is retried on transient Windows sharing errors.** Up to 5 attempts, 50 ms apart, only for
  `EPERM`, `EACCES` and `EBUSY` (an indexer or antivirus holding `project.json` open). Any other error, or the fifth
  failure, removes the temporary file and reports `E_WRITE_FAILED`. The SC-009 fault uses `EIO`, so it fails at once;
  the retry path has its own cases in `manifest.test.ts` (§7, PD12 row: EPERM twice then success, EBUSY five times,
  EACCES retried and EIO not). The waits are real (at most 4 × 50 ms = 200 ms per case), so no delay seam is needed.
- **PD13, keys are unique per kind regardless of letter case** (R-4). FR-019's grammar accepts both `S1` and `s1`, and
  FR-022's uniqueness is per (kind, key) as text, but on NTFS (the only file system this application runs on, user
  ruling 2026-12-15) `media/segments/S1/` and `media/segments/s1/` are one directory: recording one would overwrite the
  other's file. So `record` refuses a key that equals, ignoring ASCII letter case, the key of another existing entry of
  the same kind (`E_KEY_COLLIDES`, naming both keys; re-recording the identical key is the normal replace);
  `readManifest` refuses a manifest holding two such entries (`E_MANIFEST_SCHEMA`, naming both); `impliedKeys` keeps
  only the first of two `id`s that differ only in case (the later one could never be recorded; judging duplicate IDs
  is Phase 7's). Keys are compared with `key.toLowerCase()`, which is exact for the ASCII-only FR-019 alphabet.

---

## 3. Module-by-module design

Threads: none native in this phase. Everything runs on the Node main thread with promise-based `node:fs` I/O; there is
no worker thread and no child process in `src/` (SC-024). No audio thread, UI thread or host process exists.

### 3.1 Package files

`apps/krate-demo/package.json` (FR-001 to FR-003, FR-006, FR-008), as it stands after G6 (G1 writes it without the
two `check:*` lines, §1):

```json
{
  "name": "krate-demo",
  "version": "0.1.0",
  "private": true,
  "type": "module",
  "description": "Krate Demo orchestrator: replays a validated demonstration file and assembles the video. No AI inside.",
  "engines": { "node": "^24.12.0" },
  "scripts": {
    "krate-demo": "node src/cli/main.ts",
    "typecheck": "tsc --noEmit -p tsconfig.json",
    "lint": "eslint . --max-warnings 0",
    "test": "vitest run",
    "test:contracts": "node --test --test-reporter=tap \"contracts/project/*.test.mjs\"",
    "check:no-ai": "node ../../tools/lint-demo-no-ai.js",
    "check:plugin-names": "node ../../tools/lint-demo-plugin-names.js"
  },
  "dependencies": { "ajv": "8.20.0" },
  "devDependencies": {
    "@eslint/js": "10.0.1",
    "@types/node": "24.19.5",
    "eslint": "10.17.0",
    "typescript": "6.0.3",
    "typescript-eslint": "8.76.0",
    "vite": "8.4.4",
    "vitest": "5.1.2"
  }
}
```

`package-lock.json` is generated once by `npm install` in G1 (lockfileVersion 3, npm 12.2.3 on the dev box) and
committed; every later install is `npm ci`.

`apps/krate-demo/tsconfig.json` (FR-004; the strictness floor of `apps/krate-manager/tsconfig.json:13-18`, without its
`DOM` lib :6 and `bundler` resolution :8; the Node settings the Node docs recommend for type stripping):

```json
{
  "compilerOptions": {
    "target": "ES2024",
    "lib": ["ES2024"],
    "module": "nodenext",
    "moduleResolution": "nodenext",
    "types": ["node"],
    "noEmit": true,
    "allowImportingTsExtensions": true,
    "erasableSyntaxOnly": true,
    "verbatimModuleSyntax": true,
    "isolatedModules": true,
    "skipLibCheck": true,
    "strict": true,
    "noUnusedLocals": true,
    "noUnusedParameters": true,
    "noFallthroughCasesInSwitch": true,
    "noUncheckedIndexedAccess": true,
    "exactOptionalPropertyTypes": true
  },
  "include": ["src", "tests", "vitest.config.ts"]
}
```

The tests are inside `include`, so `npm run typecheck` also checks the type-level assertions of SC-013 and SC-031
(`expectTypeOf`, §7).

`apps/krate-demo/eslint.config.mjs` (FR-005; `apps/krate-manager/eslint.config.mjs:1-21` pattern):

```js
import js from "@eslint/js";
import { defineConfig } from "eslint/config";
import tseslint from "typescript-eslint";

export default defineConfig(
  // Other phases' trees and their own tests: probes are never shipped, the fixture plugin and the Presentation API
  // wire tests belong to Phases 1 to 3, host/ is Phase 5's C++.
  { ignores: ["probes/", "fixture-plugin/", "host/", "contracts/presentation/"] },
  js.configs.recommended,
  tseslint.configs.strictTypeChecked,
  { languageOptions: { parserOptions: { projectService: true, tsconfigRootDir: import.meta.dirname } } },
  {
    files: ["**/*.mjs"],
    extends: [tseslint.configs.disableTypeChecked],
    languageOptions: { globals: { console: "readonly", process: "readonly", URL: "readonly" } },
  },
  { linterOptions: { reportUnusedDisableDirectives: "error" } },
);
```

ESLint ignores `**/node_modules/` by default, so `contracts/node_modules` is never read. The `.mjs` files linted are
this config and `contracts/project/project-contract.test.mjs`. Style rule the code follows for `strictTypeChecked`: no
number in a template literal without `String()` (`restrict-template-expressions`), no `any` from `JSON.parse` (parsed
values are `unknown` and narrowed by guard functions). Any disable directive carries `-- <reason>` (FR-005); no
eslint-comments plugin is added for it (FR-002 asks a justification per package): `tests/unit/package.test.ts` scans
`src/`, `tests/`, `contracts/project/` and the config files for an `eslint-disable` comment without ` -- ` followed by
text, and fails on one (§7, FR-004/FR-005 row).

`apps/krate-demo/vitest.config.ts`:

```ts
import { defineConfig } from "vitest/config";

// Only this package's Vitest cases: the node:test files under contracts/, probes/ and fixture-plugin/ match Vitest's
// default include ('**/*.{test,spec}.?(c|m)[jt]s?(x)', https://vitest.dev/config/include, v5.1.2) and are not Vitest's.
export default defineConfig({
  test: { include: ["tests/unit/**/*.test.ts"], environment: "node", testTimeout: 30_000 },
});
```

`passWithNoTests` defaults to `false` (https://vitest.dev/config/passwithnotests), so a run that finds no test fails
(FR-086). Vitest's cache goes to Vite's `cacheDir`, default `node_modules/.vite` (https://vite.dev/config/shared-options,
Vite 8.4.2 docs; Vitest config "cache": "controlled by the Vite's cacheDir", https://vitest.dev/config/cache), that is
`apps/krate-demo/node_modules/.vite`, inside the git-ignored `node_modules/` (`.gitignore:93`; FR-092).

### 3.2 `src/project/`: the Project manager (FR-013 to FR-056, FR-097 to FR-103)

Files and their one job each:

| File | Job |
|---|---|
| `index.ts` | The entry module: exports `ProjectManager`, `createProject`, `openProject`, the public types, `ProjectError` (FR-009, FR-028) |
| `errors.ts` | `ProjectError` and its codes (§3.11) |
| `kinds.ts` | `ARTIFACT_KINDS`, `KIND_RULES` (FR-020, FR-046, FR-099 data), `expectedPath()` |
| `keys.ts` | `isSafeKey()` (FR-019) |
| `hash.ts` | `hashFile()` streamed (FR-023, FR-035), `sha256Hex()` |
| `canonical.ts` | `canonicalJson()` (FR-036), `setFingerprint()` (FR-037) |
| `parts.ts` | `readDemoDocument()`, `partFingerprint()` (FR-047), `impliedKeys()` (FR-101), `extractProvenance()` (FR-040) |
| `schema.ts` | Loads and compiles `contracts/project/*.schema.json` once (FR-027, FR-033, FR-039) |
| `manifest.ts` | Types, `readManifest()` (FR-027), `serializeManifest()` (FR-025), `writeManifestAtomic()` (FR-026) |
| `fs-ops.ts` | The injectable `FsOps` seam (SC-009, SC-027) |
| `module-path.ts` | `checkModulePath()` (FR-016, FR-017) |
| `staleness.ts` | `evaluate()` and `firstProblem()` (FR-043 to FR-049, FR-053 to FR-055) |
| `record.ts` | `record()` (FR-022 to FR-024, PD6, FR-100, FR-102, FR-103) |
| `forget.ts` | `forget()` (FR-098) |
| `status.ts` | `status()` with `not-recorded` (FR-049, FR-050 data, FR-101) |
| `trace.ts` | `trace()` (FR-041, FR-042) |
| `project-manager.ts` | `createProject`, `openProject`, the object behind the interface |

#### 3.2.1 Kinds and the rules table (`kinds.ts`)

```ts
export const ARTIFACT_KINDS = [
  'demo-file', 'plugin-metadata', 'plugin-build', 'validation-report', 'execution-log', 'screen-recording',
  'plugin-audio', 'voice-audio', 'narration-track', 'subtitles', 'assembly-config', 'final-video',
] as const;
export type ArtifactKind = (typeof ARTIFACT_KINDS)[number];

export type KeyDomain = 'demo-segment' | 'narration-segment';
export type PartName = 'segment-replay' | 'narration-text' | 'narration' | 'titles' | 'timeline';

export type RuleInput =
  | { readonly type: 'whole'; readonly kind: ArtifactKind }   // an unkeyed kind's one entry
  | { readonly type: 'set'; readonly kind: ArtifactKind }     // every entry of a keyed kind
  | { readonly type: 'part'; readonly part: PartName };       // keyed parts take the entry's own key

export interface KindRule {
  readonly kind: ArtifactKind;
  readonly keyedBy: KeyDomain | null;
  readonly pathTemplate: string;          // '<key>' is replaced by the entry's key
  readonly inputs: readonly RuleInput[];  // FR-046 order: the order of first-problem search (FR-049)
  readonly replay: boolean;               // gated by a current validation report (FR-100)
  readonly narrowedBy: 'phase-6' | null;  // FR-099: provisional whole-snapshot input, Phase 6 narrows it
}

export const KIND_RULES: readonly KindRule[];   // one row per kind, in ARTIFACT_KINDS order
export function ruleOf(kind: ArtifactKind): KindRule;
export function isArtifactKind(value: string): value is ArtifactKind;
export function expectedPath(kind: ArtifactKind, key: string | undefined): string;
```

The rows are FR-020's paths and FR-046's inputs, written out as data:

| kind | keyedBy | pathTemplate | inputs | replay | narrowedBy |
|---|---|---|---|---|---|
| demo-file | null | `demo.json` | none | false | null |
| plugin-metadata | null | `metadata/plugin-metadata.json` | whole plugin-build | false | null |
| plugin-build | null | `metadata/plugin-build.json` | none | false | null |
| validation-report | null | `validation/validation-report.json` | whole demo-file, whole plugin-metadata, whole plugin-build | false | null |
| execution-log | demo-segment | `execution/segments/<key>/execution-log.json` | part segment-replay, whole plugin-metadata, whole plugin-build | true | phase-6 |
| screen-recording | demo-segment | `media/segments/<key>/screen-recording.mkv` | part segment-replay, whole plugin-metadata, whole plugin-build | true | phase-6 |
| plugin-audio | demo-segment | `media/segments/<key>/plugin-audio.wav` | part segment-replay, whole plugin-metadata, whole plugin-build | true | phase-6 |
| voice-audio | narration-segment | `voice/<key>.wav` | part narration-text | false | null |
| narration-track | null | `media/narration.wav` | set voice-audio, part narration, part timeline, set execution-log | false | null |
| subtitles | null | `media/subtitles.srt` | part narration, part timeline, whole narration-track | false | null |
| assembly-config | null | `render/assembly.json` | part titles, part timeline, set execution-log, set screen-recording, set plugin-audio, whole narration-track, whole subtitles | false | null |
| final-video | null | `render/final-demo.mp4` | whole assembly-config, set screen-recording, set plugin-audio, whole narration-track, whole subtitles | false | null |

The staleness evaluation, the record-time input check and the trace read nothing but this table (FR-046, FR-056); no
name in it or in any other file of `src/` is a plugin's (FR-056, FR-064, the G6 check).

#### 3.2.2 Keys (`keys.ts`, FR-019)

```ts
export const KEY_PATTERN = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;
const RESERVED = /^(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)/i;
export function isSafeKey(key: string): boolean;   // KEY_PATTERN, not ending in '.', not RESERVED
export function sameKeyOnDisk(a: string, b: string): boolean;   // a.toLowerCase() === b.toLowerCase() (PD13)
```

`sameKeyOnDisk` is the one comparison `record` (`E_KEY_COLLIDES`), `readManifest`'s semantic checks and `impliedKeys`
use for PD13.

#### 3.2.3 Hashing and canonical JSON (`hash.ts`, `canonical.ts`)

```ts
export interface HashOptions {
  readonly chunkBytes?: number;                 // default 1 MiB; the SC-022 seam
  // The stream source, default (p, hwm) => fs.createReadStream(p, { highWaterMark: hwm }); the SC-022 seam.
  readonly openStream?: (absPath: string, highWaterMark: number) => Readable;
}
export function hashFile(absPath: string, options?: HashOptions): Promise<{ sha256: string; bytes: number }>;
export function sha256Hex(data: string | Uint8Array): string;   // node:crypto createHash('sha256'), lower-case hex
export function canonicalJson(value: unknown): string;          // FR-036
export function setFingerprint(members: readonly { key: string; sha256: string }[]): string;
```

`hashFile` reads through `openStream(absPath, chunkBytes)` (by default `fs.createReadStream(absPath, { highWaterMark:
chunkBytes })`) and `for await` over the chunks into one `createHash('sha256')`; memory stays at one chunk whatever the
file size (FR-023). The stream is its only data source: `hash.ts` calls no `readFile` / `readFileSync`. The seam is
the stream itself, not a callback the code under test calls, so the SC-022 test counts the chunks the real
`fs.createReadStream` emitted and `hashFile` consumed; a whole-file read that then reported 64-byte steps cannot pass
it (§7). A file that does not exist rejects with the `ENOENT` (or `ENOTDIR`) error, which `evaluate`'s hashing step
maps to `missing` (§3.6) and `record` maps to `E_FILE_MISSING` (PD6 checks existence first). `canonicalJson` writes
objects with their keys sorted by `Array.prototype.sort()` with no comparator (UTF-16 code-unit order), arrays in
order, strings and numbers with `JSON.stringify`, no whitespace. `setFingerprint` is
`sha256Hex(canonicalJson(members.sort(by key).map(m => [m.key, m.sha256])))`; an empty set is
`sha256Hex('[]')` (FR-037).

#### 3.2.4 Demo-file parts and provenance (`parts.ts`, FR-040, FR-047, FR-101)

```ts
export type DemoDocument = { readonly readable: false } | { readonly readable: true; readonly value: unknown };
export function readDemoDocument(bytes: Uint8Array): DemoDocument;   // UTF-8 decode, JSON.parse; any throw = unreadable
export type PartFingerprint = string;   // 64 hex digits | 'absent' | 'unreadable'
export function partFingerprint(doc: DemoDocument, part: string): PartFingerprint;  // part: 'segment-replay:s1', 'titles', ...
export function impliedKeys(doc: DemoDocument): { readonly demoSegments: readonly string[]; readonly narrationSegments: readonly string[] };
export type ProvenanceResult =
  | { readonly kind: 'none' }
  | { readonly kind: 'copy'; readonly provenance: Readonly<Record<string, unknown>> }
  | { readonly kind: 'out-of-bounds'; readonly bound: 'members' | 'depth' | 'size'; readonly detail: string };
export function extractProvenance(doc: DemoDocument): ProvenanceResult;
```

Part values (each is an object; a member that is absent in `demo.json` is omitted from it, so "absent" and `null`
fingerprint differently, FR-047):

| Part | Value fingerprinted |
|---|---|
| `segment-replay:<id>` | `{ id, actions }` of the first `segments` element that is a non-array object whose `id` is the string `<id>`; no such element (or `segments` not an array): `absent` |
| `narration-text:<id>` | `{ text }` of the first such `narration` element; none: `absent` |
| `narration` | `{ narration }` (the whole member as it is) |
| `titles` | `{ title, segments }` where `segments`, when an array, maps each object element to `{ id, title }` (a non-object element is kept as it is); a non-array `segments` is kept as it is |
| `timeline` | `{ segments }` mapped the same way to `{ id, startTimeMs }` |

A document that is not JSON gives `unreadable` for every part; a top-level value that is not an object reads as an
object with every member absent. `impliedKeys` lists, in array order, the string `id`s of `segments` and `narration`
elements that pass `isSafeKey` (FR-101), keeping only the first of `id`s that `sameKeyOnDisk` makes equal (PD13).
`extractProvenance` copies a top-level `provenance` that is a non-array object (FR-040); bounds, FR-040's three and no
other: every object has at most 32 members, the nesting depth (the provenance object itself is depth 1; an array or
object inside it adds one level) is at most 4, and `canonicalJson(provenance)` is at most 16384 UTF-8 bytes. An array's
length is not bounded on its own (FR-040 bounds "members" and allows arrays); the size bound limits it. The checks run
members, then depth, then size, and the result names the first bound exceeded.

#### 3.2.5 Manifest (`manifest.ts`, `schema.ts`, FR-021, FR-022, FR-025 to FR-027, FR-037)

```ts
export interface ToolId { readonly name: 'krate-demo'; readonly version: string }
export type InputRecord =
  | { readonly kind: ArtifactKind; readonly key?: string; readonly sha256: string }                       // whole
  | { readonly kind: ArtifactKind; readonly set: true; readonly fingerprint: string }                     // set
  | { readonly kind: 'demo-file'; readonly part: string; readonly fingerprint: string; readonly demoFileSha256: string }; // part
export interface ArtifactEntry {
  readonly kind: ArtifactKind;
  readonly key?: string;
  readonly path: string;
  readonly sha256: string;
  readonly bytes: number;
  readonly recordedAt: string;            // Date.prototype.toISOString(), UTC
  readonly recordedBy: ToolId;
  readonly formatVersion: number | null;  // PD8
  readonly inputs: readonly InputRecord[];
  readonly gatedBy?: string;              // replay kinds only (FR-037, FR-100)
}
export interface Manifest {
  readonly schemaVersion: 1;
  readonly tool: ToolId;
  readonly createdAt: string;
  readonly plugin: { readonly module: string };
  readonly provenance?: Readonly<Record<string, unknown>>;
  readonly artifacts: readonly ArtifactEntry[];
}
export const MANIFEST_SCHEMA_VERSION = 1;
export function readManifest(projectDir: string): Promise<Manifest>;          // throws ProjectError
export function serializeManifest(manifest: Manifest): string;
export function writeManifestAtomic(projectDir: string, manifest: Manifest, fsOps: FsOps): Promise<Manifest>;
```

`schema.ts` resolves the two schema files from `new URL('../../contracts/project/<name>', import.meta.url)`, reads them
once, compiles each with one `new Ajv2020({ strict: true, allErrors: true })`, and exports
`validateManifestShape(value: unknown): readonly SchemaIssue[]` and `validatePluginBuildShape(value: unknown)`, where a
`SchemaIssue` is `{ keyword, instancePath, message }` from Ajv's `errors`.

`readManifest` order (FR-027): `project.json` absent: `E_MANIFEST_MISSING`; `JSON.parse` throws: `E_MANIFEST_NOT_JSON`;
the value is an object whose `schemaVersion` is a number other than 1: `E_MANIFEST_VERSION` with
`found <n>, this build reads 1` and, when higher, `written by a newer krate-demo`; then the schema: any issue is
`E_MANIFEST_SCHEMA` naming the file, the first issue's instance path and keyword. The version check comes before the
schema so a newer manifest is named as newer, not as "unknown member". Then the semantic checks the schema cannot
state: at most one entry per (kind, key), and no two entries of one kind whose keys `sameKeyOnDisk` makes equal
(PD13); every entry's `path` equals `expectedPath(kind, key)`; the provenance bounds of FR-040 (the reader half of
FR-033's "checked by the reader and the writer"); a failure is `E_MANIFEST_SCHEMA`, its message naming `project.json`,
the entry (`<kind>[:<key>]`) and the rule (`duplicate entry`, `keys differ only in case: <a>, <b>`,
`path <found>, expected <expected>`, `provenance <bound> bound`). Each of these has its own case in the SC-007 block
(§7). Nothing acts on a refused manifest.

`serializeManifest` builds fresh objects in the fixed member order (manifest: `schemaVersion`, `tool`, `createdAt`,
`plugin`, `provenance`, `artifacts`; entry: `kind`, `key`, `path`, `sha256`, `bytes`, `recordedAt`, `recordedBy`,
`formatVersion`, `inputs`, `gatedBy`; tool: `name`, `version`; input: `kind`, `key`, `set`, `part`, `sha256`,
`fingerprint`, `demoFileSha256`), omits absent optional members, sorts entries by (kind index in `ARTIFACT_KINDS`,
key in code-unit order, the unkeyed first) and inputs by (kind index, shape whole < set < part, key or part name),
and returns `JSON.stringify(obj, null, 2) + '\n'` (LF only: `JSON.stringify` emits `\n`). `provenance` is written as it
was parsed; a second write of a read manifest gives the same bytes (FR-025, SC-002).

`writeManifestAtomic`: first sets `tool` to this package's `{ name: 'krate-demo', version: <package.json version> }`
(FR-021: "the package version that last wrote the manifest"; every write goes through here, so `createProject`,
`record` and `forget` all refresh it; an existing entry's `recordedBy` is never rewritten), then `serializeManifest`,
writes it to `project.json.<pid>.<8 random hex>.tmp` in the project directory, `rename`s it over `project.json` (PD12
retry), and on any failure `rm`s the temporary file and throws `E_WRITE_FAILED` naming the cause. It returns the
manifest it wrote, which the caller keeps as its in-memory copy (PD11). The previous `project.json` is untouched until
the rename (FR-026). Signature: `writeManifestAtomic(projectDir, manifest, fsOps): Promise<Manifest>`.

`fs-ops.ts`:

```ts
export interface FsOps {
  writeFile(path: string, data: string): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  rm(path: string): Promise<void>;
}
export const nodeFsOps: FsOps;   // node:fs/promises writeFile (utf8), rename, rm({ force: true })
```

#### 3.2.6 Plugin selection (`module-path.ts`, FR-016, FR-017)

```ts
export interface SystemVst3Root { readonly variable: 'LOCALAPPDATA' | 'CommonProgramFiles' | 'CommonProgramFiles(x86)'; readonly root: string }
export function systemVst3Roots(env: NodeJS.ProcessEnv): readonly SystemVst3Root[];
export function checkModulePath(input: string, cwd: string, env: NodeJS.ProcessEnv): string;  // returns the stored module path; throws ProjectError
export function canonicalModule(p: string): string;   // FR-103 comparison form, below
```

`systemVst3Roots` builds the three roots of `apps/krate-demo/probes/driver/launch-env.mjs:171-173`
(`%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3`, `%CommonProgramFiles(x86)%\VST3`) from `env`
at run time, looking each name up case-insensitively (a Windows environment block). It fails closed: a variable that
is unset or empty throws `E_MODULE_ROOT_UNKNOWN`, naming the variable (never a value), and `init` exits 1 having
written nothing, because a root that cannot be built cannot be checked and the module might lie under it. This is the
precedent's rule: `launch-env.mjs:33-36` `requireEnv` throws "environment variable ... is not set" and
`protectedRoots` (:170-172) calls it for all three VST3 roots (the Phase 1 C++ spike only reported a skipped variable,
`module_path_guard.cpp:143-145`, which was a probe log, not a guard to copy). `checkModulePath`, in order (P1-01's
refusal set, results.md:20-26; the roots are built first):

1. `textual = path.win32.resolve(cwd, input)` (forward slashes and `..` resolved as text);
   `real = fs.realpathSync.native(textual)` when it exists (junctions resolved), else `textual`.
2. For each root: `rootText = path.win32.resolve(root.root)`, `rootReal` its real path when it exists. The module is
   refused (`E_MODULE_SYSTEM_FOLDER`, exit 1) when either of `textual`, `real`, lower-cased, equals or starts with
   (`+ '\\'`) either of `rootText`, `rootReal`, lower-cased. The message is
   `refused: <input> is at or under <rootText> (system VST3 folder, from %<variable>%)`, so the test can read which
   root the child process saw (FR-017, SC-012).
3. Not existing: `E_MODULE_MISSING`; not a directory, or its name not ending in `.vst3` (case-insensitive):
   `E_MODULE_NOT_BUNDLE`.
4. Returns `real` (absolute, normalised by the file system: junctions, links and 8.3 short names resolved). Nothing
   inside the bundle is read (FR-016).

The FR-103 comparison uses the same normalisation on both sides: `canonicalModule(p)` = `fs.realpathSync.native(
path.win32.resolve(p))` when that path exists, else `path.win32.resolve(p)`, lower-cased. `plugin.module` is already
a real path; the `plugin-build` file's `module` is passed through `canonicalModule`, so the same bundle named through
a junction, an 8.3 short name, forward slashes or another letter case matches (FR-103 "compared case-insensitively
as on Windows"), and a path that does not exist on this machine falls back to the text comparison. `realpath` of the
bundle directory reads no file inside it (FR-016).

#### 3.2.7 The `ProjectManager` interface (`index.ts`, FR-009, FR-028)

```ts
export interface ArtifactRef { readonly kind: ArtifactKind; readonly key?: string }
export interface RecordRequest extends ArtifactRef { readonly path: string; readonly formatVersion?: number }
export type ArtifactState = 'current' | 'modified' | 'missing' | 'stale';
export type StatusState = ArtifactState | 'not-recorded';
export interface StatusLine {
  readonly kind: ArtifactKind; readonly key?: string; readonly path?: string;
  readonly state: StatusState; readonly reason?: string;
}
export interface StatusReport { readonly lines: readonly StatusLine[]; readonly counts: Readonly<Record<StatusState, number>> }
export interface TraceNode {
  readonly kind: ArtifactKind;
  readonly key?: string;
  readonly path?: string;                 // the current entry's path, when one exists
  readonly set?: true;
  readonly part?: string;
  readonly sha256?: string;               // as RECORDED in the input record (or the root entry's own hash)
  readonly fingerprint?: string;          // set or part, as recorded
  readonly demoFileSha256?: string;       // part inputs
  readonly gatedBy?: string;              // replay kinds
  readonly superseded: boolean;           // FR-041: the current entry no longer has the recorded hash
  readonly inputs: readonly TraceNode[];  // whole and part inputs; for a set, its members
}
export interface Trace { readonly root: TraceNode; readonly provenance?: Readonly<Record<string, unknown>> }
export interface ProjectOptions {
  readonly env?: NodeJS.ProcessEnv;       // default process.env (FR-017 roots)
  readonly fsOps?: FsOps;                 // default nodeFsOps (SC-009 fault seam)
  readonly hash?: HashOptions;            // SC-022 seam
  readonly now?: () => Date;              // default () => new Date()
}

/**
 * Project manager: store plans, assets, logs, versions and exports (roadmap component table, `Krate-demo-roadmap.md:264`;
 * plan §4 :157). Built in Phase 4. The only writer of project.json (FR-028).
 */
export interface ProjectManager {
  readonly projectDir: string;
  readonly pluginModule: string;                      // read only: no operation sets it after create (FR-103)
  entries(): readonly ArtifactEntry[];
  record(request: RecordRequest): Promise<ArtifactEntry>;
  forget(ref: ArtifactRef): Promise<void>;
  status(): Promise<StatusReport>;
  trace(ref: ArtifactRef): Trace;
}
export function createProject(projectDir: string, moduleInput: string, options?: ProjectOptions): Promise<ProjectManager>;
export function openProject(projectDir: string, options?: ProjectOptions): Promise<ProjectManager>;
```

`createProject` (FR-014, FR-015): checks first, writes after. `projectDir` exists and is not a directory:
`E_PROJECT_NOT_DIR`; `project.json` exists: `E_PROJECT_EXISTS`; then `checkModulePath` (which builds the three roots
first, `E_MODULE_ROOT_UNKNOWN`). A `projectDir` that does not exist yet passes the first two checks and is created
below (FR-014). Only then `mkdir` (recursive)
of the project directory and the eight layout directories (`metadata`, `validation`, `execution`,
`execution/segments`, `media`, `media/segments`, `voice`, `render`) and `writeManifestAtomic` of
`{ schemaVersion: 1, tool, createdAt: now().toISOString(), plugin: { module }, artifacts: [] }`. `tool.version` is
read once from `apps/krate-demo/package.json` (`new URL('../../package.json', import.meta.url)`); `writeManifestAtomic`
stamps it on every write (§3.2.5).

### 3.3 Recording (`record.ts`)

`record(request)` runs PD6's nine checks, then:

- inputs: for each `RuleInput` in table order, an `InputRecord`: whole = `{ kind, sha256 }` of the current entry; set
  = `{ kind, set: true, fingerprint: setFingerprint(current entries of kind) }`; part = `{ kind: 'demo-file', part:
  '<name>[:<key>]', fingerprint, demoFileSha256 }` with the fingerprint computed from the `demo.json` bytes on disk
  (current, so they are the recorded bytes, FR-047) and `demoFileSha256` the `demo-file` entry's `sha256`;
- for a replay kind, `gatedBy` = the current `validation-report` entry's `sha256` (FR-037, FR-100);
- `hashFile` (streamed), `bytes`, `recordedAt = now().toISOString()`, `recordedBy = tool`, `formatVersion` (PD8);
- the new entry replaces any entry of the same (kind, key);
- for `demo-file`, `provenance` is set from `extractProvenance` (copy), or removed (none) (FR-040);
- `writeManifestAtomic` (which also stamps `tool` with this package's version, §3.2.5); the in-memory manifest changes
  only after the rename succeeded.

Kind checks (step 7): `plugin-build`: parse the file (not JSON: `E_PLUGIN_BUILD_INVALID`), a numeric `schemaVersion`
other than 1: `E_PLUGIN_BUILD_VERSION` naming `found <n>, this build reads 1`; then `validatePluginBuildShape` (any
issue: `E_PLUGIN_BUILD_INVALID` naming the first issue); then `module` vs `plugin.module` (`E_MODULE_MISMATCH` naming
both). `demo-file`: `extractProvenance` out of bounds: `E_PROVENANCE_BOUNDS` naming the bound. A `demo-file` that is
not JSON records (spec Edge cases), with no provenance.

The replay gate (step 9, FR-100): a `validation-report` entry exists, its evaluated state is `current`, and its
recorded whole `demo-file` input `sha256` equals the current `demo-file` entry's `sha256`; otherwise
`E_NOT_GATED` naming `validation-report`.

What the Phase 4 gate binds, and what it does not: the binding is the record-time snapshot only. The report's
`demo-file` input hash is taken from the manifest when the report is recorded (inputs above), not read from the
report; Phase 4 does not judge the report's content, because no validator and no `validation-report.schema.json`
exist before Phase 7 (spec "Contracts"). So in this phase any bytes recorded at `validation/validation-report.json`
after `demo.json` gate the replay kinds, including a report whose verdict is a failure or one produced for another
`demo.json`. This is safe in Phase 4 because nothing replays (the engine is Phase 10's) and the only writers are this
phase's tests; it is not the cross-cutting rule "only a validation result bound to the file's hash reaches the engine"
(roadmap :897-898, :2076), which needs the content check. Hand-off to Phase 7 (§4 Contracts): in the step that adds
`validation-report.schema.json`, `record()` gains a step-7 kind check for `validation-report` (schema, its
`schemaVersion` checked where it is read, a passing verdict, and the report's own judged-file hash equal to the
current `demo-file` entry's `sha256`), refusing otherwise with a named code. `gatedBy` and Phase 16's `export`
refusal (roadmap :1629) rely on that check, not on Phase 4's snapshot.

### 3.4 Forget (`forget.ts`, FR-098)

Refusals in order, each leaving `project.json` untouched: unknown kind (`E_KIND_UNKNOWN`), key presence
(`E_KEY_REQUIRED` / `E_KEY_FORBIDDEN`), the roots `demo-file` and `plugin-build` (`E_FORGET_ROOT`), no entry
(`E_FORGET_NO_ENTRY`). Then the entry is removed and `writeManifestAtomic` runs (stamping `tool`, §3.2.5); the file
stays on disk.

### 3.5 Status (`status.ts`, FR-049 to FR-052, FR-101)

`status()` = `evaluate()` (§3.6) over every entry, plus the `not-recorded` lines: `impliedKeys` of the `demo.json` on
disk now (missing or unreadable: none), for each demo segment key the three replay kinds and for each narration key
`voice-audio`, without an entry. Lines are sorted like the manifest's entries (kind index, key code-unit order), so a
`not-recorded` line sits where its entry would. `counts` has all five states. It writes nothing: no temporary file, no
manifest write, no directory creation (FR-051).

### 3.6 Staleness evaluation (`staleness.ts`, FR-043 to FR-049, FR-053 to FR-055)

```ts
export interface EntryVerdict { readonly state: ArtifactState; readonly reason?: string }
export interface EvaluationContext {
  readonly projectDir: string;
  readonly manifest: Manifest;
  readonly demo: DemoDocument | null;           // the demo.json on disk now; null when absent
  readonly hashes: ReadonlyMap<string, { sha256: string } | 'missing'>;  // per entry id, from hashFile
}
export function evaluate(ctx: EvaluationContext): ReadonlyMap<string, EntryVerdict>;   // entry id = 'kind' or 'kind:key'
export function firstProblem(rule: KindRule, key: string | undefined, recorded: readonly InputRecord[] | null,
                             ctx: EvaluationContext, verdicts: (id: string) => EntryVerdict): string | undefined;
```

The hashes are computed first, sequentially, by `hashFile` (content only, never the modification time, FR-053); a file
that does not exist (`hashFile` rejects with `ENOENT` or `ENOTDIR`) is `missing`, so a deleted artifact never throws
out of `status`; any other I/O error propagates as a defect (exit 1). Then, memoised per entry over the DAG of the
rules table:

1. `missing` if the file is missing; `modified` if its hash differs from the entry's `sha256` (FR-043, FR-045: these
   win over stale).
2. Otherwise `firstProblem` walks the rule's inputs in FR-046 order and returns the first reason (FR-049):
   - whole `K`: no current entry, or its `sha256` differs from the recorded one: `K changed` (PD10); else the input's
     verdict is not current: `K <state>`;
   - set `K`: `setFingerprint(current entries of K)` differs from the recorded fingerprint: `set K changed`; else the
     first member in key order whose verdict is not current: `K:<key> <state>`;
   - part `P`: the fingerprint now (`partFingerprint(ctx.demo, P)`) is `absent` or `unreadable`: `part P absent` /
     `part P unreadable`; differs from the recorded one: `part P changed`. The `demo-file` entry's own state and
     `demoFileSha256` are never read here (FR-044).
3. A reason makes the entry `stale`; none makes it `current`.

At record time `firstProblem` runs with `recorded = null` (nothing to compare), so it only asks "recorded and current"
for whole and set inputs and "demo-file recorded and current, part usable" for parts; it returns the same reason
strings, which the refusal message carries (PD6), plus one that only record time can produce: a whole input (or the
`demo-file` behind a part) with no entry gives `<kind> not recorded` (`E_INPUT_NOT_RECORDED`). An empty set is a
recorded set (FR-037), never "not recorded". The code is chosen from the reason: `not recorded` →
`E_INPUT_NOT_RECORDED`, `part ... absent|unreadable` → `E_PART_UNUSABLE`, any other → `E_INPUT_NOT_CURRENT`. `gatedBy` and `demoFileSha256` are informational (FR-037).

### 3.7 Trace (`trace.ts`, FR-041, FR-042)

`trace(ref)` starts at the current entry of `ref` (none: `E_FORGET_NO_ENTRY`-style `E_NO_ENTRY`) and builds a
`TraceNode` per recorded input record, with the hash, fingerprint and `demoFileSha256` exactly as recorded. A whole
input descends into the input's current entry only while that entry's `sha256` equals the recorded one, otherwise
the node is `superseded: true` with no `inputs`. A set input descends into each current member (as whole nodes with
their own recorded inputs) only while the set's current fingerprint equals the recorded one; otherwise superseded. A
part node is a leaf (the root it names is `demo-file`, through `demoFileSha256`). Replay entries carry `gatedBy`. The
trace carries the manifest's `provenance`. It reads the manifest alone (no file I/O).

### 3.8 The CLI (`src/cli/`, FR-057 to FR-064)

| File | Job |
|---|---|
| `main.ts` | The entry `npm run krate-demo` starts (`node src/cli/main.ts`): `process.exitCode = await runCli(process.argv.slice(2), { cwd: process.cwd(), env: process.env, stdout, stderr })` |
| `run.ts` | `runCli(argv, io): Promise<ExitCode>`: dispatch, error-to-exit-code mapping |
| `usage.ts` | `UsageError`, `parseCommand(argv, options)` over `util.parseArgs({ args, options, strict: true, allowPositionals: true })` |
| `help.ts` | The help text and the version line (FR-060, FR-061) |
| `init.ts` | `init <projectDir> --module <bundlePath>` |
| `status.ts` | `status <projectDir>` |
| `format-status.ts` | `formatStatus(projectDir, report): string` (FR-050) |
| `stubs.ts` | The seven stubs and their phases |

```ts
export type ExitCode = 0 | 1 | 2 | 3;
export interface CliIo {
  readonly cwd: string;
  readonly env: NodeJS.ProcessEnv;
  readonly stdout: (text: string) => void;
  readonly stderr: (text: string) => void;
}
export function runCli(argv: readonly string[], io: CliIo): Promise<ExitCode>;
export const STUB_PHASES = {
  'export-pack': 8, validate: 7, run: 10, 'narration-script': 14, 'import-voice': 14, preview: 15, export: 15,
} as const;
```

Dispatch: no argument or `--help` (alone): help to stdout, 0. `--version` (alone): the package version, 0. A stub
name: `krate-demo <subcommand>: not implemented yet (roadmap Phase <N>)` to stderr, 3, before any argument is looked at
and without any file access (PD7). `init` and `status`: `util.parseArgs` with `strict: true` (verified on Node
v24.23.0 this session: an unknown option throws `ERR_PARSE_ARGS_UNKNOWN_OPTION`, an option without its value
`ERR_PARSE_ARGS_INVALID_OPTION_VALUE`; the docs, https://nodejs.org/docs/latest-v24.x/api/util.html section
`util.parseArgs([config])`, page for v24.24.0, as the spec cites them). Any parse error, a missing positional or
`--module`, or an extra positional: `krate-demo <sub>: <problem>` plus the subcommand's usage line to stderr, 2. Any
other first word: `krate-demo: unknown subcommand '<word>'` plus the top usage line, 2. A `ProjectError`:
`krate-demo <sub>: <message>` to stderr, 1. Any other exception is a defect: its message to stderr, 1.

`init` prints `initialised <projectDir> for <module>` (both from the user's arguments and the file system, FR-064).
`status` resolves `<projectDir>` against `io.cwd`, `openProject`, `status()`, prints `formatStatus`, exits 0. Neither
`init` nor `status` has a default for `<projectDir>`: a missing positional is the usage error above (exit 2), never
`io.cwd` (FR-013). `env` is read only for the three VST3 roots. No command prints an environment variable (FR-082),
with one stated exception that FR-017 requires: the `E_MODULE_SYSTEM_FOLDER` refusal names the resolved system VST3
root the path matched (`path.win32.resolve` of `%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3` or
`%CommonProgramFiles(x86)%\VST3`) and the variable's name. That root, for those three variables only, is the only
environment-derived text any output may contain; `E_MODULE_ROOT_UNKNOWN` names a variable, never a value, and no
other variable's value is ever printed (§3.9; SC-016's fourth-variable case, §7; spec correction R-5, §13).

Status text (FR-050; pinned by SC-021):

```
project <projectDir>
<state> <kind>[:<key>] <path>[ (<reason>)]          one line per entry, manifest order
not-recorded <kind>:<key>                          at the position its entry would have
summary: current <n>, modified <n>, missing <n>, stale <n>, not-recorded <n>
```

Help text (FR-060, FR-061), exactly these lines:

```
krate-demo: replays a validated demonstration file on a real VST3 plugin and assembles the video.
It contains no AI: it calls no model and no speech service.

Usage: krate-demo <subcommand> [options]

  init <projectDir> --module <bundle.vst3>   create a demo project for one plugin bundle (step 1, select a plugin)
  export-pack        write the authoring pack for the file's author (not implemented yet, roadmap Phase 8)
  validate           validate demo.json (not implemented yet, roadmap Phase 7)
  run                replay the validated file and record it (not implemented yet, roadmap Phase 10)
  narration-script   export the narration script (not implemented yet, roadmap Phase 14)
  import-voice       import the supplied voice files (not implemented yet, roadmap Phase 14)
  preview            render a preview (not implemented yet, roadmap Phase 15)
  export             render the final video (not implemented yet, roadmap Phase 15)
  status <projectDir>  report every artifact: current, modified, missing, stale or not-recorded

Outside the application (plan section 15, steps 2 to 5): provide the manual, choose the demonstration type and
approximate duration, generate the draft plan, review and edit it. An LLM of your choice writes demo.json from the
authoring pack and the manual; krate-demo calls no model.

  --help       this text
  --version    the krate-demo version
```

### 3.9 Error model (`src/project/errors.ts`)

```ts
export type ProjectErrorCode =
  | 'E_MANIFEST_MISSING' | 'E_MANIFEST_NOT_JSON' | 'E_MANIFEST_VERSION' | 'E_MANIFEST_SCHEMA'
  | 'E_PROJECT_EXISTS' | 'E_PROJECT_NOT_DIR'
  | 'E_MODULE_ROOT_UNKNOWN' | 'E_MODULE_SYSTEM_FOLDER' | 'E_MODULE_MISSING' | 'E_MODULE_NOT_BUNDLE' | 'E_MODULE_MISMATCH'
  | 'E_KIND_UNKNOWN' | 'E_KEY_REQUIRED' | 'E_KEY_FORBIDDEN' | 'E_KEY_UNSAFE' | 'E_KEY_COLLIDES'
  | 'E_PATH_NOT_KIND_PATH' | 'E_PATH_ESCAPES' | 'E_FILE_MISSING'
  | 'E_PLUGIN_BUILD_INVALID' | 'E_PLUGIN_BUILD_VERSION' | 'E_PROVENANCE_BOUNDS'
  | 'E_INPUT_NOT_RECORDED' | 'E_INPUT_NOT_CURRENT' | 'E_PART_UNUSABLE' | 'E_NOT_GATED'
  | 'E_FORGET_ROOT' | 'E_FORGET_NO_ENTRY' | 'E_NO_ENTRY' | 'E_WRITE_FAILED';

export class ProjectError extends Error {
  readonly code: ProjectErrorCode;
  readonly subject: string | undefined;   // the kind[:key], input, path or file the message names
  constructor(code: ProjectErrorCode, message: string, subject?: string);
}
```

Every refusal is a thrown `ProjectError` before any write, so a refusal leaves `project.json` byte-identical (tests
compare bytes). Messages name the cause (the kind, the input in FR-049 wording, the expected path, the bound, both
versions, both module paths), never an environment value (FR-082), with the one exception FR-017 requires and §3.8
states: `E_MODULE_SYSTEM_FOLDER` names the resolved system VST3 root it matched (from `LOCALAPPDATA`,
`CommonProgramFiles` or `CommonProgramFiles(x86)` only). `E_MODULE_ROOT_UNKNOWN` names the unset variable, not a
value. Fields are declared in the class body, not as parameter properties (PD1).

### 3.10 The nine other component interfaces (FR-009, FR-010)

One `index.ts` per directory; each exports exactly one interface with one member. Doc comment wording from the
roadmap component table (`specs/Krate-demo-roadmap.md:252-265`):

| File | Interface | `component` | Doc comment (responsibility; builder) |
|---|---|---|---|
| `src/metadata/index.ts` | `MetadataProvider` | `'metadata'` | Supply authoritative parameter and UI / page information. Phase 6 defines its operations. |
| `src/validator/index.ts` | `DemoFileValidator` | `'validator'` | Reject invalid or unsupported instructions; the only gate (S4). Phase 7. |
| `src/engine/index.ts` | `ExecutionEngine` | `'engine'` | Execute validated actions deterministically. Phase 10. |
| `src/host/index.ts` | `HostAdapter` | `'host'` | Load the plugin, set parameters, send MIDI, manage state, through the demo host process. Phase 5. |
| `src/presentation/index.ts` | `PresentationAdapter` | `'presentation'` | Handle visual-only host / plugin presentation actions. Phases 5, 11, 12. |
| `src/capture/index.ts` | `CaptureController` | `'capture'` | Record plugin video and audio. Phase 9. |
| `src/narration/index.ts` | `NarrationImporter` | `'narration'` | Import the supplied voice audio and fit it to the timeline (S2). Phase 14. |
| `src/assembly/index.ts` | `VideoCompositor` | `'assembly'` | Synchronise and assemble assets. Phase 15. |
| `src/authoring/index.ts` | `AuthoringPackExporter` | `'authoring'` | Give the file's author the format specification and the valid names. Phase 8. |

```ts
/** Capture controller: record plugin video and audio (roadmap component table). Built in Phase 9, which defines its operations. */
export interface CaptureController {
  readonly component: 'capture';
}
```

The eleventh directory, `src/cli/`, holds the command; `src/project/` holds `ProjectManager` (§3.2.7). No other
directory exists under `src/` (FR-007), and no exported name or path word starts with a forbidden token (FR-011).

### 3.11 `tools/lint-demo-plugin-names.js` (FR-065 to FR-070)

CommonJS, `'use strict'`, Node built-ins only, the repo's lint header form (`tools/lint-workflow-triggers.js:1-21`).

```
Usage: node tools/lint-demo-plugin-names.js [--self-test]
Exit codes: 0 = clean, 1 = a hit, 2 = usage or internal error.
```

```js
function pluginNames(repoRoot)        // readdirSync(plugins, { withFileTypes }) directories, minus 'shared', lower-cased
function targetFiles(repoRoot)        // FR-067 roots, sorted, forward-slash relative paths
function findHits(relPath, text, names) // [{ relPath, line, name }]: case-insensitive substring per line, comments included
function scan(repoRoot)               // pluginNames + targetFiles + findHits
function selfTest()                   // temporary repository under os.tmpdir(), removed in finally
```

Targets (FR-067): every file under `apps/krate-demo/src/`, `apps/krate-demo/authoring/`, `apps/krate-demo/patterns/`;
the `*.schema.json` files under `apps/krate-demo/contracts/`; `apps/krate-demo/package.json`. Skipped anywhere below
them: a file whose name matches `*.test.*`, a directory named `tests`, `fixtures`, `examples` or `node_modules`. A
missing root is skipped (authoring and patterns do not exist yet). Output: one `file:line: <name>` per hit, then a
summary line `lint-demo-plugin-names: OK (<files> files, <n> plugin names)` or `FAILED (<hits> hits)`.

Self-test cases (FR-068), each `[description, files, wantHits]` in a temporary tree with `plugins/{alpha,shared}/`:
`profundum` planted under `plugins/` and as a literal in `src/x.ts` (1); the same literal in `src/x.test.ts`,
`contracts/project/fixtures/a.json`, `authoring/examples/a.json` (0 each); a new `plugins/newplug/` directory and
`newplug` in `src/y.ts` (1); `shared` in `src/z.ts` (0); the literal in `contracts/project/a.schema.json` (1);
`ProfundumParams` mixed case (1); a missing `authoring/` root (0, no error). Prints `<n> cases OK` or each failure.

### 3.12 `tools/lint-demo-no-ai.js` (FR-071 to FR-079)

```
Usage: node tools/lint-demo-no-ai.js [--self-test]
Exit codes: 0 = clean, 1 = a hit, 2 = usage or internal error.
```

Data, in the file:

```js
// Deny table (FR-072): exact names, and scopes ending in '/'. Category model | speech | mcp.
const DENY = [
  { name: 'openai', category: 'model' }, { name: 'anthropic', category: 'model' },
  { name: '@anthropic-ai/', category: 'model' }, { name: 'langchain', category: 'model' },
  { name: '@langchain/', category: 'model' }, { name: '@google/generative-ai', category: 'model' },
  { name: '@google/genai', category: 'model' }, { name: 'ollama', category: 'model' },
  { name: 'cohere-ai', category: 'model' }, { name: '@mistralai/', category: 'model' },
  { name: 'elevenlabs', category: 'speech' }, { name: '@elevenlabs/', category: 'speech' },
  { name: 'microsoft-cognitiveservices-speech-sdk', category: 'speech' },
  { name: '@google-cloud/text-to-speech', category: 'speech' }, { name: '@aws-sdk/client-polly', category: 'speech' },
  { name: 'speech', category: 'speech' }, { name: 'tts', category: 'speech' },
  { name: 'text-to-speech', category: 'speech' }, { name: 'whisper', category: 'speech' },
  { name: '@modelcontextprotocol/', category: 'mcp' }, { name: 'modelcontextprotocol', category: 'mcp' },
  { name: 'mcp-server', category: 'mcp' },
];
// The package-shaped names of apps/krate-demo/probes/checks/no-ai-no-network.mjs:35-39 are all above.
const NETWORK_MODULES = ['net', 'http', 'https', 'http2', 'tls', 'dgram', 'dns', 'undici', 'ws'];  // also 'node:' and subpaths
const NETWORK_GLOBALS = ['fetch', 'WebSocket', 'EventSource', 'XMLHttpRequest'];
const NATIVE_INCLUDES = ['winsock2.h', 'winsock.h', 'ws2tcpip.h', 'winhttp.h', 'wininet.h', 'urlmon.h', 'sys/socket.h'];
const NATIVE_CALLS = ['WSAStartup', 'WinHttpOpen', 'InternetOpen', 'InternetOpenA', 'InternetOpenW',
                      'URLDownloadToFile', 'URLDownloadToFileA', 'URLDownloadToFileW'];
// FR-074, DS8: the files that may open the recorder's local control connection. Empty until Phase 9 needs one.
const RECORDER_ALLOWANCE = [];
```

A package name is denied when it equals an exact entry or starts with a scope entry; a module specifier is denied when
its package part (the first segment, or the first two for `@scope/x`) is. A specifier is a network module when, after
removing a `node:` prefix, its first segment is in `NETWORK_MODULES` (`node:dns/promises` is a hit).

Reads:
- Dependencies: `apps/krate-demo/package.json` (`dependencies`, `devDependencies`, `optionalDependencies`,
  `peerDependencies`, the key and, for an `npm:<name>@<v>` alias, the aliased name); `apps/krate-demo/package-lock.json`
  and `apps/krate-demo/contracts/package-lock.json`, lockfileVersion 2 or 3 only (`packages`; any other version: exit
  2, "unsupported lockfileVersion"), every key's last `node_modules/<name>` segment and each entry's `name` field. A
  missing lockfile is not read.
- Script sources: `.ts .mts .js .mjs .cjs` under `apps/krate-demo/`, except the top-level directories `node_modules`,
  `build`, `probes`, `fixture-plugin`, `host` and any directory named `node_modules` deeper. **`src/host/` is read**:
  the exclusion is `apps/krate-demo/host/` only (a self-test case pins it).
- Native sources: `.cpp .h .hpp` under `apps/krate-demo/host/` when it exists.

Two views of each source, built by one tokenizer in the file (comments, strings, template literals, regex literals and
C++ char literals, every newline kept so line numbers hold; the approach of `apps/krate-demo/probes/checks/lib/scan.mjs:1-80`,
re-implemented here because probe code is never imported): `code` = comments removed, strings kept; `bare` = comments
removed and every string, template and regex body blanked. Rules:

| Rule id | View | Hit |
|---|---|---|
| `deny-dependency:<category>` | package.json / lockfile | a denied package name |
| `deny-import:<category>` | `code` | `import ... from '<s>'`, `import '<s>'`, `export ... from '<s>'`, `import('<s>')`, `require('<s>')` with a denied `<s>` |
| `network-module` | `code` | the same five forms with a network-module `<s>` |
| `network-global` | `bare` | `fetch`, `WebSocket`, `EventSource` or `XMLHttpRequest` as an identifier not preceded by `.` (or `globalThis.<name>`) |
| `native-include` | `code` | `#include <...>` / `"..."` of a `NATIVE_INCLUDES` header, case-insensitive |
| `native-call` | `bare` | a `NATIVE_CALLS` name followed by `(` |
| `allowance-non-loopback` | `code` | in an allowed file: a `ws://`, `wss://`, `http://` or `https://` URL or a `host:` literal whose host is not `127.0.0.1`; or a connect call (`connect(`, `createConnection(`, `net.connect(`, `tls.connect(`, `new WebSocket(`) any of whose string-literal arguments is not `127.0.0.1` and not a URL already judged above, or that has no string-literal host at all (a variable host cannot be shown to be loopback) |

In an allowed file the `network-module` and `network-global` hits are suppressed and `allowance-non-loopback` applies
(FR-074). The `bare` view is why `apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs:281`
(`'fetch the schema again, validate again, then retry'`, a string) is not a hit; comments are why
`invalid-fixtures.test.mjs:6` ("no fetch") is not. Output: one `file:line: <rule> (<match>)` per hit and a summary
line.

Self-test (FR-075), in memory and in one temporary repository under `os.tmpdir()` removed in `finally`, with a
`scan(repoRoot, { allowance })` parameter so the allowance path is testable while the real list is empty:
- per `DENY` entry: a `package.json` `devDependencies` hit, and a lockfile `packages["node_modules/a/node_modules/<name>"]`
  transitive hit (scopes as `<scope>x`); an npm alias `"x": "npm:openai@1.0.0"` hit;
- per network rule: `fetch('https://example.org')` and `import net from 'node:net'` in `src/a.ts`, the same in
  `tests/unit/a.test.ts`, `require('https')`, `import('undici')`, `export * from 'ws'`, `globalThis.fetch(`,
  `new WebSocket(`, `node:dns/promises`; `#include <winsock2.h>`, `#include "WinHTTP.h"` and `WinHttpOpen(` in
  `host/x.cpp`;
- per table entry, generated from the tables themselves so a dropped or mistyped entry turns a case red: for each
  `NETWORK_MODULES` entry `m`, `import x from '<m>'` and `import x from 'node:<m>'` in `src/a.ts` (one hit each); for
  each `NETWORK_GLOBALS` entry, `<g>(` in `src/a.ts`; for each `NATIVE_INCLUDES` entry, `#include <h>` in
  `host/x.cpp`; for each `NATIVE_CALLS` entry, `<c>(` in `host/x.cpp`. The generated set is checked against a
  hand-written list of the FR-073 names in the self-test (`http`, `http2`, `tls`, `dgram`, `winsock.h`, `ws2tcpip.h`,
  `wininet.h`, `urlmon.h`, `sys/socket.h`, `WSAStartup`, `InternetOpen*`, `URLDownloadToFile*` and the rest), so
  removing a name from both the table and its generated case still fails;
- clean: `fetch(` in a `//` and a `/* */` comment; `'fetch the schema again'` in a string; `res.fetch(` (property);
  `import fs from 'node:fs'`; `import { spawn } from 'node:child_process'`; a division `a / b / c` next to a regex
  literal; a hit planted under `probes/`, `fixture-plugin/`, `node_modules/` and `contracts/node_modules/` (not read);
- `fetch(` in `src/host/adapter.ts` (read: hit);
- allowance: `new WebSocket('ws://127.0.0.1:4455')` in an allowed file (no hit), `ws://example.org` there (hit), the
  loopback socket in a file outside the allowance (hit); in an allowed file `net.connect(4455, '127.0.0.1')` (no hit),
  `net.connect(4455, 'localhost')` (hit: FR-074 allows only a `127.0.0.1` literal), `net.connect({ host: 'localhost',
  port: 4455 })` (hit) and `net.connect(4455, hostVar)` (hit, no literal).

URLs and hostnames in the self-test are built from fragments, the convention of `no-ai-no-network.mjs:13`, so no other
scanner reading `tools/` counts them.

### 3.13 `tools/lint-gate-mirrors-ci.js` (FR-096)

Line 73 changes from `/'([\w./-]*\*[\w./*-]*\.test\.js)'/g` to `/'([\w./-]*\*[\w./*-]*\.test\.m?js)'/g`. The self-test
gate text (:97-101) gains `{ workflow: 'd.yml', cwd: 'a', args: ['--test', 'contracts/project/*.test.mjs'] }` in its
`NODE_SUITES` line, and `cases` (:102-120) gains:

```js
    ['          if node --test --test-reporter=tap "contracts/project/*.test.mjs"; then\n', 0],
    ['          node --test --test-reporter=tap "contracts/other/*.test.mjs"\n', 1],
```

Every existing case keeps its expected count; the self-test prints `19 cases OK` (17 today, measured this session:
`lint-gate-mirrors-ci self-test: 17 cases OK`). The header comment's `node --test ... "<glob>"` line gains "(`.test.js`
or `.test.mjs`)".

### 3.14 `tools/hooks/guard-ci-gates.js` (FR-089)

`LINTS` (:39-104) gains, after the `lint-presentation-api-guard.js` pair (:71-72):

```js
    { script: 'lint-demo-no-ai.js', args: ['--self-test'], what: 'Krate Demo "no AI inside" check self-test (demo-ci.yml)' },
    { script: 'lint-demo-no-ai.js', what: 'Krate Demo model, speech or MCP dependency, or a network call in the application' },
    { script: 'lint-demo-plugin-names.js', args: ['--self-test'], what: 'Krate Demo plugin-name check self-test (demo-ci.yml)' },
    { script: 'lint-demo-plugin-names.js', what: 'a plugin name in a general Krate Demo orchestrator file' },
```

`NODE_SUITES` (:112-119) gains the two entries of FR-089 verbatim (cwd `apps/krate-demo` with glob
`contracts/project/*.test.mjs`, deps `apps/krate-demo`; cwd `.` with glob
`apps/krate-demo/contracts/presentation/*.test.mjs`, deps `apps/krate-demo/contracts`). Both run only when a staged
path matches `demo-ci.yml`'s `on.push.paths`, which `pushPathFilters` reads as `      - '<glob>'` lines under
`    paths:` under `  push:` (:159-181): `demo-ci.yml` writes its paths exactly in that form. The entries must be written
in the `{ script: '...', args: [...] ...}` shape the mirror lint's gate regex reads
(`lint-gate-mirrors-ci.js:68`).

### 3.15 `.github/workflows/demo-ci.yml` (FR-083 to FR-088)

The whole file (the step commands are FR-085's; the annotation form is `manager-ci.yml:271-277`'s):

```yaml
name: Demo CI

# Krate Demo orchestrator lane: specs/krate-demo-phase4/spec.md FR-083 to FR-088; plan section 3.15.
# Every run step prints exactly one ::notice (pass) or ::error (fail) titled for the step; compliance reads annotations.
# The path filters cover everything a step reads, including the v0-remnant scan's trees (FR-084).
on:
  # push runs on main only: a branch commit is already tested by its pull_request run (tools/lint-workflow-triggers.js).
  push:
    branches: [main]
    paths:
      - 'apps/krate-demo/**'
      - '.github/workflows/demo-ci.yml'
      - 'plugins/**'
      - 'tests/**'
      - 'tools/**'
      - 'specs/krate-demo/contracts/**'
      - 'specs/ai_vst_demo_production_system_plan.md'
  pull_request:
    paths:
      - 'apps/krate-demo/**'
      - '.github/workflows/demo-ci.yml'
      - 'plugins/**'
      - 'tests/**'
      - 'tools/**'
      - 'specs/krate-demo/contracts/**'
      - 'specs/ai_vst_demo_production_system_plan.md'
  workflow_dispatch:

permissions:
  contents: read

concurrency:
  group: demo-ci-${{ github.ref }}
  cancel-in-progress: true

jobs:
  orchestrator-windows:
    name: orchestrator-windows
    runs-on: windows-2022
    defaults:
      run:
        shell: bash
    steps:
      - uses: actions/checkout@3d3c42e5aac5ba805825da76410c181273ba90b1 # v7.0.1

      - uses: actions/setup-node@949feb2413d6458794dcd2491c4babbbce0c15c1 # v7.1.0
        with:
          node-version: '24'

      - name: npm ci (orchestrator)
        working-directory: apps/krate-demo
        run: npm ci

      - name: npm ci (contracts)
        run: npm ci --prefix apps/krate-demo/contracts

      - name: typecheck
        working-directory: apps/krate-demo
        run: |
          set -euo pipefail
          if npm run typecheck; then
            echo "::notice title=typecheck::tsc --noEmit passed"
          else
            echo "::error title=typecheck::tsc --noEmit failed"; exit 1
          fi

      - name: lint
        working-directory: apps/krate-demo
        run: |
          set -euo pipefail
          if npm run lint; then
            echo "::notice title=lint::eslint with --max-warnings 0 passed"
          else
            echo "::error title=lint::eslint failed"; exit 1
          fi

      - name: vitest
        working-directory: apps/krate-demo
        run: |
          set -euo pipefail
          if ! npm test -- --reporter=default --reporter=json --outputFile.json="$RUNNER_TEMP/vitest.json"; then
            echo "::error title=vitest::vitest run failed"; exit 1
          fi
          node - "$RUNNER_TEMP/vitest.json" <<'COUNT'
          const r = JSON.parse(require("fs").readFileSync(process.argv[2], "utf8"));
          const skipped = r.numPendingTests + r.numTodoTests;
          const bad = r.numTotalTests === 0 ? "no test ran"
            : skipped > 0 ? `${skipped} test(s) skipped or todo`
            : r.numPassedTests !== r.numTotalTests ? `${r.numPassedTests} of ${r.numTotalTests} passed` : "";
          if (bad) { console.log(`::error title=vitest::${bad}`); process.exit(1); }
          console.log(`::notice title=vitest::vitest run passed (${r.numPassedTests} tests, none skipped)`);
          COUNT

      - name: contract tests
        working-directory: apps/krate-demo
        run: |
          set -euo pipefail
          if ! node --test --test-reporter=tap "contracts/project/*.test.mjs" | tee "$RUNNER_TEMP/contract-tap.txt"; then
            echo "::error title=contract tests::project and plugin-build schema fixtures failed"; exit 1
          fi
          node - "$RUNNER_TEMP/contract-tap.txt" "contract tests" "project and plugin-build schema fixtures" <<'COUNT'
          const [file, title, what] = process.argv.slice(2);
          const tap = require("fs").readFileSync(file, "utf8");
          const n = (k) => { const m = new RegExp(`^# ${k} (\\d+)$`, "m").exec(tap); return m ? Number(m[1]) : -1; };
          const bad = n("tests") <= 0 ? "no test ran" : n("skipped") !== 0 || n("todo") !== 0 ? "a test was skipped or todo"
            : n("pass") !== n("tests") ? `${n("pass")} of ${n("tests")} passed` : "";
          if (bad) { console.log(`::error title=${title}::${what}: ${bad}`); process.exit(1); }
          console.log(`::notice title=${title}::${what} passed (${n("tests")} tests, none skipped)`);
          COUNT

      - name: presentation wire tests
        run: |
          set -euo pipefail
          if ! node --test --test-reporter=tap "apps/krate-demo/contracts/presentation/*.test.mjs" | tee "$RUNNER_TEMP/wire-tap.txt"; then
            echo "::error title=presentation wire tests::Presentation API wire tests failed"; exit 1
          fi
          node - "$RUNNER_TEMP/wire-tap.txt" "presentation wire tests" "Presentation API wire, fixture, lock and v0 tests" <<'COUNT'
          const [file, title, what] = process.argv.slice(2);
          const tap = require("fs").readFileSync(file, "utf8");
          const n = (k) => { const m = new RegExp(`^# ${k} (\\d+)$`, "m").exec(tap); return m ? Number(m[1]) : -1; };
          const bad = n("tests") <= 0 ? "no test ran" : n("skipped") !== 0 || n("todo") !== 0 ? "a test was skipped or todo"
            : n("pass") !== n("tests") ? `${n("pass")} of ${n("tests")} passed` : "";
          if (bad) { console.log(`::error title=${title}::${what}: ${bad}`); process.exit(1); }
          console.log(`::notice title=${title}::${what} passed (${n("tests")} tests, none skipped)`);
          COUNT

      - name: no-ai self-test
        run: |
          set -euo pipefail
          if node tools/lint-demo-no-ai.js --self-test; then
            echo "::notice title=no-ai self-test::every planted model, speech, MCP and network case caught"
          else
            echo "::error title=no-ai self-test::self-test failed"; exit 1
          fi

      - name: no-ai check
        run: |
          set -euo pipefail
          if node tools/lint-demo-no-ai.js; then
            echo "::notice title=no-ai check::no model, speech or MCP dependency and no network call"
          else
            echo "::error title=no-ai check::the application gained a model, speech or MCP dependency or a network call"; exit 1
          fi

      - name: plugin-names self-test
        run: |
          set -euo pipefail
          if node tools/lint-demo-plugin-names.js --self-test; then
            echo "::notice title=plugin-names self-test::every planted plugin name caught"
          else
            echo "::error title=plugin-names self-test::self-test failed"; exit 1
          fi

      - name: plugin-names check
        run: |
          set -euo pipefail
          if node tools/lint-demo-plugin-names.js; then
            echo "::notice title=plugin-names check::no plugin name in a general orchestrator file"
          else
            echo "::error title=plugin-names check::a general orchestrator file names a plugin"; exit 1
          fi
```

Constraints the text keeps: no annotation message contains `node tools/lint-` or `node --test` (the mirror lint would
read it as a check, `lint-gate-mirrors-ci.js:41`, :50), no ` #` inside a command (comment stripping, :40); no cache step
(FR-087); no `cmake`, `ctest`, `run-gate.js` (FR-088; `lint-ci-runner-pins.js:27` would then require the pin it already
has). The four node checks match FR-089's gate entries (glob text and cwd identical).

Steps 6 to 8 judge the test counts, not only the exit code (FR-086 "a step that finds no test fails", SC-014 "none
skipped"). Measured this session on Node v24.23.0: `node --test --test-reporter=tap "contracts/project/*.test.mjs"` in
a directory with no match prints `1..0`, `# tests 0` and exits 0, and a run holding one `{ skip: true }` case prints
`# skipped 1` and exits 0; so a renamed or deleted contract test file, or an `it.skip`, would otherwise leave the step
green. Vitest likewise exits 0 with skipped cases. Each step therefore tees its report to `$RUNNER_TEMP` and a short
`node -` script (stdin is read as CommonJS even inside the `"type": "module"` package; measured the same session)
fails the step with its one `::error` when no test ran, any test was skipped or todo, or the passed count differs from
the total; otherwise it prints the step's one `::notice`, carrying the count. The Vitest counts come from the JSON
reporter that `manager-ci.yml:280-283` already uses (`--reporter=default --reporter=json --outputFile.json=...`); its
`numTotalTests`, `numPassedTests`, `numPendingTests` (skipped and `mode === "skip"`) and `numTodoTests` fields are read
from the installed reporter source (`apps/krate-manager/node_modules/vitest/dist/chunks/cli-api.De07GUeT.js:9310-9313`,
:9366-9370, vitest 5.0.5; the JSON reporter, https://vitest.dev/guide/reporters#json-reporter). This keeps exactly the
nine FR-086 titles: no tenth "required tests ran" step is added (that `manager-ci.yml:285-316` form needs a
`required-tests.json` list this phase does not have, and would add a title FR-086 and SC-020 do not list).

The commit gate's `NODE_SUITES` runner (`guard-ci-gates.js:112-119`, `--test-reporter=dot`) judges the exit code only,
for every workflow's suites; changing it is outside this phase. The local cover is in the orchestrator lane:
`tests/unit/package.test.ts` asserts that each of the two node test globs matches at least one existing file, and
`tests/unit/source-scan.test.ts` fails on `.skip(`, `.only(`, `.todo(`, `{ skip:` or `{ todo:` in `tests/` and
`contracts/project/*.test.mjs` (§7). The orchestrator lane's reporter quotes the Vitest summary and the TAP `# tests`,
`# pass` and `# skipped` lines, so a zero count is visible in the gate record (SC-014).

### 3.16 Lane register and CI reader (`specs/krate-demo-phase4/evidence/`)

`lanes.md`: the Phase 3 register form (`specs/krate-demo-phase3/evidence/lanes.md`), one entry, "Lane CI" (§10), plus
the PENDING-CI list (SC-020).

`lane-ci-read.mjs <run id>` (Node built-ins and `gh`): `gh api "repos/{owner}/{repo}/actions/runs/<run id>/jobs"`
(GitHub REST "List jobs for a workflow run", fields `id`, `name`, `conclusion`, `html_url`; https://docs.github.com/en/rest/actions/workflow-jobs,
read 2026-12-17), picks the job named `orchestrator-windows`, then `gh api --paginate
"repos/{owner}/{repo}/check-runs/<job id>/annotations"` (GitHub REST "List check run annotations", fields
`annotation_level` notice / warning / failure, `title`, `message`; https://docs.github.com/en/rest/checks/runs#list-check-run-annotations,
API version 2026-03-10, read 2026-12-17). `gh` substitutes `{owner}` and `{repo}` from the checkout. It writes
`records/ci.md` (run URL, job conclusion, every annotation as `level title: message`), and exits 0 only when the
conclusion is `success`, no annotation is `failure`, and the sorted notice titles equal the sorted nine of FR-086
(each exactly once). Warnings are recorded, never judged (a runner-image notice is not ours). It uses the jobs and
annotations endpoints because the token on this box reads no logs (spec, "Lanes that need the user").

---

## 4. Contracts

| Contract | Version | Written by | Version checked where it is read |
|---|---|---|---|
| `project.json`, `apps/krate-demo/contracts/project/project.schema.json`, `$id` `urn:krate-demo:project:v1` (new) | `schemaVersion` 1 | `ProjectManager` only (`writeManifestAtomic`) | `readManifest` (§3.2.5), before the schema and before any use; `openProject` is the only reader |
| `metadata/plugin-build.json`, `.../plugin-build.schema.json`, `$id` `urn:krate-demo:plugin-build:v1` (new, DS4) | `schemaVersion` 1 | Phase 6's generator (this phase: test fixtures) | `record()` step 7 for kind `plugin-build` (§3.3) |
| Presentation wire schemas `urn:krate-demo:presentation:v1:*` | v1 (Phase 3) | unchanged | unchanged; their tests now run in `demo-ci.yml` |
| `validation/validation-report.json` (no schema yet) | none in Phase 4 | Phase 7's validator (this phase: test fixtures) | **Not read in Phase 4.** The replay gate binds by record time only (§3.3): the report's `demo-file` input hash is the manifest's, its content is not judged. Hand-off to Phase 7, in the step that adds `validation-report.schema.json`: `record()` gains a step-7 kind check for `validation-report` (schema; `schemaVersion` checked where it is read; a passing verdict; the report's own judged-file hash equal to the current `demo-file` entry's `sha256`), refusing otherwise with a named code |
| `demo.json` (no schema yet) | none in Phase 4 | the user (an LLM outside the application) | **Read without a version check in Phase 4** by `parts.ts` (`readDemoDocument`, `partFingerprint`, `impliedKeys`, `extractProvenance`), which depend on the member names `segments[].id`, `actions`, `title`, `startTimeMs`, `narration[].id`, `text`, `provenance`. Hand-off to Phase 7, below |

No demo-file schema, `FORMAT.md` or example exists in this phase, so no format specification edit is owed. The part
names of FR-047 are the one dependency on the future demo file: Phase 7 confirms them or changes `parts.ts` and the
rules table in the step that adds `demo-file.schema.json` and `FORMAT.md` (spec "Contracts"). In that same step Phase 7
also (a) adds the demo file's version check to `readDemoDocument`: a `demo.json` whose `schemaVersion` is not one this
build reads is `unreadable`, with a reason naming the version found and the versions supported, so a renamed member
can never read as every part `absent` without the version being named (cross-cutting "every contract is a versioned
schema with a version check where it is read"); and (b) lists `parts.ts` and the `KIND_RULES` part rows among the files
every later demo-file schema change must edit, beside `FORMAT.md` and the examples ("the format specification and the
schema move together"). Phase 4 has no demo-file version to check, which is why the check is owed, not skipped.

`project.schema.json` (FR-033; `additionalProperties: false` on every object but `provenance`):

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "$id": "urn:krate-demo:project:v1",
  "title": "Krate Demo project manifest, version 1",
  "type": "object",
  "additionalProperties": false,
  "required": ["schemaVersion", "tool", "createdAt", "plugin", "artifacts"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "tool": { "$ref": "#/$defs/toolId" },
    "createdAt": { "$ref": "#/$defs/timestamp" },
    "plugin": {
      "type": "object", "additionalProperties": false, "required": ["module"],
      "properties": { "module": { "type": "string", "minLength": 1 } }
    },
    "provenance": { "type": "object", "maxProperties": 32 },
    "artifacts": { "type": "array", "items": { "$ref": "#/$defs/entry" } }
  },
  "$defs": {
    "kind": { "enum": ["demo-file", "plugin-metadata", "plugin-build", "validation-report", "execution-log",
      "screen-recording", "plugin-audio", "voice-audio", "narration-track", "subtitles", "assembly-config", "final-video"] },
    "keyedKind": { "enum": ["execution-log", "screen-recording", "plugin-audio", "voice-audio"] },
    "replayKind": { "enum": ["execution-log", "screen-recording", "plugin-audio"] },
    "key": {
      "type": "string",
      "pattern": "^(?!(?:[Cc][Oo][Nn]|[Pp][Rr][Nn]|[Aa][Uu][Xx]|[Nn][Uu][Ll]|[Cc][Oo][Mm][1-9]|[Ll][Pp][Tt][1-9])(?:\\.|$))[A-Za-z0-9][A-Za-z0-9._-]{0,63}(?<!\\.)$"
    },
    "sha256": { "type": "string", "pattern": "^[0-9a-f]{64}$" },
    "timestamp": { "type": "string", "pattern": "^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}\\.[0-9]{3}Z$" },
    "toolId": {
      "type": "object", "additionalProperties": false, "required": ["name", "version"],
      "properties": { "name": { "const": "krate-demo" }, "version": { "type": "string", "pattern": "^[0-9]+\\.[0-9]+\\.[0-9]+$" } }
    },
    "partName": {
      "type": "string",
      "pattern": "^(?:(?:segment-replay|narration-text):[A-Za-z0-9][A-Za-z0-9._-]{0,63}|narration|titles|timeline)$"
    },
    "wholeInput": {
      "type": "object", "additionalProperties": false, "required": ["kind", "sha256"],
      "properties": { "kind": { "$ref": "#/$defs/kind" }, "key": { "$ref": "#/$defs/key" }, "sha256": { "$ref": "#/$defs/sha256" } }
    },
    "setInput": {
      "type": "object", "additionalProperties": false, "required": ["kind", "set", "fingerprint"],
      "properties": { "kind": { "$ref": "#/$defs/keyedKind" }, "set": { "const": true }, "fingerprint": { "$ref": "#/$defs/sha256" } }
    },
    "partInput": {
      "type": "object", "additionalProperties": false, "required": ["kind", "part", "fingerprint", "demoFileSha256"],
      "properties": {
        "kind": { "const": "demo-file" }, "part": { "$ref": "#/$defs/partName" },
        "fingerprint": { "$ref": "#/$defs/sha256" }, "demoFileSha256": { "$ref": "#/$defs/sha256" }
      }
    },
    "input": { "oneOf": [ { "$ref": "#/$defs/wholeInput" }, { "$ref": "#/$defs/setInput" }, { "$ref": "#/$defs/partInput" } ] },
    "entry": {
      "type": "object", "additionalProperties": false,
      "required": ["kind", "path", "sha256", "bytes", "recordedAt", "recordedBy", "formatVersion", "inputs"],
      "properties": {
        "kind": { "$ref": "#/$defs/kind" },
        "key": { "$ref": "#/$defs/key" },
        "path": { "type": "string", "pattern": "^[A-Za-z0-9][A-Za-z0-9._/-]*$" },
        "sha256": { "$ref": "#/$defs/sha256" },
        "bytes": { "type": "integer", "minimum": 0 },
        "recordedAt": { "$ref": "#/$defs/timestamp" },
        "recordedBy": { "$ref": "#/$defs/toolId" },
        "formatVersion": { "type": ["integer", "null"] },
        "inputs": { "type": "array", "items": { "$ref": "#/$defs/input" } },
        "gatedBy": { "$ref": "#/$defs/sha256" }
      },
      "allOf": [
        { "if": { "required": ["kind"], "properties": { "kind": { "$ref": "#/$defs/keyedKind" } } },
          "then": { "required": ["key"], "properties": { "key": true } }, "else": { "properties": { "key": false } } },
        { "if": { "required": ["kind"], "properties": { "kind": { "$ref": "#/$defs/replayKind" } } },
          "then": { "required": ["gatedBy"], "properties": { "gatedBy": true } }, "else": { "properties": { "gatedBy": false } } }
      ]
    }
  }
}
```

`plugin-build.schema.json` (FR-039):

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "$id": "urn:krate-demo:plugin-build:v1",
  "title": "Krate Demo plugin build identity, version 1",
  "type": "object",
  "additionalProperties": false,
  "required": ["schemaVersion", "module", "pluginVersion", "bundleSha256"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "module": { "type": "string", "minLength": 1, "pattern": "^(?:[A-Za-z]:[\\\\/]|[\\\\/]{2}[^\\\\/])" },
    "pluginVersion": { "type": "string", "minLength": 1 },
    "bundleSha256": { "type": "string", "pattern": "^[0-9a-f]{64}$" }
  }
}
```

The two `then` branches declare their required property (`"key": true`, `"gatedBy": true`): Ajv 8.20.0's
strictRequired refuses a `required` name that the same subschema does not declare (found in T006).

The `module` pattern is FR-039's "absolute path" on Windows: a drive letter and a separator, or a UNC (`\\`) prefix.
A relative, drive-relative (`C:A.vst3`) or root-relative (`\A.vst3`) path is refused, since `canonicalModule` would
resolve it against the working directory or its drive.

Ajv's strict mode (`strictTypes`, `strictRequired`) is the risk in these texts (R8 in §11): G2's contract test compiles
both with `{ strict: true, allErrors: true }` first, so any strict-mode objection is found before G3 uses them. Ajv
compiles JSON Schema `pattern` with the `u` flag; the lookbehind `(?<!\.)` is ES2018 syntax. The test fixtures' hex
strings are repeated digits (`"1".repeat(64)` style), which cannot contain the v0 UUID (FR-012).

---

## 5. Dependencies

No model, speech or MCP package; no network call by the application (G6's check holds it). Versions read with
`npm view <package> version` against the public registry on 2026-12-17.

| Package / tool | Version | Why | Verified against |
|---|---|---|---|
| Node.js | `^24.12.0` (dev box v24.23.0; CI `setup-node` `'24'`) | runtime; type stripping stable from 24.12.0 (PD1) | https://nodejs.org/docs/latest-v24.x/api/typescript.html (v24.24.0 page); measured this session |
| `ajv` (dependency) | 8.20.0 (MIT, `ajv/package.json`) | runtime draft 2020-12 validation of the manifest and `plugin-build` (PD2); deps `fast-deep-equal`, `fast-uri`, `json-schema-traverse`, `require-from-string` (`npm view ajv@8.20.0 dependencies`) | https://ajv.js.org/json-schema.html; installed `dist/2020.js:9`, :38-39, `dist/2020.d.ts:3` |
| `typescript` | 6.0.3 | `tsc --noEmit`, and the TS 6 API typescript-eslint loads (PD4) | `npm view typescript@6 version`; https://www.typescriptlang.org/ |
| `eslint` | 10.17.0 (engines `^20.19.0 \|\| ^22.13.0 \|\| >=24`) | lint | `npm view eslint@10.17.0 engines` |
| `@eslint/js` | 10.0.1 (peer `eslint ^10.0.0`) | `js.configs.recommended` | `npm view @eslint/js@10.0.1 peerDependencies` |
| `typescript-eslint` | 8.76.0 (peers `eslint ^8.57.0 \|\| ^9 \|\| ^10`, `typescript >=4.8.4 <6.1.0`) | `strictTypeChecked`, `disableTypeChecked` | `npm view typescript-eslint@8.76.0 peerDependencies` |
| `vitest` | 5.1.2 (engines `^22.12.0 \|\| ^24.0.0 \|\| >=26.0.0`) | unit tests | `npm view vitest@5.1.2 engines`; https://vitest.dev/config/include (v5.1.2) |
| `vite` | 8.4.4 (engines `^20.19.0 \|\| >=22.12.0`) | Vitest's required peer (`peerDependenciesMeta.vite.optional: false`, `npm view vitest@5.1.2 peerDependenciesMeta`), pinned so its version is in `package.json`, not only in the lockfile | `npm view vite version`, `npm view vite@8 engines` |
| `@types/node` | 24.19.5 (the newest 24.x) | Node types of the runtime the package declares; 26.x would offer APIs Node 24 lacks | `npm view @types/node@24 version` |
| `gh` | 2.89.0 (P1-25 environment) | `lane-ci-read.mjs` only, outside the application | GitHub REST pages cited in §3.16 |
| `actions/checkout`, `actions/setup-node` | `3d3c42e5...` v7.0.1, `949feb24...` v7.1.0 | CI | the pins of `manager-ci.yml:45`, :47 |

Not used: no `globals` package (three `.mjs` globals written out), no `ajv-formats` (no `format` keyword), no argument
parser package (`util.parseArgs`), no glob package (`fs.readdirSync` walks), no YAML package in the product. No VST3
SDK class is used in this phase.

---

## 6. Safety design

- **Plugins.** Nothing loads a plugin. `init` stores a `.vst3` bundle path and refuses one at or under a system VST3
  folder (§3.2.6); nothing inside the bundle is read. Phase 5 loads plugins.
- **Settings.** Nothing reads or writes a settings location; there is no editor and no remembered zoom. The refusal
  tests give their child process stub VST3 roots: `LOCALAPPDATA`, `CommonProgramFiles`, `CommonProgramW6432` (same
  stub, `run-headless.mjs:426-430`) and `CommonProgramFiles(x86)` under the test's temp directory, set with the
  case-insensitive replace of `run-headless.mjs:134-141` (a Windows environment block must not carry two spellings of
  one name). The real folders are never named or listed.
- **Where files are written.** A project only in the directory the user names (FR-013). Tests: only under
  `fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p4-')))`, removed in `afterEach` with junctions unlinked first
  (`fs.unlinkSync` on each junction the test made, then `fs.rmSync(dir, { recursive: true, force: true })`), so a
  recursive delete never follows a link out. Junctions only point at directories inside the same temp root. Lint
  self-tests: only in a temp tree they remove in `finally`. `npm ci`: only `apps/krate-demo/node_modules` (Vitest's
  cache inside it) and `apps/krate-demo/contracts/node_modules`, both git-ignored (`.gitignore:93`). `status` writes
  nothing (FR-051).
- **Processes.** No host process and no note exist in this phase. The CLI tests start `process.execPath` with the
  absolute path of `src/cli/main.ts` through `spawnSync(..., { timeout: 20_000 })`, which kills the child on timeout;
  the child's working directory is a fresh temp directory.
- **Network.** None in `src/` or `tests/` (G6 check, SC-024). `npm ci` and `gh` are tooling steps outside the
  application.
- **Secrets.** Nothing reads a secret. No manifest member but `provenance` is open, and `provenance` is only ever
  copied from the user's own demo file (FR-080, FR-081).
- **Never run in a test:** a plugin, a host, a window, a recorder, FFmpeg, OBS, the network, a system folder,
  `%ProgramData%\Krate Audio`, `%APPDATA%\Krate Audio`, `%USERPROFILE%\Documents\Krate Audio` (FR-092).

---

## 7. Test plan

Every case below runs in an agent gate (FR-095): Vitest through `npm test` and the node tests through
`npm run test:contracts`, both in the orchestrator lane; the two checks' self-tests in the tooling lane; the closing
checks in G9. No C++ test, no new test executable, no Catch2 tag, no allocation-override TU, no
`pinSimdDispatchForTests` and no CPU lane exist in this phase. No case is hidden or opt-in. Helpers:
`tests/helpers/temp-dir.ts` (`useTempDir()`: mkdtemp, then `fs.realpathSync.native` of it, so every path a test builds
under it is already a real path (no 8.3 short name, no junction above it) and SC-001's "the stub's absolute path" and
the stored real path are the same string; junction bookkeeping; cleanup), `tests/helpers/fixture-project.ts`
(`buildFixtureProject({ provenance? })`: `demo.json` with segments `s1` (actions holding a numeric value), `s2`
(`startTimeMs` after `s1`'s end), narration `n1`, `n2`; every artifact file; every kind recorded in dependency order,
the replay kinds after `validation-report`), `tests/helpers/cli.ts` (`runCliChild(args, { cwd, env })`, which starts
`process.execPath` with the entry module it reads from `package.json` `scripts['krate-demo']` (the `node <path>` word
after `node`, resolved against `apps/krate-demo/`), so the child runs exactly what `npm run krate-demo` runs (FR-006,
SC-011); `withEnv(base, overrides, removed?)`), `tests/helpers/listing.ts` (recursive listing of path, size, mtime,
SHA-256).

| SC / FR | File | Test name (`describe` / `it`) | Assertion strategy | Lane |
|---|---|---|---|---|
| SC-001 (FR-013 to FR-016, FR-021) | `tests/unit/init.test.ts` | `SC-001 init` / `writes the eight layout directories and an empty manifest`, `a second init refuses and keeps project.json`, `creates a projectDir that does not exist yet`, `refuses a projectDir that is a regular file` | `runCli(['init', dir, '--module', stub])` in process; listing equals exactly the eight dirs plus `project.json`; manifest passes `validateManifestShape`, `schemaVersion` 1, `artifacts` `[]`, `plugin.module` equals `path.win32.resolve(stub)`, the stub's absolute path (the spec's wording; `useTempDir` returns a real path, so it is also the real path); second init exit 1, bytes equal. Not-yet-existing: `dir/a/b` (neither exists) → exit 0, `dir/a/b` holds the eight dirs and `project.json` (FR-014). Regular file: `dir/f` written with known bytes → exit 1, code `E_PROJECT_NOT_DIR` named in stderr, `dir/f` bytes unchanged, listing of `dir` unchanged (FR-015) | orchestrator |
| FR-021 `tool.version` | `tests/unit/manifest.test.ts` | `FR-021 tool is the last writer` | a project whose `project.json` is hand-edited to `tool.version` `'0.0.1'`; `openProject`, record `demo-file`: `project.json`'s `tool.version` equals `package.json`'s `version`, the earlier entries' `recordedBy` unchanged; the same after `forget` | orchestrator |
| SC-002 (FR-025) | `tests/unit/manifest.test.ts` | `SC-002 round trip` / `write, read, write gives the same bytes`, `the writer sorts entries and inputs` | a manifest with all twelve kinds (two keys per keyed kind) and a provenance block; `serializeManifest` → file → `readManifest` → `serializeManifest`: strings equal, objects `toStrictEqual`. Sorting: in a fixture project, record `plugin-build` before `plugin-metadata` and `screen-recording:s2` before `screen-recording:s1` (and the other replay kinds likewise s2 first); then `JSON.parse(project.json).artifacts` is in (`ARTIFACT_KINDS` index, key code-unit order) order, and each entry's `inputs` in (kind index, whole < set < part, key or part name) order, checked against an order computed in the test, not by `serializeManifest` | orchestrator |
| SC-003 (FR-020, FR-024, FR-039, FR-040, FR-100) | `tests/unit/record.test.ts` | `SC-003 twelve kinds` / `records <kind>` (12, `it.each`), `refuses parsed-documentation and approved-plan`, `refuses plugin-build: array, no bundleSha256, schemaVersion 2`, `refuses provenance with 33 members or depth 5`, `refuses provenance over 16384 canonical bytes`, `accepts a provenance array of 40 elements`, `re-recording demo-file without provenance removes it` | entry read back with kind, key (`s1`, `s2`, `n1`), path, `bytes`, `sha256` computed in the test with `node:crypto`; refusals: `ProjectError.code`, message names versions 2 and 1 or the bound, `project.json` bytes equal. Size: a flat provenance of 3 string members (within the member and depth bounds) whose canonical JSON is 16385 bytes (computed in the test with its own canonical writer) → `E_PROVENANCE_BOUNDS` naming `size`; one of 16384 bytes records. Array: `{ sources: [40 short strings] }` (under 16 KiB) records and `provenance` deep-equals it (FR-040 bounds members, not array length). Re-record: record a `demo.json` with a block, then rewrite `demo.json` without one and record it again: the manifest has no `provenance` member | orchestrator |
| SC-003, SC-016 schema halves; FR-034 | `contracts/project/project-contract.test.mjs` | `valid fixture <name> passes`, `invalid fixture <name> fails with <keyword> at <path>`, the same for `plugin-build` | Ajv from the package (PD3); `fixtures/invalid/index.json` maps each file to `[keyword, instancePath]`: unknown kind `enum` `/artifacts/0/kind`; unknown top member `additionalProperties` ``; `password` entry member `additionalProperties` `/artifacts/0`; keyed kind without key `required` `/artifacts/0`; unkeyed kind with key `false schema` `/artifacts/0/key`; key `a/b` `pattern` `/artifacts/0/key`; `schemaVersion` 2 `const` `/schemaVersion`; missing `sha256` `required` `/artifacts/0`; upper-case `sha256` `pattern` `/artifacts/0/sha256`; provenance a string `type` `/provenance`; plugin-build: `schemaVersion` 2 `const`, missing `bundleSha256` `required`, unknown member `additionalProperties`, a JSON array `type`; valid: empty manifest, full manifest with provenance members the schema does not name, one plugin-build file | orchestrator (`npm run test:contracts`) |
| SC-004 (FR-043, FR-044, FR-049, FR-053) | `tests/unit/staleness.test.ts` | `SC-004 one byte` / `<kind> flipped` (12) | in `buildFixtureProject`, one byte changed in place (size kept, mtime restored with `fs.utimesSync`); expected states and reasons per entry from a table written by hand in the test from FR-046 and FR-049 (for `demo-file`: one digit inside `segments[s1].actions`, so the expected set is SC-005 case 3) | orchestrator |
| SC-005 (FR-044 to FR-049, FR-054, FR-097, FR-101) | `tests/unit/staleness.test.ts` | `SC-005 staleness table` / cases 1 to 11 | each case edits the fixture and asserts the exact `modified`, `missing`, `stale` and `not-recorded` sets (set equality) and the reasons the spec lists; every other entry `current` | orchestrator |
| FR-043, FR-045, FR-049 (`missing`); spec Edge case "Artifact file deleted" | `tests/unit/staleness.test.ts` | `SC-005 staleness table` / `case 12: deleted files are missing, dependents stale` | in the fixture, `fs.rmSync` of `voice/n1.wav` and `media/segments/s1/screen-recording.mkv`; `runCli(['status', dir])` exits 0 (no `ENOENT` thrown out of `evaluate`); exact sets: missing = {`voice-audio:n1`, `screen-recording:s1`}, modified = {}, stale = {`narration-track`, `subtitles`, `assembly-config`, `final-video`}, every other entry current; reasons: `narration-track` `voice-audio:n1 missing` (set voice-audio is its first input, fingerprint unchanged, n1 first in key order), `subtitles` `narration-track stale`, `assembly-config` `screen-recording:s1 missing` (part titles, part timeline and set execution-log are current, set screen-recording is next in FR-046 order), `final-video` `assembly-config stale`; the status lines read `missing voice-audio:n1 voice/n1.wav` and `missing screen-recording:s1 media/segments/s1/screen-recording.mkv` | orchestrator |
| SC-006 (FR-024, FR-055, FR-100) | `tests/unit/regenerate.test.ts` | `SC-006 re-record` / `re-recording demo-file, report and s1's recordings makes those five current`, `recording screen-recording:s1 before demo-file is refused naming demo-file` | states after each step; `E_INPUT_NOT_CURRENT`, subject `demo-file`; after `demo-file` is re-recorded and before the report is, `validation-report` is stale with the reason `demo-file changed` (FR-049's whole-input `changed` form: its first input's current entry no longer has the recorded hash) | orchestrator |
| SC-007 (FR-027, FR-052) | `tests/unit/status-cli.test.ts` | `SC-007 version check` / the four spec cases, `refuses a manifest the schema accepts but the semantic checks do not` (`it.each`) | `runCli(['status', dir])`: `schemaVersion` 2 → 1, stderr names 2 and 1 and "newer"; non-JSON and unknown member → 1 naming `project.json`; no manifest → 1. Semantic cases (FR-022, FR-033 reader half, FR-102, PD13), each a hand-written `project.json` that passes `validateManifestShape` (asserted first, so the case proves the semantic check, not the schema): two `screen-recording:s1` entries (`duplicate entry`); `screen-recording:S1` beside `screen-recording:s1` (`keys differ only in case`); an entry `screen-recording:s1` with `path` `media/x.mkv` (`path media/x.mkv, expected media/segments/s1/screen-recording.mkv`); a provenance of depth 5 (`provenance depth bound`); a provenance of 33 members nested one level down (`provenance members bound`); a provenance of 16385 canonical bytes (`provenance size bound`). Each exits 1, stderr names `project.json` and the rule, and the project listing is unchanged | orchestrator |
| SC-008 (FR-051) | `tests/unit/status-cli.test.ts` | `SC-008 status writes nothing` | listing (path, size, mtime, SHA-256) before and after `status` in a project with stale and modified entries: equal | orchestrator |
| SC-009 (FR-026) | `tests/unit/manifest.test.ts` | `SC-009 atomic manifest` | `fsOps.rename` rejects with `EIO`; `record` rejects `E_WRITE_FAILED`; `project.json` bytes equal; no `*.tmp` in the project directory | orchestrator |
| PD12 (FR-026, R2) | `tests/unit/manifest.test.ts` | `PD12 rename retry` / `EPERM twice then success`, `EBUSY five times gives up`, `EACCES is retried, EIO is not` | an `FsOps` whose `rename` rejects with an `Error` carrying `code` for the first N calls, then calls `nodeFsOps.rename`; the wrapper counts calls. (a) EPERM ×2: `record` resolves, 3 rename calls, `project.json` holds the new entry, no `*.tmp`. (b) EBUSY ×5 (every call): `E_WRITE_FAILED`, exactly 5 rename calls, `project.json` bytes equal, no `*.tmp`. (c) EACCES ×1 then success: 2 calls, written; EIO ×1: 1 call, `E_WRITE_FAILED`, bytes equal, no `*.tmp`. Real 50 ms waits (at most 200 ms a case) | orchestrator |
| SC-010 (FR-037, FR-040 to FR-042) | `tests/unit/trace.test.ts` | `SC-010 trace` / cases 1 to 4 | walk the `Trace`: `demoFileSha256` of every part node equals H0, `plugin-build` and `plugin-metadata` nodes carry recorded hashes, each replay node's `gatedBy` equals the report's `sha256`; after the narration edit and re-record (H1): every recording and execution-log part node still H0, `assembly-config` node not superseded; `provenance` `toStrictEqual` the demo block; case 3 as a re-record: with the block recorded, `demo.json` rewritten without it and re-recorded, the trace (and the manifest) has no `provenance`. Case 4 (FR-041 `superseded`): after case 2, new bytes written to `voice/n1.wav` and `voice-audio:n1` re-recorded: in the trace of `final-video`, the `narration-track` whole node is not superseded and its set `voice-audio` child is `superseded: true`, carries the recorded (old) fingerprint and has no `inputs`; then new bytes written to `media/narration.wav` and `narration-track` re-recorded: the `narration-track` whole node under `final-video` is `superseded: true`, its `sha256` is the old recorded hash (not the new entry's), and it has no `inputs` (the walk never descends into the new entry's lineage) | orchestrator |
| SC-011 (FR-057 to FR-062) | `tests/unit/cli.test.ts` | `SC-011 CLI` / `<stub> exits 3 naming Phase <N>` (7), `unknown subcommand exits 2`, `unknown option exits 2`, `--help and no arguments list nine subcommands`, `--version prints the package version` | child process (`runCliChild`, which runs the module `scripts['krate-demo']` names), cwd a fresh temp dir; stub listing of cwd and of a temp project passed to the stub equal before and after; help contains the nine names, each stub's phase, "steps 2 to 5" and "calls no model"; version equals `package.json` | orchestrator |
| FR-062, FR-052, FR-013 (usage errors) | `tests/unit/cli.test.ts` | `SC-011 CLI` / `usage error exits 2: <args>` (`it.each`) | child process, cwd a fresh temp dir holding a stub `X.vst3`; cases `['init']`, `['init', 'p']` (no `--module`), `['init', 'p', '--module']` (option without value), `['init', 'p', 'q', '--module', 'X.vst3']` (extra positional), `['status']`, `['status', 'a', 'b']`; each exits 2, stderr's first line is `krate-demo <sub>: <problem>` naming the missing argument, the value-less option or the extra positional, followed by the subcommand's usage line; the recursive listing of the child's cwd is unchanged, so no project was written to a default location (FR-013) | orchestrator |
| SC-012 (FR-017 to FR-019, FR-093) | `tests/unit/refusals.test.ts` | `SC-012 refusals` / the seven P1-01 cases, `non-.vst3 directory`, `missing path`, `artifact path absolute / .. / junction out`, `unsafe keys` | child process with the four stub variables; exit 1, stderr names the stub root and its variable, nothing created; `Stub.vst3` stubs are directories; API cases assert codes `E_PATH_NOT_KIND_PATH` (absolute, `..`), `E_PATH_ESCAPES` (junction out), `E_KEY_UNSAFE` for `con`, `a/b`, `.x`, 65 characters. Fail-closed roots (`it.each` over the three variables): the child env with `CommonProgramFiles(x86)` (then `LOCALAPPDATA`, then `CommonProgramFiles`) removed in every letter case by `withEnv`, and once set to the empty string: exit 1, stderr names the variable and `E_MODULE_ROOT_UNKNOWN`'s reason, the target directory is not created. Case collision (PD13, API): with `screen-recording:s1` recorded, recording `screen-recording:S1` is refused `E_KEY_COLLIDES` naming `S1` and `s1`, `project.json` bytes equal and `media/segments/s1/screen-recording.mkv` bytes unchanged; a `demo.json` with segment ids `Intro` and `intro` implies only `Intro` (one `not-recorded` triple) | orchestrator |
| SC-013 (FR-007, FR-009 to FR-011) | `tests/unit/interfaces.test.ts`, `tests/unit/source-scan.test.ts` | `SC-013 interfaces` / `each interface is exported from its entry module`, `the nine have exactly the component member`; `SC-013 names` / `no forbidden word in src`, `no forbidden directory`, `the word rule's own cases` | type level: `import type` of each interface (compile fails if absent) and `expectTypeOf<keyof CaptureController>().toEqualTypeOf<'component'>()` per interface, `expectTypeOf<CaptureController['component']>().toEqualTypeOf<'capture'>()`, checked by `npm run typecheck`; runtime: each `index.ts` text has `export interface <Name>`; the scan splits exported names (`export (interface|type|class|function|const|let|async function) <Name>` and `export { ... }`) and file / directory names into words and checks FR-011's tokens; its own cases: `TtsProvider`, `approvedPlan`, `mcp-server` hit, `fullMatch` not | orchestrator |
| SC-014 (FR-003 to FR-005, FR-034) | the lane | `npm run typecheck` no output; `npm run lint` exit 0; `npm test` and `npm run test:contracts` all pass, none skipped | the orchestrator lane quotes each summary line: Vitest's `Tests  <n> passed` with no `skipped` / `todo` count, and the TAP `# tests <n>` (n > 0), `# pass <n>`, `# skipped 0`, `# todo 0` lines | orchestrator |
| FR-004, FR-005, FR-006, FR-086 (configuration the exit codes cannot see) | `tests/unit/package.test.ts` | `FR-004 tsconfig`, `FR-005 eslint config`, `FR-005 every disable directive has a reason`, `FR-006 the krate-demo script`, `FR-086 the node test globs match files` | tsconfig: `JSON.parse(tsconfig.json)` (the file is written without comments): `strict`, `noUnusedLocals`, `noUnusedParameters`, `noFallthroughCasesInSwitch`, `noUncheckedIndexedAccess`, `exactOptionalPropertyTypes` each `true`, `erasableSyntaxOnly` and `verbatimModuleSyntax` `true`, `lib` has no entry starting `dom` (case-insensitive), `types` includes `'node'`. ESLint: `import('../../eslint.config.mjs')`: some entry has `linterOptions.reportUnusedDisableDirectives === 'error'`, and every rule that an entry of `tseslint.configs.strictTypeChecked` sets is set to the same value by some entry of the exported config (so swapping it for `recommended` fails). Disable directives: every `eslint-disable` / `eslint-disable-next-line` / `eslint-disable-line` comment in `src/`, `tests/`, `contracts/project/` and the config files matches `-- \S` (FR-005 "a suppression carries a one-line reason"), with its own cases (a bare directive hits, one with `-- reason` does not; their texts built from fragments, `'eslint-' + 'disable'`, so the scan of this file does not find them). Script: `scripts['krate-demo']` matches `^node (\S+\.ts)$` and the file exists; `runCliChild` uses that path. Globs: `contracts/project/*.test.mjs` and `contracts/presentation/*.test.mjs` each match at least one existing file (a renamed contract test cannot leave `test:contracts` or the gate's suite running zero tests) | orchestrator |
| SC-015 (FR-065 to FR-079) | `tools/lint-demo-plugin-names.js --self-test`, `tools/lint-demo-no-ai.js --self-test`; `npm run check:plugin-names`, `npm run check:no-ai` | §3.11, §3.12 case lists | case counts printed; real tree exit 0 | tooling, orchestrator |
| SC-016 (FR-080 to FR-082) | `tests/unit/secrets.test.ts` | `SC-016 secrets` | `KRATE_DEMO_TEST_SECRET=<32 random hex>` in the child env for `init` and `status`, and in `process.env` (restored) around an in-process `record`; the value's bytes in no file of the project and in no line printed. The stated FR-017 exception (§3.8, §3.9): an `init` whose `--module` lies under the stub `CommonProgramFiles` root, with the secret planted in a fourth variable (`KRATE_DEMO_TEST_SECRET`) and the stub roots set; the refusal's stderr contains the matched stub root (the one permitted environment-derived text) and not the secret, and contains no value of any other variable of the child env (each non-empty value of 8 or more characters other than the three VST3 variables and `CommonProgramW6432` is checked) | orchestrator |
| SC-017 (FR-083 to FR-090, FR-096) | closing check | `node tools/lint-gate-mirrors-ci.js`, `--self-test` (19 cases), `lint-workflow-triggers.js`, `lint-ci-runner-pins.js`, `lint-actions-cache-budget.js` | exit 0 each; logs quoted | G9 |
| SC-018 (FR-012, DS3) | closing check | `node --test --test-reporter=dot "apps/krate-demo/contracts/presentation/*.test.mjs"`; `node apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` | exit 0 each, after both `npm ci` | G9 |
| SC-019 | closing check | `git diff --name-only <phase base>..HEAD` and `git status --porcelain` | no path outside the allowed set; under `tools/` exactly the four files | G9 |
| SC-020 | lane CI | `node specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id>` | §3.16 | user (CI) |
| SC-021 (FR-049, FR-050, FR-101) | `tests/unit/status-format.test.ts` | `SC-021 status text` / `after case 7`, `after case 11` | `runCli(['status', dir])` stdout with the project path replaced by `<project>` equals a pinned multi-line string in the test | orchestrator |
| SC-022 (FR-023, FR-035) | `tests/unit/hash.test.ts` | `SC-022 streamed hash` | `hashFile(p, { chunkBytes: 64, openStream })` on 3 × 64 + 1 bytes, where the test's `openStream(path, hwm)` asserts `hwm === 64`, creates the real `fs.createReadStream(path, { highWaterMark: hwm })` and returns `Readable.from(gen())`, `gen` an async generator that iterates the real stream, pushes each chunk's length to a list and yields the chunk: the list is `[64, 64, 64, 1]` (4 reads, none larger than one chunk, all emitted by the real stream), the generator ran to completion (every chunk consumed), and the digest equals `createHash('sha256').update(bytes)`. A source assertion: `hash.ts` contains no `readFile` (a whole-file read cannot hide behind the stream seam) | orchestrator |
| SC-023 (FR-001, FR-002, FR-008) | `tests/unit/package.test.ts` | `SC-023 package pins` / `pins`, `the pin rule's own cases` | every dependency version matches `^\d+\.\d+\.\d+$` or `^npm:(?:@[^/@]+\/)?[^@]+@\d+\.\d+\.\d+$` (a scoped alias such as `apps/krate-manager/package.json:22`'s allowed); own cases: `6.0.3` passes, `npm:@typescript/typescript6@6.0.2` passes, `npm:typescript@7.0.2` passes, `npm:typescript@^7.0.2` fails, `^8.20.0` fails, `~1.2.3` fails, `latest` fails; `engines.node` floor parsed as ≥ 24.12.0 and < 25; `private` true; `type` `module` | orchestrator |
| SC-024 (FR-063) | `tests/unit/source-scan.test.ts` | `SC-024 no process start in src` | no `child_process` / `worker_threads` import or require, with or without `node:`, in any `src/**/*.ts` | orchestrator |
| SC-014 "none skipped" (local cover of FR-086) | `tests/unit/source-scan.test.ts` | `no skipped, focused or todo test` | no `.skip(`, `.only(`, `.todo(`, `.skipIf(`, `.runIf(`, `{ skip:` or `{ todo:` in `tests/**/*.ts` and `contracts/project/*.test.mjs` (comments stripped by the same small stripper the word scan uses); own cases: `it.skip(` hits, `test('x', { skip: true }, ...)` hits, a comment `// it.skip(` does not. The own cases' texts are built from fragments (`'it.' + 'skip('`), the convention of `no-ai-no-network.mjs:13`, so the scan of this file does not find them | orchestrator |
| SC-025 (FR-091, FR-092) | closing check | `git status --porcelain=v1 --untracked-files=all` at G9 vs the build stage's starting record | only the starting lines plus the phase's own files | G9 |
| SC-026 (FR-020, FR-024, FR-046, FR-097) | `tests/unit/regenerate.test.ts` | `SC-026 one-segment regeneration` | after case 3: re-record `demo-file`, report, `s1`'s three; then, before `narration-track` is re-recorded, `status` reports `narration-track` stale with the reason `set execution-log changed` (FR-049's set form: `execution-log:s1` was re-recorded, so the set's fingerprint differs; its earlier inputs set voice-audio, part narration and part timeline are unchanged by case 3); `narration-track` and `assembly-config` record; after `subtitles` and `final-video` every entry current; `s2` entries' bytes in `project.json` unchanged; unkeyed replay records refused `E_KEY_REQUIRED` | orchestrator |
| SC-027 (FR-024, FR-026, FR-054, FR-098) | `tests/unit/forget.test.ts` | `SC-027 forget` | after case 7, `demo-file` and the report re-recorded: `assembly-config` refused `E_INPUT_NOT_CURRENT` naming `execution-log:s2 stale` (FR-046 order, R-2) and `final-video` refused naming `assembly-config stale`; after `forget` of the three `:s2` entries, `narration-track`, `subtitles`, `assembly-config`, `final-video` record in order; the three files' bytes unchanged on disk; `status` has no `:s2` line; the six refusals keep `project.json` byte-identical; the `EIO` rename fault leaves bytes and no `*.tmp`. After the three `forget`s and before `assembly-config` is re-recorded, `status` reports `assembly-config` stale with the reason `set execution-log changed` (FR-098: a forgotten member changes the set) | orchestrator |
| PD10 (FR-049 whole `changed` with no entry, FR-098) | `tests/unit/forget.test.ts` | `PD10 a forgotten whole input reads <kind> changed` | in the fixture (all current), `forget` `narration-track`: `subtitles` is stale with the reason `narration-track changed` and `assembly-config` with `narration-track changed` (its earlier inputs are current), `final-video` with `assembly-config stale`; `media/narration.wav` still on disk byte-identical | orchestrator |
| SC-028 (FR-024, FR-037, FR-100) | `tests/unit/record.test.ts` | `SC-028 replay gate` | each of the four report situations × three replay kinds refused `E_NOT_GATED` naming `validation-report`, bytes equal; with a current report each records and `gatedBy` equals the report hash; both problems at once name `demo-file` | orchestrator |
| SC-029 (FR-045, FR-050, FR-052, FR-101) | `tests/unit/not-recorded.test.ts` | `SC-029 not-recorded` | eight `not-recorded` lines in manifest order, no unkeyed line, summary count 8, exit 0; none when `demo.json` is missing, not JSON or without the members; `con` gives none; listing unchanged | orchestrator |
| SC-030 (FR-020, FR-024, FR-102) | `tests/unit/record.test.ts` | `SC-030 fixed path` | the six wrong paths (files on disk) refused `E_PATH_NOT_KIND_PATH` naming `media/segments/s1/screen-recording.mkv` (or the unkeyed / execution-log expected path); bytes equal | orchestrator |
| SC-031 (FR-028, FR-039, FR-103) | `tests/unit/record.test.ts` | `SC-031 plugin selection fixed` | `B.vst3` refused `E_MODULE_MISMATCH` naming both; `A.VST3` case records; another `bundleSha256` replaces the entry and stales `plugin-metadata` (reason `plugin-build changed`, FR-049's whole `changed` form), the report and every replay entry; `pluginModule` unchanged; `expectTypeOf<keyof ProjectManager>()` equals the seven members (no setter). Junction spelling (FR-103 "the same bundle in another spelling"): a second project initialised with `--module J/A.vst3`, `J` a junction to the directory holding `A.vst3` (both inside the test's temp root): `plugin.module` is the real path of `A.vst3`; a `plugin-build` file whose `module` is the junction path `J\A.vst3` records; one naming a path that does not exist, `<tmp>\gone\A.vst3`, is refused `E_MODULE_MISMATCH` (text fallback) | orchestrator |
| FR-024, FR-102, PD9 (record refusals the SCs do not reach); spec Edge case "Recording an artifact before its inputs" | `tests/unit/record.test.ts` | `record refusals` / `<case>` (`it.each`) | each case asserts the `ProjectError.code`, that the message names the subject in FR-049 wording (or the path / key), and that `project.json` is byte-identical before and after: (1) file missing: `demo-file` at `demo.json` that does not exist → `E_FILE_MISSING` naming `demo.json`; (2) input not recorded, in a fresh project: `plugin-metadata` before `plugin-build` → `E_INPUT_NOT_RECORDED`, message `plugin-build not recorded`; `validation-report` with `demo-file` and `plugin-build` recorded but no `plugin-metadata` → `E_INPUT_NOT_RECORDED`, `plugin-metadata not recorded`; (3) unkeyed kind with a key: `narration-track` key `x` → `E_KEY_FORBIDDEN`; (4) part unusable: with `demo-file` and a current report recorded, `screen-recording:s9` (path `media/segments/s9/screen-recording.mkv`, file on disk; `demo.json` has no `s9`) → `E_PART_UNUSABLE` naming `part segment-replay:s9 absent`; `demo.json` overwritten with non-JSON bytes and re-recorded as `demo-file` (it records, spec Edge cases), then `execution-log:s1` → `E_PART_UNUSABLE` naming `part segment-replay:s1 unreadable` | orchestrator |
| SC-032 (FR-046, FR-048, FR-099) | `tests/unit/rules-table.test.ts` | `SC-032 provisional metadata input` | `KIND_RULES.filter(r => r.narrowedBy === 'phase-6')` is exactly the three replay rows, each with a whole `plugin-metadata` input; case 4 of SC-005 stales them for both keys; the table is a DAG in `ARTIFACT_KINDS` order | orchestrator |

FR coverage outside the SC column: FR-006 (SC-011 runs the entry `npm run krate-demo` starts, read from the script by
`runCliChild`, and the FR-006 row checks the script); FR-013 (the usage-error row: no positional, no default location);
FR-012 (SC-018);
FR-029 (SC-001, SC-025); FR-030 to FR-032 (SC-016, the schema's closed objects in SC-003's fixtures); FR-036 (SC-005
case 5); FR-038 (SC-003 checks `recordedBy`, `formatVersion` 1 for `plugin-build`, `null` otherwise); FR-056, FR-064
(the plugin-name check); FR-070, FR-077 (`demo-ci.yml` steps, gate entries, SC-017); FR-078 (the check's roots, §3.12);
FR-079 (the check reads `tests/`); FR-088 (SC-019: `ci.yml` untouched); FR-091 (helpers, SC-025); FR-094 (PD5: no
digest of a checked-in fixture).

CI-only proof: SC-020 alone, by `demo-ci.yml` job `orchestrator-windows`. No `build-windows` or `test-windows` job of
`ci.yml` proves anything in this phase.

---

## 8. Build integration

- **package.json scripts:** §3.1. The orchestrator lane (`krate-demo-phase.js` `ORCH_LANE`) runs, from
  `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`,
  `npm run check:no-ai`, `npm run check:plugin-names`, each to a log under `F:/tmp/gate/`.
- **CMake:** no change. `KRATE_PRESENTATION_API` (root `CMakeLists.txt:145`) still gates the fixture plugin
  (:674-675); `apps/krate-demo/host` does not exist and Phase 5 adds its option. No target is added, so the fixture
  plugin's install settings are untouched.
- **CI:** `.github/workflows/demo-ci.yml` (§3.15). `ci.yml` unchanged; the fixture plugin's native legs stay there
  until Phase 5.
- **Commit gate:** §3.14; the mirror lint change §3.13.
- **clang-tidy, scan roots:** no C++ is added, so `tools/run-clang-tidy.ps1`, `tools/run-clang-tidy.sh`,
  `tools/affected-tests.js` (`SCAN_ROOTS` :48, already holding `apps/krate-demo/fixture-plugin` from Phase 3),
  `tools/tidy-changed-files.js` and `tools/header-consumers.js` are not touched (spec Non-goals, SC-019).
- **Gate lanes per group:** §1. No native lane, no plugin lane, no CPU lane.
- **Specs index:** `specs/INDEX.md` already lists `krate-demo-phase4` (:205) and `node tools/gen-specs-index.js
  --check` reports it up to date (measured this session); a new `plan.md` or `tasks.md` in the folder does not change
  the index entry.

---

## 9. Plugin-side changes

None. No file under `plugins/` changes, no `editor.uidesc`, no parameter, no state byte, no `process()`. The plugin
lints (editor baseline, state paths, audio-thread allocations, block-rate probe, option-menu popup) are unaffected and
are not part of this phase's lanes; the commit gate still runs them on every commit (`guard-ci-gates.js:57-70`). The
default look of no editor can change, so there is no screenshots lane.

---

## 10. Lanes that need the user

| Lane | SC | What the user does first | Script | Record |
|---|---|---|---|---|
| CI | SC-020 | Opens the roadmap-wide pull request into `main` (the main loop commits; only the user pushes and opens it) | The pull request runs `demo-ci.yml`; then the main loop runs `node specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id>` (§3.16) | `specs/krate-demo-phase4/evidence/records/ci.md`; `lanes.md` "Lane CI" status line; the compliance row stays `pending-ci` until the record exists |

No other lane: no plugin bundle is built, no pluginval, no screenshots, no recording, no authoring trial, no voice
files, no CPU lane.

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | Vitest transforms `.ts` with its own pipeline, Node strips types itself: code could pass the tests and fail at run time | `erasableSyntaxOnly` + `verbatimModuleSyntax` in `tsc` (PD1); SC-011 and SC-012 run the real entry through Node's own stripping |
| R2 | `fs.rename` over `project.json` fails transiently on Windows (indexer, antivirus) | PD12 bounded retry; the temp file is removed on final failure; SC-009 proves the immediate-failure path and the PD12 row proves the retry, the success after retries, the give-up after five and the cleanup |
| R15 | Two keys that differ only in letter case name one NTFS directory and overwrite each other's files | PD13: `E_KEY_COLLIDES` at record, the manifest reader refuses such a pair, `impliedKeys` keeps the first |
| R16 | A partial environment (a test helper, a sanitised parent) drops one of the three VST3 variables and the system-folder refusal silently skips that root | `systemVst3Roots` fails closed (`E_MODULE_ROOT_UNKNOWN`, §3.2.6); SC-012's fail-closed cases |
| R3 | A child environment with two spellings of one variable (`CommonProgramFiles` and `COMMONPROGRAMFILES`) reaches the real folder | `withEnv` removes every case variant before setting (`run-headless.mjs:134-141`); SC-012 asserts the message names the stub root |
| R4 | A test's recursive delete follows a junction | junctions are unlinked first and only point inside the test's temp root (§6) |
| R5 | The Presentation wire tests run on CI for the first time (no workflow ran them before, spec "Existing repo pieces") and meet a CI-only difference (CRLF checkout) | `lib/lock.mjs:33` normalises CRLF before hashing; they run locally on a `core.autocrlf=true` checkout already (1.6 s); a red is recorded in the CI record and fixed as a Phase 2/3 test defect |
| R6 | A deny-table name collides with a legitimate transitive package | exact names and explicit scopes only; the real-tree run in G6 and every orchestrator lane shows a collision at once; the table changes only with a reason line |
| R7 | The tokenizer misreads `/` (division versus regex) in TypeScript and blanks or keeps the wrong text | self-test cases for division next to a regex, strings holding `fetch(`, template literals; the real tree (`doc-requirements.mjs:281`) is a standing case |
| R8 | Ajv strict mode rejects a construct of the schema texts (`strictTypes` on `if` / `properties`, `strictRequired`) | G2 compiles both schemas first; the fallback forms are written beside them (`type: "object"` repeated inside `if`) |
| R9 | The widened mirror-lint regex reads a quoted string of the gate that is not a suite glob | it requires `*` and a `.test.js` / `.test.mjs` end inside single quotes; the gate holds no other such string (read this session) |
| R10 | `demo-ci.yml`'s wide filter (`plugins/**`, `tools/**`) adds work to many pull requests and commits | the job builds no C++; the node suites cost about 2 s in the commit gate (presentation suite 1.6 s, spec); `npm ci` on CI only |
| R11 | `@types/node` 24 and `vitest` 5 disagree on a type | `skipLibCheck`; the pin set is installed once in G1 and `npm run typecheck` proves it |
| R12 | SC-027's parenthetical names `screen-recording:s2` where FR-046's order names `execution-log:s2` | the test follows FR-024 / FR-046 (R-2); the spec text is corrected when the user rules |
| R13 | A later phase adds `enum` or a parameter property | `tsc` fails with TS1294 (PD1); no lint suppression may cover it |
| R14 | The v0-remnant scan (`v0-remnants.mjs:18`, :24) reads every new file under `apps/krate-demo` and `tools/` | no fixture holds a 32-hex run (repeated digits); SC-018 runs the scan on the final tree |

---

## 12. ODR and name record

TypeScript names live in their own package, outside the C++ ODR domain. Searched this session with
`grep -rlw --exclude-dir=node_modules --exclude-dir=target --exclude-dir=dist <name> apps`: `ProjectManager`,
`MetadataProvider`, `DemoFileValidator`, `ExecutionEngine`, `PresentationAdapter`, `CaptureController`,
`NarrationImporter`, `VideoCompositor`, `AuthoringPackExporter`, `ProjectError`: no file. `HostAdapter`: one file,
`apps/krate-demo/fixture-plugin/tests/fixture_transport_checks_test.cpp:47` (`using HostAdapter =
Presentation::PresentationHostAdapter;`, a C++ alias local to one test TU): no clash with a TypeScript interface. No
`tools/` file has "demo", "no-ai" or "plugin-name" in its name (spec DS7).

---

## 13. Decisions needed

**Ruled 2026-12-17 by the user: R-1 to R-5 each as recommended** (spec Clarifications, "Session 2026-12-17 (plan rulings)"; FR-022, FR-024, FR-082 and SC-027 carry them). The task list's substitution for a VST3 variable Windows re-creates in a child process (T018) is accepted too.

| # | Decision | Recommendation (the plan is written to it) | Alternatives |
|---|---|---|---|
| R-1 | Recording an artifact whose part input is `absent` (its segment or narration segment is not in `demo.json`) or `unreadable` (`demo.json` not JSON) | Refuse, `E_PART_UNUSABLE`, naming `part <name> absent|unreadable` (PD9): FR-024 refuses an input that is not usable, and a recording "of segment s9" that the file does not have cannot be current in any meaningful sense | Allow it with the fingerprint `absent` / `unreadable` recorded; the entry would then be `current` while the part stays absent, and the schema's `fingerprint` would need the two words |
| R-2 | SC-027 says `assembly-config` is refused naming `screen-recording:s2 stale`, but its FR-046 inputs put `set execution-log` before `set screen-recording`, so FR-024 / FR-049 name `execution-log:s2 stale` | Follow the FRs: the test asserts `execution-log:s2 stale`; the SC-027 text is corrected to "naming an `:s2` replay entry (`execution-log:s2`, first in FR-046 order)" | Reorder the `assembly-config` row (a spec change of FR-046 and SC-004's expectations) |
| R-3 | Whether a stub judges its arguments | A stub accepts any arguments and exits 3 without reading them (PD7); FR-062's unknown-option rule applies to the top level, `init` and `status` | Stubs reject every option (exit 2) and take at most one positional; the phase that implements each then widens it |
| R-4 | Keys of one kind that differ only in letter case (`S1`, `s1`): FR-019 accepts both and FR-022's uniqueness is textual, but on NTFS they are one directory | Refuse the second, `E_KEY_COLLIDES` (PD13), and add "no two entries of one kind whose keys differ only in letter case" to FR-022 (and the refusal to FR-024's list) as a spec correction | Make FR-019 lower-case only (a grammar change Phase 7's ID grammar would then have to follow) |
| R-5 | FR-017 requires the refusal to name the matched system VST3 root "as resolved from the environment", FR-082 forbids echoing environment variables, and the spec does not say which wins | The FR-017 root (for `LOCALAPPDATA`, `CommonProgramFiles`, `CommonProgramFiles(x86)` only) is the one stated exception (§3.8, §3.9); FR-082 is corrected to say so, so Phase 9's recorder password variable rests on a written rule, not an unstated one | Name only the variable, never the resolved root (a spec change of FR-017 and SC-012, which then cannot prove which root the child read) |

---

## Review notes

- The spec's line citations were re-checked against the files this session: `lint-gate-mirrors-ci.js:73`, :96-129
  (17 cases); `guard-ci-gates.js:39-104`, :112-119; `manager-ci.yml:40-49`, :261-282; `launch-env.mjs:169-178`;
  `run-headless.mjs:397-430`; `v0-remnants.mjs:18`, :24, :40-44; `.gitignore:93`; `ci.yml:476-483` (the pin is at
  :483); hosting.md Q12 :199-203. HEAD moved from `e347c44b` to `06360ab7` with docs only.
- Measured this session: Node type stripping and `erasableSyntaxOnly` (PD1); Ajv 8.20.0 ESM import, strict-mode
  `format` refusal, URN `$id` rule, error shapes `["additionalProperties","",{additionalProperty:"z"}]` and
  `["enum","/k",...]` (PD2); `util.parseArgs` error codes (§3.8); `lint-gate-mirrors-ci.js --self-test` = 17 cases;
  `gen-specs-index.js --check` up to date.
- Review round 2 (2026-12-17), every issue applied, none rejected; the adaptations:
  - PD10 case: the suggested "forget `validation-report`, then a dependent reports `validation-report changed`"
    cannot happen: no rules-table row takes `validation-report` as an input (it is only `gatedBy`, §3.2.1), so nothing
    reads it as a whole input. The case uses `narration-track` instead (a whole input of `subtitles`,
    `assembly-config` and `final-video`), and PD10's own example, which named `validation-report`, is corrected.
  - FR-086 counts: the count checks are folded into steps 6 to 8 (each still prints exactly one annotation) rather
    than added as a tenth "required tests ran" step, because FR-086 and SC-020 fix the nine titles. The commit gate's
    shared `NODE_SUITES` runner is not changed (it serves every workflow's suites); the orchestrator lane covers the
    gap with the glob and skip scans (§3.15). Measured: `node --test` with no matching file exits 0 with `# tests 0`,
    and a `{ skip: true }` case exits 0 with `# skipped 1` (Node v24.23.0).
  - FR-040 array bound: dropped (the spec bounds members, depth and size only); not raised as a spec change.
  - The case-collision fix (PD13) and the FR-017/FR-082 exception are recorded as decisions R-4 and R-5 because each
    corrects spec text (FR-022/FR-024, FR-082); the plan is written to both recommendations.
  - PD12's retry cases use the real 50 ms waits (at most 200 ms a case), so no delay seam was added.
