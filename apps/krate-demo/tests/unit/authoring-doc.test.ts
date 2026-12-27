// AUTHORING.md's sync test (specs/krate-demo-phase8/spec.md FR-040 to FR-049, SC-011, SC-012, SC-020's AUTHORING.md
// half; plan.md PD10 and section 7.2 row `authoring-doc.test.ts`; tasks.md T023).
// One pure checker, `authoringProblems`, reads the committed file against the rule registry, the demo-file schema's
// `demoType` enum and the catalog schema, and returns one message per defect. The planted cases each edit the
// committed text (or a copy of a schema) and expect exactly one message, naming that defect.
// The catalog path walk is Phase 7's PD16 walker (`format-doc.test.ts`), reimplemented here and extended by PD10:
// a `$ref` into the authoring-view schema (by its `$id` plus a JSON Pointer) and every document's own `#/$defs`
// references are followed; a `oneOf` whose branches are closed objects each with a `const` `kind` is a tagged form
// `[<kind>]`; a `$ref` into any other contract is a leaf. Members are joined by `.`, array items are `[]`.
import fs from "node:fs";
import { fileURLToPath } from "node:url";
import { describe, expect, it } from "vitest";

import { RULES } from "../../src/validator/rules.ts";
import type { RuleDef } from "../../src/validator/rules.ts";
import { DEMO_TYPES } from "../../src/validator/demo-types.ts";
import { ACTION_KINDS, TIMING_CLASS } from "../../src/validator/types.ts";

const AUTHORING_FILE = fileURLToPath(new URL("../../authoring/AUTHORING.md", import.meta.url));
const DEMO_FILE_SCHEMA = fileURLToPath(new URL("../../contracts/demo-file/demo-file.schema.json", import.meta.url));
const CATALOG_SCHEMA = fileURLToPath(new URL("../../contracts/catalog/catalog.schema.json", import.meta.url));
const AUTHORING_VIEW_SCHEMA = fileURLToPath(
  new URL("../../contracts/plugin-metadata/authoring-view.schema.json", import.meta.url),
);
const PLUGINS_DIR = fileURLToPath(new URL("../../../../plugins/", import.meta.url));
/** One demo file per type of Phase 22: the outlines its sections give (`authoring-type-templates.test.ts` compares them). */
const OUTLINES_DIR = fileURLToPath(new URL("../fixtures/authoring/types/", import.meta.url));

type Json = Readonly<Record<string, unknown>>;

function isRecord(value: unknown): value is Json {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

// ---------------------------------------------------------------------------------------------------------------------
// What the file must hold (PD10). Each constant cites the requirement it pins.
// ---------------------------------------------------------------------------------------------------------------------

/** PD10: the eight level-2 headings, in this order (DS6). */
const HEADINGS = [
  "What you are given",
  "What you produce",
  "Demonstrating, not explaining",
  "The eleven constraints",
  "Grounding",
  "Demo types",
  "Reading catalog.json",
  "The validation round trip",
];

const CATALOG = "`catalog.json`";
const MANUAL = "your own reading of the manual you are given";
const REQUEST = "the request";
/** FR-041: plan §9.1's nine inputs, in the plan's order, each with where it comes from. */
const INPUTS: readonly { readonly lead: string; readonly source: string }[] = [
  { lead: "Plugin identity and version", source: CATALOG },
  { lead: "Parsed manual sections", source: MANUAL },
  { lead: "Extracted features and concepts", source: MANUAL },
  { lead: "Parameter metadata", source: CATALOG },
  { lead: "Page/section metadata", source: CATALOG },
  { lead: "Available presets", source: CATALOG },
  { lead: "Available execution actions and capabilities", source: CATALOG },
  { lead: "Target video type and approximate duration", source: REQUEST },
  { lead: "Optional editorial preferences (audience, tone, depth, musical style)", source: REQUEST },
];

/** FR-042: plan §9.2's two artifacts and the optional third. */
const OUTPUTS = ["Execution plan", "Narration script", "Shot / visual plan (optional)"];

/** FR-043: plan §9.3's six steps of the stable-sub-oscillator example, verbatim and in order. */
const STEPS = [
  "Play a suitable low note.",
  "Establish a baseline sound.",
  "Change the relevant synthesis parameter(s).",
  "Let the listener hear the difference.",
  "Explain what remained stable and why it matters.",
  "Optionally compare before and after.",
];

/** FR-044: plan §9.5's eleven constraints, verbatim and in order. */
const CONSTRAINTS = [
  "Use only declared parameter IDs and action types.",
  "Avoid unsupported controls or features.",
  "Respect parameter ranges and discrete values.",
  "Avoid contradictory parameter instructions.",
  "Provide sensible action durations and waits.",
  "Ensure MIDI note-offs are sent.",
  "Avoid leaving sustained notes active.",
  "Avoid excessive simultaneous changes that make cause and effect unclear.",
  "Generate narration that matches the actual sequence.",
  "Cite or internally reference documentation evidence for factual claims.",
  "Flag uncertain claims for human review.",
];

type MarkKind = "enforced" | "warned" | "yours";
/** FR-044: the three marks; exactly one per constraint. */
const MARKS: Readonly<Record<MarkKind, string>> = {
  enforced: "**The validator enforces this:**",
  warned: "**The validator warns:**",
  yours: "**Your responsibility.**",
};
/** FR-044: what the report shows for the author's own constraints 9 to 11. */
const REPORT_SHOWS: ReadonlyMap<number, string> = new Map([
  [9, "`outline`"],
  [10, "`unreferenced_narration`"],
  [11, "`needs_review`"],
]);

/** FR-045: plan §5.3's four kinds of claim, verbatim and in order. */
const KINDS = [
  "Facts explicitly stated in the manual.",
  "Facts supplied by plugin metadata.",
  "Reasonable demonstration suggestions.",
  "Claims that are not supported by either source.",
];

/** FR-046: the first template (Q8). Phase 22 FR-005 gives every other type its own. */
const TEMPLATE_HEADING = "Short feature walkthrough";
const DEMO_TYPE_SPAN = /`demoType: "([^"`]*)"`/g;

/** FR-047: the catalog chapter's table. */
const CATALOG_HEADER = ["Path", "What it means for you"];

/** The one-`json`-block sentence, verbatim: lane T8 extracts that block (FR-056; plan R3). */
const JSON_BLOCK_SENTENCE = "Return the whole file in one fenced code block marked `json`, and no other `json` block.";

/** Phase 14 FR-040: the catalog paths of the optional pronunciation list. */
const PRONUNCIATION_PATHS = ["pronunciation", "pronunciation[].term", "pronunciation[].sayAs"];

/** Phase 12 FR-030: the catalog paths of the optional elements, highlight styles and highlight limit. */
const ELEMENT_PATHS = [
  "elements",
  "elements[].id",
  "elements[].type",
  "elements[].name",
  "elements[].description",
  "elements[].parent",
  "elements[].actions",
  "elements[].relatedParameters",
  "elements[].default",
  "elements[].default.selected",
  "elements[].default.expanded",
  "elements[].coveredWhileExpanded",
  "highlightStyles",
  "maxHighlights",
];

