// Schema errors to findings (specs/krate-demo-phase7/plan.md section 3.9, PD3, PD4; spec DS3, FR-042). Each Ajv
// error of the demo-file schema (schemas.ts `demoFileErrors`, run with `verbose`, so every error carries `data`,
// `schema` and `parentSchema`) becomes one finding, or none when PD3 rule 3 drops it. `invalidPointers` are the
// instance paths with a finding (PD8 uses them to skip elements).

import type { ErrorObject } from 'ajv/dist/2020.js';

import { compareFindings, finding, nearestIds } from './findings.ts';
import type { Allowed, Finding } from './findings.ts';
import { pointer } from './pointer.ts';
import { demoFileErrors, discriminatorValues } from './schemas.ts';

/** The key of the action-level discriminator in `discriminatorValues()`; the nested ones are keyed by their type. */
const ACTION_DISCRIMINATOR = '#/$defs/action/discriminator';
const MIDI_DISCRIMINATOR = '#/$defs/midi/discriminator';

/** DS3's type aliases (the first seven rows of PD3's table): the written `type` to the canonical spelling. */
const TYPE_ALIASES: ReadonlyMap<string, string> = new Map([
  ['parameter', '"type": "set_parameter"'],
  ['note', '"type": "midi" with "action": "play_note"'],
  ['chord', '"type": "midi" with "action": "play_chord"'],
  ['pattern', '"type": "midi" with "action": "play_pattern"'],
  ['sequence', '"type": "midi" with "action": "play_events"'],
  ['hold', '"type": "wait"'],
  ['sweep', '"type": "sweep_parameter"'],
]);

/**
 * DS3's member aliases. An alias applies where its canonical member is a property of the object's schema: `arguments`
 * is declared only on the presentation element actions and `purpose` only on a segment, which are DS3's "args on a
 * presentation action" and "a segment description" (a `description` on a shot is canonical, never an alias).
 */
const MEMBER_ALIASES: readonly { readonly alias: string; readonly canonical: string }[] = [
  { alias: 'args', canonical: 'arguments' },
  { alias: 'description', canonical: 'purpose' },
];

/** The last alias row: a `midi` action carrying `events` and no string `action`. */
const MIDI_EVENTS_HINT = 'Add "action": "play_events" to a midi action that carries "events".';

/** PD3: a reference is `{ catalog }` or `{ manual }`; a bare string names both forms. */
const REFERENCE_HINT =
  'Write a reference as an object with exactly one member: { "catalog": "<catalog ID>" } or { "manual": "<manual heading anchor>" }.';

/** The identifier grammars of the schema, by the end of the failing `pattern` keyword's schema path. */
const GRAMMARS: readonly (readonly [string, string])[] = [
  ['#/$defs/demoId/pattern',
    'the demo ID grammar: lowercase letters and digits, starting with a letter, words joined by single "_" or "-"'],
  ['common#/$defs/elementId/pattern',
    'the catalog ID grammar: dot-separated words of lowercase letters, digits and single "_", each starting with a letter, with no run of three digits and no coordinate-like or hash-like word'],
  ['common#/$defs/segmentId/pattern',
    'the identifier grammar of `pluginId`: lowercase letters, digits and single "_", starting with a letter, with no run of three digits and no coordinate-like or hash-like word'],
  ['#/$defs/manualAnchor/pattern', 'the manual anchor grammar: lowercase letters and digits joined by single "-", "_" or "."'],
  ['/properties/pluginVersion/pattern', 'dotted integers, 1 to 4 components, such as 1.2.0.0'],
  ['/properties/manualSha256/pattern', 'a SHA-256: 64 lowercase hexadecimal digits'],
];

/** DS16: a list over 32 entries is cut to the nearest (findings.ts `nearestIds`). */
const LIST_MAX = 32;

function record(value: unknown): Readonly<Record<string, unknown>> | undefined {
  return typeof value === 'object' && value !== null && !Array.isArray(value) ? (value as Record<string, unknown>) : undefined;
}

/** The value of `member` in `data`, or undefined when the object does not carry it. */
function memberOf(data: unknown, member: string): unknown {
  const object = record(data);
  return object !== undefined && Object.hasOwn(object, member) ? object[member] : undefined;
}

function propertyNames(schema: unknown): string[] {
  return Object.keys(record(record(schema)?.properties) ?? {});
}

function allowedList(values: readonly (string | number)[], offending: unknown): Allowed {
  if (values.length > LIST_MAX && typeof offending === 'string') return nearestIds(values.map(String), offending);
  return { values };
}

/** `where` for a message: the pointer, or "the file" for the root. */
function where(path: string): string {
  return path === '' ? 'the file' : `"${path}"`;
}

