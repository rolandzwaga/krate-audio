// FORMAT.md's sync test (specs/krate-demo-phase7/spec.md DS18, FR-010 to FR-015, SC-009; plan.md PD16, section 7.2
// row `format-doc.test.ts`; tasks.md T010 for the field reference, T061 for the rest: rules, limits, timeline,
// encoding, examples, illustrations and the report).
// The markdown table parser, the section and fenced-block readers and the schema walker live here. PD16's path
// grammar: members joined by `.`, array items `[]`, a discriminated branch `[<tag value>]`, a nested branch
// `[<type>:<branch>]` (the nested tag's `const`, or the branch's `title` for an `enum` branch), a map's values `.*`;
// a `$ref` into another contract is a leaf.
import fs from "node:fs";
import { fileURLToPath } from "node:url";
import { describe, expect, it } from "vitest";

import { DEMO_TYPES } from "../../src/validator/demo-types.ts";
import { validateDemo } from "../../src/validator/gate.ts";
import { LIMITS } from "../../src/validator/limits.ts";
import { renderReportText } from "../../src/validator/render-text.ts";
import { serializeReport } from "../../src/validator/report.ts";
import { RULES, ruleOf } from "../../src/validator/rules.ts";
import type { RuleId } from "../../src/validator/rules.ts";
import { ACTION_KINDS, TIMING_CLASS } from "../../src/validator/types.ts";
import { coveredPresentationContext, exampleContext, presentationContext } from "../helpers/demo-files.ts";

const FORMAT_FILE = fileURLToPath(new URL("../../authoring/FORMAT.md", import.meta.url));
const SCHEMA_FILE = fileURLToPath(new URL("../../contracts/demo-file/demo-file.schema.json", import.meta.url));
const PLUGINS_DIR = fileURLToPath(new URL("../../../../plugins/", import.meta.url));
const FIELD_HEADER = ["Path", "Type", "Required", "Allowed", "Names from"];
const RULES_HEADER = ["Rule", "Severity", "Triggered when", "How to fix"];
const LIMITS_HEADER = ["Limit", "Value", "Meaning"];
const CLASS_HEADER = ["Class", "Actions"];
/** FR-012's seven subsections and Phase 25's "Controllers", in the order the chapter gives them. */
const TIMELINE_SUBSECTIONS = [
  "Timestamps relative to segment start",
  "Sequential order with non-blocking effects",
  "Ramp overlap",
  "MIDI scheduling",
  "Controllers",
  "Waits and settling",
  "Failed actions",
  "Capture markers and narration",
];
const REQUESTED_DURATION_SENTENCE =
  "Durations in the file are requested automation and note durations, measured on the host's sample clock.";
const ENTRY_STATE_FAILED_SENTENCE =
  "A segment whose entry state cannot be reached runs no action and has no recording, and the later segments still run.";
/** The kinds with a worked example under a heading of their own: `select_page` and the twelve presentation actions. */
const SCREEN_KINDS = ACTION_KINDS.filter((kind) => kind.type === "select_page" || kind.type === "presentation");
/** The six controller and program actions (specs/krate-demo-phase25/spec.md FR-016). */
const CONTROLLER_ACTIONS = ["pitch_bend", "mod_wheel", "sustain_pedal", "aftertouch", "control_change", "program_change"];
/**
 * What the Timeline chapter says about controllers and programs (specs/krate-demo-phase25/spec.md FR-046): the place, a
 * `**Lead.**` paragraph of the introduction or a `### ` subsection, and a phrase it holds.
 */
const CONTROLLER_STATEMENTS: readonly (readonly [place: string, phrase: string])[] = [
  // FR-059, DS14: no order on one millisecond, the wait, and how the pedal is then judged (FR-038).
  ["**Same time.**", "A controller movement and a note event on the same millisecond are simultaneous too: no order between them is promised"],
  ["**Same time.**", "put a `wait` between the movement and the note"],
  ["**Same time.**", "among the note events of the MIDI actions file order holds too"],
  ["**Same time.**", "a note-off at the moment the pedal goes down counts as held"],
  ["**Same time.**", "a pedal lifted and pressed at one time counts as never lifted, in either file order"],
  // FR-038: the pedal holds a note; its last movements at one time that end with a lift.
  ["**Sounding.**", "A note whose note-off comes while the sustain pedal is down sounds until the pedal goes up, plus the release"],
  ["**Sounding.**", "With a pedal that never goes up, the note sounds until the segment's end, and only `pedal_not_released` is reported"],
  ["**Sounding.**", "`note_past_segment_end` and `note_retriggered` still use the note-off itself"],
  ["**Sounding.**", "When the pedal's last movements share one time and the last of them in the file lifts it, the pedal is up after it, so `pedal_not_released` is not reported"],
  ["**Sounding.**", "the note sounds until the later of two times: the segment's end, or the release after the lift"],
  ["**Sounding.**", "`segment_not_ended` is reported when that is after the segment's end"],
  // FR-037.
  ["**Known start values.**", "Four things forget every known start value: an entry `presetId`, a `load_preset` action, a `program_change`, and an instant set"],
  // FR-036.
  ["Ramp overlap", "Two ramps of one controller must not overlap either, and a controller must not be moved while its own ramp runs"],
  ["Ramp overlap", "Each controller that moves within the window counts like a parameter"],
  ["Ramp overlap", "at a `load_preset`, at a `program_change` or at an instant set of a parameter that is not automatable"],
  ["MIDI scheduling", "the `controlChange` and `pitchBend` events and `program_change` are placed on exact samples"],
  // FR-032, DS13, FR-049.
  ["Controllers", "A target is what a controller moves in the plugin"],
  ["Controllers", "The rules work per target"],
  ["Controllers", "Every segment starts with all controllers at their defaults"],
  ["Controllers", "A preset may reset the controllers"],
  ["Controllers", "every controller must be at its default and the pedal up at a `load_preset` and at a `program_change`"],
  ["Controllers", "`transition_crosses_state_change`"],
  ["Controllers", "At the end of a run the host returns every controller to its default"],
  // DS12, FR-036: both sides of a program change.
  ["Waits and settling", "A `program_change` needs `settleMs` on both sides"],
  ["Waits and settling", "After it, the next fixed-time or must-complete action and the next controller movement come at least `settleMs` later"],
  ["Waits and settling", "Before it, the last instant set, the last end of a ramp or sweep and the last controller movement came at least `settleMs` earlier"],
  ["Waits and settling", "an event of a `play_events` that began earlier is judged too"],
  // FR-039.
  ["Capture markers and narration", "no must-complete action or `program_change` is settling"],
];
/** The backticked snake-case names of the prose that are no rule ID, action, type or timing class; every demo type is one. */
const OTHER_NAMES = [
  "action_execution_failed", "action_failed", "completed_late", "demo_focus", "entry_state_failed", "example_synth",
  "issued_late", "release_tail", "state_disagrees", "transport_failed", ...DEMO_TYPES,
].sort();