/** Phase 25 FR-044: the catalog paths of the optional controllers and programs. */
const PLUGIN_MIDI_PATHS = [
  "midiControllers",
  "midiControllers[].type",
  "midiControllers[].controller",
  "midiControllers[].name",
  "midiControllers[].channels",
  "midiControllers[].default",
  "midiControllers[].target",
  "midiPrograms",
  "midiPrograms[].channels",
  "midiPrograms[].count",
  "midiPrograms[].parameterId",
];

/** Phase 25 SC-023: the backticked snake-case names that are no rule ID, action, type, timing class, demo type or outline segment. */
const OTHER_NAMES = ["example_synth", "scroll_container"];

/** Phase 12 FR-027: the part of the catalog chapter that explains the elements. */
const ELEMENTS_HEADING = "Reading the elements";
/** Phase 22 FR-031: the part of the catalog chapter that explains the change list of a pack. */
const CHANGES_HEADING = "Reading changes.json";

/** Phase 14 plan section 4.5: the introduction's sentence on the pauses the program may add, verbatim. */
const ADDED_PAUSES_SENTENCE =
  "It does exactly what the file says and nothing else, apart from the pauses it may add so that a longer narration " +
  "fits (see Capture markers and narration in `FORMAT.md`), and it refuses a file that names anything the plugin does " +
  "not have.";

/** Where a required literal must stand. */
type Place =
  | { readonly kind: "prose"; readonly sub?: string }
  /** Inside the list that follows the four kinds of claim (PD10 Grounding). */
  | { readonly kind: "rules-list" }
  /** In the "What it means for you" cell of the catalog table's row for `path`. */
  | { readonly kind: "row"; readonly path: string };

interface RequiredLiteral {
  readonly name: string;
  readonly heading: string;
  readonly place: Place;
  readonly text: string;
}

/** PD10 "What the sync test checks besides FR-049's list": one constant per point. */
const LITERALS: readonly RequiredLiteral[] = [
  // FR-043: the two static warnings that check part of a demonstration.
  {
    name: "the warning feature_not_demonstrated",
    heading: "Demonstrating, not explaining",
    place: { kind: "prose" },
    text: "`feature_not_demonstrated`",
  },
  {
    name: "the warning change_not_heard",
    heading: "Demonstrating, not explaining",
    place: { kind: "prose" },
    text: "`change_not_heard`",
  },
  // FR-043: musical material must make the feature audible, never an unsuitable note or sequence.
  {
    name: "the musical-material rule",
    heading: "Demonstrating, not explaining",
    place: { kind: "prose" },
    text: "Choose musical material that makes the feature audible; never demonstrate a feature with an unsuitable note or sequence.",
  },
  // FR-045: put the source in `references`.
  { name: "the references rule", heading: "Grounding", place: { kind: "rules-list" }, text: "`references`" },
  // FR-045: set `needsReview` with a reason on anything uncertain.
  { name: "the needsReview rule", heading: "Grounding", place: { kind: "rules-list" }, text: "`needsReview`" },
  // FR-047: use only kinds with `supported: true`.
  {
    name: "the supported: true row",
    heading: "Reading catalog.json",
    place: { kind: "row", path: "actions[].supported" },
    text: "Use only the action kinds with `supported: true`",
  },
  // FR-047: a stepped parameter's value is one of its steps.
  {
    name: "the stepped-parameter row",
    heading: "Reading catalog.json",
    place: { kind: "row", path: "parameters[].values" },
    text: "A stepped parameter's value is one of its steps",
  },
  // FR-047 (Q15): a parameter with `isAutomatable: false` is set instantly, never ramped.
  {
    name: "the isAutomatable: false row",
    heading: "Reading catalog.json",
    place: { kind: "row", path: "parameters[].isAutomatable" },
    text: "A parameter with `isAutomatable: false` is set instantly, never ramped",
  },
  // FR-047: compare `snapshot.sha256` with the report's.
  {
    name: "the snapshot.sha256 row",
    heading: "Reading catalog.json",
    place: { kind: "row", path: "snapshot" },
    text: "Compare its `sha256` with the report's `snapshot.sha256`",
  },
  // FR-048: the person runs the check and gives the report's text back.
  {
    name: "the round trip's run-and-return point",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: "runs the check and gives you the report's text",
  },
  // FR-048: fix the errors first, from the first finding.
  {
    name: "the errors-first point",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: "Fix the errors first, starting with the first finding",
  },
  // FR-048: return the whole corrected file, never a fragment.
  {
    name: "the whole-file point",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: "Return the whole corrected file, never a fragment",
  },
  // FR-048: never invent or rename an ID to silence a finding (take one from `allowed` or the catalog).
  {
    name: "the no-invented-ID point",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: "Never invent or rename an ID to silence a finding: take it from the finding's `allowed` or from `catalog.json`",
  },
  // FR-048: keep every unflagged statement.
  {
    name: "the keep-unflagged point",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: "Keep every statement that no finding flags",
  },
  // FR-048: a report whose `snapshot.sha256` differs from the catalog's means the pack is stale.
  {
    name: "the stale-pack point",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: "If the report's `snapshot.sha256` is not the `sha256` of your catalog's `snapshot`, the pack is stale",
  },
  // FR-048: it points to FORMAT.md's Report chapter for the members.
  {
    name: "the pointer to FORMAT.md's Report chapter",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: "the Report chapter of `FORMAT.md`",
  },
  // PD10 / plan R3: the one-`json`-block sentence, verbatim.
  {
    name: "the one-json-block sentence",
    heading: "The validation round trip",
    place: { kind: "prose" },
    text: JSON_BLOCK_SENTENCE,
  },
  // FR-046: the template stands for plan §9.4's "Full feature walkthrough" in its short form.
  {
    name: "the short-form sentence",
    heading: "Demo types",
    place: { kind: "prose", sub: TEMPLATE_HEADING },
    text: "This is the short form of a full feature walkthrough.",
  },
  // Phase 12 FR-027, FR-030: what the element members mean for the author.
  {
    name: "the elements' actions point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "An element's `actions` are the only actions it accepts",
  },
  {
    name: "the elements' parent point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "An element's `parent` is the element it sits inside",
  },
  {
    name: "the elements' default point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "An element's `default` is what the editor shows when a segment starts",
  },
  {
    name: "the hidden-element point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "An element on a tab that is not selected, or in a collapsed panel, cannot be used before that is changed",
  },
  // Phase 18 FR-016: an open panel that covers an element.
  {
    name: "the covered-element point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "An element with `coveredWhileExpanded` cannot be used while one of the panels it lists is expanded",
  },
  {
    name: "the collapse-first point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "Collapse that panel first",
  },
  {
    name: "the highlightStyles point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "`highlightStyles` lists the only values for the `style` of a `highlight`",
  },
  {
    name: "the maxHighlights point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: ELEMENTS_HEADING },
    text: "`maxHighlights` is how many highlights may show at the same time",
  },
  // Phase 25 FR-046: how to read the controllers and the programs, and to return every controller.
  {
    name: "the listed-controllers point",
    heading: "Reading catalog.json",
    place: { kind: "prose" },
    text: "Move a controller only when `midiControllers` has an entry for it",
  },
  {
    name: "the listed-programs point",
    heading: "Reading catalog.json",
    place: { kind: "prose" },
    text: "Use `program_change` only when `midiPrograms` has an entry",
  },
  {
    name: "the same-target point",
    heading: "Reading catalog.json",
    place: { kind: "prose" },
    text: "Entries with the same `target` move the same thing, so returning one of them returns it",
  },
  {
    name: "the return-every-controller point",
    heading: "Reading catalog.json",
    place: { kind: "prose" },
    text: "Return every controller you move to its `default`, and lift the sustain pedal, before the segment ends",
  },
  {
    name: "the at-rest point",
    heading: "Reading catalog.json",
    place: { kind: "prose" },
    text: "Do the same before a `load_preset` or a `program_change`",
  },
  {
    name: "the controller-and-note wait point",
    heading: "Reading catalog.json",
    place: { kind: "prose" },
    text: "Put a `wait` between a controller movement and a note whose order matters",
  },
  // Phase 22 FR-031: how to read changes.json; the manual explains a change; a `midi` line (tasks.md correction 9).
  {
    name: "the manual-explains-a-change point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: CHANGES_HEADING },
    text: "The manual, not this file, explains a change",
  },
  {
    name: "the midi-line point",
    heading: "Reading catalog.json",
    place: { kind: "prose", sub: CHANGES_HEADING },
    text: "compare the entry of the controller you use",
  },
];