/**
 * The discriminator an error belongs to: the nested `midi` and `presentation` discriminators sit in a schema whose
 * `properties.type` is that type's `const` (PD2); the action-level one declares no properties.
 */
function discriminatorKey(e: ErrorObject): string {
  const typeConst = record(record(record(e.parentSchema)?.properties)?.type)?.const;
  return typeof typeConst === 'string' ? `#/$defs/${typeConst}/discriminator` : ACTION_DISCRIMINATOR;
}

/** PD3 rule 1. */
function discriminatorFinding(e: ErrorObject): Finding {
  const params = e.params as { readonly error?: unknown; readonly tag?: unknown; readonly tagValue?: unknown };
  const tag = String(params.tag);
  const path = e.instancePath + pointer(tag);
  const value = memberOf(e.data, tag);
  const key = discriminatorKey(e);
  const values = discriminatorValues().get(key);
  if (values === undefined) throw new Error(`schema-findings: no discriminator ${key} in the demo-file schema`);
  const allowed = allowedList(values, value);

  if (params.error === 'mapping' && key === ACTION_DISCRIMINATOR && typeof value === 'string') {
    const canonical = TYPE_ALIASES.get(value);
    if (canonical !== undefined) {
      return finding('noncanonical_name', path, {
        value, allowed,
        message: `"type": "${value}" at ${where(path)} is an alternative spelling; it is refused, never rewritten. The format spells it ${canonical}.`,
        fixHint: `Write ${canonical}.`,
      });
    }
  }
  if (params.error === 'tag' && key === MIDI_DISCRIMINATOR && memberOf(e.data, 'events') !== undefined) {
    return finding('noncanonical_name', path, {
      value, allowed,
      message: `The midi action at ${where(e.instancePath)} carries "events" but no "action"; it is refused, never rewritten. The format spells it "action": "play_events".`,
      fixHint: MIDI_EVENTS_HINT,
    });
  }
  const message = value === undefined
    ? `The object at ${where(e.instancePath)} has no "${tag}", which says which form it is.`
    : typeof value === 'string'
      ? `"${tag}": "${value}" at ${where(e.instancePath)} is not one of the allowed values.`
      : `"${tag}" at ${where(e.instancePath)} must be a string.`;
  return finding('schema_violation', path, {
    value, allowed, message, fixHint: `Set "${tag}" to one of: ${values.join(', ')}.`,
  });
}

/** PD3 rule 2. */
function additionalPropertyFinding(e: ErrorObject): Finding {
  const member = String((e.params as { readonly additionalProperty?: unknown }).additionalProperty);
  const path = e.instancePath + pointer(member);
  const value = memberOf(e.data, member);
  const names = propertyNames(e.parentSchema);
  const allowed = allowedList(names, member);
  const alias = MEMBER_ALIASES.find((a) => a.alias === member && names.includes(a.canonical));
  if (alias !== undefined) {
    return finding('noncanonical_name', path, {
      value, allowed,
      message: `"${member}" at ${where(path)} is an alternative spelling; it is refused, never rewritten. The format spells it "${alias.canonical}".`,
      fixHint: `Rename "${member}" to "${alias.canonical}".`,
    });
  }
  return finding('schema_violation', path, {
    value, allowed,
    message: `"${member}" is not a member of the object at ${where(e.instancePath)}.`,
    fixHint: `Remove "${member}", or rename it to the member meant: ${names.join(', ')}.`,
  });
}

/** PD3 rule 3 and PD4: dropped when the object carries the member's alias (rule 2 names the canonical member). */
function requiredFinding(e: ErrorObject): Finding | null {
  const missing = String((e.params as { readonly missingProperty?: unknown }).missingProperty);
  if (MEMBER_ALIASES.some((a) => a.canonical === missing && memberOf(e.data, a.alias) !== undefined)) return null;
  return finding('schema_violation', e.instancePath + pointer(missing), {
    allowed: { description: `the required member "${missing}"` },
    message: `The object at ${where(e.instancePath)} has no "${missing}", which it requires.`,
    fixHint: `Add the required member "${missing}" as the field reference describes it.`,
  });
}

/** A key of an object that fails the object's `propertyNames`; its inner errors are this one's reason. */
function propertyNameFinding(e: ErrorObject): Finding {
  const name = String((e.params as { readonly propertyName?: unknown }).propertyName);
  const path = e.instancePath + pointer(name);
  return finding('schema_violation', path, {
    value: memberOf(e.data, name), allowed: rangeOf(e.schema, 'minLength', 'maxLength', 0, 'characters'),
    message: `The key "${name}" in the object at ${where(e.instancePath)} is not an allowed key.`,
    fixHint: `Rename the key "${name}" to one within the bound given.`,
  });
}