type Json = Readonly<Record<string, unknown>>;

function isRecord(value: unknown): value is Json {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

interface Table {
  readonly header: readonly string[];
  readonly rows: readonly (readonly string[])[];
}

/** The cells of one table line: split on `|` not preceded by `\`, outer pipes dropped, `\|` unescaped, trimmed. */
function splitRow(line: string): string[] {
  let body = line.trim();
  if (body.startsWith("|")) body = body.slice(1);
  if (body.endsWith("|") && !body.endsWith("\\|")) body = body.slice(0, -1);
  return body.split(/(?<!\\)\|/).map((cell) => cell.replaceAll("\\|", "|").trim());
}

/** The first markdown table under the `## <heading>` line, up to the next `## ` heading; LF and CRLF accepted. */
function tableUnder(markdown: string, heading: string): Table {
  const lines = markdown.split(/\r?\n/);
  const start = lines.indexOf(`## ${heading}`);
  if (start < 0) throw new Error(`no "## ${heading}" section`);
  const section: string[] = [];
  for (const line of lines.slice(start + 1)) {
    if (line.startsWith("## ")) break;
    section.push(line);
  }
  const first = section.findIndex((line) => line.trim().startsWith("|"));
  if (first < 0) throw new Error(`no table under "## ${heading}"`);
  const tableLines: string[] = [];
  for (const line of section.slice(first)) {
    if (!line.trim().startsWith("|")) break;
    tableLines.push(line);
  }
  const [headerLine, separator, ...rest] = tableLines;
  if (headerLine === undefined || separator === undefined || !/^\|?\s*:?-+/.test(separator.trim())) {
    throw new Error(`the table under "## ${heading}" has no header and separator`);
  }
  return { header: splitRow(headerLine), rows: rest.map(splitRow) };
}

/** A first-column cell's path: the text inside its backticks. */
function cellPath(cell: string): string {
  const match = /^`([^`]+)`$/.exec(cell);
  if (match?.[1] === undefined) throw new Error(`the path cell ${JSON.stringify(cell)} is not one backticked path`);
  return match[1];
}

const PATH_TOKEN = String.raw`[A-Za-z][A-Za-z0-9]*(?:\[(?:[a-z_]+(?::[a-z_]+)?)?\])?`;
/** PD16's path grammar. */
const FIELD_PATH = new RegExp(String.raw`^${PATH_TOKEN}(?:\.(?:${PATH_TOKEN}|\*))*$`);

/** Every property path of a schema (PD16), with whether its object's or branch's `required` names it. */
function schemaPaths(root: Json): Map<string, boolean> {
  const out = new Map<string, boolean>();
  const add = (path: string, required: boolean): void => {
    if (out.has(path)) throw new Error(`the walker reached ${path} twice`);
    out.set(path, required);
  };
  const resolve = (node: unknown): Json | null => {
    if (!isRecord(node)) return null;
    const ref = node.$ref;
    if (typeof ref !== "string") return node;
    if (!ref.startsWith("#/$defs/")) return null; // a reference into another contract is a leaf
    const defs = root.$defs;
    if (!isRecord(defs)) throw new Error("the schema has no $defs");
    return resolve(defs[ref.slice("#/$defs/".length)]);
  };
  const branches = (node: Json, prefix: string): [string, Json][] => {
    const discriminator = node.discriminator;
    const oneOf = node.oneOf;
    if (!isRecord(discriminator) || typeof discriminator.propertyName !== "string" || !Array.isArray(oneOf)) {
      throw new Error("a discriminator without a propertyName or a oneOf");
    }
    const tag = discriminator.propertyName;
    const found: [string, Json][] = [];
    for (const item of oneOf) {
      const branch = resolve(item);
      const properties = branch?.properties;
      const tagSchema = isRecord(properties) ? properties[tag] : undefined;
      if (branch === null || !isRecord(tagSchema)) throw new Error(`a branch without properties.${tag}`);
      const value = typeof tagSchema.const === "string" ? tagSchema.const : branch.title;
      if (typeof value !== "string") throw new Error(`an enum branch of ${tag} without a title`);
      const label = prefix === "" ? value : `${prefix}:${value}`;
      if (branch.discriminator === undefined) found.push([label, branch]);
      else found.push(...branches(branch, label));
    }
    return found;
  };
  const walkProperties = (node: Json, path: string): void => {
    const properties = node.properties;
    if (!isRecord(properties)) return;
    const required = Array.isArray(node.required) ? node.required : [];
    for (const [key, child] of Object.entries(properties)) {
      const childPath = path === "" ? key : `${path}.${key}`;
      add(childPath, required.includes(key));
      walkValue(child, childPath);
    }
  };
  const walkValue = (node: unknown, path: string): void => {
    const schema = resolve(node);
    if (schema === null) return;
    if (schema.items !== undefined) {
      const items = resolve(schema.items);
      if (items?.discriminator !== undefined) {
        for (const [label, branch] of branches(items, "")) walkProperties(branch, `${path}[${label}]`);
      } else {
        walkValue(schema.items, `${path}[]`);
      }
      return;
    }
    walkProperties(schema, path);
    if (isRecord(schema.additionalProperties)) {
      add(`${path}.*`, false);
      walkValue(schema.additionalProperties, `${path}.*`);
    }
  };
  walkProperties(root, "");
  return out;
}

function readSchema(): Json {
  const parsed: unknown = JSON.parse(fs.readFileSync(SCHEMA_FILE, "utf8"));
  if (!isRecord(parsed)) throw new Error("the demo-file schema is not an object");
  return parsed;
}

function fieldTable(): Table {
  return tableUnder(fs.readFileSync(FORMAT_FILE, "utf8"), "Field reference");
}

function formatText(): string {
  return fs.readFileSync(FORMAT_FILE, "utf8");
}

/** The backticked snake-case names outside fenced blocks, each once, sorted. */
function snakeCaseNames(markdown: string): string[] {
  const names = new Set<string>();
  let inFence = false;
  for (const line of markdown.split(/\r?\n/)) {
    if (isFence(line)) inFence = !inFence;
    else if (!inFence) for (const m of line.matchAll(/`([a-z][a-z0-9]*(?:_[a-z0-9]+)+)`/g)) names.add(m[1] ?? "");
  }
  return [...names].sort();
}

/** The snake-case names of `markdown` that are no rule ID, action, type or timing class. */
function otherNames(markdown: string): string[] {
  const known = new Set<string | null | undefined>([
    ...RULES.map((r) => r.id), ...ACTION_KINDS.flatMap((kind) => [kind.type, kind.action, TIMING_CLASS(kind)]),
  ]);
  return snakeCaseNames(markdown).filter((name) => !known.has(name));
}

/** The paragraph of `lines` that starts with `lead`, up to the next blank line, as prose; "" when there is none. */
function paragraphOf(lines: readonly string[], lead: string): string {
  const start = lines.findIndex((line) => line.startsWith(lead));
  if (start < 0) return "";
  const end = lines.findIndex((line, i) => i > start && line.trim() === "");
  return prose(lines.slice(start, end < 0 ? undefined : end));
}

/** Lines of prose as one string, every run of whitespace (a line wrap included) one space. */
function prose(lines: readonly string[]): string {
  return lines.join(" ").replace(/\s+/g, " ").trim();
}

/** A fence line opens or closes a fenced block. */
function isFence(line: string): boolean {
  return line.trim().startsWith("```");
}

