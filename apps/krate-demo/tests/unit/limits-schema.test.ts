// DS15's count and length bounds in the demo-file schema equal src/validator/limits.ts, key by key
// (specs/krate-demo-phase7/spec.md DS15, FR-007; plan.md section 3.2, section 7.2 row `limits-schema.test.ts`; tasks.md
// T010 and correction 7: the report schema's `limits` case is validation-report-limits.test.ts). PD1: no duration bound
// is in the schema, so `duration_out_of_limits` can fire; the durations are plain integers.
import fs from "node:fs";
import { fileURLToPath } from "node:url";
import { describe, expect, it } from "vitest";
import { LIMITS } from "../../src/validator/limits.ts";

const SCHEMA_FILE = fileURLToPath(new URL("../../contracts/demo-file/demo-file.schema.json", import.meta.url));

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

const schema: unknown = JSON.parse(fs.readFileSync(SCHEMA_FILE, "utf8"));

/** The schema node a member path names, following a local `#/$defs/<name>` reference at each step. */
function at(...keys: readonly string[]): Record<string, unknown> {
  let node: unknown = schema;
  for (const key of keys) {
    node = resolve(node);
    if (!isRecord(node) || !(key in node)) throw new Error(`no ${keys.join(".")} in the schema (at ${key})`);
    node = node[key];
  }
  const resolved = resolve(node);
  if (!isRecord(resolved)) throw new Error(`${keys.join(".")} is not a schema object`);
  return resolved;
}

function resolve(node: unknown): unknown {
  if (isRecord(node) && typeof node.$ref === "string" && node.$ref.startsWith("#/$defs/")) {
    return resolve(at("$defs", node.$ref.slice("#/$defs/".length)));
  }
  return node;
}

describe("limits in the demo-file schema", () => {
  it("DS15 schema bounds equal limits.ts", () => {
    const segment = ["$defs", "segment", "properties"] as const;
    const narration = ["$defs", "narration", "properties"] as const;
    expect(at("properties", "segments").minItems).toBe(LIMITS.segmentsMin);
    expect(at("properties", "segments").maxItems).toBe(LIMITS.segmentsMax);
    expect(at("properties", "narration").maxItems).toBe(LIMITS.segmentsMax);
    expect(at(...segment, "actions").maxItems).toBe(LIMITS.actionsPerSegmentMax);
    expect(at("$defs", "playChord", "properties", "notes").minItems).toBe(LIMITS.chordNotesMin);
    expect(at("$defs", "playChord", "properties", "notes").maxItems).toBe(LIMITS.chordNotesMax);
    expect(at("$defs", "playEvents", "properties", "events").maxItems).toBe(LIMITS.playEventsMax);
    expect(at("properties", "title").maxLength).toBe(LIMITS.titleMax);
    expect(at(...segment, "title").maxLength).toBe(LIMITS.titleMax);
    expect(at(...segment, "purpose").maxLength).toBe(LIMITS.purposeMax);
    expect(at(...narration, "text").minLength).toBe(LIMITS.narrationTextMin);
    expect(at(...narration, "text").maxLength).toBe(LIMITS.narrationTextMax);
    expect(at(...narration, "pronunciationHints").maxProperties).toBe(LIMITS.pronunciationHintsMax);
    expect(at(...narration, "pronunciationHints", "propertyNames").maxLength).toBe(LIMITS.pronunciationKeyMax);
    expect(at(...narration, "pronunciationHints", "additionalProperties").maxLength).toBe(LIMITS.pronunciationValueMax);
    expect(at(...narration, "deliveryNotes").maxLength).toBe(LIMITS.deliveryNotesMax);
    expect(at(...narration, "references").maxItems).toBe(LIMITS.referencesMax);
    expect(at(...segment, "documentationReferences").maxItems).toBe(LIMITS.referencesMax);
    expect(at(...narration, "needsReview", "properties", "reason").maxLength).toBe(LIMITS.needsReviewReasonMax);
    expect(at("$defs", "sweepParameter", "properties", "halfCycles").minimum).toBe(LIMITS.sweepHalfCyclesMin);
    expect(at("$defs", "sweepParameter", "properties", "halfCycles").maximum).toBe(LIMITS.sweepHalfCyclesMax);
  });

  it("PD1 no duration bound is in the schema", () => {
    const plainInteger = { type: "integer" };
    expect(at("$defs", "wait", "properties", "durationMs")).toEqual(plainInteger);
    expect(at("$defs", "setParameter", "properties", "rampDurationMs")).toEqual(plainInteger);
    expect(at("$defs", "sweepParameter", "properties", "durationMs")).toEqual(plainInteger);
    expect(at("$defs", "playNote", "properties", "durationMs")).toEqual(plainInteger);
    expect(at("$defs", "playChord", "properties", "durationMs")).toEqual(plainInteger);
    expect(at("properties", "targetDurationMs")).toEqual(plainInteger);
  });
});
