// JSON Pointers (RFC 6901) for the report's paths (specs/krate-demo-phase7/plan.md section 3.6; spec DS16's order).

/** A canonical array index (RFC 6901 section 4: no leading zero); `-` and `01` are not. */
const INDEX = /^(?:0|[1-9][0-9]*)$/;

/** RFC 6901 encoding of the tokens (`~` as `~0`, `/` as `~1`), each prefixed by `/`; no token is `""`. */
export function pointer(...tokens: readonly (string | number)[]): string {
  return tokens.map((t) => '/' + String(t).replaceAll('~', '~0').replaceAll('/', '~1')).join('');
}

/** The decoded tokens of a pointer, or null when it is not one (a non-empty pointer starts with `/`). */
function tokensOf(ptr: string): readonly string[] | null {
  if (ptr === '') return [];
  if (!ptr.startsWith('/')) return null;
  return ptr.slice(1).split('/').map((t) => t.replaceAll('~1', '/').replaceAll('~0', '~'));
}

export function resolvePointer(doc: unknown, ptr: string): { readonly found: boolean; readonly value?: unknown } {
  const tokens = tokensOf(ptr);
  if (tokens === null) return { found: false };
  let at: unknown = doc;
  for (const t of tokens) {
    if (Array.isArray(at)) {
      if (!INDEX.test(t) || Number(t) >= at.length) return { found: false };
      at = at[Number(t)] as unknown;
    } else if (typeof at === 'object' && at !== null && Object.hasOwn(at, t)) {
      at = (at as Record<string, unknown>)[t];
    } else {
      return { found: false };
    }
  }
  return { found: true, value: at };
}

/** Ordinal UTF-16 comparison (code unit by code unit), never locale-aware. */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

/** Token by token; both canonical integers: numeric; else ordinal UTF-16; a prefix sorts first. */
export function comparePointers(a: string, b: string): number {
  const ta = tokensOf(a) ?? [a];
  const tb = tokensOf(b) ?? [b];
  const n = Math.min(ta.length, tb.length);
  for (let i = 0; i < n; i++) {
    const x = ta[i] ?? '';
    const y = tb[i] ?? '';
    if (x === y) continue;
    // Canonical integers have no leading zero, so the longer one is the larger; equal lengths compare as text.
    if (INDEX.test(x) && INDEX.test(y)) return x.length !== y.length ? x.length - y.length : ordinal(x, y);
    return ordinal(x, y);
  }
  return ta.length - tb.length;
}