// ---------------------------------------------------------------------------------------------------------------------
// Readers: sections, lists, tables, prose.
// ---------------------------------------------------------------------------------------------------------------------

function isFence(line: string): boolean {
  return line.trim().startsWith("```");
}

/** Lines of prose as one string, every run of whitespace (a line wrap included) one space. */
function prose(lines: readonly string[]): string {
  return lines.join(" ").replace(/\s+/g, " ").trim();
}

function linesOf(markdown: string): string[] {
  return markdown.split(/\r?\n/);
}

/** The `## ` headings outside fenced blocks, in order. */
function level2Headings(markdown: string): string[] {
  const out: string[] = [];
  let inFence = false;
  for (const line of linesOf(markdown)) {
    if (isFence(line)) inFence = !inFence;
    else if (!inFence && line.startsWith("## ")) out.push(line.slice(3));
  }
  return out;
}

/** The index range [start, end) of the lines under `<level #> <heading>` up to the next heading of that level or higher. */
function sectionRange(lines: readonly string[], heading: string, level: number): [number, number] | null {
  const marker = `${"#".repeat(level)} ${heading}`;
  const start = lines.indexOf(marker);
  if (start < 0) return null;
  let inFence = false;
  for (let i = start + 1; i < lines.length; i++) {
    const line = lines[i] ?? "";
    if (isFence(line)) inFence = !inFence;
    const hashes = inFence ? undefined : /^(#{1,6}) /.exec(line)?.[1];
    if (hashes !== undefined && hashes.length <= level) return [start + 1, i];
  }
  return [start + 1, lines.length];
}

function sectionOf(lines: readonly string[], heading: string, level = 2): string[] | null {
  const range = sectionRange(lines, heading, level);
  return range === null ? null : lines.slice(range[0], range[1]);
}

/** The `### ` titles among `lines`, outside fenced blocks, in order. */
function subsectionTitles(lines: readonly string[]): string[] {
  const out: string[] = [];
  let inFence = false;
  for (const line of lines) {
    if (isFence(line)) inFence = !inFence;
    else if (!inFence && line.startsWith("### ")) out.push(line.slice(4));
  }
  return out;
}

interface List {
  readonly ordered: boolean;
  /** Each item's text as prose, without its `- ` or `<n>. ` marker. */
  readonly items: readonly string[];
}

/**
 * The lists among `lines`, outside fenced blocks: an item starts at column 0 with `- ` or `<n>. `, continues on
 * indented lines, and a blank line or any other line ends the list.
 */
function listsIn(lines: readonly string[]): List[] {
  const lists: { ordered: boolean; items: string[][] }[] = [];
  let current: { ordered: boolean; items: string[][] } | null = null;
  let inFence = false;
  for (const line of lines) {
    if (isFence(line)) {
      inFence = !inFence;
      current = null;
      continue;
    }
    if (inFence) continue;
    const item = /^(?:(-)|\d+\.) (.*)$/.exec(line);
    if (item !== null) {
      const ordered = item[1] === undefined;
      if (current === null || current.ordered !== ordered) {
        current = { ordered, items: [] };
        lists.push(current);
      }
      current.items.push([item[2] ?? ""]);
      continue;
    }
    const last = current?.items.at(-1);
    if (last !== undefined && /^\s+\S/.test(line)) {
      last.push(line);
      continue;
    }
    current = null;
  }
  return lists.map((list) => ({ ordered: list.ordered, items: list.items.map(prose) }));
}

function firstList(lines: readonly string[], ordered: boolean): List | undefined {
  return listsIn(lines).find((list) => list.ordered === ordered);
}

/** The cells of one table line: split on `|` not preceded by `\`, outer pipes dropped, `\|` unescaped, trimmed. */
function splitRow(line: string): string[] {
  let body = line.trim();
  if (body.startsWith("|")) body = body.slice(1);
  if (body.endsWith("|") && !body.endsWith("\\|")) body = body.slice(0, -1);
  return body.split(/(?<!\\)\|/).map((cell) => cell.replaceAll("\\|", "|").trim());
}

interface Table {
  readonly header: readonly string[];
  readonly rows: readonly (readonly string[])[];
}

/** The first table among `lines`, or null. */
function firstTable(lines: readonly string[]): Table | null {
  const first = lines.findIndex((line) => line.trim().startsWith("|"));
  if (first < 0) return null;
  const tableLines: string[] = [];
  for (const line of lines.slice(first)) {
    if (!line.trim().startsWith("|")) break;
    tableLines.push(line);
  }
  const [headerLine, separator, ...rest] = tableLines;
  if (headerLine === undefined || separator === undefined || !/^\|?\s*:?-+/.test(separator.trim())) return null;
  return { header: splitRow(headerLine), rows: rest.map(splitRow) };
}

/** A path cell's path: the text inside its backticks, or null when the cell is not one backticked path. */
function cellPath(cell: string): string | null {
  return /^`([^`]+)`$/.exec(cell)?.[1] ?? null;
}

// ---------------------------------------------------------------------------------------------------------------------
// The catalog walk (PD10's extension of PD16).
// ---------------------------------------------------------------------------------------------------------------------

/** Every property path of the catalog schema, the authoring view's members included. */
function catalogPaths(catalogSchema: Json, authoringViewSchema: Json): string[] {
  const viewId = authoringViewSchema.$id;
  if (typeof viewId !== "string") throw new Error("the authoring-view schema has no $id");
  const out: string[] = [];
  const pointer = (doc: Json, ptr: string): unknown => {
    let node: unknown = doc;
    for (const raw of ptr.split("/").slice(1)) {
      if (!isRecord(node)) throw new Error(`the pointer ${ptr} does not resolve`);
      node = node[raw.replaceAll("~1", "/").replaceAll("~0", "~")];
    }
    return node;
  };
  /** The schema a node stands for and the document it lives in; null for a leaf (a reference into another contract). */
  const resolve = (node: unknown, doc: Json): [Json, Json] | null => {
    if (!isRecord(node)) return null;
    const ref = node.$ref;
    if (typeof ref !== "string") return [node, doc];
    if (ref.startsWith("#/$defs/")) return resolve(pointer(doc, ref.slice(1)), doc);
    if (ref.startsWith(`${viewId}#`)) {
      return resolve(pointer(authoringViewSchema, ref.slice(viewId.length + 1)), authoringViewSchema);
    }
    return null;
  };
  const walkProperties = (node: Json, doc: Json, path: string): void => {
    const properties = node.properties;
    if (!isRecord(properties)) return;
    for (const [key, child] of Object.entries(properties)) {
      const childPath = path === "" ? key : `${path}.${key}`;
      if (out.includes(childPath)) throw new Error(`the walker reached ${childPath} twice`);
      out.push(childPath);
      walkValue(child, doc, childPath);
    }
  };
  const walkValue = (node: unknown, doc: Json, path: string): void => {
    const resolved = resolve(node, doc);
    if (resolved === null) return;
    const [schema, home] = resolved;
    if (schema.items !== undefined) {
      walkValue(schema.items, home, `${path}[]`);
      return;
    }
    if (Array.isArray(schema.oneOf)) {
      for (const branch of schema.oneOf as unknown[]) {
        const [form, formHome] = resolve(branch, home) ?? [null, home];
        const properties = form?.properties;
        const kind = isRecord(properties) && isRecord(properties.kind) ? properties.kind.const : undefined;
        if (form === null || form.additionalProperties !== false || typeof kind !== "string") {
          throw new Error(`${path}: a oneOf whose branches are not closed objects with a const kind`);
        }
        walkProperties(form, formHome, `${path}[${kind}]`);
      }
      return;
    }
    walkProperties(schema, home, path);
  };
  walkProperties(catalogSchema, catalogSchema, "");
  return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// The checker.