/** A `{min, max}` range from a schema's two bounds (the lower one defaulting to `low`), else a description. */
function rangeOf(schema: unknown, lowKey: string, highKey: string, low: number | undefined, unit: string): Allowed {
  const s = record(schema);
  const lowBound = s?.[lowKey];
  const highBound = s?.[highKey];
  const min = typeof lowBound === 'number' ? lowBound : low;
  const max = typeof highBound === 'number' ? highBound : undefined;
  if (min !== undefined && max !== undefined) return { min, max };
  const suffix = unit === '' ? '' : ` ${unit}`;
  if (min !== undefined) return { description: `at least ${String(min)}${suffix}` };
  return { description: max === undefined ? 'within the bound of the field reference' : `at most ${String(max)}${suffix}` };
}

const ARTICLE: Readonly<Record<string, string>> = {
  object: 'an object', array: 'an array', integer: 'an integer', number: 'a number', string: 'a string',
  boolean: 'a boolean', null: 'null',
};

function typeDescription(type: unknown): string {
  const types = Array.isArray(type) ? type.map(String) : String(type).split(',');
  return types.map((t) => ARTICLE[t] ?? t).join(' or ');
}

function grammarOf(schemaPath: string, pattern: unknown): string {
  const known = GRAMMARS.find(([suffix]) => schemaPath.endsWith(suffix));
  return known !== undefined ? known[1] : `a string matching the pattern ${String(pattern)}`;
}

/** PD3 rule 4: every other keyword, at the instance path (an `uniqueItems` error at the repeated item). */
function otherFinding(e: ErrorObject): Finding {
  const params = e.params as Readonly<Record<string, unknown>>;
  let path = e.instancePath;
  let value: unknown = e.data;
  let allowed: Allowed;
  let message = `The value at ${where(path)} ${e.message ?? 'does not match the format'}.`;
  switch (e.keyword) {
    case 'enum':
      allowed = allowedList(Array.isArray(params.allowedValues) ? (params.allowedValues as (string | number)[]) : [], value);
      break;
    case 'const':
      allowed = { values: [params.allowedValue as string | number] };
      break;
    case 'minimum':
    case 'maximum':
      allowed = rangeOf(e.parentSchema, 'minimum', 'maximum', undefined, '');
      break;
    case 'minItems':
    case 'maxItems':
      allowed = rangeOf(e.parentSchema, 'minItems', 'maxItems', 0, 'items');
      break;
    case 'minLength':
    case 'maxLength':
      allowed = rangeOf(e.parentSchema, 'minLength', 'maxLength', 0, 'characters');
      break;
    case 'minProperties':
    case 'maxProperties':
      allowed = rangeOf(e.parentSchema, 'minProperties', 'maxProperties', 0, 'members');
      break;
    case 'pattern':
      allowed = { description: grammarOf(e.schemaPath, params.pattern) };
      message = `The value at ${where(path)} does not match ${allowed.description}.`;
      break;
    case 'type':
      allowed = { description: typeDescription(params.type) };
      message = `The value at ${where(path)} must be ${allowed.description}.`;
      break;
    case 'uniqueItems': {
      const index = String(params.i);
      path = e.instancePath + pointer(index);
      value = Array.isArray(e.data) ? (e.data as unknown[])[Number(index)] : undefined;
      allowed = { description: 'each item listed once' };
      message = `The item at ${where(path)} repeats an earlier item of the list.`;
      break;
    }
    default:
      allowed = { description: e.message ?? 'the field reference' };
  }
  const isReference = propertyNames(e.parentSchema).sort().join(',') === 'catalog,manual';
  return finding('schema_violation', path, { value, allowed, message, ...(isReference ? { fixHint: REFERENCE_HINT } : {}) });
}

function findingOf(e: ErrorObject): Finding | null {
  switch (e.keyword) {
    case 'discriminator': return discriminatorFinding(e);
    case 'additionalProperties': return additionalPropertyFinding(e);
    case 'required': return requiredFinding(e);
    case 'propertyNames': return propertyNameFinding(e);
    default:
      // A key's own failure (its length) is reported once, by the `propertyNames` error of its object.
      if (e.schemaPath.includes('/propertyNames/')) return null;
      return otherFinding(e);
  }
}

export function schemaFindings(doc: unknown): { readonly findings: readonly Finding[]; readonly invalidPointers: readonly string[] } {
  const findings = demoFileErrors(doc)
    .map(findingOf)
    .filter((f): f is Finding => f !== null)
    .sort(compareFindings);
  return { findings, invalidPointers: [...new Set(findings.map((f) => f.path))] };
}
