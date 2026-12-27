# Krate Demo Phase 24: Graphical Project Editor and Partial Regeneration. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-27. **Base:** `feat/krate-demo` at `8a191dce9`, with the uncommitted review of the spec.
**Spec:** `specs/krate-demo-phase24/spec.md` (DS1 to DS13, FR-001 to FR-066, SC-001 to SC-026). Plan decisions are PD1 to PD30, listed in section 13.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call. A design that adds one is a defect.

**Built last,** after Phases 25, 22, 23, 19, 20 and 26 (DS11). Every `file:line` below was read at the base. The build finds code by name.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`. `EV/` is `specs/krate-demo-phase24/evidence/`.
"Core" is the spec's "receiving code". "Page" is what the window shows.

| # | Spec text | What was found | Consequence |
|---|---|---|---|
| C1 | FR-066: the later phases' commands are found at the start | Their plans already name them: `import-input` with `--id`, `--description`, `--replace` (P20), `catalog-diff` with `--demo`, `export --preset`, `export-pack --changes-from` (P22), `check` with `--against` (P26). P19, P23 and P25 add none | Section 3.5 gives each a planned place. Step 0 checks them against the tree |
| C2 | DS3, FR-044: the command notices that its connection is gone | Measured: an ordinary child process on Windows is ended together with its parent, at once and without a `disconnect` event. A child started with `detached: true` lives on, gets `disconnect`, and then an `EPIPE` error on its output, which ends Node.js when nobody listens | The command process is started detached and ignores output errors (PD6) |
| C3 | FR-024: the rest of the text is kept, line breaks included | Measured in Chromium 156: a `<textarea>` turns CR LF into LF | The text view sends the changed range, not the whole text. The core maps the range to the file's own line breaks (3.2) |
| C4 | jsdom for the page tests | Measured: in Vitest's `jsdom` environment the application's modules do not load (`fileURLToPath`: "The URL must be of scheme file", from `src/authoring/examples.ts:17`), because the environment replaces `URL` | The page tests run in the `node` environment and make a `JSDOM` object. The page takes its `document` as an argument (PD13) |
| C5 | FR-040: the facts of `lockHeldLine` | Its `command` takes six command names (`src/engine/jobs.ts:184`), and its line starts with "krate-demo `<command>`:" | The core writes its own line from the same `LockState` facts. `lockHeldLine` stays as it is |
| C6 | SC-012: "paths outside the open project are refused, one case each" | No message needs a path: the core opens the system dialog itself (PD8) | The cases show that a message with an added path member is refused, that `open-video` knows only two words, and that a narration ID that is no safe file name is refused (3.8) |
| C7 | FR-033: suggestions come from the snapshot | P20's `play_input` has `inputId`, whose names come from the project's own `inputs/`, and its schema does not use `catalogId` | The rule that finds ID members is wider (3.4); its list is read by P20's own reader |
| C8 | FR-034: moving uses the outline's durations | The outline holds only segments that resolved (`src/validator/report.ts:79`) | While a segment has no duration there, or two have one ID, moving is refused with the reason (PD11) |
| C9 | FR-045: no separate window during a `run` | Lists of a `<select>` or `<datalist>` and the hint of a `title` attribute are drawn by the browser outside the page's own area. Whether they would lie above the plugin window was not measured | The page uses none of them. Its lists are elements of the page (PD12) |
| C10 | SC-019: judged and listed programs | The capture asks Windows through `powershell.exe` (`src/capture/win32-query.ts:21`), and a video player can become a child of the editor | Judged by path: the editor's `electron.exe`, and the `node.exe` that started it. Everything else in the tree is listed (section 10) |

---

## 1. Summary

`apps/krate-demo/editor/` is a small desktop application on **Electron 45.8.2**. It has three parts, all TypeScript:

1. **The core** (`editor/src/core/`): plain Node.js code without Electron. It holds the open project, the working text, the settings and the one running command. It checks each message of
   the page and decides everything. It reaches the window only through an interface with seven functions.
2. **The command process** (`editor/src/command/`): one Node.js process per command, which calls the application's `runCli`.
3. **The page** (`editor/src/page/`): plain HTML, CSS and DOM code. No framework. It shows the core's state and sends messages.

A thin layer (`editor/src/window/`) connects the core with Electron.

The application itself changes in a few small places (8.6): some private functions become exports, the ESLint ignore list and one script get an entry, `GUIDE.md` gets a section, and `krate-demo-editor.cmd` is new.
No C++, no CMake, no plugin, no host method, no `FORMAT.md` text, no demo-file or manifest schema changes. One schema is new: the editor's settings.

### 1.1 The stack: Electron (DS1, PD1)

| Point | Electron 45.8.2 | Tauri 2 (`@tauri-apps/cli` 2.13.1) |
|---|---|---|
| Who starts the Node.js process that runs commands | The core is Node.js code and uses `child_process.spawn`, with its message channel | Rust starts it (`tauri-plugin-shell`), and the messages go over its text streams. The validator is TypeScript, so a second Node.js process has to stay open for "validation on every edit" |
| What "Build once" needs | `npm ci`, one download of about 159 MB (358 MB unpacked), a page build of about 2 s | Rust, a compiler run of minutes, `npm ci`, and a bundled page |
| First start without network requests | **Measured:** a first start with an empty profile, hidden window, 112 samples in 24 s: 0 TCP and 0 UDP endpoints in its 4 processes | The page runs in `msedgewebview2.exe`, which SC-019 cannot judge |
| What the no-AI check has to learn | JavaScript rules for a few names of one package | The same, and Cargo files, Rust sources and their denied packages |
| A window that can be tested without appearing | The core has no Electron in it. `show: false` starts the real page hidden (**tried**) | WebDriver needs a real window. The Rust layer needs tests of its own |

Two more reasons: the messages are defined once, in one language, so `editor-messages.schema.json` is not needed; and Electron runs the application's `.ts` files directly
(**tried:** `runCli(['--version'])` inside Electron's main process returned 0). Nothing is bundled. That matters, because many modules read their schema files with
`new URL('../../contracts/...', import.meta.url)`, which a bundle would break. The price is the size of the download.

### 1.2 What was checked for this plan

- **Read:** the spec, the roadmap's section, the files cited here, the plans of Phases 16, 19, 20, 22, 23, 25 and 26 (the last six by search and in parts), and Electron's documents at tag `v45.8.2`, cited in section 5.
- **Run with real Electron 45.8.2** in a scratch folder, window hidden: the first start above; the lists of keys under `HKCU\Software` and `HKCU\Software\Classes` were the same before and after; the page had
  neither `require` nor `process`; a `fetch` in it failed; the reply channel worked and named `app://editor/index.html` as its sender; with `require-trusted-types-for 'script'` an assignment to
  `innerHTML` threw a `TypeError`; a top-level `await app.whenReady()` in the entry module never ended.
- **Run with real child processes:** C2. A message sent directly after `spawn`, before the child had loaded, was delivered. After the parent was killed, a detached child finished a cleanup of 1.5 s and ended its own child.
- **Run in plain Node.js 24.23.0, on a real clock:** the real `run` command with `fakeEngineHost` and `scriptedCapture`. Two segments of 4 s take 11.7 s. A stop delivered with `setImmediate` when the handler is
  registered: exit 5, lock gone, host ended, "all notes off" received. A stop after 3 s: exit 5 after 3.1 s. A pause sent at once and `continue` after 1.5 s: exit 0. So SC-010 can be built as DS13 says.
- **Run in Vitest 5.1.2 from another package:** `tests/helpers/workflow-chain.ts` went through `init` to `status` without a change. C4 comes from the same trial.
- **Run with `tsc` 6.0.3:** a page project with `rewriteRelativeImportExtensions` emits browser modules with `.js` names; Electron's types compile without the browser's types in `lib`.
- **Run with `tsc` 6.0.3 for the layout of 3.1:** `shared/` with types of its own, a page module that imports only `shared/`, and a core module that gives the application's `ValidationReport`, `StatusLine` and readiness segments to those types
  without a cast. Both projects of 8.1 ended with 0. (With an application type imported in `shared/`, the page project fails: the file lies outside `rootDir` and needs Node.js types.)
- **Read for the error handling:** Electron opens a system dialog on an uncaught exception of the main process, unless the application has a listener of its own (`lib/browser/init.ts` at `v45.8.2`).
- **Not run:** the window with exactly the scheme privileges and the WebRTC setting of 3.10, any test, build or lint of the repository, a recording, a visible window, a second start against the single-instance lock, the system dialogs, the clipboard.

---

## 2. Architecture

```
 krate-demo-editor.cmd --> node editor/start.mjs        checks what "Build once" made, relays output, waits
                              |  spawn, detached
                              v
 electron.exe (main process, one thread)                                  renderer process (sandboxed)
 +-----------------------------------------------------------+            +---------------------------------------+
 | window/main.ts, window/shell.ts     (Electron only here)  |  app://    | page/index.html, style.css, page.ts   |
 |        | WindowPort (7 functions)                         |<---------->| views, lists, fields                  |
 |        v                                                  |  invoke /  | shows EditorState, sends requests     |
 | core/editor.ts                                            |  update    +---------------------------------------+
 |   working-text   form-model   segment-table   settings    |                 ^ window/preload.cjs: 2 functions
 |        |              |             |                     |
 |   validateDemo   demo-file.schema   openProject().status(), readiness, readLockState
 +--------|--------------------------------------------------+   (application code, imported as .ts)
          | StartCommand: spawn(node, [entry, ...argv], detached, IPC)
          v
 node.exe  command/entry.ts --> command-process.ts --> runCli(argv, io)      one process per command
                                                          |
                                                          v   as today
                                         krate_demo_host.exe, ffmpeg.exe, ffprobe.exe, powershell.exe
```

**Threads.** There is no native code. The core runs on the main thread of Electron's main process. `validateDemo` runs there too, once per edit: 6 ms for the accepted file, at most 92 ms for
0.92 MB (DS6). Hashing the project (`status`) is asynchronous. Each command has a process of its own. The threads of the host are untouched.

**Who may write what**

| File | Writer |
|---|---|
| `demo.json`, `run-configuration.json`, `render-configuration.json` | the core, through one function (3.3) that reads the lock first |
| `editor-settings.json` in the settings folder | the core |
| one new folder below `%TEMP%` per voice import | the core, which also deletes it by its full name |
| everything else in the project, the pack folder, the script folder | the commands |

---

## 3. Modules

All of them follow the application's settings: erasable TypeScript, `.ts` import names, strict.

### 3.1 What both sides share: `editor/src/shared/`

**The folder stands alone** (PD28). `shared/` imports nothing from outside `shared/`, and `page/` imports only from `page/` and `shared/`; `sources.test.ts` checks both. So the page project (8.1) never sees a file of the application or of the core.
It has four modules:

| Module | Content |
|---|---|
| `messages.ts` | the one definition of what the page and the core say to each other |
| `views.ts` | every type that the page sees, written out here: the report, the states, the segment table (3.7), the form model and `formOf` (3.4), the parsed demo file, the configuration texts, and the closed lists of names below |
| `edits.ts` | `DemoEdit` (3.2) |
| `json-text.ts` | the positions in a JSON text (3.2), which both sides use |

The core fills these types with the application's values by plain assignment, without a cast. So `tsconfig.json`, which has the application's files and the Node.js types, proves that they fit, and a new `StatusState` or `SegmentFitResult` of the application does not
compile until `views.ts` has it (**tried**, 1.2).