// ---------------------------------------------------------------------------------------------------------------------

interface AuthoringInput {
  readonly markdown: string;
  readonly rules: readonly RuleDef[];
  readonly demoFileSchema: Json;
  readonly catalogSchema: Json;
  readonly authoringViewSchema: Json;
  readonly pluginNames: readonly string[];
}

/** A backticked token shaped like a rule ID: lowercase words joined by `_` (every registry ID has one). */
const RULE_LIKE = /`([a-z][a-z0-9]*(?:_[a-z0-9]+)+)`/g;
/** The chapters whose rule-like tokens are rule IDs: the constraints and the round trip name nothing else so shaped. */
const RULE_CHAPTERS = ["The eleven constraints", "The validation round trip"];

/** The mark a constraint must carry, read from the registry: none listed = yours; all errors = enforced; all warnings = warned. */
function expectedMark(rules: readonly RuleDef[], n: number): MarkKind {
  const listed = rules.filter((r) => r.constraint === n);
  if (listed.length === 0) return "yours";
  if (listed.every((r) => r.severity === "error")) return "enforced";
  if (listed.every((r) => r.severity === "warning")) return "warned";
  throw new Error(`constraint ${String(n)} mixes severities in the registry`);
}

/** The segment IDs of the committed outlines, which the sections of the demo types name. */
function outlineSegmentIds(): string[] {
  if (!fs.existsSync(OUTLINES_DIR)) return [];
  return fs.readdirSync(OUTLINES_DIR).flatMap((name) => {
    const demo = JSON.parse(fs.readFileSync(`${OUTLINES_DIR}${name}`, "utf8")) as { segments: { id: string }[] };
    return demo.segments.map((segment) => segment.id);
  });
}

/**
 * The backticked snake-case names outside fenced blocks that are no rule ID, action, type, timing class, demo type or
 * segment of an outline, sorted.
 */
function otherNames(markdown: string): string[] {
  const known = new Set<string | null | undefined>([
    ...RULES.map((r) => r.id), ...ACTION_KINDS.flatMap((kind) => [kind.type, kind.action, TIMING_CLASS(kind)]),
    ...DEMO_TYPES, ...outlineSegmentIds(),
  ]);
  const names = new Set<string>();
  let inFence = false;
  for (const line of linesOf(markdown)) {
    if (isFence(line)) inFence = !inFence;
    else if (!inFence) for (const m of line.matchAll(RULE_LIKE)) names.add(m[1] ?? "");
  }
  return [...names].filter((name) => !known.has(name)).sort();
}

function sameList(a: readonly string[], b: readonly string[]): boolean {
  return a.length === b.length && a.every((value, i) => value === b[i]);
}

function neutralityProblems(markdown: string, pluginNames: readonly string[]): string[] {
  const problems: string[] = [];
  const lower = markdown.toLowerCase();
  for (const name of pluginNames) if (lower.includes(name)) problems.push(`names the plugin "${name}"`);
  if (markdown.includes("src/")) problems.push("refers to a source directory (src/)");
  const sourceFiles = [...markdown.matchAll(/[\w./-]*\.(?:ts|cpp)\b/g)].map((m) => m[0]);
  if (sourceFiles.length > 0) problems.push(`names a source file: ${sourceFiles.join(", ")}`);
  if (markdown.includes("specs/")) problems.push("refers to an internal planning document (specs/)");
  if (markdown.includes("§")) problems.push("uses a section sign (§) of an internal planning document");
  return problems;
}

function givenProblems(lines: readonly string[]): string[] {
  const items = firstList(lines, false)?.items ?? [];
  const wrong: string[] = [];
  for (let i = 0; i < Math.max(items.length, INPUTS.length); i++) {
    const item = items[i];
    const input = INPUTS[i];
    if (input === undefined) wrong.push(`an extra item "${String(item)}"`);
    else if (item === undefined) wrong.push(`"${input.lead}" is missing`);
    else if (!item.startsWith(input.lead)) wrong.push(`item ${String(i + 1)} does not begin with "${input.lead}"`);
    else if (!item.includes(input.source)) wrong.push(`"${input.lead}" does not name its source ${input.source}`);
  }
  return wrong.length === 0 ? [] : [`## What you are given does not list the nine inputs with their sources: ${wrong.join("; ")}`];
}

function leadsProblem(where: string, items: readonly string[], leads: readonly string[], what: string): string[] {
  const ok = items.length === leads.length && leads.every((lead, i) => items[i]?.startsWith(lead) === true);
  return ok ? [] : [`${where} does not list ${what} in order: ${JSON.stringify(items.map((item) => item.slice(0, 48)))}`];
}

