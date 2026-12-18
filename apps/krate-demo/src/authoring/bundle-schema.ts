// The pack's self-contained copy of the demo-file schema (specs/krate-demo-phase8/plan.md section 3.5 and PD1; FR-004,
// DS5). Method B: every definition the schema references in another contract resource is copied into its own `$defs`
// under `<resource slug>.<definition name>` and the reference is rewritten to it. The result is a derived resource, so it
// gets its own `$id` and a `$comment` naming its source, both computed from the source `$id`. The caller serialises it as
// `JSON.stringify(schema, null, 2) + '\n'`.

import * as fs from 'node:fs';

import { PackError } from './errors.ts';

/** The contract files the validator loads (src/validator/schemas.ts:15-21, not exported there); the root is the demo file. */
const VALIDATOR_SCHEMA_FILES = [
  'presentation/common.schema.json',
  'presentation/element.schema.json',
  'presentation/get-presentation-schema.schema.json',
  'demo-file/demo-file.schema.json',
  'validation-report/validation-report.schema.json',
] as const;
const DEMO_FILE_SCHEMA = 'demo-file/demo-file.schema.json';

const URN_PREFIX = 'urn:krate-demo:';
const PACK_PREFIX = 'urn:krate-demo:authoring-pack:';

type Json = Record<string, unknown>;

function refuse(message: string, subject?: string): never {
  throw new PackError('E_SCHEMA_BUNDLE', message, subject);
}

function isObject(value: unknown): value is Json {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function idOf(schema: Json, what: string): string {
  const id = schema.$id;
  if (typeof id !== 'string' || !id.startsWith(URN_PREFIX)) refuse(`${what} has no $id starting ${URN_PREFIX}`);
  return id;
}

/** `true` when a member named `$ref` is anywhere in `node` (objects and arrays). */
function holdsRef(node: unknown): boolean {
  if (Array.isArray(node)) return node.some(holdsRef);
  if (!isObject(node)) return false;
  return Object.entries(node).some(([key, value]) => key === '$ref' || holdsRef(value));
}

/** RFC 6901: resolves `pointer` (the fragment after `#`) in `resource`; `undefined` when it names nothing. */
function resolvePointer(resource: unknown, pointer: string): unknown {
  if (!pointer.startsWith('/')) return undefined;
  let node = resource;
  for (const token of pointer.slice(1).split('/')) {
    const key = token.replaceAll('~1', '/').replaceAll('~0', '~');
    if (Array.isArray(node)) {
      if (!/^(?:0|[1-9][0-9]*)$/.test(key)) return undefined;
      node = node[Number(key)];
    } else if (isObject(node)) {
      if (!Object.hasOwn(node, key)) return undefined;
      node = node[key];
    } else {
      return undefined;
    }
  }
  return node;
}

/** Pure: copies every definition `root` references in `resources` into its own `$defs` and rewrites the references. */
export function bundleSchema(root: object, resources: readonly object[]): Readonly<Record<string, unknown>> {
  if (!isObject(root)) refuse('the source schema is not an object');
  const sourceId = idOf(root, 'the source schema');
  if (Object.hasOwn(root, '$comment')) refuse(`${sourceId} already has a top-level $comment`, sourceId);
  if (root.$defs !== undefined && !isObject(root.$defs)) refuse(`${sourceId} $defs is not an object`, sourceId);

  const byId = new Map<string, Json>();
  for (const resource of resources) {
    if (!isObject(resource)) refuse('a resource schema is not an object');
    byId.set(idOf(resource, 'a resource schema'), resource);
  }

  const sourceDefs: Json = isObject(root.$defs) ? root.$defs : {};
  const copied = new Map<string, { readonly ref: string; readonly definition: unknown }>();

  const rewrite = (ref: string): string => {
    const hash = ref.indexOf('#');
    const resourceId = hash < 0 ? ref : ref.slice(0, hash);
    const pointer = hash < 0 ? '' : ref.slice(hash + 1);
    const resource = byId.get(resourceId);
    if (resource === undefined) refuse(`${ref}: no resource with $id ${resourceId}`, ref);
    const target = resolvePointer(resource, pointer);
    const name = pointer.split('/').at(-1) ?? '';
    if (target === undefined || name === '') refuse(`${ref} resolves to nothing`, ref);
    if (holdsRef(target)) refuse(`${ref}: the copied definition holds a $ref`, ref);
    const key = `${resourceId.slice(URN_PREFIX.length).replaceAll(':', '.')}.${name}`;
    const earlier = copied.get(key);
    if (Object.hasOwn(sourceDefs, key) || (earlier !== undefined && earlier.ref !== ref)) {
      refuse(`${ref}: $defs already has the key ${key}`, ref);
    }
    if (earlier === undefined) copied.set(key, { ref, definition: structuredClone(target) });
    return `#/$defs/${key}`;
  };

  const walk = (node: unknown): unknown => {
    if (Array.isArray(node)) return node.map(walk);
    if (!isObject(node)) return node;
    const out: Json = {};
    for (const [key, value] of Object.entries(node)) {
      out[key] = key === '$ref' && typeof value === 'string' && !value.startsWith('#') ? rewrite(value) : walk(value);
    }
    return out;
  };

  const derivedId = PACK_PREFIX + sourceId.slice(URN_PREFIX.length);
  const comment = `Derived from ${sourceId} for the authoring pack; validate a demo file with krate-demo validate.`;
  const result: Json = {};
  for (const [key, value] of Object.entries(root)) {
    if (key === '$id') {
      result.$id = derivedId;
      result.$comment = comment;
    } else {
      result[key] = walk(value);
    }
  }
  if (copied.size > 0) {
    const defs: Json = isObject(result.$defs) ? result.$defs : {};
    for (const [key, { definition }] of copied) defs[key] = definition;
    result.$defs = defs;
  }
  return result;
}

function readContract(file: string): object {
  const schema: unknown = JSON.parse(fs.readFileSync(new URL(`../../contracts/${file}`, import.meta.url), 'utf8'));
  if (!isObject(schema)) throw new Error(`contracts/${file} is not an object`);
  return schema;
}

/** The derived schema, from the contract files the validator loads. */
export function bundleDemoFileSchema(): Readonly<Record<string, unknown>> {
  const resources = VALIDATOR_SCHEMA_FILES.filter((file) => file !== DEMO_FILE_SCHEMA).map(readContract);
  return bundleSchema(readContract(DEMO_FILE_SCHEMA), resources);
}