```ts
// messages.ts
export type KeptChoice = 'new-project' | 'module' | 'host' | 'sidecar' | 'pack-folder' | 'script-folder' | 'voice-folder' | 'voice-file';
export type Choice = KeptChoice | 'project' | 'demo-file' | 'run-configuration' | 'render-configuration';
export type Copyable = 'report' | 'output';
export type RunPlan = { readonly kind: 'all' } | { readonly kind: 'resume' } | { readonly kind: 'trial'; readonly segmentIds: readonly string[] }
  | { readonly kind: 'segments'; readonly segmentIds: readonly string[] };

export type EditorRequest =
  | { readonly op: 'hello' } | { readonly op: 'close' }
  | { readonly op: 'choose'; readonly what: Choice; readonly narrationId?: string }     // opens the system dialog; narrationId with 'voice-file' and only there
  | { readonly op: 'open-known-project'; readonly index: number }
  | { readonly op: 'command'; readonly name: 'init' | 'metadata' | 'export-pack' | 'validate' | 'status' | 'narration-script' | 'preview' | 'export' }
  | { readonly op: 'run'; readonly plan: RunPlan }
  | { readonly op: 'import-voice'; readonly confirmText: readonly string[] }
  | { readonly op: 're-record'; readonly segmentId: string } | { readonly op: 're-record-all' } | { readonly op: 're-assemble' }
  | { readonly op: 'remove-old-recordings' }
  | { readonly op: 're-import-voice'; readonly narrationId: string; readonly confirmText: boolean }
  | { readonly op: 'pause' } | { readonly op: 'continue' } | { readonly op: 'stop' }
  | { readonly op: 'edit'; readonly revision: number; readonly edit: DemoEdit } | { readonly op: 'undo' } | { readonly op: 'redo' } | { readonly op: 'save' }
  | { readonly op: 'save-configuration'; readonly which: 'run' | 'render'; readonly text: string }
  | { readonly op: 'copy'; readonly what: Copyable } | { readonly op: 'open-video'; readonly which: 'preview' | 'final' }
  | { readonly op: 'answer'; readonly question: number; readonly answer: string };

export type Reply = { readonly ok: true } | { readonly ok: false; readonly reason: string };
/** Null for an unknown `op`, a member that is not in the table, a missing one, or one of the wrong type. */
export function parseRequest(value: unknown): EditorRequest | null;
```

- **No message has a path** (PD8). `choose` makes the core open the system dialog. What happens with the answer is fixed per choice (PD27):

| Choice | Dialog | Questions, after the dialog and before the step | What `choose` does with the answer |
|---|---|---|---|
| `project` | folder | `unsaved`, when there are unsaved changes | opens the project there (FR-014), also one that is not in the known list, and puts it first in that list |
| `demo-file` | file, `.json` | `unsaved`; then `replace-file`, when `demo.json` exists | copies the chosen bytes to `demo.json`, reads them, runs `validate` (FR-020) |
| `run-configuration`, `render-configuration` | file, `.json` | `replace-file`, when the file exists (PD30) | copies the chosen bytes to the project's file and shows what the application's reader says (FR-015) |
| `new-project` | folder, a new name allowed | none | kept in memory. `command init` uses it together with `module`: it asks `unsaved` when the open project has unsaved changes, runs `init`, and opens the new project when the exit code is 0 |
| `module`, `pack-folder`, `script-folder`, `voice-folder` | folder | none | kept in memory for `init`, `export-pack`, `narration-script`, `import-voice` |
| `host`, `sidecar` | file | none | kept and written to the settings, the sidecar with its project; for `metadata` and `run` |
| `voice-file` | file, the extensions of `INPUT_FORMATS` (`src/narration/constants.ts:21`) | none | kept in memory under its narration ID; `re-import-voice` for this ID uses it |

  A cancelled dialog and the answer "cancel" change nothing. "Discard" takes effect only together with the step, so a dialog that is cancelled later cannot cost the text. A `command` or `re-import-voice` whose choice is missing is refused with the name of what to choose.
- `parseRequest` is a table from `op` to a closed list of members with one check each. The commands of later phases add their rows here (3.5).
- There is no version member: both sides come from one checkout and start together (spec, "Contracts").

```ts
export interface ChosenPath { readonly path: string; readonly missing: boolean }
export interface EditorState {
  readonly project: { readonly folder: string; readonly name: string; readonly module: string } | null;
  readonly knownProjects: readonly { readonly folder: string; readonly missing: boolean }[];
  readonly chosen: Readonly<Partial<Record<Exclude<KeptChoice, 'voice-file'>, ChosenPath>>>;
  readonly chosenVoices: readonly (ChosenPath & { readonly narrationId: string })[];                    // at most one per narration ID
  readonly demo: { readonly revision: number; readonly text: string; readonly dirty: boolean; readonly canUndo: boolean; readonly canRedo: boolean;
    readonly parsed: ParsedDemo | null; readonly formsLocked: string | null } | null;
  readonly report: { readonly revision: number; readonly report: ReportView; readonly text: string } | { readonly revision: number; readonly message: string } | null;
  readonly segments: SegmentTable | null;                               // 3.7; null only without an open project or when its states cannot be read
  readonly suggestions: Readonly<Record<CatalogList, readonly { readonly id: string; readonly name: string }[]>> | null;
  readonly forms: FormModel;                                            // 3.4; sent once
  readonly configurations: { readonly run: ConfigurationView; readonly render: ConfigurationView } | null;
  readonly command: { readonly name: string; readonly argv: readonly string[]; readonly output: string; readonly running: boolean;
    readonly stoppable: boolean; readonly pausable: boolean; readonly exitCode: number | null; readonly meaning: string | null } | null;
  readonly locks: Readonly<Record<ActionId, string | null>>;            // why an action is locked; null when it is free
  readonly question: Question | null;
  readonly notice: string | null;
}
export type Question = { readonly id: number; readonly kind: QuestionKind;
  readonly text: readonly string[]; readonly answers: readonly { readonly id: string; readonly label: string }[] };

/** The top-level members that changed. Two members exist only here: new output of the running command, and the window's wish to close. */
export type EditorUpdate = Partial<EditorState> & { readonly outputAdded?: string; readonly closeWanted?: true };
```

- `command.output` is sent in full only by `hello` and at a command's start and end. While a command runs, each new piece goes out at once as `outputAdded`, and the page adds it to what it has. So a long run does not send the same text again and again.
- `closeWanted` is sent when the window is asked to close. The page answers with its last text edit and `close` (3.10).

```ts
// views.ts, beside the types of 3.4 and 3.7
export const VIEW_IDS = ['plugin', 'author', 'demo-file', 'run', 'voice', 'video', 'segments'] as const;       export type ViewId = (typeof VIEW_IDS)[number];
export const ACTION_IDS = [/* one name per action: 'create-project', 'read-plugin-data', ..., 'pause', 'continue', 'stop' */] as const;   export type ActionId = (typeof ACTION_IDS)[number];
export const QUESTION_KINDS = ['start-run', 'replace-file', 'unsaved', 'command-running', 'changed-outside'] as const;   export type QuestionKind = (typeof QUESTION_KINDS)[number];
export const CONTROL_NAMES = [...ACTION_IDS, /* 'view-tab', 'field', 'suggestion', 'finding', 'answer', 'text-view', 'segment-box', 'next-part' */] as const;   // every kind of control (3.9)

/** A demo file as the forms and the table read it, tolerantly: a member that is missing or of another type is null. The indices are those of the text. */
export interface ParsedDemo { readonly title: string | null; readonly targetDurationMs: number | null; readonly segments: readonly ParsedSegment[];
  readonly narration: readonly ParsedNarration[]; readonly shotSegmentIds: readonly (string | null)[] }
export interface ParsedSegment { readonly id: string | null; readonly title: string | null; readonly purpose: string | null; readonly startTimeMs: number | null; readonly actions: readonly unknown[] }
export interface ParsedNarration { readonly id: string | null; readonly demoSegmentId: string | null; readonly text: string | null; readonly deliveryNotes: string | null }

export interface FindingView { readonly ruleId: string; readonly severity: 'error' | 'warning' | 'review'; readonly path: string; readonly fixHint: string; readonly message: string }
export interface ReportView { readonly valid: boolean; readonly omittedFindings: number; readonly findings: readonly FindingView[];
  readonly outline: readonly { readonly id: string; readonly title: string; readonly purpose: string; readonly startTimeMs: number; readonly durationMs: number }[];
  readonly reviewItems: readonly (FindingView & { readonly narrationId: string; readonly reason?: string })[] }
export interface ConfigurationView { readonly text: string | null; readonly ok: boolean; readonly message: string }
```

`editor/src/core/parsed-demo.ts` has `parseDemoText(text: string): ParsedDemo | null`: null for a text that is no JSON or has no segment list (FR-023). It is a type of the editor's own and not `DemoFile` (`src/validator/types.ts`), because a working text may break the schema at any time.

### 3.2 The working text: `editor/src/shared/json-text.ts`, `edits.ts`, `editor/src/core/working-text.ts`

```ts
// shared/json-text.ts: where each member of a valid JSON text lies. About 120 lines, no package (PD10).
export interface JsonNode { readonly kind: 'object' | 'array' | 'value'; readonly start: number; readonly end: number;
  readonly members?: readonly { readonly name: string; readonly nameStart: number; readonly value: JsonNode }[]; readonly items?: readonly JsonNode[] }
export function parseJsonText(text: string): JsonNode;                    // only for a text that JSON.parse accepted
export function nodeAt(root: JsonNode, pointer: string): JsonNode | null;
export function nearestNodeAt(root: JsonNode, pointer: string): { readonly node: JsonNode; readonly pointer: string };   // FR-026: the nearest existing member

// shared/edits.ts
export type DemoEdit =
  | { readonly kind: 'set'; readonly pointer: string; readonly json: string }             // `json` is the JSON text of the value, so `0.50` stays `0.50`
  | { readonly kind: 'remove'; readonly pointer: string }                                 // a member or an item
  | { readonly kind: 'insert-item'; readonly array: string; readonly index: number; readonly json: string }
  | { readonly kind: 'move-item'; readonly array: string; readonly from: number; readonly to: number }
  | { readonly kind: 'remove-segment'; readonly index: number }
  | { readonly kind: 'move-segment'; readonly from: number; readonly to: number }
  | { readonly kind: 'text'; readonly start: number; readonly end: number; readonly insert: string };   // positions in the text with LF line breaks

// core/working-text.ts
export interface Splice { readonly start: number; readonly removed: string; readonly inserted: string }
export class WorkingText {
  static open(bytes: Uint8Array): WorkingText;
  get text(): string; get revision(): number; get dirty(): boolean; get canUndo(): boolean; get canRedo(): boolean;
  bytes(): Uint8Array;                                      // the opened bytes while nothing has changed
  apply(edit: DemoEdit, facts: SegmentFacts): { readonly ok: true } | { readonly ok: false; readonly reason: string };
  undo(): boolean; redo(): boolean; saved(bytes: Uint8Array): void;      // the bytes that were written; an edit may have come since
}
export type SegmentFacts = { readonly durations: ReadonlyMap<string, number> };           // segment ID to ms, from the outline of the report for exactly this text (3.3)
```

- **`set`** replaces the characters of the value. When the member does not exist, it is added after the last member of its object with that member's own spacing (line break, indentation, space after the colon). In an
  empty object it is written without spacing.
- **`remove`** takes the member with one separator: from the end of the one before it, or up to the start of the next one when it was the first.
- **`move-item`** exchanges only the texts of the items. The separators stay where they are.
- **`text`:** the page finds the changed range (common start and end of the old and new value) in LF form. The core maps both ends to its own text. Line breaks inside the inserted text take the form that the file uses
  most; every character outside the range is kept (C3).
- **What a form may touch.** `set` and `remove` are refused outside this list: `/title`, `/targetDurationMs`, `/segments/<n>/{title,purpose,startTimeMs}`, anything below
  `/segments/<n>/actions/<m>`, `/narration/<n>/{text,deliveryNotes}`. The array edits work on `/segments/<n>/actions` and on arrays below an action. So `schemaVersion` and every reference are out of a form's reach.
- **Undo** keeps a list of edits, each a list of splices, for both views. `remove-segment` and `move-segment` are one entry with several splices. Undo applies the opposite splices, so the text comes back character for
  character. A save keeps the list. Reading another version of the file clears it.
- `dirty` compares the bytes with the last bytes read or written, so an undone change is no change.
- **Not UTF-8:** the text is shown with replacement characters, the validator's finding is shown, and saving says first that the file will be written as UTF-8. A byte order mark is kept as a character of the text.
- **The pause while typing.** The page sends a `text` edit 250 ms after the last key and before every other message. One such edit is one undo step.
- **Order of messages.** `handle` applies an `edit` before its first `await`, so messages take effect in the order they were sent. An `edit` names the revision it was made for, and the core refuses one for another revision. The page sends one message at a time: the next one waits for the
  `Reply` and takes the revision that is then shown. A waiting message with a position in it is dropped when the edit before it added, moved or removed an item.

**`editor/src/core/segment-edits.ts`** (FR-034):

```ts
export function removeSegment(text: string, root: JsonNode, demo: ParsedDemo, index: number): readonly Splice[];
export function moveSegment(text: string, root: JsonNode, demo: ParsedDemo, from: number, to: number, durations: ReadonlyMap<string, number>):
  | { readonly ok: true; readonly splices: readonly Splice[] } | { readonly ok: false; readonly reason: string };
```