function constraintProblems(lines: readonly string[], rules: readonly RuleDef[]): string[] {
  const problems: string[] = [];
  const items = firstList(lines, true)?.items ?? [];
  const registry = new Set<string>(rules.map((r) => r.id));
  const seen: number[] = [];
  const idDiffs: string[] = [];
  for (const item of items) {
    const index = CONSTRAINTS.findIndex((sentence) => item.startsWith(sentence));
    if (index < 0) {
      problems.push(`## The eleven constraints has an item that begins with no constraint: "${item.slice(0, 60)}"`);
      continue;
    }
    const n = index + 1;
    seen.push(n);
    const found = (Object.keys(MARKS) as MarkKind[]).flatMap((kind) =>
      item.split(MARKS[kind]).slice(1).map(() => kind),
    );
    if (found.length !== 1) {
      problems.push(`constraint ${String(n)} carries ${found.length === 0 ? "no" : "more than one"} enforcer mark`);
      continue;
    }
    const mark = found[0] as MarkKind;
    const expected = expectedMark(rules, n);
    if (mark !== expected) {
      problems.push(`constraint ${String(n)} is marked ${MARKS[mark]}, the registry says ${MARKS[expected]}`);
      continue;
    }
    if (mark === "yours") {
      const shows = REPORT_SHOWS.get(n);
      if (shows !== undefined && !item.includes(shows)) {
        problems.push(`constraint ${String(n)} does not say what the report shows (${shows})`);
      }
      continue;
    }
    const after = item.slice(item.indexOf(MARKS[mark]) + MARKS[mark].length);
    const listed = new Set([...after.matchAll(RULE_LIKE)].map((m) => m[1] ?? "").filter((id) => registry.has(id)));
    const want = new Set<string>(rules.filter((r) => r.constraint === n).map((r) => r.id));
    for (const id of want) if (!listed.has(id)) idDiffs.push(`constraint ${String(n)} lacks \`${id}\``);
    for (const id of listed) {
      if (!want.has(id)) {
        const home = rules.find((r) => r.id === id)?.constraint ?? null;
        idDiffs.push(`constraint ${String(n)} names \`${id}\`, whose registry constraint is ${String(home)}`);
      }
    }
  }
  if (idDiffs.length > 0) problems.push(`the constraints' rule IDs differ from the registry: ${idDiffs.join("; ")}`);
  CONSTRAINTS.forEach((sentence, i) => {
    if (!seen.includes(i + 1)) problems.push(`constraint ${String(i + 1)} is missing: "${sentence}"`);
  });
  if (seen.some((n, i) => i > 0 && n <= (seen[i - 1] ?? 0))) {
    problems.push(`the constraints are out of order: ${seen.join(", ")}`);
  }
  return problems;
}

function demoTypeProblems(lines: readonly string[], demoFileSchema: Json): string[] {
  const problems: string[] = [];
  const properties = demoFileSchema.properties;
  const demoType = isRecord(properties) ? properties.demoType : undefined;
  const enumValues = isRecord(demoType) && Array.isArray(demoType.enum) ? (demoType.enum as unknown[]) : [];
  const titles = subsectionTitles(lines);
  if (!titles.includes(TEMPLATE_HEADING)) problems.push(`## Demo types has no "### ${TEMPLATE_HEADING}"`);
  const templated: string[] = [];
  for (const title of titles) {
    const body = prose(sectionOf(lines, title, 3) ?? []);
    const types = [...body.matchAll(DEMO_TYPE_SPAN)].map((m) => m[1] ?? "");
    const [type] = types;
    if (types.length !== 1 || type === undefined) {
      problems.push(`the template "### ${title}" names ${String(types.length)} demoType code spans, expected one`);
      continue;
    }
    templated.push(type);
    if (!enumValues.includes(type)) {
      problems.push(`the template "### ${title}" declares demoType "${type}", which the demo-file schema's enum does not have`);
    }
  }
  for (const value of enumValues) {
    if (typeof value === "string" && !templated.includes(value)) {
      problems.push(`the demo-file schema's demoType "${value}" has no template`);
    }
  }
  return problems;
}

function catalogTableProblems(lines: readonly string[], schemaPaths: readonly string[]): string[] {
  const table = firstTable(lines);
  if (table === null || !sameList(table.header, CATALOG_HEADER)) {
    return [`## Reading catalog.json has no table | ${CATALOG_HEADER.join(" | ")} |`];
  }
  const problems: string[] = [];
  const documented: string[] = [];
  for (const row of table.rows) {
    const path = cellPath(row[0] ?? "");
    if (path === null || row.length !== CATALOG_HEADER.length || (row[1] ?? "") === "") {
      problems.push(`## Reading catalog.json has a malformed row: ${row.join(" | ")}`);
      continue;
    }
    if (documented.includes(path)) problems.push(`## Reading catalog.json documents "${path}" twice`);
    documented.push(path);
  }
  for (const path of schemaPaths) {
    if (!documented.includes(path)) problems.push(`the catalog path "${path}" is not documented under ## Reading catalog.json`);
  }
  for (const path of new Set(documented)) {
    if (!schemaPaths.includes(path)) {
      problems.push(`## Reading catalog.json documents "${path}", which catalog.schema.json does not have`);
    }
  }
  return problems;
}

/** The text a required literal is looked for in, or null when its place does not exist. */
function placeText(lines: readonly string[], literal: RequiredLiteral): string | null {
  const section = sectionOf(lines, literal.heading);
  if (section === null) return null;
  const place = literal.place;
  switch (place.kind) {
    case "prose":
      return place.sub === undefined ? prose(section) : prose(sectionOf(section, place.sub, 3) ?? []);
    case "rules-list": {
      const lists = listsIn(section);
      const kinds = lists.findIndex((list) => list.items[0]?.startsWith(KINDS[0] ?? "") === true);
      return (kinds < 0 ? undefined : lists[kinds + 1])?.items.join(" ") ?? "";
    }
    case "row": {
      const row = firstTable(section)?.rows.find((cells) => cellPath(cells[0] ?? "") === place.path);
      return row?.[1] ?? "";
    }
  }
}

function literalWhere(literal: RequiredLiteral): string {
  const place = literal.place;
  if (place.kind === "row") return `the "${place.path}" row of ## ${literal.heading}`;
  if (place.kind === "rules-list") return `the rules list of ## ${literal.heading}`;
  return place.sub === undefined ? `## ${literal.heading}` : `### ${place.sub}`;
}

