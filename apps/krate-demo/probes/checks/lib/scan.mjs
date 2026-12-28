// Shared file walker and comment stripper for the probe checks (specs/krate-demo-phase1 plan §3.8, task T003).
// Node built-ins only. Comments are removed, strings are kept, and every newline survives, so a hit in `code`
// reports the same line number as in `text`.
import fs from 'node:fs';
import path from 'node:path';

const LANGS = new Set(['js', 'cpp', 'json', 'cmake']);

// A `/` after one of these characters, or after one of these keywords, starts a js regex literal; otherwise it divides.
const REGEX_AFTER_CHARS = new Set('(,=:[!&|?{};+-*%<>~^');
const REGEX_AFTER_WORDS = new Set([
  'return', 'typeof', 'instanceof', 'in', 'of', 'new', 'delete', 'void', 'throw', 'case', 'do', 'else', 'yield', 'await',
]);

const isWordChar = (ch) => /[A-Za-z0-9_$]/.test(ch);

function regexMayStart(out) {
  let i = out.length - 1;
  while (i >= 0 && /\s/.test(out[i])) i--;
  if (i < 0) return true;
  if (REGEX_AFTER_CHARS.has(out[i])) return true;
  let start = i;
  while (start > 0 && isWordChar(out[start - 1])) start--;
  return REGEX_AFTER_WORDS.has(out.slice(start, i + 1));
}

// C++14 digit separator (1'000): the token in front of the quote is a number. u8'a' or L'a' are char literals.
function isDigitSeparator(text, i) {
  let start = i;
  while (start > 0 && /[A-Za-z0-9_'.]/.test(text[start - 1])) start--;
  return start < i && /[0-9]/.test(text[start]);
}

// End (exclusive) of the quoted text opening at `start`. A '...' or "..." in js / C++ ends at an unescaped newline.
function quotedEnd(text, start, multiline) {
  const quote = text[start];
  let j = start + 1;
  while (j < text.length) {
    const ch = text[j];
    if (ch === '\\') j += 2;
    else if (ch === quote) return j + 1;
    else if (ch === '\n' && !multiline) return j;
    else j++;
  }
  return text.length;
}

// End (exclusive) of the js regex literal opening at `start` (a `/` inside [...] does not close it).
function regexEnd(text, start) {
  let inClass = false;
  let j = start + 1;
  while (j < text.length) {
    const ch = text[j];
    if (ch === '\\') j += 2;
    else if (ch === '\n') return j;
    else if (inClass) { if (ch === ']') inClass = false; j++; }
    else if (ch === '[') { inClass = true; j++; }
    else if (ch === '/') return j + 1;
    else j++;
  }
  return text.length;
}

// What replaces a block comment: its newlines, or one space when it has none (so `a/* */b` does not become `ab`).
function blockReplacement(comment) {
  const newlines = comment.split('\n').length - 1;
  return newlines > 0 ? '\n'.repeat(newlines) : ' ';
}

/**
 * Removes comments and keeps strings and newlines.
 * js / cpp: `//` and `/* *\/` comments; '...', "..." and (js) `...` strings; js regex literals; C++ char literals and
 * digit separators. No raw C++ strings, and a js template's `${...}` is read as part of the string.
 * cmake: `#` line comments and `#[[ ]]` / `#[=[ ]=]` bracket comments; "..." strings.
 * json: unchanged (JSON has no comments).
 */
export function stripComments(text, lang /* 'js' | 'cpp' | 'json' | 'cmake' */) {
  if (!LANGS.has(lang)) throw new Error(`stripComments: unknown language '${lang}'`);
  if (lang === 'json') return text;
  let out = '';
  let i = 0;
  while (i < text.length) {
    const ch = text[i];
    const next = text[i + 1];
    if (ch === '\\') {
      out += text.slice(i, i + 2);
      i += 2;
      continue;
    }
    if (lang === 'cmake') {
      if (ch === '#') {
        const bracket = /#\[(=*)\[/y;
        bracket.lastIndex = i;
        const open = bracket.exec(text);
        if (open) {
          const close = text.indexOf(`]${open[1]}]`, bracket.lastIndex);
          const end = close < 0 ? text.length : close + open[1].length + 2;
          out += blockReplacement(text.slice(i, end));
          i = end;
        } else {
          const nl = text.indexOf('\n', i);
          i = nl < 0 ? text.length : nl;
        }
        continue;
      }
      if (ch === '"') {
        const end = quotedEnd(text, i, true);
        out += text.slice(i, end);
        i = end;
        continue;
      }
    } else {
      if (ch === '/' && next === '/') {
        const nl = text.indexOf('\n', i);
        i = nl < 0 ? text.length : nl;
        continue;
      }
      if (ch === '/' && next === '*') {
        const close = text.indexOf('*/', i + 2);
        const end = close < 0 ? text.length : close + 2;
        out += blockReplacement(text.slice(i, end));
        i = end;
        continue;
      }
      const isString = ch === '"' || (ch === '`' && lang === 'js')
        || (ch === "'" && !(lang === 'cpp' && isDigitSeparator(text, i)));
      if (isString) {
        const end = quotedEnd(text, i, ch === '`');
        out += text.slice(i, end);
        i = end;
        continue;
      }
      if (ch === '/' && lang === 'js' && regexMayStart(out)) {
        const end = regexEnd(text, i);
        out += text.slice(i, end);
        i = end;
        continue;
      }
    }
    out += ch;
    i++;
  }
  return out;
}

function langFor(file) {
  const base = path.basename(file);
  if (base === 'CMakeLists.txt') return 'cmake';
  const ext = path.extname(base).toLowerCase();
  if (['.js', '.mjs', '.cjs'].includes(ext)) return 'js';
  if (['.c', '.cc', '.cpp', '.cxx', '.h', '.hpp'].includes(ext)) return 'cpp';
  if (ext === '.json') return 'json';
  if (ext === '.cmake') return 'cmake';
  throw new Error(`scan: no comment syntax known for ${file}`);
}

const toSlashes = (p) => p.split(path.sep).join('/');

/**
 * Every file under `root` whose extension (".mjs") or whole name ("CMakeLists.txt") is in `exts`, as absolute paths
 * sorted by their forward-slash form (code-unit order, the same on every OS). A node_modules entry is never read:
 * the walk throws on it, because none may exist under a scan root (FR-081). Symbolic links are not followed.
 */
export function walk(root, { exts }) {
  const wanted = new Set(exts);
  const files = [];
  const visit = (dir) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.name === 'node_modules') throw new Error(`node_modules must not exist under a scan root: ${full}`);
      if (entry.isDirectory()) visit(full);
      else if (entry.isFile() && (wanted.has(path.extname(entry.name)) || wanted.has(entry.name))) files.push(full);
    }
  };
  visit(root);
  const key = (f) => toSlashes(f);
  return files.sort((a, b) => (key(a) < key(b) ? -1 : key(a) > key(b) ? 1 : 0));
}

/**
 * The files of `roots` (relative to `repoRoot`, in the order given), each as { relPath, text, code }: relPath relative
 * to repoRoot with forward slashes, text as read (UTF-8), code = stripComments(text) for the file's language.
 */
export function scanFiles({ repoRoot, roots, exts }) {
  const result = [];
  for (const root of roots) {
    for (const file of walk(path.resolve(repoRoot, root), { exts })) {
      const text = fs.readFileSync(file, 'utf8');
      result.push({ relPath: toSlashes(path.relative(repoRoot, file)), text, code: stripComments(text, langFor(file)) });
    }
  }
  return result;
}