- **Removing** also removes each `narration[]` entry with this `demoSegmentId` and each `shots[]` entry with this `segmentId`. When another segment has the same ID, these stay.
- **Moving** exchanges the segment texts and then sets start times. The first position keeps the first start time. After position k comes the same pause as before the move (the old start at k + 1 minus the old end at k,
  at least 0). So the total length stays, nothing overlaps, and a start time that does not change is not touched.

### 3.3 Validating, saving, changes from outside: `editor/src/core/validation.ts`, `project-files.ts`

```ts
export type Inputs = { readonly ok: true; readonly context: ValidationContext } | { readonly ok: false; readonly message: string };
export async function loadInputs(pm: ProjectManager, status: StatusReport): Promise<Inputs>;      // never rejects

/** The only function of the editor that writes into a project. */
export async function writeProjectFile(projectDir: string, name: 'demo.json' | 'run-configuration.json' | 'render-configuration.json', bytes: Uint8Array,
  expected?: { readonly sha256: string | null }): Promise<{ readonly ok: true } | { readonly ok: false; readonly why: 'locked' | 'changed-outside' | 'failed'; readonly text: string }>;
```

- **Order in `writeProjectFile`:** `readLockState` (`src/engine/jobs.ts:161`); `live` or `unreadable` refuses with the lock's path, run and process ID. Then the file's hash is compared with `expected`. Then
  `writeFileAtomic` (`src/project/manifest.ts:290`) writes a temporary file and renames it.
- **After an edit** the core raises the revision, sends the text, and validates in the next turn of the event loop (`setImmediate`). When another edit has come, that turn does nothing. The report carries its revision, and the page
  shows a report only when the revision is the one it shows.
- **Whoever uses the report asks `currentReport()`**, which validates at once when the report is older than the text. `copy report` and `move-segment` do so before their first `await`. So an edit and "Copy report" sent directly after each other give the text for the new bytes, and a move
  after a changed `wait` uses the new duration. When there is only a message (inputs missing or not current), `copy report` leaves the clipboard alone and answers with that message, and `move-segment` is refused as in 3.2.
- **Inputs** are loaded when the states are read (3.7), with the status report that was just made, so the project is hashed once.
- **The application's part.** `readInputs` (`src/cli/validation-inputs.ts:112`) is split. The new exports are `assertCurrentInputs(status)`, the pure part of `requireCurrentInputs` (:48), and
  `contextOf(pm, runConfiguration)`, everything but the demo file. `runConfigurationOf` (`src/cli/validate.ts:26`) moves beside them. P22 plans to move the last two itself; then only the first is left to do.
  Commands keep their texts, codes and order.
- **Opening a demo file** is `choose` with `demo-file` (3.1). The chosen file is read once; the core writes those bytes with `writeProjectFile`, takes them as the new working text and runs `validate`.
- **Saving without a change** (`dirty` is false) writes nothing and starts nothing; the `Reply` is `ok` (FR-028). The page locks "Save" then.
- **Outside changes** (FR-030): on focus, after a command and before a save, the core compares the bytes of `demo.json` with the last known ones. Unchanged working text: read the new file, run `validate`. Changed working text:
  the question `changed-outside` ("keep my changes", "take the file from the disk"). "Keep" remembers the disk's hash as the expected one, and the next save replaces it. While a command runs this waits for its end.

### 3.4 Forms: `editor/src/shared/views.ts`, `editor/src/core/form-model.ts`, `catalog-fields.ts`

```ts
// shared/views.ts
export type Shape =
  | { readonly kind: 'text' } | { readonly kind: 'id'; readonly list: CatalogList } | { readonly kind: 'number'; readonly integer: boolean }
  | { readonly kind: 'yes-no' } | { readonly kind: 'one-of'; readonly values: readonly string[] }
  | { readonly kind: 'object'; readonly fields: readonly Field[] } | { readonly kind: 'list'; readonly item: Shape } | { readonly kind: 'json' };
export interface Field { readonly name: string; readonly required: boolean; readonly shape: Shape }
export interface ActionForm { readonly label: string; readonly constants: Readonly<Record<string, string>>; readonly fields: readonly Field[] }
export interface FormModel { readonly actions: readonly ActionForm[] }
export function formOf(model: FormModel, action: unknown): ActionForm | null;                     // the page calls it
export type CatalogList = 'parameters' | 'presets' | 'pages' | 'patterns' | 'elements';           // and 'inputs' when Phase 20 is there

// core/
/** Reads `$defs.action` of the schema. Follows `$ref`, also into the common presentation schema, and flattens `oneOf`. */
export function buildFormModel(schema: unknown, common: unknown): FormModel;
/** `<definition>.<member>` of the demo-file schema to the list its names come from (FR-033). */
export const CATALOG_FIELDS: Readonly<Record<string, CatalogList>>;
export function catalogMembers(schema: unknown): readonly string[];                               // what the map must hold
```

- The schema is read from `contracts/demo-file/demo-file.schema.json` at the start. Today it has eight branches in `$defs.action`; `midi` and `presentation` have branches of their own. One form per value of `type`, and of `action`
  where there is one: 22 forms, the entries of `ACTION_KINDS` (`src/validator/types.ts`).
- A schema shape that the table does not know becomes `json`: one field with the member's JSON text. So a member of a later version has a field without new code.
- A **new action** holds only the constants of its form, for example `{ "type": "midi", "action": "play_note" }`. The missing members are the validator's findings, and the form shows each with its message.
- A **number field** with a text that is no number shows a sentence and sends nothing, because the file could not hold it. ID and text fields accept anything.
- **ID members** are found mechanically: a text member of an action whose `$ref` ends at `elementId` of the common schema, or whose name ends with `Id`. The second half finds P20's `inputId` (C7). Today's map:
  `setParameter.parameterId` and `sweepParameter.parameterId` to parameters, `loadPreset.presetId` to presets, `selectPage.pageId` to pages, `playPattern.patternId` to patterns, `presentationElement.elementId` to elements.
- The names come from `snapshot.authoring` (parameters, presets, pages, patterns; `src/metadata/types.ts`) and `snapshot.presentation.schema.elements`. The page filters by the typed text in ID or name, without regard to case, and shows at most
  50. No names without a current snapshot.
- Action lists longer than 100 items (a `play_events` can hold 4096) are shown in parts, with a button for the next part.

### 3.5 Commands: `editor/src/core/command-table.ts`, `command-line.ts`, `command-runner.ts`

```ts
export type Place = { readonly view: ViewId; readonly action: ActionId } | { readonly none: string };
export interface CommandRow { readonly place: Place; readonly options: Readonly<Record<string, Place>>; readonly needsSavedText: boolean; readonly stop: 'none' | 'signal' }
export const COMMAND_TABLE: Readonly<Record<CommandName, CommandRow>>;                 // a missing name does not compile

export interface CommandEnd { readonly exitCode: number | null }                       // null: the process ended without a code
export interface RunningCommand { readonly ended: Promise<CommandEnd>; send(message: ControlMessage): void }
export type StartCommand = (argv: readonly string[], onOutput: (text: string) => void) => RunningCommand;
/** The entry file is fixed here, by the caller's code. Nothing else can select it (DS13). */
export function processStarter(options: { readonly nodeExe: string; readonly entryFile: string; readonly cwd: string; readonly env: NodeJS.ProcessEnv }): StartCommand;
```

| Command | Place (view, action) | Options | Saved text needed | Stop |
|---|---|---|---|---|
| `init` | Plugin, "Create the project", after "Choose a new folder" | `--module`: "Choose the plugin" | no | none |
| `metadata` | Plugin, "Read the plugin's data" | `--host`, `--sidecar`: their "Choose" buttons | no | none |
| `export-pack` | Plugin, "Export the pack" | `--out`: "Choose the pack folder" | no | none |
| `validate` | Demo file, "Validate" | | yes (FR-028) | none |
| `run` | Run, "Start" | `--host`; `--dry-run`: "Trial without recording"; `--segment`: the segment boxes; `--resume`: "Resume" | yes | signal |
| `narration-script` | Voice, "Write the script" | `--out` | yes | none |
| `import-voice` | Voice, "Import the folder" | `--from`; `--confirm-text`: "Accept this recording" | yes | none |
| `preview`, `export` | Video, "Make the preview", "Export the video" | | yes | signal |
| `status` | Segments, "Show the state as text" | | no | none |
| `presentation` | none: "a test tool, it belongs to no workflow step" | all: none, the same reason | | |
| *P20* `import-input` | Plugin, "Add a sound file" | `--id`, `--description`, `--replace`: fields of this action | no | none |
| *P22* `catalog-diff <old snapshot> <new snapshot>` | Plugin, "Compare with the earlier plugin data" | first file: "Choose the earlier plugin data"; second file: always the project's `metadata/plugin-metadata.json`; `--demo`: always the project's `demo.json` | yes | none |
| *P22* `export --preset` | Video, "Destination" | a list of the preset IDs | yes | signal |
| *P22* `export-pack --changes-from` | Plugin, "Export the pack", with the box "With the changes since the earlier plugin data" | the same chosen file | no | none |
| *P26* `check` | Video, "Check the finished video" | `--against`: "Compare with another project" | yes | signal |

The rows in italics are planned and are written when step 0 has found the command. They need these additions to 3.1, each with its row in `parseRequest`, and none has a path (PD8):