/** Every defect of AUTHORING.md against the registry, the demo-file schema and the catalog schema (FR-049, PD10). */
function authoringProblems(input: AuthoringInput): string[] {
  const lines = linesOf(input.markdown);
  const problems: string[] = [];
  const headings = level2Headings(input.markdown);
  if (!sameList(headings, HEADINGS)) {
    problems.push(`the level-2 headings are ${JSON.stringify(headings)}, expected ${JSON.stringify(HEADINGS)}`);
  }
  problems.push(...neutralityProblems(input.markdown, input.pluginNames));

  const section = (heading: string): string[] | null => sectionOf(lines, heading);
  const given = section("What you are given");
  if (given !== null) problems.push(...givenProblems(given));
  const produce = section("What you produce");
  if (produce !== null) {
    problems.push(...leadsProblem("## What you produce", firstList(produce, false)?.items ?? [], OUTPUTS, "the three artifacts"));
  }
  const demonstrating = section("Demonstrating, not explaining");
  if (demonstrating !== null) {
    problems.push(
      ...leadsProblem("## Demonstrating, not explaining", firstList(demonstrating, true)?.items ?? [], STEPS, "the six steps"),
    );
  }
  const constraints = section("The eleven constraints");
  if (constraints !== null) problems.push(...constraintProblems(constraints, input.rules));
  const registry = new Set<string>(input.rules.map((r) => r.id));
  const unknown = RULE_CHAPTERS.flatMap((heading) => {
    const text = prose(section(heading) ?? []);
    return [...text.matchAll(RULE_LIKE)].map((m) => m[1] ?? "").filter((id) => !registry.has(id));
  });
  if (unknown.length > 0) problems.push(`names rule IDs the registry does not have: ${[...new Set(unknown)].join(", ")}`);
  const grounding = section("Grounding");
  if (grounding !== null) {
    problems.push(...leadsProblem("## Grounding", firstList(grounding, false)?.items ?? [], KINDS, "the four kinds of claim"));
  }
  const demoTypes = section("Demo types");
  if (demoTypes !== null) problems.push(...demoTypeProblems(demoTypes, input.demoFileSchema));
  const catalog = section("Reading catalog.json");
  if (catalog !== null) {
    problems.push(...catalogTableProblems(catalog, catalogPaths(input.catalogSchema, input.authoringViewSchema)));
  }
  for (const literal of LITERALS) {
    const text = placeText(lines, literal);
    if (text !== null && !text.includes(literal.text)) {
      problems.push(`${literalWhere(literal)} lacks ${literal.name}: "${literal.text}"`);
    }
  }
  return problems;
}

// ---------------------------------------------------------------------------------------------------------------------
// Inputs and plants.
// ---------------------------------------------------------------------------------------------------------------------

function readJson(file: string): Json {
  const parsed: unknown = JSON.parse(fs.readFileSync(file, "utf8"));
  if (!isRecord(parsed)) throw new Error(`${file} is not an object`);
  return parsed;
}

/** The plugin names `tools/lint-demo-plugin-names.js` uses: the directory names under plugins/ other than `shared`. */
function pluginNames(): string[] {
  return fs
    .readdirSync(PLUGINS_DIR, { withFileTypes: true })
    .filter((entry) => entry.isDirectory() && entry.name.toLowerCase() !== "shared")
    .map((entry) => entry.name.toLowerCase())
    .sort();
}

function committedText(): string {
  return fs.readFileSync(AUTHORING_FILE, "utf8");
}

function committedInput(): AuthoringInput {
  return {
    markdown: committedText(),
    rules: RULES,
    demoFileSchema: readJson(DEMO_FILE_SCHEMA),
    catalogSchema: readJson(CATALOG_SCHEMA),
    authoringViewSchema: readJson(AUTHORING_VIEW_SCHEMA),
    pluginNames: pluginNames(),
  };
}

function escapeRegExp(text: string): string {
  return text.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
}

/** Replaces every occurrence of `from` (any run of whitespace in it matching any run, so a line wrap) with `to`. */
function replaceFlex(text: string, from: string, to: string): string {
  const pattern = new RegExp(escapeRegExp(from).replace(/ /g, "\\s+"), "g");
  if (!pattern.test(text)) throw new Error(`the plant found no ${JSON.stringify(from)}`);
  return text.replace(pattern, to);
}

/** Applies `edit` to the lines under `<level #> <heading>` (the first such heading) of `markdown`. */
function editSection(markdown: string, heading: string, edit: (body: string[]) => string[], level = 2): string {
  const lines = linesOf(markdown);
  const range = sectionRange(lines, heading, level);
  if (range === null) throw new Error(`the plant found no section ${heading}`);
  return [...lines.slice(0, range[0]), ...edit(lines.slice(range[0], range[1])), ...lines.slice(range[1])].join("\n");
}

/** The [start, end) line range of the list item that starts with `prefix`, its indented continuation lines included. */
function itemRange(body: readonly string[], prefix: string): [number, number] {
  const start = body.findIndex((line) => line.startsWith(prefix));
  if (start < 0) throw new Error(`the plant found no item ${JSON.stringify(prefix)}`);
  let end = start + 1;
  while (end < body.length && /^\s+\S/.test(body[end] ?? "")) end++;
  return [start, end];
}

function editItem(markdown: string, heading: string, prefix: string, edit: (item: string) => string, level = 2): string {
  return editSection(markdown, heading, (body) => {
    const [start, end] = itemRange(body, prefix);
    const edited = edit(body.slice(start, end).join("\n"));
    return [...body.slice(0, start), ...(edited === "" ? [] : edited.split("\n")), ...body.slice(end)];
  }, level);
}

function swapItems(markdown: string, heading: string, first: string, second: string): string {
  return editSection(markdown, heading, (body) => {
    const [a0, a1] = itemRange(body, first);
    const [b0, b1] = itemRange(body, second);
    if (a1 !== b0) throw new Error("the plant swaps adjacent items only");
    return [...body.slice(0, a0), ...body.slice(b0, b1), ...body.slice(a0, a1), ...body.slice(b1)];
  });
}

function removeRow(markdown: string, path: string): string {
  return editSection(markdown, "Reading catalog.json", (body) => {
    const kept = body.filter((line) => !line.startsWith(`| \`${path}\` |`));
    if (kept.length !== body.length - 1) throw new Error(`the plant found no single row for ${path}`);
    return kept;
  });
}

function capitalised(name: string): string {
  return `${name.charAt(0).toUpperCase()}${name.slice(1)}`;
}

/** Appends a paragraph at the end of the file (inside its last chapter). */
function appendParagraph(markdown: string, paragraph: string): string {
  return `${markdown.replace(/\s*$/, "")}\n\n${paragraph}\n`;
}

interface Plant {
  readonly defect: string;
  readonly plant: (input: AuthoringInput) => AuthoringInput;
  /** A substring of the one message the planted defect must produce. */
  readonly needle: (input: AuthoringInput) => string;
}

function onText(edit: (markdown: string) => string): (input: AuthoringInput) => AuthoringInput {
  return (input) => ({ ...input, markdown: edit(input.markdown) });
}

const C = "The eleven constraints";

