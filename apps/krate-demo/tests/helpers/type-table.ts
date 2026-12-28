// The table of the demo types in a document, `| Type | What it is for |` (specs/krate-demo-phase22/spec.md FR-002, SC-001):
// FORMAT.md and GUIDE.md have one each, and the tests compare it with DEMO_TYPES.

const HEADER = ['Type', 'What it is for'];
/** A time unit, or a clock time: a type has no shortest and no longest length (FR-001). */
const LENGTH = /\b(?:milliseconds?|seconds?|minutes?|hours?|ms|secs?|mins?)\b|\d\s*[smh]\b|\d:\d\d\b/i;

/** The trimmed cells of one table line; an escaped pipe stays in its cell. */
function cellsOf(line: string): string[] {
  return line.trim().replace(/^\|/, '').replace(/(?<!\\)\|$/, '').split(/(?<!\\)\|/).map((cell) => cell.trim());
}

/**
 * The type IDs of the first table under the heading with the text `heading` (of any level), in order. Throws when there
 * is no such heading or table, when a row is not a backticked ID and a description, and when a cell names a length.
 */
export function typesInTable(markdown: string, heading: string): string[] {
  const lines = markdown.split(/\r?\n/);
  const start = lines.findIndex((line) => /^#{1,6} /.test(line) && line.replace(/^#+ /, '') === heading);
  if (start < 0) throw new Error(`no heading "${heading}"`);
  const next = lines.findIndex((line, i) => i > start && /^#{1,6} /.test(line));
  const section = lines.slice(start + 1, next < 0 ? undefined : next);
  const first = section.findIndex((line) => line.startsWith('|'));
  if (first < 0) throw new Error(`no table under "${heading}"`);
  const after = section.findIndex((line, i) => i > first && !line.startsWith('|'));
  const [header = '', separator = '', ...rows] = section.slice(first, after < 0 ? undefined : after);
  if (cellsOf(header).join(' | ') !== HEADER.join(' | ') || !/^\|\s*:?-+/.test(separator)) {
    throw new Error(`the table under "${heading}" does not start with | ${HEADER.join(' | ')} |`);
  }
  return rows.map((row) => {
    const [cell = '', description = '', ...more] = cellsOf(row);
    const id = /^`([a-z0-9_]+)`$/.exec(cell)?.[1];
    if (id === undefined || description === '' || more.length > 0) throw new Error(`not a type and what it is for: ${row}`);
    if (LENGTH.test(description)) throw new Error(`the row of ${id} names a length: ${description}`);
    return id;
  });
}