| Phase | New `KeptChoice` | New or changed request |
|---|---|---|
| P20 | `sound-file` | `{ op: 'import-input'; id: string; description: string; replace: boolean }` |
| P22 | `earlier-snapshot` | `{ op: 'catalog-diff' }`; `{ op: 'export-pack'; withChanges: boolean }` and `{ op: 'export'; preset: string \| null }`, which both leave the list of `command`. The core accepts only a preset ID that `presetIds` lists (`src/assembly/publishing.ts` in P22's plan, 3.9), and the state carries that list |
| P26 | `other-project` | `{ op: 'check'; against: boolean }` |

- **Arguments** are made by pure functions in `command-line.ts`, one per request, for example `runArgs(dir, host, plan)`. They are what a user would type, with whole paths.
- **`processStarter`** calls `spawn(nodeExe, [entryFile, ...argv], { cwd, env, detached: true, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe', 'ipc'] })`. `nodeExe` is the Node.js that ran the launcher, never Electron. Both streams go to `onOutput` in the order they
  arrive. `ended` settles at `close`, when all output has been read.
- A remembered path that no longer exists is refused before the start, with 0 processes.
- **The meaning of an exit code:** 0 done; 1 refused, or the file has an error; 2 the arguments or a configuration file cannot be used; 4 a step failed while it ran; 5 stopped; 6 another command holds the project, or a condition of the
  run is not met; no code: the process ended unexpectedly.

### 3.6 The command process: `editor/src/command/command-process.ts`, `entry.ts`

```ts
export type ControlMessage = { readonly kind: 'pause' } | { readonly kind: 'continue' } | { readonly kind: 'stop' };
export type RunCommand = (argv: readonly string[], io: CliIo) => Promise<ExitCode>;
export interface CommandHost {                                  // `process` in an entry file, a fake in a test
  readonly argv: readonly string[]; readonly env: NodeJS.ProcessEnv; cwd(): string;
  readonly stdout: NodeJS.WritableStream; readonly stderr: NodeJS.WritableStream;
  on(event: 'message', l: (m: unknown) => void): unknown; on(event: 'disconnect', l: () => void): unknown;
  disconnect(): void; readonly connected: boolean; exitCode: number | string | null | undefined;
}
export async function runCommandProcess(run: RunCommand, host: CommandHost): Promise<void>;
```

`entry.ts` is two lines: import `runCli` and `runCommandProcess`, then `await runCommandProcess(runCli, process)`. The behaviour:

1. `stdout` and `stderr` get an `error` listener that does nothing, before anything else (C2).
2. **`signals`** (`SignalSeam`, `src/cli/run-command.ts:27-30`): `on` stores the handler. When a stop was already asked for, it calls the handler in `setImmediate`, if it is still registered. `run` registers at `run-command.ts:189-190` and calls
   `engine.run` in the same turn, so the later turn finds an active engine. `preview` and `export` register at `assembly-inputs.ts:206` and look at `signal.aborted` afterwards (:150).
3. **`stdinLines`** gives `pause` and `continue` lines. The first line is delivered in a later turn after the command asked for lines, for the same reason. Lines that came earlier are kept.
4. `stop` and `disconnect` do the same: they remember the stop and call the `SIGINT` handlers that are registered, once. A command that registers none runs to its end (FR-044).
5. When the command has returned, the process sets `exitCode` and calls `disconnect()`. It never calls `process.exit`, so all output is written.

An unknown message is ignored. The editor sends only the three.

### 3.7 States and offered actions: `editor/src/core/project-state.ts`, `segment-table.ts`

```ts
// core/project-state.ts
export interface ProjectReading { readonly status: StatusReport; readonly narration: NarrationStatus; readonly settingsNotChecked?: string;
  readonly savedDemo: ParsedDemo | null;                      // demo.json on the disk, never the working text; null when it is missing or no JSON with a segment list
  readonly entries: readonly ArtifactEntry[]; readonly replayMap: PartFingerprint;      // the snapshot's part on the disk (src/project/parts.ts, snapshotPartFingerprint)
  readonly inputs: Inputs; readonly run: ConfigurationView; readonly render: ConfigurationView }
export async function readProject(projectDir: string, env: NodeJS.ProcessEnv): Promise<ProjectReading>;

// shared/views.ts
export type StatusState = 'current' | 'modified' | 'missing' | 'stale' | 'not-recorded';
export type VoiceState = 'current' | 'missing' | 'stale' | 'unusable';
export type SegmentFitResult = 'fits' | 'needs_rerecording' | 'does_not_fit' | 'no_voice' | 'not_recorded';
export interface StateLine { readonly kind: string; readonly key?: string; readonly path?: string; readonly state: StatusState; readonly reason?: string }
export interface SegmentRow { readonly id: string; readonly title: string; readonly narrationId: string | null;
  readonly artifacts: readonly StateLine[];                                                                                    // log, video, audio, voice
  readonly voice: { readonly state: VoiceState; readonly result: SegmentFitResult; readonly missingMs: number; readonly reason?: string } | null;
  readonly advice: string | null;                                                                                              // the line `status` prints for this segment
  readonly makesVideoOutOfDate: boolean; readonly reRecord: boolean; readonly reImportVoice: boolean }
export interface SegmentTable { readonly rows: readonly SegmentRow[]; readonly project: readonly StateLine[];
  readonly notChecked: { readonly narration?: string; readonly settings?: string };                                            // why something could not be judged
  readonly removed: readonly { readonly id: string; readonly kinds: readonly string[] }[]; readonly removedAdvice: readonly string[];
  readonly reRecordAll: readonly string[]; readonly allStale: number | null; readonly reAssemble: boolean; readonly removeOld: string | null; readonly allCurrent: boolean }

// core/segment-table.ts
/** Pure: FR-050 to FR-053 and FR-056 as one function. */
export function segmentTable(projectDir: string,
  reading: Pick<ProjectReading, 'status' | 'narration' | 'settingsNotChecked' | 'savedDemo' | 'entries' | 'replayMap'>): SegmentTable;
```

- **The table speaks about the saved file.** It is built from `savedDemo`, as `status` reads `demo.json` from the disk, and not from the working text. Unsaved edits change it only after a save.
- **Without a `savedDemo`** there are no rows, no `removed` and no action, but `project` has all its lines: the metadata, the report and the four project-level results. So a project before its demo file, or with one that is no JSON, still shows its states.
- **What could not be judged is said.** `notChecked` holds the two texts that `status` prints as "narration not checked" and "assembly settings not checked" (`src/cli/format-status.ts`). The page shows them above the table with the same words.
- **`allCurrent`** is true only when there is a `savedDemo`, both members of `notChecked` are absent, every line of the status is `current`, every result is `fits` and `removed` is empty.
- **The application's part.** `src/cli/status.ts` gets one export, `projectStatus(pm): Promise<{ status, narration, notChecked? }>`, made of the lines of `statusCommand` (:94) before the print. `statusCommand` calls it. The printed text does not change.
- **`advice`** is `narrationLines(projectDir, { segments: [segment] })[0]`: for `does_not_fit` "... ms missing; shorten the text or lengthen the demonstration", for an unusable voice its reason, for `needs_rerecording` the missing time. The function is private in `src/cli/format-status.ts` today and
  becomes an export. So a segment that does not fit shows its next step, although no action is offered for it.
- **`removedAdvice`** holds the lines of `removedSegmentLines` (`src/cli/assembly-inputs.ts:296`, exported today), which `preview` and `export` print. When `reRecordAll` is not empty, a sentence of the editor follows: "Recording any of the segments above again also removes these." So the user sees the way out also when
  "Remove old recordings" is not offered.
- **`makesVideoOutOfDate`:** `final-video` is recorded and not `current`, and one of the segment's four artifacts is not `current` or has a `recordedAt` later than the video's (`src/project/manifest.ts`; all times are `toISOString` texts, so
  they compare as texts).
- **`reRecord`:** one of the three replay lines is not `current` or is missing from the report, or the result is `needs_rerecording`. **`reImportVoice`:** the voice line is not `current`, or its state in the readiness is not `current`. A segment without a narration entry, or whose entry has no voice line in
  the status, gets no `reImportVoice`: `status` leaves out an ID that is no safe file name (`idsOf`, `src/project/parts.ts`), and such an ID is a finding of the validator first.
- **`reAssemble`:** one of `narration-track`, `subtitles`, `assembly-config`, `final-video` is not `current`, every segment has four current artifacts and the result `fits`, and `removed` is empty. P22's `published-*` files and P26's report are shown in
  `project` and do not count here.
- **`removeOld`:** the first segment's ID when `removed` is not empty and `reRecordAll` is.
- **`allStale`** (FR-056) looks at the recordings that exist. It is set when at least one replay artifact of a segment in the file is in the manifest and **every** such entry was made with another plugin build or other parameters, presets or patterns: its recorded `plugin-build` hash or its recorded `replay-map`
  fingerprint (`InputRecord`, `src/project/manifest.ts`) is not the one of now. The recorded inputs are used, not the reason text, because `status` gives only the first reason, and an edited segment names its edit. Then all segments are in `reRecordAll`, those that were never recorded too, and the value is their number.
- Two segments with one ID: neither gets an action until that is repaired.
- **When it is read** (FR-051): after every command and save, and on focus. One reading at a time. A request during a reading starts one more after it. While a command runs, only a note is kept.

### 3.8 The core: `editor/src/core/editor.ts`

```ts
export interface WindowPort {
  send(update: EditorUpdate): void;
  focus(): void;
  chooseFolder(title: string): Promise<string | null>;
  chooseFile(title: string, extensions: readonly string[]): Promise<string | null>;
  writeClipboard(text: string): Promise<void>;
  openFile(file: string): Promise<string>;                    // '' or the system's message
  close(): void;
}
export interface EditorOptions { readonly window: WindowPort; readonly startCommand: StartCommand; readonly settingsDir: string; readonly env: NodeJS.ProcessEnv }
export interface Editor { handle(message: unknown): Promise<Reply>; windowFocused(): void; closeAsked(): void; secondStart(): void;
  reportProblem(text: string): void }                         // an error that no message caused: sets `notice` (3.10)
export async function createEditor(options: EditorOptions): Promise<Editor>;
```

**The order of checks in `handle`:**

1. The message's shape (`parseRequest`).
2. What the core is doing. Only the messages in the table pass; every other one is refused with the reason (PD29):

   | The core | Messages that pass |
   |---|---|
   | has a question open | the `answer` to it, `hello`, `edit`, `copy`, `pause`, `continue`, `stop` |
   | waits for a system dialog | `hello`, `edit`, `undo`, `redo`, `copy` |
   | runs a command, or is between two steps of a flow | `hello`, `edit`, `undo`, `redo`, `copy`, `pause`, `continue`, `stop`, `close`, and `open-video` unless the command is `run` |

   When two rows apply, the upper one counts. So a stop works from the start of a command to its end, also while the closing question is open. A page that was loaded again gets the whole state with the open question, because `hello` always passes. And no `run`, no other command and no second dialog
   starts while a system dialog is open. `pause`, `continue` and `stop` without a command that knows them are refused.
3. The action needs saved text and there is a change (FR-029 b).
4. A repeat action is not offered for this segment.
5. A choice is missing, or a remembered path no longer exists. For `choose` with `voice-file` and for `re-import-voice`: the narration ID does not pass `isSafeKey` (`src/project/keys.ts`).

Each refusal is a `Reply` with a reason and starts and writes nothing. A saved file with an error (FR-029 a) is **not** checked here: the page locks the action, and the command itself refuses (SC-003).

**Questions.** `ask(kind, text, answers)` puts the question into the state and waits for `answer`. One question is open at a time; a second `ask` waits for the first. **When the command ends while `command-running` is open** (by itself, or by a `stop`), the question stays with its ID and its two answers, and its text becomes
"The command has ended. Close the editor?". So nothing closes without an answer, and "yes" then has nothing to stop. When an `edit` that passed an open question has made the first unsaved change, the flow asks `unsaved` before it goes on. The flows are ordinary functions:

| Flow | Steps |
|---|---|
| **run** (each kind but the trial) | question `start-run`: the text of "Prepare the desktop", read from `GUIDE.md` at that moment; "The plugin window will lie above this window."; for `removeOld` that the first segment is recorded again although it may be current; for `allStale` the number of segments. Then the command |
| **close** | command running: `command-running`; unsaved: `unsaved`. **Both are asked before anything is done.** Then `stop` where the command has one, wait for its end, save when chosen (with its `validate`), `window.close()`. A refused save ends the flow with the window open |
| **another project** (`choose project`, `open-known-project`, `command init`), **another demo file** (`choose demo-file`) | the dialog, where there is one; `unsaved` when needed; for the demo file `replace-file` when one exists; then the step (3.1). "Save" saves with its `validate` first; a refused save ends the flow |
| **a configuration file** | the dialog; `replace-file` when one exists; `writeProjectFile`; the states. For a typed text (`save-configuration`) only the last two |
| **save** | nothing at all when `dirty` is false; else `writeProjectFile`, then `validate`, then the states |
| **voice import** (one file) | the ID passes `isSafeKey` (check 5), so the name cannot leave the folder; a new folder with `fs.mkdtemp` below the temporary folder; copy as `<narration ID>.<extension>`; `import-voice --from <folder>`; delete that folder in `finally`. For "accept", the same with `--confirm-text`; the chosen file's path is kept in memory for that |

- **During a `run`** the core calls none of `focus`, `chooseFolder`, `chooseFile` and `openFile`, whoever asks, and none of them is still open when the run starts (check 2). `openFile` is refused with a reason. `secondStart` only sets `notice`; at any other time it also calls `focus`.
- `openFile` gets the project folder joined with one of two fixed paths, from `expectedPath` and the preview's constant.
- A skipped voice is found by the command's own line `skipped <ID> (<file>): voice_recorded_for_old_text` (`src/cli/import-voice.ts`, `importLines`). A test runs the real command, so a changed line is noticed.
- The core uses no timer. It never ends a process.
- **Work outside `handle`** (the validation turn, a reading of the states, the steps after a command's end) goes through one function that catches an error and gives it to `reportProblem`.

**`editor/src/core/settings.ts`:** `loadSettings(dir)` and `saveSettings(dir, settings)`. The file is `<dir>/editor-settings.json`. The version is checked first, then the schema. A file with another version, or one that cannot be read, is renamed to
`editor-settings.<date and time>.set-aside.json`, the editor starts without paths, and `notice` names the file. Written with `writeFileAtomic`, only when something changed.

**`editor/src/core/steps.ts`:** the ten step names of the plan and the texts for steps 2 to 4. A test compares the names with the headings of `GUIDE.md`.

### 3.9 The page: `editor/src/page/`

`index.html` (one `<main>`, one script, one style sheet), `style.css`, `page.ts`, `dom.ts`, `choice-list.ts`, `action-form.ts`, and `views/{plugin,author,demo-file,run,voice,video,segments}.ts`.

```ts
export interface PageBridge { request(message: EditorRequest): Promise<Reply>; onUpdate(listener: (update: EditorUpdate) => void): void }
export function mountPage(document: Document, bridge: PageBridge): void;
/** Makes an element. A string child becomes a text node. There is no way to pass markup. */
export function el(document: Document, tag: string, attributes: Readonly<Record<string, string | boolean | (() => void)>>, ...children: readonly (Node | string)[]): HTMLElement;
```

- **Seven views** in the order of the work, with the plan's step numbers in their names: Plugin (1), Author (2 to 4), Demo file (5, 6), Run (7), Voice (8), Video (9, 10), Segments (10 and the state). Below them, always visible: the command's output, its end and its meaning, and Pause, Continue, Stop.
- **Drawing.** After an update the page draws the parts whose state members changed. Each control has a fixed `id` (view, member, segment). After drawing, the focus and the text selection go back to the control with the same `id`. A field that is being edited is not
  drawn again until it is left.
- **While a question is open** the page shows it above the view and locks every control but its answers, Pause, Continue, Stop and the copy buttons.
- **Controls are made in one place.** `dom.ts` has the only function that makes an element that takes the focus, and it asks for a name of `CONTROL_NAMES` (3.1), which the element carries as `data-control`. `sources.test.ts` finds no other place that makes one. So SC-016 can tell which control it never saw.
- **Fields** send on `change` (Enter or leaving the field). Undo and redo are buttons and Ctrl+Z / Ctrl+Y, also inside the text view, where the browser's own undo is switched off.
- **`choice-list.ts`** is one control for ID suggestions, action types and fixed values: a text field with `role="combobox"` and a list with `role="listbox"` inside the page, used with the arrow keys, Enter and Escape (C9).
- **A finding** is a button. It opens the form field of its member, or the text view with that member selected, by `nearestNodeAt`.
- **Not used:** `innerHTML` and its relatives, `title` attributes, `<select>`, `<datalist>`, `alert`, `confirm`, `prompt`, inline styles or scripts, web storage. A test reads the sources for them.
- States are words ("current", "stale", "missing"), with a colour in addition.

### 3.10 The window: `editor/src/window/`

```ts
// window-options.ts: data only, no import from electron but types. SC-012 pins all of it.
export const PAGE_URL = 'app://editor/index.html';
export const CONTENT_POLICY = "default-src 'none'; script-src 'self'; style-src 'self'; base-uri 'none'; form-action 'none'; "
  + "frame-ancestors 'none'; require-trusted-types-for 'script'; trusted-types 'none'";
export const LAUNCH_SWITCHES: readonly (readonly [string, string])[] = [['host-resolver-rules', 'MAP * ^NOTFOUND'], ['no-proxy-server', '']];
export function windowOptions(preload: string): BrowserWindowConstructorOptions;
// { width: 1280, height: 860, show: false, alwaysOnTop: false, title: 'Krate Demo', webPreferences: { preload, contextIsolation: true, sandbox: true,
//   nodeIntegration: false, webviewTag: false, navigateOnDragDrop: false, spellcheck: false, webgl: false, enableWebSQL: false, devTools: false } }
export const SCHEME = { scheme: 'app', privileges: { standard: true, secure: true } } as const;             // nothing else is granted, `bypassCSP` least of all
export const WEBRTC_POLICY = 'disable_non_proxied_udp';
/** Every name the page can ask for: its file in the editor's folder and its Content-Type. */
export const PAGE_FILES: Readonly<Record<string, { readonly file: string; readonly type: 'text/html' | 'text/css' | 'text/javascript' }>>;

// guards.ts, without Electron: the first thing main.ts calls
export interface GuardedProcess { on(event: 'uncaughtException' | 'unhandledRejection', l: (error: unknown) => void): unknown;
  readonly stdout: NodeJS.WritableStream; readonly stderr: NodeJS.WritableStream }
export function installGuards(target: GuardedProcess, report: (text: string) => void): void;

// shell.ts: every other Electron call. It imports only types; main.ts gives it the real parts, a test gives it fakes.
export interface ElectronParts { readonly app: App; readonly protocol: Protocol; defaultSession(): Session; readonly ipcMain: IpcMain; readonly dialog: Dialog;
  readonly clipboard: Clipboard; readonly shell: Shell; readonly menu: typeof Menu; makeWindow(options: BrowserWindowConstructorOptions): BrowserWindow }
export function electronPlatform(parts: ElectronParts, files: { readonly editorDir: string }): Platform;

// start.ts: the start without Electron, so that SC-022 can fake it
export interface Platform { useFolder(dir: string): void; requestSingleInstance(): boolean; onSecondStart(l: () => void): void;
  openWindow(connect: (window: WindowPort) => Promise<Editor>): Promise<void>; say(text: string): void; exit(code: number): void }
export async function startEditor(platform: Platform, options: { readonly settingsDir: string; readonly startCommand: StartCommand; readonly env: NodeJS.ProcessEnv }): Promise<void>;
export function settingsFolder(env: NodeJS.ProcessEnv): string;         // KRATE_DEMO_EDITOR_DIR, else %LOCALAPPDATA%\Krate Demo Editor
```

- **`main.ts`** is the entry and the only file that imports `electron` at run time. In this order: `installGuards(process, ...)`; `protocol.registerSchemesAsPrivileged([SCHEME])`, which Electron allows once and only before `ready`; the switches; the folders; the single-instance lock; then `app.whenReady().then(...)`.
  **It never awaits `whenReady` at the top level:** Electron sends `ready` only after the entry module has ended (tried).
- **Guards** (FR-045). Electron itself opens a system dialog on any uncaught exception of the main process, unless the application has a listener (`lib/browser/init.ts`). And the main process writes to a pipe of the launcher, which breaks when the console is closed (C2 has the same case for the command process). So `installGuards`
  puts `error` listeners that do nothing on `stdout` and `stderr`, and listeners on `uncaughtException` and `unhandledRejection` that write the text to `stderr` and give it to `editor.reportProblem`. They never open a dialog. Until the window is shown they also end the application with code 1, so that no editor
  without a window is left.
- **Folders:** `app.setPath('userData', <settings folder>/browser)` and `sessionData` below it, before the lock, because the lock belongs to that folder.
- **The page's files** come through `protocol.handle('app', ...)` from the fixed table `PAGE_FILES`: `index.html` and `style.css` from `src/page/`, modules from `dist/`. Any other name is 404. Every answer has the content policy as a header, and each file its `Content-Type`: Chromium runs a module script only with a JavaScript type.
  The scheme is `standard`, because relative names (`./dom.js`) do not resolve in another one (`api/protocol.md`).
- **Closed doors:** `setWindowOpenHandler` denies; `will-navigate` and `will-frame-navigate` are prevented; `setPermissionRequestHandler` and `setPermissionCheckHandler` refuse; `webRequest.onBeforeRequest` cancels every address that does not start with
  `app://editor/`; `setSpellCheckerEnabled(false)`; `setWebRTCIPHandlingPolicy(WEBRTC_POLICY)`, because WebRTC's own traffic passes neither the request filter nor the name switch; `Menu.setApplicationMenu(null)`. A message counts only when `event.senderFrame?.url` is `PAGE_URL`.
- **`preload.cjs`** (12 lines, plain JavaScript with `@ts-check`, because a sandboxed preload cannot be a module) gives the page `request` and `onUpdate`, nothing else.
- **Dialogs:** both choosers call `dialog.showOpenDialog(window, options)` with the editor's window, which makes them modal (`api/dialog.md`). So the page cannot be used while one is open.
- **Showing:** the window is made hidden and shown once, at `ready-to-show`. `win.show()` stands in one place of the sources.
- **Closing:** the window's `close` event is prevented and becomes `editor.closeAsked()`, which sends `closeWanted`. The page answers with its last text edit and then `close`, so nothing typed is lost. While a question is open, `closeAsked` only sets `notice` ("Answer the question first."); a system dialog blocks the window until it is closed. `WindowPort.close` destroys the window and ends the application.
- **`render-process-gone`:** the page is loaded again and sends `hello`, which is never refused. The working text, an open question and the running command live in the core, so nothing is lost: the new page shows the question and can stop the command.

### 3.11 The launcher: `krate-demo-editor.cmd`, `editor/start.mjs`, `editor/build-page.mjs`

`krate-demo-editor.cmd` has the three lines of `krate-demo.cmd` with `editor\start.mjs` as its program. `start.mjs`:

1. `--version` prints `krate-demo-editor <version>` and ends with 0. Any other argument: usage, exit 2.
2. Checks what "Build once" makes and names the missing command, exit 1: `node_modules/electron/path.txt` with its program (else `npx install-electron --no`), and `dist/stamp.json` equal to the SHA-256 over the page's sources (else `npm run build`). It never imports
   the package `electron`, because that starts a download when the program is missing.
3. Starts `electron.exe <editor folder> --node-exe=<this node.exe>`, detached, without `ELECTRON_RUN_AS_NODE` in the environment, passes its output on and waits. Exit 0: closed. Exit 3: "The Krate Demo editor is already open." Closing the console does not close the editor.

`build-page.mjs` runs `tsc -p tsconfig.page.json` into `editor/dist/` and writes the stamp.

---

## 4. Contracts

| Contract | Version | Change | Where the version is checked |
|---|---|---|---|
| `contracts/editor/editor-settings.schema.json`, `urn:krate-demo:editor-settings:v1` | 1, new | below | `editor/src/core/settings.ts`, `loadSettings`: `schemaVersion` first, then the schema |
| all others | as they are | none | as today |

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "$id": "urn:krate-demo:editor-settings:v1",
  "title": "Krate Demo editor settings, version 1",
  "type": "object", "additionalProperties": false, "required": ["schemaVersion", "projects"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "hostProgram": { "type": "string", "minLength": 1 },
    "projects": { "type": "array", "maxItems": 200, "items": {
      "type": "object", "additionalProperties": false, "required": ["folder"],
      "properties": { "folder": { "type": "string", "minLength": 1 }, "sidecar": { "type": "string", "minLength": 1 } } } }
  }
}
```

The newest project is first. A 201st pushes the oldest out. `contracts/editor/editor-settings-contract.test.mjs` follows the other contract tests: fixtures in `fixtures/valid/` and `fixtures/invalid/`, with the expected errors in `index.json`.

**The demo-file schema does not change,** so `FORMAT.md` and its examples do not either.

---

## 5. Dependencies

New in `editor/package.json`, each an exact version. Every other row is what the application already uses.

| Package | Version | For | Why not Node.js or our own code | Source |
|---|---|---|---|---|
| `electron` (dev) | 45.8.2 | the window: Chromium 156.0.8078.159, Node.js 24.24.0 | section 1.1 | registry.npmjs.org/electron/45.8.2; `DEPS` at the tag |
| `ajv` | 8.20.0 | the settings schema | the application's own validator and version (`package.json`) | ajv.js.org |
| `jsdom` (dev) | 31.0.1 | page tests | the version of `apps/krate-manager`; Node.js has no DOM. Needs Node.js 24.15 or later, for tests only | github.com/jsdom/jsdom |
| `@types/jsdom` (dev) | 30.0.0 | its types | jsdom has none | registry.npmjs.org/@types/jsdom |
| `typescript`, `typescript-eslint`, `eslint`, `@eslint/js`, `@types/node`, `vite`, `vitest` (dev) | 6.0.3, 8.76.0, 10.17.0, 10.0.1, 24.19.5, 8.4.4, 5.1.2 | type check, page build, lint, tests | the application's versions | its `package.json` |

`electron` is a development dependency, because nothing is packaged. **Not used:** a page framework, a code editor component, a bundler, `jsonc-parser` (PD10), Playwright. None of the packages is a model, speech or MCP package.

**Electron functions used** (documents at `https://github.com/electron/electron/blob/v45.8.2/docs/`):

| Function or option | Document |
|---|---|
| `app.whenReady`, `setPath`, `requestSingleInstanceLock` (one per `userData` folder), `second-instance`, `exit`; `commandLine.appendSwitch` | `api/app.md`, `api/command-line.md` |
| switches `host-resolver-rules`, `no-proxy-server`; the target `^NOTFOUND` (every name fails) | `api/command-line-switches.md`; Chromium 156.0.8078.159, `net/dns/mapped_host_resolver.h:45` and `.cc:74` |
| `BrowserWindow`: `show`, `alwaysOnTop`, `ready-to-show`; `webPreferences` | `api/browser-window.md`, `api/structures/base-window-options.md`, `api/structures/web-preferences.md` |
| `protocol.registerSchemesAsPrivileged` (once, before `ready`), `protocol.handle` | `api/protocol.md`, `api/structures/custom-scheme.md` |
| what Electron does on an uncaught exception without a listener of the application | source at the same tag: `lib/browser/init.ts` |
| `ses.setSpellCheckerEnabled`, `setPermissionRequestHandler`, `setPermissionCheckHandler`; `webRequest.onBeforeRequest` | `api/session.md`, `api/web-request.md` |
| `setWindowOpenHandler`, `will-navigate`, `will-frame-navigate`, `render-process-gone`, `setWebRTCIPHandlingPolicy` | `api/web-contents.md`, `api/window-open.md` |
| `dialog.showOpenDialog`, modal with a window as its first argument, with `openFile`, `openDirectory`, `promptToCreate`, `dontAddToRecent` | `api/dialog.md` |
| `clipboard.writeText` (returns a promise), `shell.openPath` ('' or a message), `Menu.setApplicationMenu(null)` | `api/clipboard.md`, `api/shell.md`, `api/menu.md` |
| `contextBridge`, `ipcMain.handle`, `ipcRenderer`; `ELECTRON_RUN_AS_NODE`; CommonJS for a sandboxed preload | `api/context-bridge.md`, `api/ipc-main.md`, `api/environment-variables.md`, `tutorial/esm.md` |
| `npx install-electron --no`; no download at `npm ci` | `tutorial/installation.md`, `breaking-changes.md` |

**Requests that Electron makes by itself, and what switches them off** (SC-012 lists the same):

| Request | Switched off by |
|---|---|
| spell-check lists from a server | `spellcheck: false` and `setSpellCheckerEnabled(false)` (`api/session.md`) |
| the program's own download | `npx install-electron --no` in "Build once"; the launcher never imports the package |
| crash reports | `crashReporter.start` is never called, and the name is denied (section 8.4) |
| updates | `autoUpdater` is never used, and the name is denied |
| WebRTC's own UDP and TCP traffic, which only a page script could start | no page script uses it: its names are denied (8.4). `setWebRTCIPHandlingPolicy('disable_non_proxied_udp')` in addition; with `no-proxy-server` there is no proxy that could carry UDP (`api/web-contents.md`) |
| anything else in Chromium that needs a name or a proxy | the two switches |

**Node.js 24:** `child_process.spawn` with `detached`, `windowsHide` and `'ipc'`, `subprocess.send`, `process.disconnect`, the `disconnect` event: https://nodejs.org/docs/latest-v24.x/api/child_process.html and `process.html`. **TypeScript:**
`rewriteRelativeImportExtensions`: https://www.typescriptlang.org/tsconfig/#rewriteRelativeImportExtensions. **Content policy:** `require-trusted-types-for` and `trusted-types`: https://developer.mozilla.org/docs/Web/HTTP/Reference/Headers/Content-Security-Policy.

External tools are those of the application: FFmpeg 9.1 or newer and the demo host. No SDK class is used.

---

## 6. Error model

| Source | How it is carried | What the user sees |
|---|---|---|
| A message that cannot be read | `Reply` with `ok: false`; nothing happens | nothing in normal use: only a defect sends one |
| An action that is locked | the reason in `locks`; from the core a `Reply` with the same text | the sentence beside the control |
| A command refuses or fails | its own output and exit code, unchanged | the output and what the code means |
| The command's process ends without a code | `exitCode: null` | "The command ended unexpectedly." The next command recovers the lock (`src/engine/jobs.ts:249`) |
| The process cannot be started (`error` event) | the same, with the system's message in the output | the message |
| A write fails, is refused by a lock, or meets a changed file | the result of `writeProjectFile` | the message; the working text stays |
| A state cannot be read (no folder, a broken manifest, another version) | `ProjectError.message` | the message in place of the table. The project stays in the list as missing |
| The page ends unexpectedly | `render-process-gone` | the page again, with its text |
| Anything else thrown while a message is handled | caught around `handle`, given back as a reason, and printed by the launcher | the message; the editor stays open |
| An error in the core's own work, outside `handle` (3.8) | `reportProblem`: `notice` and `stderr` | the message inside the page; never a dialog of the system |
| An exception or a rejection that nothing caught | `installGuards` (3.10), the same way | the same. Before the window is shown: the text in the console and exit code 1 |
| The console was closed, so output cannot be written | the `error` listeners of `installGuards` | nothing; the editor goes on |

No error is turned into another text, and no exit code or refusal of a command is hidden.

---

## 7. Safety design

- **Plugins.** The editor loads none. `init` refuses a system VST3 folder, as today. Gate tests load none: the chain helper's module is a text file that is never loaded. E24 uses the build tree by explicit path.
- **An unvalidated file is never replayed.** The editor adds no way to the engine: it starts `run`, which validates by itself and passes only a result bound to the file's hash.
- **Semantic, never positional.** No message, setting or state has a coordinate. The page's own layout is the only use of sizes. No input is sent to any window, and nothing captures the screen. A source test looks for `sendInputEvent`, `capturePage` and `desktopCapturer`.
- **Settings.** `KRATE_DEMO_EDITOR_DIR` moves the settings file and the browser's data together. Every test and lane sets it. Test commands get the redirected `APPDATA`, `LOCALAPPDATA`, `ProgramData` and `TEMP` of the chain helper. The plugin's own settings are redirected by the host, as today.
- **Stopping.** Only through the engine's stop: notes off, recorder stopped, host ended. When the editor's process disappears, the command notices it at once (C2) and does the same. When the command's process is ended by force, Windows ends the host and the
  recorder with it, because they are ordinary children (C2; `src/host/launcher.ts:29`, `src/capture/seams.ts`).
- **The desktop.** The window is an ordinary one. During a `run` nothing brings it forward (3.8). It is never minimised or moved by itself.
- **What never runs in a test:** a visible window, a plugin, the real host, FFmpeg, the network, a system plug-in folder, `C:/ProgramData/Krate Audio`, the user's settings, voice files or kept projects. The one opt-in case that starts Electron keeps its window hidden.
- **Deleting.** The core deletes only the voice folder that it made, by its full name. It ends no process.
- **Foreign text** is always a text node; the content policy refuses markup in addition. A path or an ID goes to a command as one argument, never through a shell.

---

## 8. Build integration

### 8.1 Files of the package

```
editor/package.json, package-lock.json      private, "type": "module", "main": "src/window/main.ts", engines node ^24.12.0
editor/tsconfig.json                        core, command, window, shared: lib ES2024, types node; allowJs and checkJs for preload.cjs; no emit
editor/tsconfig.page.json                   page and shared, which import nothing else (3.1): lib ES2024 and DOM, no node types; rootDir src, outDir dist, rewriteRelativeImportExtensions
editor/tsconfig.test.json                   tests: both libraries, types node
editor/eslint.config.mjs                    the application's rules (strictTypeChecked, unused directives are errors)
editor/vitest.config.ts                     tests/unit/**, node environment, 30 s, at most 10 workers, server.fs for the application's folder
editor/vitest.quiet.config.ts               tests/quiet/**, one worker, 120 s
editor/vitest.window.config.ts              tests/window/**, opt-in
```

The strict options are those of `tsconfig.json`. `editor/tests/unit/package.test.ts` compares them, so a change on one side is noticed.

### 8.2 Scripts of `editor/package.json`

`typecheck` (the three projects), `lint` (`eslint . --max-warnings 0`), `build` (`node build-page.mjs`), `test` (`vitest run`), `test:quiet`, `test:window`.

In the application's `package.json`: `test:contracts` gets `"contracts/editor/*.test.mjs"`. Its `eslint.config.mjs` ignores `editor/`. `.gitignore` gets `apps/krate-demo/editor/dist/`.

### 8.3 CI: `.github/workflows/demo-ci.yml`, job `orchestrator-windows`

After the steps of the application, each with one `::notice` or `::error`:

1. `npm ci (editor)`. It downloads no Electron program, and no step needs one.
2. `editor typecheck`, `editor lint`, `editor page build`.
3. `editor vitest`, with the count check of the step "vitest" (none skipped).
4. `editor quiet group`, alone, after 3.
5. The step "contract tests" gets the new folder in its list and texts, and so does `tools/hooks/guard-ci-gates.js:126-132`.
6. "no-ai check" and "plugin-names check" stand after the page build, so they run with `dist/` there.

`actions/setup-node` with `node-version: '24'` gives a version that jsdom accepts. The path filter covers the folder already. `native-windows` does not change. **No CMake, no clang-tidy target and no scan root changes, because there is no C++.**

### 8.4 `tools/lint-demo-no-ai.js` and `tools/lint-demo-plugin-names.js`

- **New constants:** `EDITOR = 'apps/krate-demo/editor'`; `GENERATED = ['apps/krate-demo/editor/dist']`, which `listFiles` skips for every rule, the `mcp-server` rule included. `editor/package.json` and `editor/package-lock.json` join the files that are read. `node_modules` is skipped as today.
- **Rule `editor-remote-address`:** in `.html` and `.css` below `editor/`, any address with a scheme other than `app:` and any `//host` in an attribute, a `url()` or an `@import`; in scripts below `editor/src/` and in `editor/*.mjs`, a string with `http`, `https`, `ws` or `wss` and `://`. The content policy is such a string.
- **Rule `editor-policy`:** in a string of `editor/src/` that holds `default-src`, a source other than `'none'` and `'self'` is a hit.
- **Rule `stack-network`:** from the module `electron`, the names `net`, `autoUpdater`, `crashReporter` and `pushNotifications`, by import, `require` or destructuring; a default or namespace import of `electron`, because it hides the names; and the calls
  `.openExternal(`, `.downloadURL(`, `.resolveHost(`, `.setProxy(` and `.fetch(` below `editor/src/` and in `editor/*.mjs`. Their documents: `api/net.md`, `auto-updater.md`, `crash-reporter.md`, `push-notifications.md`, `shell.md`, `session.md` (:815, :826, :921, :1564), `web-contents.md` (:1140).
- **Rule `page-network`:** the names `RTCPeerConnection`, `webkitRTCPeerConnection`, `WebTransport` and `sendBeacon` in any script below `editor/`, bare or after a dot. The page is the first browser code of the application, and today's list has only four such names (:69). They are a table of their own, so the rules for the rest of the
  application do not change.
- **Denied packages**, a new category `network`: `electron-updater`, `update-electron-app`.
- **Self-test:** one planted hit per row above and per name; one denied call and one remote address in `editor/start.mjs`; one in `editor/dist/`, not reported; the same one beside it, reported; a clean copy of the real content policy.
- **Plugin names:** `targetFiles` gets a walk over `editor/` without `dist`. `tests` is skipped as everywhere (`SKIP_DIRS`). Two new self-test cases: a plugin name planted below `editor/src/` is reported, the same one below `editor/dist/` is not.
- **Counts:** the closing line of both tools gets a second number: `OK (<n> files, <e> of them in the editor)`. `package.test.ts` runs both and compares `<e>` with its own list of the files that the tool has to read. So a walk that is missing or has a wrong path fails, although nothing is found.

### 8.5 Which lanes run

Per task, in `editor/`: `npm run typecheck`, `npm run lint`, the changed test files. At the end of a step: the editor's whole `npm test`, both lints, and `npm run test:contracts` when a contract changed. For a change in the application's own files: its `typecheck`, `lint` and
`npx vitest run`. Never the quiet group beside something else. pluginval, `tools/gen-screenshots.js`, the CPU lane, `test:host`, `test:capture`, `test:narration` and `test:assembly` are not needed.

### 8.6 Changes in the application

| File | Change |
|---|---|
| `src/cli/status.ts` | `projectStatus` exported (3.7) |
| `src/cli/format-status.ts` | `narrationLines` exported, unchanged |
| `src/cli/assembly-inputs.ts` | `removedSegmentLines` asks only for what it reads: its `demo` becomes `{ readonly segments: readonly { readonly id: string }[] }`. A type change; no caller and no line changes |
| `src/cli/validation-inputs.ts`, `src/cli/validate.ts` | the split of 3.3 |
| `tests/helpers/workflow-chain.ts` | `Chain` gets `run(argv, io)`: a whole argument list, as `runCli` takes it, on the same fakes. `command` is built on it. What stands for the user (copying `run-configuration.json`, writing `demo.json`) stays in `command` |
| `package.json`, `eslint.config.mjs`, `GUIDE.md`, `tests/unit/guide-doc.test.ts` | as above and in step 11 |
| `krate-demo-editor.cmd` | new |

---

## 9. Test plan

Lanes: **editor** = `npm test` in `editor/`; **quiet** = `npm run test:quiet`, alone; **app** = `npx vitest run` in the application; **contracts** = `npm run test:contracts`; **tooling** = the lints; **window** = `npm run test:window`, opt-in; **evid** = `node --test EV/*.test.mjs`; **B24**, **E24**, **CI**. No C++ test.

### 9.1 Helpers in `editor/tests/helpers/`

- **`bench.ts`** `openBench({ root, start?, page? })`: a real core with a recording `WindowPort` (chosen paths are given by the test), a settings folder below the test's own folder and, with `page: true`, the real page in a `JSDOM` object. Messages pass through `structuredClone`, as in
  Electron. `calls` lists every use of the window and `starts` every command. `updates` lists every update in its order, and `page` is a view of the state after each of them. A dialog can be left open by the test.
- **`chain-start.ts`** makes a `StartCommand` from `chain.run`: a command inside the test, with the chain helper's fakes. It works on Vitest's fake clock, which is why the core has no timer.
- **`press.ts`** sends a key event. When it was not prevented and the element is a native button, it calls `click()`, as the HTML standard has it for Enter and Space; jsdom does not do that.
- **`process/fake-entry.ts`** is the test entry of DS13. It calls `runCommandProcess` with a function that gives `runRunCommand`, `previewCommand`, `exportCommand` and `importVoiceCommand` fakes on a real clock. Each fake tool is a child process of its own: `fake-engine-host-child.ts`
  (`fakeEngineHost` behind stdin and stdout; writes the requests it got into a file of the test), `fake-recorder-child.ts` (lives as long as a take of `scriptedCapture`), `fake-tool-child.ts` (`fakeFfmpeg` behind `createRunTool`, with a delay).
- **`electron-fake.ts`**: an `ElectronParts` that keeps every handler, option and call, so that a test can call a handler with an event of its own.
- **`process/editor-child.ts`**: a core in a process of its own, for "killed editor".

### 9.2 Success criteria

| SC | Test file and name | What is asserted | Lane |
|---|---|---|---|
| 001 | `same-state.test.ts` "commands and editor", "commands, then editor", "editor, then commands"; `shipped-entry.test.ts` | Kinds, keys and states; input records after run IDs, times and hashes of files that hold them are replaced; seven files byte for byte; path sets with numbered run IDs; `status` texts. Real child with `entry.ts` for `init`, `status`, `validate` against `runCli`: output and code | editor |
| 002 | `command-table.test.ts` "every name and option"; `page-commands.test.ts`, one case per row | Names and options from every exported `*_USAGE` text of `src/cli/usage.ts` equal the table; `parseCommand` accepts each option; a planted option fails. In the page: use the control, compare the argument list | editor |
| 003 | `locks.test.ts` "invalid", "unsaved" | Finding shown, file holds the edit, five locks with a reason; sent past the page: exit code not 0, 0 starts of host, recorder and FFmpeg, hashes of four folders unchanged. Unsaved: eight locks; past the page 0 commands; after the save and its `validate` all eight are free | editor |
| 004 | `one-segment.test.ts`, three cases | SHA-256 of every file of the other segments and their entries before and after; 0 host starts for the voice; after "Re-assemble" all `current` | editor |
| 005 | `segment-table.test.ts`, one row per state, and the rows "unreadable render configuration", "narration not judged", "no demo file", "demo file is no JSON", "does not fit", "removed, with and without a segment to re-record", "new build, one segment never recorded", "new build, one segment edited too", "every segment edited, same build"; `repeat.test.ts` "out of date because of it", "way out", "all", "shown again", "unsaved edit"; `page-segments.test.ts` "advice", "not checked" | The table as a whole value. `allCurrent` false in the first four of these rows, with the reason of `status` in the first two and all project lines in the next two; the advice equals the line that `status`, or `preview` for a removed segment, prints for the same project; `allStale` is the number of all segments in both rows with a new build and null in the last. The page shows each advice, the sentence about removed recordings and both "not checked" texts. An unsaved edit does not change the table. The question's text with 0 processes started. One `run` with two IDs. The number equals the segments. New state after a command, a save and focus | editor |
| 006 | `report-copy.test.ts` "every fixture", "edit and copy at once", "no report"; `finding-place.test.ts`; `page-forms.test.ts` "review view", for a `flagged.json` and a `reject.json` | Clipboard text against what `validate` prints for a project with the fixture's snapshot, build and configuration; the list of rules that fit no project, each needed; `listTree` equal; an older result not shown; each finding opens its member or the nearest one. The files are found by walking the folder, and the test fails when there are fewer than step 0 counted. An edit and `copy`, sent without a pause: the clipboard has the report of the new text. With missing inputs: 0 clipboard writes and the message. **Review view** (FR-021): title, purpose and duration of every segment of the outline, and every review flag and finding of the report, are in the page as text | editor |
| 007 | `quiet/validation-speed.test.ts` "[wallclock] 20 edits" | From `handle` to the `send` with the report: each at most 1000 ms; the reading is printed; on the dev box at most 600 ms, recorded by the build | quiet |
| 008 | `working-text.test.ts`, `form-model.test.ts`, `page-forms.test.ts`, one case per field of FR-022 | For every valid fixture and each form edit: parsed difference in one member, order kept, all characters outside the range equal; compact, unusually spaced, CR LF, `1.50e0`, unknown members. A planted type and a planted shape. No JSON: typed, saved, repaired. 50 mixed edits undone. **In the page:** the title and the target duration of the demonstration; title, purpose and start time of a segment, moving and removing one; adding, moving and removing an action, and one member of each shape of 3.4; narration text and delivery notes. The control is used as a user does it, the text is saved, and the parsed `demo.json` differs in exactly that. A missing control fails the case | editor |
| 009 | `outside-change.test.ts`, four cases, "during a run", "open a demo file", "report belongs to the file", "save without a change" | No write before the answer; for a save without a change 0 writes and 0 commands; bytes of the copy; the chosen file untouched; the report's hash after each of the three; `import-voice` not refused | editor |
| 010 | `quiet/stop-and-close.test.ts` "[wallclock]" pause, stop x 3, early stop x 3, closing during `run` ("no", "yes"), closing during `import-voice`, killed editor, killed command | Events in `run-events.jsonl`, exit codes, lock, work folder, hash of the video, `transport.panic` in the fake host's file, every noted process ID gone. Killed editor within 30 s, time printed | quiet |
| 011 | `one-at-a-time.test.ts`, with a case per row of the table in 3.8; `quiet/stop-and-close.test.ts` "[wallclock] output while it runs" | Second command and save refused by the core; a lock held by a live child process: six commands exit 6; three writes refused, bytes equal, path, run and ID in the text; the same with an unreadable lock; afterwards the save succeeds; output line by line. Every message of 3.1 against every row of 3.8: it passes or is refused as the table says. **As it comes** (FR-041), with the real child process and two segments: after the update that brings the first `segment ... started` line, and before the next segment has started, the page state holds that line, `command.running` is true and the command's process still lives | editor, quiet |
| 012 | `page-text.test.ts`, `messages.test.ts`, `window-options.test.ts`, `shell.test.ts`, `guards.test.ts`, `quiet-run.test.ts`, `before-run.test.ts`, `sources.test.ts` | Text equal and the same number of elements; one refusal per message and member; the pinned options, switches, policy, scheme privileges and WebRTC setting; `PAGE_FILES` has `index.html`, `style.css` and one module per file of `page/` and `shared/`, each with its type. **`shell.ts` with fakes, one case each** (FR-002, FR-003): the window gets `windowOptions`; `window.open` is denied; `will-navigate` and `will-frame-navigate` are prevented; both permission handlers refuse; the request filter cancels `https:`, `ws:`, `file:` and another `app:` host and lets the page's own address pass; an unknown name gives 404; every answer, the 404 too, has the policy, and each file its type; a message from another sender is refused with 0 calls of `handle`; both dialogs get the window; spell check and WebRTC are set. A handler that is never registered fails its case. **Guards:** with a listener called and with an `EPIPE` on each stream, the text arrives in `notice` and nothing is thrown. 0 window calls in four cases, and 0 commands for a `run` that is sent while a `chooseFile` is unanswered; the guide's text before the first start; in the sources no forbidden name, one `.show(`, no import that leaves `shared/` and `page/` (3.1), no maker of controls but `dom.ts`, `electron` imported at run time only by `main.ts`, and `installGuards` as its first statement | editor |
| 013 | `settings.test.ts` | Only the test's folder is written; another version and a broken file are set aside with a notice; missing host, sidecar, project: 0 processes; no such path in the project's files | editor |
| 014 | `configuration-files.test.ts`, four cases x two files, each typed and chosen as a file | The reader's own message; a chosen file is copied byte for byte and only read; an existing one is replaced only after "yes"; the two texts for a missing file | editor |
| 015 | the four commands; `--self-test` cases of 8.4 for both tools; `package.test.ts` "both checks read the editor" | exit 0; one hit per kind and name; same result with and without `dist/`; **the count of files read rises by the editor's files,** for both tools: the number they print for the editor equals the test's own list, and the total is compared with that of step 0 in `compliance.md` | tooling, editor, CI |
| 016 | `keyboard.test.ts` | Walks all views and forms in **each of these states** and collects every control: no project; a project without a demo file; a finished one; one with findings and review flags; a text that is no JSON; unsaved changes, with something to undo and to redo; a running `run`, before and after a pause; each question kind open; a voice that was skipped; a removed segment with everything else current; all recordings stale; an action list longer than 100. Each control that is enabled: focus, name, key equals click. Every state cell has a word. **At the end every name of `CONTROL_NAMES` was seen enabled at least once;** one that was not fails the test with its name | editor |
| 017 | `tests/unit/guide-doc.test.ts`: a new row; `launcher.test.ts` "from a folder with a space" | Five subjects; the commands parse; `--version` prints the version, 0 `electron.exe` started; missing program and stale page each name their command | app, editor |
| 018 | `EV/check-paths.mjs` | `git diff --name-only <phase base>` against the spec's list; no changed file under `tests/unit/` but the guide's and new ones | evid |
| 019 | `EV/lane-e24.mjs` | section 10 | E24 |
| 020 | job `orchestrator-windows` | the run is green, with the steps of 8.3 | CI |
| 021 | `package.test.ts` (pins, strict options); both type-check projects, which also prove the types of `shared/` (3.1); the scripts; `node tools/lint-gate-mirrors-ci.js` | exit 0 each; the folder is in all three lists | editor, contracts, tooling |
| 022 | `one-editor.test.ts` | Fake `Platform`: second start: message, exit 3, 0 windows, settings bytes equal; after the end a start succeeds; a second project replaces the first; during a `run` 0 calls. `sources.test.ts`: no `listen(` | editor |
| 023 | `leaving.test.ts`, 3 ways x 3 answers, "held lock", "during a command", "page loaded again", "stop while asked", "ended while asked", "edit while asked", "dialog cancelled" | Writes counted at `demo.json`; order of process end, write and close. **With a question open:** `hello` brings the full state with the question, and its answer still works; `stop` with the closing question open ends the `run` with exit 5, and the question stays with its new text; the same when the command ends by itself, and the editor closes only after "yes"; an `edit` that arrives then is kept, and `unsaved` is asked. A cancelled dialog: no question appears, and the working text stays | editor |
| 024 | `catalog-fields.test.ts`, `suggestions.test.ts` | `catalogMembers` equals the map; a planted member fails; per member: right names, none of another list, free text kept; none without a snapshot | editor |
| 025 | `segment-edits.test.ts` | Removing; three moves; findings; differences limited to order and `startTimeMs`; undo and redo byte for byte; a missing duration refused; a `wait` made longer and a move sent directly after it: no overlap | editor |
| 026 | `EV/start-record.test.mjs` | Seven phases, each with its state; each new command and option with a place or a reason | evid |

**Opt-in, window:** `tests/window/hidden-start.test.ts` starts the real `electron.exe` with `tests/window/hidden-main.ts`, which uses the shipped `shell.ts` and `guards.ts` with a hidden window. It checks: the page loads its modules and draws the first view, no `require` in the page, `innerHTML` throws, a second start gives exit 3;
`window.open` gives null and no second window; after a try to go to another address the page is still `PAGE_URL`; a request to a foreign address fails; an unknown `app://` name gives 404 and carries the policy header. **Broken pipe:** the process that reads the editor's output is ended, the main process writes a line and then throws an error of the test
in a later turn: it still lives, `notice` has the text, and `dialog.showErrorBox`, which `hidden-main.ts` has replaced by a counter, was called 0 times.
The build agent runs it after each change in `editor/src/window/`, and at the close. It is not in the gate and not in CI, because it needs the downloaded program.

**Only CI can prove SC-020.**

### 9.3 Functional requirements

| FR | Proof | FR | Proof |
|---|---|---|---|
| 001 | SC-017, E24 (registry) | 034 | SC-025, SC-005 "way out", SC-008 in the page |
| 002, 003 | SC-012 (`shell.test.ts`), SC-015, `test:window`, E24 (network) | 040; 041 | SC-011; SC-011 "output while it runs" |
| 004, 007 | SC-012 | 042, 043, 044 | SC-010, SC-023 |
| 005 | SC-015 | 045 | SC-012 "quiet", `guards.test.ts`, `test:window` "broken pipe", E24 |
| 006 | SC-016, E24 | 050 to 053, 056 | SC-005 |
| 008 | SC-022 | 054 | SC-004, `voice-import.test.ts` (any name, folder deleted also after a failure, skipped and accepted; the IDs `..\..\x` and `nul`: 0 files written, 0 commands started) |
| 010 to 012 | SC-001, SC-002 | 055 | SC-004, E24 |
| 013 | SC-011 | 060, 061 | SC-015 |
| 014, 016 | SC-001, SC-013; SC-023 for a project chosen by its folder | 062, 063 | SC-021, SC-020 |
| 015 | SC-014 | 064 | SC-017 |
| 017 | SC-012 | 065 | SC-018 |
| 020; 021, 022; 023 to 030 | SC-009; `page-forms.test.ts` in SC-006 and SC-008; SC-003 and SC-006 to SC-009 | 066 | SC-026 |
| 031, 032, 033 | SC-008, SC-023, SC-024 | | |

---

## 10. Lanes that need the user

Scripts and `lanes.md` lie in `EV/`, in the form of `specs/krate-demo-phase16/evidence/lanes.md`. Exit 0 passed, 1 a check failed, 2 a precondition is missing and nothing was started. No agent runs one. `EV/lane-common.mjs` takes `checkList`, `sha256File`, `writeJson`, `redactor`, `buildProblems`,
`checkInstallsOff`, `busyMachine` and `hostProcesses` from Phase 16's file and has its own folders (`F:/tmp/krate-demo-phase24`). Each script's logic has a `node --test` file with fakes.

| Lane | What the user does first | Command | Record |
|---|---|---|---|
| **B24** | Nothing; the main loop has nothing else running | `node specs/krate-demo-phase24/evidence/lane-b24.mjs` | `EV/records/lane-b24/result.json`, `build.log`, `warnings.log` |
| **E24** | Unlocks the desktop, turns notifications off, closes the video player, has Phase 16's voice files at hand | `node .../lane-e24.mjs start`; in a second terminal `node .../lane-e24.mjs mark`; after closing `node .../lane-e24.mjs check --answers yes,yes,yes,yes,yes,yes,yes --note "<text>"` | `EV/records/lane-e24/result.json` |
| **CI24** | Opens the roadmap's one pull request | none | the run's link in `compliance.md` |

- **B24** builds `Profundum` and `krate_demo_host` in `build/krate-demo-probes` with `cappedBuild`, after `checkInstallsOff`. It ends with 0 without a build when `buildProblems` finds nothing against Phase 16's record.
- **E24 `start`** makes an empty working folder, sets `KRATE_DEMO_EDITOR_DIR` to a new folder in it, stores the list of registry keys, starts `krate-demo-editor.cmd` and samples until it ends.
- **The sampler** is the C# reader of `specs/krate-demo-phase5/evidence/lane-common.mjs` with one addition: at each reading it takes the list of processes with their parents (`CreateToolhelp32Snapshot`) and keeps the tree of the launcher. A process stays in the tree by ID and start time, also after its
  parent has ended, because the command process is detached. Planned interval 50 ms; a gap above 500 ms fails the check. It does **not** use `Get-NetTCPConnection`: that needed about 214 ms per reading in the trial for this plan.
- **Judged, by whole path:** `editor/node_modules/electron/dist/electron.exe` in all its processes, and the `node.exe` that ran the launcher (launcher and command processes). **Listed, not judged:** everything else in the tree, that is `krate_demo_host.exe`, `ffmpeg.exe`, `ffprobe.exe`, `powershell.exe`, a video
  player. A listening TCP port fails the check in any process of the tree.
- **`mark`** and **`check`** as the spec has them. The keys compared are the uninstall and run keys of the user and the computer, and names with `krate`, `electron` or the package's name directly under `HKCU\Software` and `HKCU\Software\Classes`.
- No record names a folder of the user: every path passes through `redactor`.

---

## 11. Order of work

0. **Start check** (FR-066, SC-026). `EV/records/start.md`: the phase base; for each of Phases 18, 19, 20, 22, 23, 25 and 26 its commit and what its compliance report says; new commands, options, demo-file members, action types, artifact kinds; each new command and option with its place. Compare with C1 and 3.5. Find again by name: `readInputs`,
   `runConfigurationOf`, `statusCommand`, `DEMO_SCHEMA_VERSION` (`src/cli/status.ts`), the chain helper's functions. Count SC-006's files.
1. **The package:** `editor/` with its settings, empty sources, the settings contract, the three lists, both lints with their self-tests, the CI steps. Everything is green before there is a feature.
2. **The application's exports** (8.6), `Chain.run`, and the types of `editor/src/shared/` with the core's assignments to them, so that both type-check projects are green before anything is built on them. All existing tests stay unchanged and green.
3. **Text:** `json-text`, `working-text`, `segment-edits` (SC-008, SC-025).
4. **Forms and suggestions** (SC-024; the model part of SC-008).
5. **The command process,** the runner, the table, the argument lists (SC-002's first half, `shipped-entry`).
6. **States and actions** (SC-005's table).
7. **The core:** messages, settings, files, questions, flows (SC-001, 003, 004, 009, 011, 013, 014, 022, 023).
8. **The page** (SC-002, 006, 012, 016).
9. **The window,** the launcher, the page build (`test:window`, SC-017).
10. **The quiet group** (SC-007, SC-010).
11. **`GUIDE.md`:** the section "The graphical editor" with its five subjects, two lines in "Build once" (`npm ci`, `npx install-electron --no`, `npm run build` in `apps/krate-demo/editor`), and the note that the download stays in the user's cache folder.
12. **Lane scripts** with their tests, `lanes.md`, `check-paths.mjs`.
13. **Close:** `compliance.md` row by row with the tests' output. Then B24 and E24 by the main loop and the user.

Steps 3, 4, 5 and 6 share no file and can run side by side after step 2. Step 7 needs all four. Steps 8 and 9 need 7.

**Plugin-side changes:** none (FR-065).

---

## 12. Risks

| Risk | What is done |
|---|---|
| The phases before this one change the reused functions | Step 0 finds them by name. The table does not compile without a new command name, and SC-002 fails for a new option |
| A new option is accepted by `parseCommand` but missing from its usage text | SC-002 cannot see it. The review of step 0 reads `usage.ts` as a whole |
| Electron 45 is no longer supported when this is built | Step 0 looks at the current version. Another major version repeats the hidden start (`test:window`) and the first-start measurement before it is pinned |
| Chromium makes a request that the hidden start of 24 s did not show | Two switches, one request filter, and E24 judges the whole session |
| A key press or a click brings the editor over the plugin window during a recording | The plugin window is topmost (`host/src/editor_window.cpp:205-208`) and the editor is not. The guide says to leave mouse and keyboard alone. E24 asks |
| A command process hangs and the editor cannot close | The editor does not end it by force (FR-042). It shows the process ID with "still running", so the user can end it. Then the next command recovers the lock |
| A video player that opens a port is started from the editor during E24 | It fails the check with the player's name. The lane's text says to close it before, or to use another one |
| The first validation takes longer than the later ones (65 ms, DS6) | Far below the bar; SC-007 counts the first edit too |
| Reading the states hashes large recordings on each focus | One reading at a time, asynchronous. The table keeps the old states with "reading" until then. The measured time of E24's project goes into `compliance.md` |
| jsdom and Chromium differ (focus, keys, layout) | `press.ts` states the one rule it adds. The Tab key and the real window are questions of E24 |
| The page's stamp is stale after `git pull` | The launcher compares the sources and names the command |
| The page's modules do not load with only `standard` and `secure` as scheme privileges (not tried with exactly these) | `test:window` loads them. A further privilege is added only when it fails, pinned with its reason; never `bypassCSP` |
| `detached` leaves a command process behind after the editor was killed | It stops as after "Stop"; SC-010 waits for each process ID |
| The clipboard, the dialogs and the hand-over to a second start were not tried for this plan | `test:window` covers the second start. E24's steps use the others |

---

## 13. Plan decisions

| PD | Decision | Why |
|---|---|---|
| PD1 | Electron 45.8.2, not Tauri 2 | 1.1: one language, the application's modules without a bundle, a first start that can be judged |
| PD2 | The core is free of Electron and reaches the window through seven functions | Everything but a thin layer is tested without a window |
| PD3 | The working text lives in the core, not in the page | The core must know unsaved changes (FR-029 b), and a page that ends loses nothing |
| PD4 | Commands run with the Node.js that started the launcher | They run as on the command line, and `ELECTRON_RUN_AS_NODE` cannot reach the host or FFmpeg |
| PD5 | The application's `.ts` files are imported directly | No second build, and `import.meta.url` stays right |
| PD6 | The command process is detached and ignores output errors | C2: without it a killed editor would end a run without "notes off" |
| PD7 | The start of a command process is a function given to the core; the shipped one fixes its entry file | DS13, with one seam for both kinds of tests |
| PD8 | No message has a path | Stronger than FR-003 asks. The one value of a message that becomes part of a file name, the narration ID, is checked with `isSafeKey` |
| PD9 | The core decides on every action again, except for an invalid saved file | SC-003 wants the command's own refusal there |
| PD10 | A JSON position reader of our own | About 120 lines for texts that `JSON.parse` already accepted. `jsonc-parser` would format what it inserts and accepts what our validator refuses |
| PD11 | Moving keeps the pauses by position and is refused without durations | The total length stays the same; a guessed duration could overlap |
| PD12 | One list control of our own; no `<select>`, `<datalist>` or `title` | C9 |
| PD13 | Page tests make a `JSDOM` object in the `node` environment | C4 |
| PD14 | No page framework, no bundler, no code editor component | Seven views with one state object. The text view is a `<textarea>` |
| PD15 | The page is compiled with `tsc` into `editor/dist`, with a stamp | The compiler is there already, and a stale page cannot start |
| PD16 | "Prepare the desktop" is read from `GUIDE.md` when it is shown | One text, which cannot drift |
| PD17 | All questions before a `run` are one question | One answer starts it. The sentences of FR-045, FR-052 and FR-056 stand together |
| PD18 | A configuration text is written as typed and then judged | As with the demo file: it can be saved while it is wrong, and the reader's own message is shown |
| PD19 | "Re-assemble" looks at four fixed results | P22's published files and P26's report have actions of their own |
| PD20 | `check` and `catalog-diff` need saved text too | They read `demo.json`. This goes beyond the eight actions of FR-029 and is recorded with FR-066 |
| PD21 | The settings folder is `%LOCALAPPDATA%\Krate Demo Editor`, moved by `KRATE_DEMO_EDITOR_DIR` | One folder for the settings and the browser's data |
| PD22 | The launcher waits for the editor, which is detached | The exit code and messages appear in the console, and closing it does no harm |
| PD23 | The editor never ends a command process | FR-042; a hanging one is the user's decision |
| PD24 | The hidden start is opt-in and not in CI | It needs a download of 159 MB. CI proves the rest |
| PD25 | The editor adds a `network` category to the denied packages | Update packages are no AI, but FR-002 forbids their requests |
| PD26 | Undo is kept as splices | It gives back every character, and 1000 edits of a 53 kB file need little memory |
| PD27 | `choose` opens a project, copies a demo file or a configuration file by itself; every other choice is kept for the action that uses it | One message per user action, and still no message with a path. The dialog comes before the questions, so a cancelled dialog never costs the text |
| PD28 | `shared/` has its own types and imports nothing; the core proves by assignment that the application's types fit | The page is compiled without Node.js types. An application type imported there would pull the application's modules into the page project |
| PD29 | One table says which messages pass while a question or a dialog is open or a command runs | A stop, a page that was loaded again and typed text must never be refused; a `run` must never start beside an open dialog |
| PD30 | A chosen configuration file replaces an existing one only after a question | The user wrote the existing file by hand (`GUIDE.md`, "Configuration files"). The spec asks this only for `demo.json` |

**Decisions left to the user:** none that stop the build. The spec's own list stays open for a later "no": the additions FR-006, FR-031 and FR-053, and the two bars of 1000 ms and 30 s.