const PLANTS: readonly Plant[] = [
  {
    defect: "a constraint removed",
    plant: onText((md) => editItem(md, C, "5. ", () => "")),
    needle: () => "constraint 5 is missing",
  },
  {
    defect: "two constraints swapped",
    plant: onText((md) => swapItems(md, C, "2. ", "3. ")),
    needle: () => "the constraints are out of order: 1, 3, 2",
  },
  {
    defect: "one constraint's mark removed",
    plant: onText((md) => editItem(md, C, "3. ", (item) => replaceFlex(item, MARKS.enforced, ""))),
    needle: () => "constraint 3 carries no enforcer mark",
  },
  {
    defect: "a rule ID moved between constraints",
    plant: onText((md) =>
      editItem(
        editItem(md, C, "3. ", (item) => replaceFlex(item, ", `not_a_step_value`", "")),
        C,
        "4. ",
        (item) => replaceFlex(item, "`contradictory_parameter`", "`contradictory_parameter`, `not_a_step_value`"),
      ),
    ),
    needle: () => "constraint 3 lacks `not_a_step_value`; constraint 4 names `not_a_step_value`",
  },
  {
    defect: "an unknown rule ID",
    plant: onText((md) =>
      editItem(md, C, "1. ", (item) => replaceFlex(item, "`action_not_supported`", "`action_not_supported`, `made_up_rule`")),
    ),
    needle: () => "names rule IDs the registry does not have: made_up_rule",
  },
  {
    defect: "a catalog path removed",
    plant: onText((md) => removeRow(md, "pages[].name")),
    needle: () => 'the catalog path "pages[].name" is not documented',
  },
  {
    defect: "the nested path parameters[].displayFormat[table].points[].display removed",
    plant: onText((md) => removeRow(md, "parameters[].displayFormat[table].points[].display")),
    needle: () => 'the catalog path "parameters[].displayFormat[table].points[].display" is not documented',
  },
  {
    defect: "a path the schema lacks added",
    plant: onText((md) =>
      editSection(md, "Reading catalog.json", (body) => {
        const [, end] = itemRange(body, "| `pages[].name` |");
        return [...body.slice(0, end), "| `pages[].colour` | The page's colour. |", ...body.slice(end)];
      }),
    ),
    needle: () => '"pages[].colour", which catalog.schema.json does not have',
  },
  {
    defect: "a plugin name",
    plant: (input) => ({
      ...input,
      markdown: appendParagraph(input.markdown, `This guide was first tried on ${capitalised(input.pluginNames[0] ?? "")}.`),
    }),
    needle: (input) => `names the plugin "${input.pluginNames[0] ?? ""}"`,
  },
  {
    defect: "a src/ reference",
    plant: onText((md) => appendParagraph(md, "The checker lives under src/ in the application.")),
    needle: () => "refers to a source directory (src/)",
  },
  {
    defect: "a .ts path",
    plant: onText((md) => appendParagraph(md, "The rules are listed in rules.ts as well.")),
    needle: () => "names a source file: rules.ts",
  },
  {
    defect: "a specs/ reference",
    plant: onText((md) => appendParagraph(md, "The plan is under specs/ in the repository.")),
    needle: () => "refers to an internal planning document (specs/)",
  },
  {
    defect: "a § sign",
    plant: onText((md) => appendParagraph(md, "This follows plan §9.5.")),
    needle: () => "uses a section sign (§)",
  },
  {
    defect: "a template demoType not in the enum",
    plant: onText((md) =>
      editSection(md, "Demo types", (body) => {
        const at = body.indexOf(`### ${TEMPLATE_HEADING}`);
        if (at < 0) throw new Error("the plant found no first template");
        const template = ["### Preset tour", "", 'Declare it with `demoType: "preset_tour"`.', ""];
        return [...body.slice(0, at), ...template, ...body.slice(at)];
      }),
    ),
    needle: () => 'declares demoType "preset_tour", which the demo-file schema\'s enum does not have',
  },
  {
    defect: "an enum value added to a copy of the demo-file schema with no template",
    plant: (input) => {
      const copy = structuredClone(input.demoFileSchema) as { properties: { demoType: { enum: string[] } } };
      copy.properties.demoType.enum.push("long_tour");
      return { ...input, demoFileSchema: copy };
    },
    needle: () => 'the demo-file schema\'s demoType "long_tour" has no template',
  },
  {
    defect: "the template of a Phase 22 type removed",
    plant: onText((md) => editSection(md, "Demo types", (body) => {
      const range = sectionRange(body, "Preset showcase", 3);
      if (range === null) throw new Error("the plant found no Preset showcase");
      return [...body.slice(0, range[0] - 1), ...body.slice(range[1])];
    })),
    needle: () => 'the demo-file schema\'s demoType "preset_showcase" has no template',
  },
  ...LITERALS.map(
    (literal): Plant => ({
      defect: `${literal.name} removed`,
      plant: onText((md) => {
        const sub = literal.place.kind === "prose" ? literal.place.sub : undefined;
        return sub === undefined
          ? editSection(md, literal.heading, (body) => replaceFlex(body.join("\n"), literal.text, "").split("\n"))
          : editSection(md, sub, (body) => replaceFlex(body.join("\n"), literal.text, "").split("\n"), 3);
      }),
      needle: () => `lacks ${literal.name}`,
    }),
  ),
];

// ---------------------------------------------------------------------------------------------------------------------
// Cases.
// ---------------------------------------------------------------------------------------------------------------------

describe("AUTHORING.md sync (FR-049)", () => {
  it("SC-011 the committed AUTHORING.md passes", () => {
    expect(authoringProblems(committedInput())).toEqual([]);
  });

  it.each(PLANTS.map((p) => [p.defect, p] as const))("SC-011 planted: %s", (_defect, p) => {
    const input = committedInput();
    const planted = p.plant(input);
    const problems = authoringProblems(planted);
    expect(problems).toHaveLength(1);
    expect(problems[0]).toContain(p.needle(input));
  });

  it("Phase 25 SC-023 every backticked snake-case name is a rule ID, an action, type, timing class, demo type or outline segment, or in the short list", () => {
    expect(otherNames(committedText())).toEqual(OTHER_NAMES);
    const planted = appendParagraph(committedText(), "Refused (`midi_type_not_supported`).");
    expect(otherNames(planted)).toEqual([...OTHER_NAMES, "midi_type_not_supported"].sort());
  });

  it("the file is LF only and is the eight chapters in order", () => {
    const text = committedText();
    expect(text.includes("\r")).toBe(false);
    expect(level2Headings(text)).toEqual(HEADINGS);
  });
});

