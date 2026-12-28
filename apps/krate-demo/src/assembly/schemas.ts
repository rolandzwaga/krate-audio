// The validators of the four contracts in contracts/assembly/ (specs/krate-demo-phase15/plan.md section 3.6; FR-021,
// FR-058, FR-071; specs/krate-demo-phase22/plan.md section 4.1; specs/krate-demo-phase23/plan.md section 4.2): one strict
// Ajv2020 instance, as src/engine/schemas.ts. The version is read before the schema runs.

import * as fs from 'node:fs';

import { Ajv2020 } from 'ajv/dist/2020.js';
import type { ErrorObject } from 'ajv/dist/2020.js';

import { canonicalJson } from '../project/canonical.ts';
import { cleanText } from './cues.ts';
import { AssemblyError } from './errors.ts';
import type { Assembly, RecordedAssembly, Size } from './index.ts';

type AssemblySchemaId = 'urn:krate-demo:render-configuration:v1' | 'urn:krate-demo:assembly:v1'
  | 'urn:krate-demo:publishing-preset:v1' | 'urn:krate-demo:element-areas:v1';
interface Problem { readonly pointer: string; readonly message: string }

/** Of all four contracts. */
const SUPPORTED_VERSION = 1;
/** The later ones refer to the earlier ones. */
const SCHEMA_FILES: readonly string[] = ['render-configuration.schema.json', 'assembly.schema.json',
  'publishing-preset.schema.json', 'element-areas.schema.json'];
const CONTRACTS_URL = new URL('../../contracts/assembly/', import.meta.url);

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

let instance: Ajv2020 | undefined;

/** Without `allErrors`: Ajv stops at the first problem, and the last error is then the outermost one. */
function assemblyAjv(): Ajv2020 {
  if (instance === undefined) {
    const ajv = new Ajv2020({ strict: true });
    for (const file of SCHEMA_FILES) {
      const url = new URL(file, CONTRACTS_URL);
      const schema: unknown = JSON.parse(fs.readFileSync(url, 'utf8'));
      if (!isRecord(schema)) throw new Error(`${url.href} is not a JSON object`);
      ajv.addSchema(schema);
    }
    instance = ajv;
  }
  return instance;
}

function messageOf(error: ErrorObject): string {
  const params: Record<string, unknown> = error.params;
  if (error.keyword === 'const') return `must be ${JSON.stringify(params['allowedValue'])}`;
  if (error.keyword === 'enum') return `must be one of ${JSON.stringify(params['allowedValues'])}`;
  return error.message ?? 'is invalid';
}

/** Ajv's errors, or null for a valid value. */
function schemaErrors(id: AssemblySchemaId, value: unknown): readonly ErrorObject[] | null {
  const validate = assemblyAjv().getSchema(id);
  if (validate === undefined) throw new Error(`${id} is not among the assembly contracts`);
  return validate(value) === true ? null : validate.errors ?? [];
}

/** An unknown member is named by its own pointer, and an `anyOf` gives one problem with the rule of every branch. */
function schemaProblem(id: AssemblySchemaId, value: unknown): Problem | null {
  const errors = schemaErrors(id, value);
  if (errors === null) return null;
  const error = errors.at(-1);
  if (error === undefined) return { pointer: '', message: `does not match ${id}` };
  if (error.keyword === 'additionalProperties') {
    const params: Record<string, unknown> = error.params;
    // RFC 6901 escaping.
    const member = String(params['additionalProperty']).replaceAll('~', '~0').replaceAll('/', '~1');
    return { pointer: `${error.instancePath}/${member}`, message: 'is not a known member' };
  }
  const message = error.keyword === 'anyOf' ? errors.slice(0, -1).map(messageOf).join(' or ') : messageOf(error);
  return { pointer: error.instancePath, message };
}

/** The version found, or null for the supported one. */
function otherVersion(value: Readonly<Record<string, unknown>>): string | null {
  const version = value['schemaVersion'];
  if (version === SUPPORTED_VERSION) return null;
  return version === undefined ? 'missing' : JSON.stringify(version);
}

/** Both versions, for every message about a version. */
export function versionMismatch(found: string): string {
  return `schemaVersion ${found}, this build reads ${String(SUPPORTED_VERSION)}`;
}