/**
 * The lines under the `<level #> <heading>` line, up to the next heading of the same or a higher level outside a
 * fenced block; LF and CRLF accepted.
 */
function sectionLines(markdown: string, heading: string, level = 2): string[] {
  const lines = markdown.split(/\r?\n/);
  const marker = `${"#".repeat(level)} ${heading}`;
  const start = lines.indexOf(marker);
  if (start < 0) throw new Error(`no "${marker}" section`);
  const out: string[] = [];
  let inFence = false;
  for (const line of lines.slice(start + 1)) {
    if (isFence(line)) inFence = !inFence;
    const hashes = inFence ? undefined : /^(#{1,6}) /.exec(line)?.[1];
    if (hashes !== undefined && hashes.length <= level) break;
    out.push(line);
  }
  return out;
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

/** The lines of `lines` before its first `### ` heading (a chapter's introduction). */
function introLines(lines: readonly string[]): string[] {
  const first = lines.findIndex((line) => line.startsWith("### "));
  return first < 0 ? [...lines] : lines.slice(0, first);
}

/** The body of the fenced block opening at `lines[i]` (exactly ```` ```<lang> ````) and the index after its closing fence. */
function fenceAt(lines: readonly string[], i: number, lang: string): { body: string[]; next: number } {
  if (lines[i]?.trim() !== "```" + lang) throw new Error(`line ${String(i + 1)}: expected a fenced ${lang} block`);
  const body: string[] = [];
  for (let j = i + 1; j < lines.length; j++) {
    const line = lines[j] ?? "";
    if (line.trim() === "```") return { body, next: j + 1 };
    body.push(line);
  }
  throw new Error(`line ${String(i + 1)}: the fenced ${lang} block is not closed`);
}

interface MarkedBlock {
  readonly kind: "example" | "illustration" | "report-example" | "context-illustration";
  readonly ruleId: string | undefined;
  /** The `## ` heading the block sits under. */
  readonly section: string;
  readonly json: readonly string[];
  /** The fenced `text` block after the `json` block of a report example or a context illustration. */
  readonly text: readonly string[] | undefined;
}

const MARKER = /^<!-- (?:(example)|(illustration): ([a-z_]+)|(report-example|context-illustration): ([a-z_]+)) -->$/;

/**
 * PD16's marked blocks: `<!-- example -->` or `<!-- illustration: <ruleId> -->` directly above a fenced `json` block;
 * `<!-- report-example: <ruleId> -->` or `<!-- context-illustration: <ruleId> -->` (Phase 18 PD5: a rule that only a
 * context can show) directly above a fenced `json` block, then (after blank lines) a fenced `text` block. A line that starts like a marker but is not one is an error, never skipped.
 */
function markedBlocks(markdown: string): MarkedBlock[] {
  const lines = markdown.split(/\r?\n/);
  const out: MarkedBlock[] = [];
  let section = "";
  let inFence = false;
  for (let i = 0; i < lines.length; i++) {
    const line = lines[i] ?? "";
    if (isFence(line)) {
      inFence = !inFence;
      continue;
    }
    if (inFence) continue;
    if (line.startsWith("## ")) {
      section = line.slice(3);
      continue;
    }
    const match = MARKER.exec(line.trim());
    if (match === null) {
      if (/<!--\s*(?:example|illustration|report-example|context)/.test(line)) throw new Error(`line ${String(i + 1)}: a malformed marker ${JSON.stringify(line)}`);
      continue;
    }
    const json = fenceAt(lines, i + 1, "json");
    const withText = match[4];
    if (withText === "report-example" || withText === "context-illustration") {
      let k = json.next;
      while ((lines[k] ?? "").trim() === "" && k < lines.length) k++;
      const text = fenceAt(lines, k, "text");
      out.push({ kind: withText, ruleId: match[5], section, json: json.body, text: text.body });
      i = text.next - 1;
    } else {
      out.push({
        kind: match[1] === undefined ? "illustration" : "example",
        ruleId: match[3],
        section,
        json: json.body,
        text: undefined,
      });
      i = json.next - 1;
    }
  }
  return out;
}

/** A block's bytes: its lines joined with LF plus a final LF, in UTF-8 (PD16), whatever the checkout's line ends. */
function blockBytes(body: readonly string[]): Uint8Array {
  return new TextEncoder().encode(`${body.join("\n")}\n`);
}

/** The distinct rule IDs of the report's findings of one severity, sorted. */
function ruleIdsOf(bytes: Uint8Array, severity: "error" | "warning", context = exampleContext()): string[] {
  const { report } = validateDemo(bytes, context);
  return [...new Set(report.findings.filter((f) => f.severity === severity).map((f) => f.ruleId))].sort();
}

/** `<type>` or `<type>:<action>` (PD16's spelling of an action in the timing-class table). */
function kindLabel(kind: { readonly type: string; readonly action?: string }): string {
  return kind.action === undefined ? kind.type : `${kind.type}:${kind.action}`;
}

/** The `<type>` / `<type>:<action>` labels of every action of a parsed demo file. */
function actionLabels(doc: unknown): string[] {
  if (!isRecord(doc) || !Array.isArray(doc.segments)) return [];
  const out: string[] = [];
  for (const segment of doc.segments as unknown[]) {
    if (!isRecord(segment) || !Array.isArray(segment.actions)) continue;
    for (const action of segment.actions as unknown[]) {
      if (!isRecord(action) || typeof action.type !== "string") continue;
      out.push(typeof action.action === "string" ? `${action.type}:${action.action}` : action.type);
    }
  }
  return out;
}

/**
 * The one worked example under the heading of a kind: `### select_page`, `### midi <action>`, or `#### <action>` below
 * `### presentation`.
 */
function workedExample(kind: { readonly type: string; readonly action?: string }): MarkedBlock {
  const lines = kind.action === undefined || kind.type === "midi"
    ? sectionLines(formatText(), kind.action === undefined ? kind.type : `${kind.type} ${kind.action}`, 3)
    : sectionLines(sectionLines(formatText(), kind.type, 3).join("\n"), kind.action, 4);
  const [example, ...more] = markedBlocks(lines.join("\n")).filter((b) => b.kind === "example");
  if (example === undefined || more.length > 0) throw new Error(`${kindLabel(kind)}: ${String(more.length + 1)} examples, not one`);
  return example;
}

/** The plugin names `tools/lint-demo-plugin-names.js` uses: the directory names under plugins/ other than `shared`. */
function pluginNames(): string[] {
  return fs
    .readdirSync(PLUGINS_DIR, { withFileTypes: true })
    .filter((entry) => entry.isDirectory() && entry.name.toLowerCase() !== "shared")
    .map((entry) => entry.name.toLowerCase());
}

describe("FORMAT.md field reference", () => {
  it("line 1 names schemaVersion 1", () => {
    const firstLine = fs.readFileSync(FORMAT_FILE, "utf8").split(/\r?\n/)[0];
    expect(firstLine).toBe("# Krate Demo demo file format, schemaVersion 1");
  });

  it("the field reference table has the PD16 columns and one path per row, each in the path grammar", () => {
    const table = fieldTable();
    expect(table.header).toEqual(FIELD_HEADER);
    const paths = table.rows.map((row) => cellPath(row[0] ?? ""));
    for (const row of table.rows) expect(row.length, row.join(" | ")).toBe(FIELD_HEADER.length);
    expect(paths.filter((p) => !FIELD_PATH.test(p))).toEqual([]);
    expect(paths.filter((p, i) => paths.indexOf(p) !== i)).toEqual([]);
  });

  it("SC-009 field reference equals the schema", () => {
    const schema = schemaPaths(readSchema());
    const documented = new Set(fieldTable().rows.map((row) => cellPath(row[0] ?? "")));
    const undocumented = [...schema.keys()].filter((p) => !documented.has(p));
    const phantom = [...documented].filter((p) => !schema.has(p));
    expect({ undocumented, phantom }).toEqual({ undocumented: [], phantom: [] });
  });

  it("the Required column equals the schema's required arrays", () => {
    const schema = schemaPaths(readSchema());
    const wrong: string[] = [];
    for (const row of fieldTable().rows) {
      const path = cellPath(row[0] ?? "");
      const cell = row[2] ?? "";
      if (cell !== "yes" && cell !== "no") wrong.push(`${path}: Required is ${JSON.stringify(cell)}`);
      else if (schema.has(path) && (cell === "yes") !== schema.get(path)) wrong.push(`${path}: Required is ${cell}`);
    }
    expect(wrong).toEqual([]);
  });
});

describe("FORMAT.md rules and limits", () => {
  it("the rules table header is exactly Rule | Severity | Triggered when | How to fix", () => {
    expect(tableUnder(formatText(), "Rules").header).toEqual(RULES_HEADER);
  });

  it("rules table equals the registry", () => {
    const table = tableUnder(formatText(), "Rules");
    expect(table.rows).toHaveLength(RULES.length);
    for (const row of table.rows) expect(row.length, row.join(" | ")).toBe(RULES_HEADER.length);
    const documented = table.rows.map((row) => [cellPath(row[0] ?? ""), row[1] ?? ""]);
    const ids = documented.map(([id]) => id);
    expect(ids.filter((id, i) => ids.indexOf(id) !== i)).toEqual([]);
    expect([...documented].sort(([a = ""], [b = ""]) => (a < b ? -1 : a > b ? 1 : 0))).toEqual(
      RULES.map((r) => [r.id, r.severity]).sort(([a = ""], [b = ""]) => (a < b ? -1 : a > b ? 1 : 0)),
    );
    // The trigger and the fix are the registry's own wording (spec FR-013; the registry's `trigger` is "the text
    // FORMAT.md prints").
    const wording = table.rows.filter((row) => {
      const rule = ruleOf(cellPath(row[0] ?? "") as RuleId);
      return row[2] !== rule.trigger || row[3] !== rule.fixHint;
    });
    expect(wording.map((row) => row[0])).toEqual([]);
  });

  it("the rules section states that only the conditions the file and the run configuration decide are checked", () => {
    const text = prose(sectionLines(formatText(), "Rules"));
    expect(text).toContain("only the conditions the file and the run configuration decide");
    expect(text).toContain("when the demo is recorded");
  });

  it("limits table equals limits.ts", () => {
    const table = tableUnder(formatText(), "Limits");
    expect(table.header).toEqual(LIMITS_HEADER);
    const bad = table.rows.filter((row) => row.length !== LIMITS_HEADER.length || !/^\d+$/.test(row[1] ?? "") || (row[2] ?? "") === "");
    expect(bad).toEqual([]);
    const keys = table.rows.map((row) => cellPath(row[0] ?? ""));
    expect(keys.filter((k, i) => keys.indexOf(k) !== i)).toEqual([]);
    expect(Object.fromEntries(table.rows.map((row) => [cellPath(row[0] ?? ""), Number(row[1])]))).toEqual({ ...LIMITS });
  });
});

describe("FORMAT.md timeline", () => {
  it("the eight timeline subsections and the requested-duration sentence", () => {
    const md = formatText();
    expect(subsectionTitles(sectionLines(md, "Timeline"))).toEqual(TIMELINE_SUBSECTIONS);
    expect(prose(sectionLines(md, "Waits and settling", 3))).toContain(REQUESTED_DURATION_SENTENCE);
    const failed = prose(sectionLines(md, "Failed actions", 3));
    expect(failed).toContain("`action_failed`");
    // Phase 10 (spec.md :504; plan.md §3.12 row `authoring/FORMAT.md:746-758`, §4.7): a segment whose entry state cannot
    // be reached fails with `entry_state_failed`.
    expect(failed).toContain("`entry_state_failed`");
    expect(failed).toContain(ENTRY_STATE_FAILED_SENTENCE);
  });

  it("Phase 12: the chapter \"Failed actions\", read alone, names the entry members, the error code and the engine's reasons", () => {
    const failed = prose(sectionLines(formatText(), "Failed actions", 3));
    for (const name of ["entry.pageId", "entry.panels", "action_execution_failed", "completed_late", "issued_late", "state_disagrees", "transport_failed"]) {
      expect(failed, name).toContain(`\`${name}\``);
    }
    expect(failed).toContain("error code");
  });

  it("the timing-class table equals TIMING_CLASS", () => {
    const intro = introLines(sectionLines(formatText(), "Timeline"));
    const table = tableUnder(["## Timeline", ...intro].join("\n"), "Timeline");
    expect(table.header).toEqual(CLASS_HEADER);
    const documented = new Map<string, string[]>();
    for (const row of table.rows) {
      const labels = [...(row[1] ?? "").matchAll(/`([^`]+)`/g)].map((m) => m[1] ?? "");
      documented.set(row[0] ?? "", labels);
    }
    const expected = new Map<string, string[]>();
    for (const kind of ACTION_KINDS) {
      const cls = TIMING_CLASS(kind) ?? "none";
      expected.set(cls, [...(expected.get(cls) ?? []), kindLabel(kind)]);
    }
    expect([...documented.keys()].sort()).toEqual(["concurrent", "delayable", "fixed", "must_complete", "none"]);
    const all = [...documented.values()].flat();
    expect(all.filter((label, i) => all.indexOf(label) !== i)).toEqual([]);
    for (const [cls, labels] of expected) expect([...(documented.get(cls) ?? [])].sort(), cls).toEqual([...labels].sort());
  });

  it("the timeline chapter has the same-time, sounding, known-start and entry-state paragraphs", () => {
    const intro = introLines(sectionLines(formatText(), "Timeline"));
    const paragraph = (lead: string): string => paragraphOf(intro, lead);
    for (const lead of ["**Same time.**", "**Sounding.**", "**Known start values.**", "**Entry state.**"]) {
      expect(paragraph(lead), lead).not.toBe("");
    }
    expect(paragraph("**Same time.**")).toContain("simultaneous");
    expect(paragraph("**Sounding.**")).toContain("`releaseAllowanceMs`");
    expect(paragraph("**Known start values.**")).toContain("set the parameter instantly first");
    expect(paragraph("**Known start values.**")).toContain("at run time");
    expect(paragraph("**Entry state.**")).toContain("`entry`");
  });

  it.each(CONTROLLER_STATEMENTS)("SC-023 %s says: %s", (place, phrase) => {
    const md = formatText();
    const text = place.startsWith("**")
      ? paragraphOf(introLines(sectionLines(md, "Timeline")), place)
      : prose(sectionLines(sectionLines(md, "Timeline").join("\n"), place, 3));
    expect(text).toContain(phrase);
  });

  it("Phase 22 FR-010 the wait section gives the meaning of untilNarrationEnds and an example with 0 findings", () => {
    const lines = sectionLines(formatText(), "wait", 3);
    const text = prose(lines);
    expect(text).toContain(
      "this wait lasts `durationMs`, and longer when that is needed to end 300 ms after the recorded narration of its segment.",
    );
    const examples = markedBlocks(lines.join("\n")).filter((b) => b.json.join("\n").includes('"untilNarrationEnds": true'));
    expect(examples.map((b) => b.kind)).toEqual(["example"]);
    const { report } = validateDemo(blockBytes(examples[0]?.json ?? []), exampleContext());
    expect([...report.findings, ...report.reviewItems].map((f) => `${f.ruleId} ${f.path}`)).toEqual([]);
  });

  it.each([
    'In a segment that has a `wait` with `"untilNarrationEnds": true`, the first such wait decides',
    "is added at that wait's end or at a point before it, never after it",
    "A later such wait adds no time",
    "at the end of each such wait nothing earlier may still sound, run or settle (`narration_wait_not_quiet`)",
    `at a holdable marker, at the end of a segment's first \`wait\` with \`"untilNarrationEnds": true\`, or at the segment's end, for at most 3000 ms each`,
  ])("Phase 22 FR-013, FR-015 the hold rule of a narration wait: %s", (phrase) => {
    expect(prose(sectionLines(formatText(), "Capture markers and narration", 3))).toContain(phrase);
  });

  it("SC-023 no sentence promises file order among all MIDI actions", () => {
    expect(prose(sectionLines(formatText(), "Timeline"))).not.toContain("among the MIDI actions file order holds");
  });
});

describe("FORMAT.md neutrality and encoding", () => {
  it("FORMAT.md names no plugin and no source file", () => {
    const md = formatText();
    const lower = md.toLowerCase();
    expect(pluginNames().length).toBeGreaterThan(0);
    expect(pluginNames().filter((name) => lower.includes(name))).toEqual([]);
    expect(md.split(/\r?\n/).filter((line) => line.includes("src/") || /\.(?:ts|cpp)\b/.test(line))).toEqual([]);
  });

  it("no plan § and no ai_vst_demo string", () => {
    const md = formatText();
    expect(md.includes("plan §")).toBe(false);
    expect(md.includes("ai_vst_demo")).toBe(false);
  });

  it("SC-023 every backticked snake-case name is a rule ID, an action, type or timing class, or in the short list", () => {
    expect(otherNames(formatText())).toEqual(OTHER_NAMES);
  });

  it("SC-023 planted: a rule ID the registry no longer has is found in the prose, and not in a fenced block", () => {
    const md = formatText();
    expect(otherNames(`${md}\nRefused (\`midi_type_not_supported\`).\n`)).toEqual([...OTHER_NAMES, "midi_type_not_supported"].sort());
    expect(otherNames(`${md}\n\`\`\`text\n\`midi_type_not_supported\`\n\`\`\`\n`)).toEqual(OTHER_NAMES);
  });

  it("the encoding section states the BOM and UTF-16 rule, and the validator keeps it", () => {
    const text = prose(sectionLines(formatText(), "Encoding"));
    for (const phrase of ["UTF-8", "byte order mark", "ignored", "UTF-16", "`not_json`"]) expect(text, phrase).toContain(phrase);
    const example = markedBlocks(formatText()).find((b) => b.kind === "example");
    if (example === undefined) throw new Error("no example block");
    const utf8 = blockBytes(example.json);
    const withBom = new Uint8Array([0xef, 0xbb, 0xbf, ...utf8]);
    expect(validateDemo(withBom, exampleContext()).report.findings.filter((f) => f.severity === "error")).toEqual([]);
    const source = new TextDecoder().decode(utf8);
    const utf16 = new Uint8Array(2 + source.length * 2);
    utf16.set([0xff, 0xfe]);
    for (let i = 0; i < source.length; i++) {
      const unit = source.charCodeAt(i);
      utf16[2 + i * 2] = unit & 0xff;
      utf16[3 + i * 2] = unit >> 8;
    }
    expect(validateDemo(utf16, exampleContext()).report.findings.map((f) => f.ruleId)).toEqual(["not_json"]);
  });
});

describe("FORMAT.md examples, illustrations and the report", () => {
  it("every example validates with 0 errors", () => {
    const examples = markedBlocks(formatText()).filter((b) => b.kind === "example");
    expect(examples.length).toBeGreaterThan(0);
    const failing = examples.flatMap((b, i) => {
      const errors = ruleIdsOf(blockBytes(b.json), "error", presentationContext());
      return errors.length === 0 ? [] : [`example ${String(i + 1)} under "${b.section}": ${errors.join(", ")}`];
    });
    expect(failing).toEqual([]);
  });

  it("every action has a worked example", () => {
    const examples = markedBlocks(formatText()).filter((b) => b.kind === "example");
    const inExamples = new Set(examples.flatMap((b) => actionLabels(JSON.parse(b.json.join("\n")))));
    expect(ACTION_KINDS.map(kindLabel).filter((label) => !inExamples.has(label))).toEqual([]);
  });

  it("SC-011 select_page and the 12 presentation actions each have a worked example with 0 findings", () => {
    expect(SCREEN_KINDS).toHaveLength(13);
    for (const kind of SCREEN_KINDS) {
      const example = workedExample(kind);
      expect(actionLabels(JSON.parse(example.json.join("\n"))), kindLabel(kind)).toContain(kindLabel(kind));
      const { report } = validateDemo(blockBytes(example.json), presentationContext());
      expect([...report.findings, ...report.reviewItems].map((f) => `${f.ruleId} ${f.path}`), kindLabel(kind)).toEqual([]);
    }
  });

  it("SC-012 the six MIDI actions each have a worked example with 0 findings", () => {
    for (const action of CONTROLLER_ACTIONS) {
      const kind = { type: "midi", action };
      const example = workedExample(kind);
      expect(actionLabels(JSON.parse(example.json.join("\n"))), kindLabel(kind)).toContain(kindLabel(kind));
      const { report } = validateDemo(blockBytes(example.json), presentationContext());
      expect([...report.findings, ...report.reviewItems].map((f) => `${f.ruleId} ${f.path}`), kindLabel(kind)).toEqual([]);
    }
  });

  it("the scroll_to example scrolls to an element before it highlights that element", () => {
    const doc = JSON.parse(workedExample({ type: "presentation", action: "scroll_to" }).json.join("\n")) as {
      segments: { actions: { type: string; action?: string; elementId?: string }[] }[];
    };
    const actions = doc.segments[0]?.actions ?? [];
    const scroll = actions.findIndex((a) => a.action === "scroll_to");
    const highlight = actions.findIndex((a) => a.action === "highlight");
    expect(scroll).toBeGreaterThanOrEqual(0);
    expect(highlight).toBeGreaterThan(scroll);
    expect(actions[highlight]?.elementId).toBe(actions[scroll]?.elementId);
    expect(actions.slice(scroll, highlight).map((a) => a.type)).toContain("wait");
  });

  it("every illustration yields exactly its rule, and its rule needs no context", () => {
    const blocks = markedBlocks(formatText());
    const illustrations = blocks.filter((b) => b.kind === "illustration");
    expect(new Set(illustrations.map((b) => b.ruleId)).size).toBeGreaterThanOrEqual(5);
    expect(illustrations.filter((b) => b.section !== "Report illustrations").map((b) => b.ruleId)).toEqual([]);
    const wrong = illustrations.flatMap((b) => {
      const id = b.ruleId ?? "";
      const rule = RULES.find((r) => r.id === id);
      if (rule === undefined) return [`${id}: not a registry rule`];
      if (rule.needsContext) return [`${id}: needs a context`];
      const errors = ruleIdsOf(blockBytes(b.json), "error");
      return errors.length === 1 && errors[0] === id ? [] : [`${id}: errors ${errors.join(", ") || "(none)"}`];
    });
    expect(wrong).toEqual([]);
  });

  it("Phase 18 SC-009 the one context illustration is refused for its rule only when the catalog has the covering panel", () => {
    const blocks = markedBlocks(formatText()).filter((b) => b.kind === "context-illustration");
    expect(blocks.map((b) => [b.ruleId, b.section])).toEqual([["element_unavailable", "Report illustrations"]]);
    const bytes = blockBytes(blocks[0]?.json ?? []);
    const { report } = validateDemo(bytes, coveredPresentationContext());
    expect(report.findings.map((f) => [f.severity, f.ruleId])).toEqual([["error", "element_unavailable"]]);
    expect(ruleIdsOf(bytes, "error", presentationContext())).toEqual([]);
    // The rendering's sections are separated by a blank line; the findings follow the header.
    expect(blocks[0]?.text?.join("\n")).toBe(renderReportText(report).split("\n\n")[1]);
  });

  it("Phase 18 FR-016 the presentation section says what an open covering panel does to elements and highlights", () => {
    const text = prose(sectionLines(formatText(), "presentation", 3));
    expect(text).toContain("An element with `coveredWhileExpanded` in the catalog cannot be used while one of the panels it lists is open");
    expect(text).toContain("Expanding or collapsing a panel ends no highlight");
  });

  it("the report section equals the renderer", () => {
    const blocks = markedBlocks(formatText());
    const reportExamples = blocks.filter((b) => b.kind === "report-example");
    expect(reportExamples.length).toBe(1);
    const shown = reportExamples[0];
    if (shown?.text === undefined) throw new Error("no report example");
    expect(shown.section).toBe("Report");
    const illustration = blocks.find((b) => b.kind === "illustration" && b.ruleId === shown.ruleId);
    if (illustration === undefined) throw new Error(`no illustration of ${String(shown.ruleId)}`);
    const { report } = validateDemo(blockBytes(illustration.json), exampleContext());
    expect(JSON.parse(shown.json.join("\n"))).toEqual(JSON.parse(serializeReport(report)));
    expect(`${shown.text.join("\n")}\n`).toBe(renderReportText(report));
  });

  it("the report section says how to act on every member of the report", () => {
    const text = sectionLines(formatText(), "Report").join("\n");
    const members = [
      "valid", "demoFile", "snapshot", "pluginBuild", "limits", "runConfiguration", "outline", "findings",
      "omittedFindings", "reviewItems", "conditionsNotChecked", "ruleId", "severity", "path", "value", "allowed",
      "fixHint", "message", "holdable", "presentationSchema",
    ];
    expect(members.filter((m) => !text.includes(`\`${m}\``))).toEqual([]);
  });
});

describe("the section and block readers", () => {
  it("reads a section up to the next heading of its level, skipping headings inside fences", () => {
    const md = "# T\r\n## A\r\nx\r\n```text\r\n## not a heading\r\n```\r\n### B\r\ny\r\n### C\r\n## D\r\nz\r\n";
    expect(sectionLines(md, "A")).toEqual(["x", "```text", "## not a heading", "```", "### B", "y", "### C"]);
    expect(subsectionTitles(sectionLines(md, "A"))).toEqual(["B", "C"]);
    expect(sectionLines(md, "B", 3)).toEqual(["y"]);
    expect(introLines(sectionLines(md, "A"))).toEqual(["x", "```text", "## not a heading", "```"]);
    expect(() => sectionLines(md, "E")).toThrow(/no "## E" section/);
  });

  it("reads examples, illustrations and a report example with CRLF line ends", () => {
    const md = [
      "## Actions", "<!-- example -->", "```json", "{", "  \"a\": 1", "}", "```",
      "## Report", "<!-- report-example: unknown_parameter -->", "```json", "{}", "```", "", "```text", "line one", "```",
      "## Report illustrations", "<!-- illustration: unknown_parameter -->", "```json", "[]", "```",
    ].join("\r\n");
    expect(markedBlocks(md)).toEqual([
      { kind: "example", ruleId: undefined, section: "Actions", json: ["{", "  \"a\": 1", "}"], text: undefined },
      { kind: "report-example", ruleId: "unknown_parameter", section: "Report", json: ["{}"], text: ["line one"] },
      { kind: "illustration", ruleId: "unknown_parameter", section: "Report illustrations", json: ["[]"], text: undefined },
    ]);
    expect(new TextDecoder().decode(blockBytes(["{", "  \"a\": 1", "}"]))).toBe("{\n  \"a\": 1\n}\n");
  });

  it("reads a context illustration with its text block", () => {
    const md = "## R\n<!-- context-illustration: some_rule -->\n```json\n{}\n```\n\n```text\nline one\n```\n";
    expect(markedBlocks(md)).toEqual([
      { kind: "context-illustration", ruleId: "some_rule", section: "R", json: ["{}"], text: ["line one"] },
    ]);
  });

  it("refuses a marker that is malformed or not directly above its fence", () => {
    expect(() => markedBlocks("<!-- example -->\n\n```json\n{}\n```\n")).toThrow(/expected a fenced json block/);
    expect(() => markedBlocks("<!-- illustration -->\n```json\n{}\n```\n")).toThrow(/malformed marker/);
    expect(() => markedBlocks("<!-- report-example: x -->\n```json\n{}\n```\n")).toThrow(/expected a fenced text block/);
    expect(() => markedBlocks("<!-- example -->\n```json\n{}\n")).toThrow(/not closed/);
    for (const marker of ["context-illustration", "context-ilustration: x", "context_illustration: x", "context-illustration: X"]) {
      expect(() => markedBlocks(`<!-- ${marker} -->\n`), marker).toThrow(/malformed marker/);
    }
    expect(() => markedBlocks("<!-- context-illustration: x -->\n```json\n{}\n```\n")).toThrow(/expected a fenced text block/);
  });

  it("does not read a marker inside a fenced block", () => {
    expect(markedBlocks("```text\n<!-- example -->\n```\n")).toEqual([]);
  });
});

describe("the table parser and the schema walker", () => {
  it("parses a table with CRLF line ends and stops at the next section", () => {
    const md = "# T\r\n\r\n## Field reference\r\n\r\nText.\r\n\r\n| Path | Type |\r\n|---|---|\r\n| `a` | string |\r\n| `b` | integer |\r\n\r\n## Next\r\n| `c` | x |\r\n";
    const table = tableUnder(md, "Field reference");
    expect(table.header).toEqual(["Path", "Type"]);
    expect(table.rows).toEqual([["`a`", "string"], ["`b`", "integer"]]);
  });

  it("keeps an escaped pipe inside a cell", () => {
    expect(splitRow("| `a` | one \\| two | yes |")).toEqual(["`a`", "one | two", "yes"]);
    expect(splitRow("| `a` | ends in \\| |")).toEqual(["`a`", "ends in |"]);
  });

  it("reads paths with [], [<tag>], [<type>:<branch>] and .*", () => {
    const md = [
      "## Field reference",
      "| Path | Type |",
      "|---|---|",
      "| `segments[].id` | string |",
      "| `segments[].actions[set_parameter].value` | number |",
      "| `segments[].actions[midi:play_note].note` | integer |",
      "| `segments[].actions[presentation:element].elementId` | string |",
      "| `narration[].pronunciationHints.*` | string |",
    ].join("\n");
    const paths = tableUnder(md, "Field reference").rows.map((row) => cellPath(row[0] ?? ""));
    expect(paths).toEqual([
      "segments[].id",
      "segments[].actions[set_parameter].value",
      "segments[].actions[midi:play_note].note",
      "segments[].actions[presentation:element].elementId",
      "narration[].pronunciationHints.*",
    ]);
    expect(paths.every((p) => FIELD_PATH.test(p))).toBe(true);
    expect(FIELD_PATH.test("segments[].actions[midi:play_note]..note")).toBe(false);
    expect(() => cellPath("segments[].id")).toThrow(/backticked/);
  });

  it("walks branches, nested branches by const and by title, maps and leaves", () => {
    const schema: Json = {
      type: "object",
      required: ["items", "ref"],
      properties: {
        ref: { $ref: "urn:other#/$defs/x" },
        hints: { type: "object", additionalProperties: { type: "string" } },
        items: { type: "array", items: { $ref: "#/$defs/item" } },
        list: { type: "array", items: { type: "object", required: ["id"], properties: { id: { type: "string" } } } },
      },
      $defs: {
        item: { discriminator: { propertyName: "kind" }, oneOf: [{ $ref: "#/$defs/a" }, { $ref: "#/$defs/b" }] },
        a: { type: "object", required: ["kind", "v"], properties: { kind: { const: "a" }, v: { $ref: "urn:other#/$defs/y" } } },
        b: {
          type: "object", required: ["kind"], properties: { kind: { const: "b" } },
          discriminator: { propertyName: "sub" }, oneOf: [{ $ref: "#/$defs/b1" }, { $ref: "#/$defs/b2" }],
        },
        b1: { type: "object", required: ["kind", "sub"], properties: { kind: { const: "b" }, sub: { const: "one" } } },
        b2: { title: "many", type: "object", required: ["kind"], properties: { kind: { const: "b" }, sub: { enum: ["x", "y"] } } },
      },
    };
    expect([...schemaPaths(schema)]).toEqual([
      ["ref", true],
      ["hints", false],
      ["hints.*", false],
      ["items", true],
      ["items[a].kind", true],
      ["items[a].v", true],
      ["items[b:one].kind", true],
      ["items[b:one].sub", true],
      ["items[b:many].kind", true],
      ["items[b:many].sub", false],
      ["list", false],
      ["list[].id", true],
    ]);
  });
});