describe("AUTHORING.md content (SC-012)", () => {
  const lines = (): string[] => linesOf(committedText());
  const under = (heading: string, level = 2): string[] => {
    const found = sectionOf(lines(), heading, level);
    if (found === null) throw new Error(`no section ${heading}`);
    return found;
  };

  it("SC-012 the nine §9.1 inputs in order as list items under ## What you are given, each naming its source", () => {
    const items = firstList(under("What you are given"), false)?.items ?? [];
    expect(items).toHaveLength(INPUTS.length);
    INPUTS.forEach((input, i) => {
      expect(items[i]?.startsWith(input.lead), input.lead).toBe(true);
      expect(items[i], input.lead).toContain(input.source);
    });
  });

  it("SC-012 the three items under ## What you produce", () => {
    const items = firstList(under("What you produce"), false)?.items ?? [];
    expect(items.map((item, i) => item.startsWith(OUTPUTS[i] ?? "\u0000"))).toEqual([true, true, true]);
  });

  it("SC-012 the six §9.3 steps in order", () => {
    const items = firstList(under("Demonstrating, not explaining"), true)?.items ?? [];
    expect(items.map((item, i) => item.startsWith(STEPS[i] ?? "\u0000"))).toEqual(STEPS.map(() => true));
  });

  it("SC-012 the eleven constraints in order, each with one mark", () => {
    const items = firstList(under(C), true)?.items ?? [];
    expect(items.map((item, i) => item.startsWith(CONSTRAINTS[i] ?? "\u0000"))).toEqual(CONSTRAINTS.map(() => true));
    expect(items.map((item, i) => item.includes(MARKS[expectedMark(RULES, i + 1)]))).toEqual(CONSTRAINTS.map(() => true));
  });

  it("SC-012 the four §5.3 kinds", () => {
    const items = firstList(under("Grounding"), false)?.items ?? [];
    expect(items.map((item, i) => item.startsWith(KINDS[i] ?? "\u0000"))).toEqual([true, true, true, true]);
  });

  it("SC-012 the short feature walkthrough template", () => {
    const template = prose(under(TEMPLATE_HEADING, 3));
    expect(template).toContain('`demoType: "short_feature_walkthrough"`');
    expect(template).toContain("This is the short form of a full feature walkthrough.");
  });

  it("Phase 22 SC-006 every type has a section, and none is listed as not yet templated", () => {
    expect(subsectionTitles(under("Demo types"))).toHaveLength(DEMO_TYPES.length);
    expect(committedText().toLowerCase()).not.toContain("not yet templated");
  });

  it("SC-012 every PD10 literal under its heading", () => {
    const missing = LITERALS.filter((literal) => !(placeText(lines(), literal) ?? "").includes(literal.text));
    expect(missing.map((literal) => literal.name)).toEqual([]);
  });

  it("Phase 14 SC-014 the table covers the pronunciation list, after the patterns", () => {
    expect(catalogPaths(readJson(CATALOG_SCHEMA), readJson(AUTHORING_VIEW_SCHEMA))).toEqual(
      expect.arrayContaining(PRONUNCIATION_PATHS),
    );
    const documented = (firstTable(under("Reading catalog.json"))?.rows ?? []).map((row) => cellPath(row[0] ?? ""));
    const start = documented.indexOf("patterns[].events") + 1;
    expect(documented.slice(start, start + PRONUNCIATION_PATHS.length)).toEqual(PRONUNCIATION_PATHS);
  });

  it("Phase 14 FR-040 one paragraph, not a constraint, says to copy matching entries into pronunciationHints", () => {
    const paragraphs = under("Reading catalog.json").join("\n").split(/\n\s*\n/).filter((p) => !p.startsWith("|"));
    const naming = paragraphs.filter((p) => p.includes("`pronunciationHints`"));
    expect(naming).toHaveLength(1);
    expect(naming[0]).toContain("`pronunciation`");
    expect(listsIn(linesOf(naming[0] ?? ""))).toEqual([]);
    expect(firstList(under(C), true)?.items).toHaveLength(11);
  });

  it("Phase 12 SC-012 the table covers the elements and the highlight members, after the pronunciation list", () => {
    expect(catalogPaths(readJson(CATALOG_SCHEMA), readJson(AUTHORING_VIEW_SCHEMA))).toEqual(
      expect.arrayContaining(ELEMENT_PATHS),
    );
    const documented = (firstTable(under("Reading catalog.json"))?.rows ?? []).map((row) => cellPath(row[0] ?? ""));
    const start = documented.indexOf("pronunciation[].sayAs") + 1;
    expect(documented.slice(start, start + ELEMENT_PATHS.length)).toEqual(ELEMENT_PATHS);
  });

  it("Phase 25 FR-044 the table covers the controllers and the programs, after the event types", () => {
    const paths = catalogPaths(readJson(CATALOG_SCHEMA), readJson(AUTHORING_VIEW_SCHEMA));
    expect(paths.filter((path) => /^midi(?:Controllers|Programs)/.test(path))).toEqual(PLUGIN_MIDI_PATHS);
    const documented = (firstTable(under("Reading catalog.json"))?.rows ?? []).map((row) => cellPath(row[0] ?? ""));
    const start = documented.indexOf("midiEventTypes.unsupported") + 1;
    expect(documented.slice(start, start + PLUGIN_MIDI_PATHS.length)).toEqual(PLUGIN_MIDI_PATHS);
  });

  it("Phase 12 FR-027 the elements are explained under one heading of the catalog chapter, not as a constraint", () => {
    expect(subsectionTitles(under("Reading catalog.json"))).toEqual([ELEMENTS_HEADING, CHANGES_HEADING]);
    expect(firstList(under(C), true)?.items).toHaveLength(11);
  });

  it("Phase 14 SC-016 AUTHORING.md names the added pauses", () => {
    const all = lines();
    const introduction = all.slice(0, all.findIndex((line) => line.startsWith("## ")));
    expect(prose(introduction)).toContain(ADDED_PAUSES_SENTENCE);
  });
});

describe("the readers and the catalog walker", () => {
  it("reads lists: markers, continuation lines, and a blank line or other text ending a list", () => {
    const md = ["Intro.", "", "- a", "  more", "- b", "", "1. one", "2. two", "   wrapped", "text", "- c"];
    expect(listsIn(md)).toEqual([
      { ordered: false, items: ["a more", "b"] },
      { ordered: true, items: ["one", "two wrapped"] },
      { ordered: false, items: ["c"] },
    ]);
  });

  it("follows authoring-view references and local $defs, tags a oneOf by its const kind, leaves other contracts", () => {
    const view: Json = {
      $id: "urn:view",
      properties: { things: { type: "array", items: { $ref: "#/$defs/thing" } } },
      $defs: {
        thing: {
          type: "object",
          properties: {
            id: { $ref: "urn:other#/$defs/id" },
            shape: {
              oneOf: [
                { type: "object", additionalProperties: false, properties: { kind: { const: "a" } } },
                { type: "object", additionalProperties: false, properties: { kind: { const: "b" }, size: { $ref: "#/$defs/size" } } },
              ],
            },
          },
        },
        size: { type: "object", properties: { w: { type: "number" } } },
      },
    };
    const catalog: Json = {
      properties: {
        things: { $ref: "urn:view#/properties/things" },
        report: { $ref: "urn:report#/properties/snapshot" },
        list: { type: "array", items: { $ref: "#/$defs/entry" } },
      },
      $defs: { entry: { type: "object", properties: { name: { type: "string" } } } },
    };
    expect(catalogPaths(catalog, view)).toEqual([
      "things",
      "things[].id",
      "things[].shape",
      "things[].shape[a].kind",
      "things[].shape[b].kind",
      "things[].shape[b].size",
      "things[].shape[b].size.w",
      "report",
      "list",
      "list[].name",
    ]);
  });

  it("reaches the nested authoring-view members of the real catalog schema", () => {
    const paths = catalogPaths(readJson(CATALOG_SCHEMA), readJson(AUTHORING_VIEW_SCHEMA));
    for (const path of [
      "parameters[].displayFormat[table].points[].display",
      "parameters[].values[].normalizedValue",
      "scenarioHints[].suggestedMidiPatternId",
      "actions[].supported",
      "snapshot",
      "limits",
    ]) {
      expect(paths, path).toContain(path);
    }
    expect(paths.filter((path) => path.startsWith("snapshot.") || path.startsWith("limits."))).toEqual([]);
  });
});
