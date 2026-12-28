// The source-scan comment stripper (specs/krate-demo-phase7/tasks.md T003, correction 9): moved verbatim from
// tests/unit/source-scan.test.ts so other scans (gate.test.ts, run-gate-cli.test.ts) strip comments the same way.

/** Characters after which a `/` starts a regular expression literal rather than a division. */
const REGEX_PREFIX = new Set(['', '(', ',', '=', ':', '[', '!', '&', '|', '?', '{', '}', ';', '+', '-', '*', '%', '<', '>', '~', '^']);

/**
 * Removes `//` and block comments from TypeScript or JavaScript text, keeping string, template and regular expression
 * literals (a `//` inside a string is not a comment). Each removed comment becomes one space; newlines are kept.
 */
export function stripComments(text: string): string {
  let out = '';
  let i = 0;
  let previous = ''; // the last non-blank character emitted, for the regular-expression heuristic
  const emit = (s: string): void => {
    out += s;
    const trimmed = s.trimEnd();
    if (trimmed !== '') previous = trimmed.slice(-1);
  };
  while (i < text.length) {
    const c = text.charAt(i);
    const next = text.charAt(i + 1);
    if (c === '/' && next === '/') {
      const end = text.indexOf('\n', i);
      i = end === -1 ? text.length : end;
      out += ' ';
    } else if (c === '/' && next === '*') {
      const end = text.indexOf('*/', i + 2);
      const comment = end === -1 ? text.slice(i) : text.slice(i, end + 2);
      out += ' ' + comment.replace(/[^\n]/g, '');
      i += comment.length;
    } else if (c === "'" || c === '"' || c === '`') {
      let j = i + 1;
      while (j < text.length && text.charAt(j) !== c) {
        if (text.charAt(j) === '\\') j += 1;
        if (c !== '`' && text.charAt(j) === '\n') break;
        j += 1;
      }
      emit(text.slice(i, j + 1));
      i = j + 1;
    } else if (c === '/' && (REGEX_PREFIX.has(previous) || /\b(?:return|typeof|case|in|of)$/.test(out.trimEnd()))) {
      let j = i + 1;
      let inClass = false;
      while (j < text.length && text.charAt(j) !== '\n') {
        const d = text.charAt(j);
        if (d === '\\') j += 1;
        else if (d === '[') inClass = true;
        else if (d === ']') inClass = false;
        else if (d === '/' && !inClass) break;
        j += 1;
      }
      emit(text.slice(i, j + 1));
      i = j + 1;
    } else {
      emit(c);
      i += 1;
    }
  }
  return out;
}