/** The first problem of a render configuration, or null for a valid one. */
export function renderConfigurationProblem(
  value: unknown,
): { readonly pointer: string; readonly message: string } | null {
  if (!isRecord(value)) return { pointer: '', message: 'not a JSON object' };
  const found = otherVersion(value);
  if (found !== null) return { pointer: '/schemaVersion', message: versionMismatch(found) };
  return schemaProblem('urn:krate-demo:render-configuration:v1', value);
}

/** The first problem of an `ElementAreas` document (src/assembly/areas.ts), or null for a valid one. */
export function elementAreasProblem(
  value: unknown,
): { readonly pointer: string; readonly message: string } | null {
  if (!isRecord(value)) return { pointer: '', message: 'not a JSON object' };
  const found = otherVersion(value);
  if (found !== null) return { pointer: '/schemaVersion', message: versionMismatch(found) };
  return schemaProblem('urn:krate-demo:element-areas:v1', value);
}

/** The problem of the preset's `oneOf`, with one branch per shape: the branch of the preset's own shape says what is wrong. */
function shapeProblem(value: Readonly<Record<string, unknown>>, errors: readonly ErrorObject[]): Problem {
  const branches = errors.slice(0, -1);
  const own = branches.find((error) => error.instancePath !== '/aspectRatio');
  if (own === undefined) return { pointer: '/aspectRatio', message: branches.map(messageOf).join(' or ') };
  if (own.keyword !== 'enum') return { pointer: own.instancePath, message: messageOf(own) };
  const params: Record<string, unknown> = own.params;
  const sizes = (params['allowedValues'] as readonly Size[]) // the enum of the schema's own sizes
    .map(({ width, height }) => `${String(width)} x ${String(height)}`).join(', ');
  return { pointer: own.instancePath, message: `must be one of ${sizes} for the shape ${String(value['aspectRatio'])}` };
}

/** The first problem of a publishing preset, or null for a valid one. */
export function publishingPresetProblem(
  value: unknown,
): { readonly pointer: string; readonly message: string } | null {
  if (!isRecord(value)) return { pointer: '', message: 'not a JSON object' };
  const found = otherVersion(value);
  if (found !== null) return { pointer: '/schemaVersion', message: versionMismatch(found) };
  const id = 'urn:krate-demo:publishing-preset:v1';
  const errors = schemaErrors(id, value);
  return errors?.at(-1)?.keyword === 'oneOf' ? shapeProblem(value, errors) : schemaProblem(id, value);
}

function parseAssembly(text: string): Exclude<RecordedAssembly, { readonly kind: 'none' }> {
  // JSON.parse quotes the text, line breaks included.
  const unreadable = (message: string) => ({ kind: 'unreadable', message: cleanText(message) } as const);
  let value: unknown;
  try {
    value = JSON.parse(text);
  } catch (error) {
    return unreadable(`not JSON: ${error instanceof Error ? error.message : String(error)}`);
  }
  if (!isRecord(value)) return unreadable('not a JSON object');
  const found = otherVersion(value);
  if (found !== null) return { kind: 'other_version', found };
  const problem = schemaProblem('urn:krate-demo:assembly:v1', value);
  if (problem !== null) return unreadable(`${problem.pointer === '' ? '/' : problem.pointer} ${problem.message}`);
  return { kind: 'readable', assembly: value as unknown as Assembly }; // the schema has accepted its shape
}

/** Never throws for a bad document: JSON first, then `schemaVersion`, then the schema. */
export function readAssembly(text: string): RecordedAssembly {
  return parseAssembly(text);
}

/** For the renderer: throws AssemblyError `assembly_version` or `assembly_invalid`. */
export function requireAssembly(text: string): Assembly {
  const read = parseAssembly(text);
  switch (read.kind) {
    case 'readable':
      return read.assembly;
    case 'other_version':
      throw new AssemblyError('assembly_version', `the assembly has ${versionMismatch(read.found)}`);
    case 'unreadable':
      throw new AssemblyError('assembly_invalid', `the assembly cannot be read: ${read.message}`);
  }
}

/** The bytes of the assembly file, as canonical JSON. */
export function assemblyText(assembly: Assembly): string {
  return canonicalJson(assembly);
}
