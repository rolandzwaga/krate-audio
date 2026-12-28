#!/usr/bin/env node
//
// lint-demo-plugin-names.js
// =============================================================================
// Fails when a general Krate Demo orchestrator file names a plugin or one of its presentation elements.
//
// Plugin names: the directory names under plugins/ other than `shared`, read when the check runs, so a plugin added
// later is covered without editing this file. Matching is case-insensitive and by substring (`ProfundumParams` is a
// hit), comments included.
//
// Element identifiers: those of each plugin's newest listing (plugins/<p>/tests/data/presentation-schema.r<N>.txt) and
// of the fixture's kElements (fixture_provider.cpp), read when the check runs. One with a dot (`page.main`) is a hit as
// a whole token inside a string literal, or anywhere in a file without string literals of its own (Markdown). One
// without a dot (`drawer`) is a hit only when a whole string literal equals it. authoring/FORMAT.md is left out: its
// invented plugin has a `page.main` by chance (specs/krate-demo-phase17/spec.md DS8, FR-049 to FR-051).
//
// Scanned: every file under apps/krate-demo/src/, apps/krate-demo/authoring/, apps/krate-demo/patterns/ and
// apps/krate-demo/host/src/; the *.schema.json files under apps/krate-demo/contracts/; apps/krate-demo/package.json.
// Skipped anywhere below them: a file named *.test.*, and any directory named tests, fixtures, examples or
// node_modules. A missing root is skipped.
// Not scanned: apps/krate-demo/probes/, fixture-plugin/ and host/ outside host/src/ (host/tests/ is not scanned).
//
// WHY. Everything plugin-specific in Krate Demo is data (the per-plugin sidecar plugins/<p>/demo/metadata.json); the
// general pipeline must never hard-code one plugin's assumptions (specs/krate-demo-phase4/spec.md FR-065 to FR-070).
//
// Usage: node tools/lint-demo-plugin-names.js [--self-test]
// Exit codes: 0 = clean, 1 = a hit, 2 = usage or internal error.
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');

const REPO_ROOT = path.resolve(__dirname, '..');
const APP = 'apps/krate-demo';
const FIXTURE_PROVIDER = `${APP}/fixture-plugin/src/fixture_provider.cpp`;
const MIN_FIXTURE_ENTRIES = 9;
const SKIP_DIRS = new Set(['tests', 'fixtures', 'examples', 'node_modules']);

/** Directory names under plugins/, minus `shared`, lower-cased. */
function pluginNames(repoRoot) {
  return fs.readdirSync(path.join(repoRoot, 'plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared')
    .map((d) => d.name.toLowerCase())
    .sort();
}

/** Files below `rel` (repo-relative, forward slashes) that pass the skip rules and `keep`; a missing root yields none. */
function walk(repoRoot, rel, keep, out) {
  let entries;
  try {
    entries = fs.readdirSync(path.join(repoRoot, rel), { withFileTypes: true });
  } catch (err) {
    if (err.code === 'ENOENT') return;
    throw err;
  }
  for (const e of entries) {
    const child = `${rel}/${e.name}`;
    if (e.isDirectory()) {
      if (!SKIP_DIRS.has(e.name)) walk(repoRoot, child, keep, out);
    } else if (e.isFile() && !/\.test\./.test(e.name) && keep(e.name)) {
      out.push(child);
    }
  }
}

/** The FR-067 targets: sorted, forward-slash repo-relative paths. */
function targetFiles(repoRoot) {
  const out = [];
  const any = () => true;
  walk(repoRoot, `${APP}/src`, any, out);
  walk(repoRoot, `${APP}/authoring`, any, out);
  walk(repoRoot, `${APP}/patterns`, any, out);
  walk(repoRoot, `${APP}/host/src`, any, out);
  walk(repoRoot, `${APP}/contracts`, (name) => name.endsWith('.schema.json'), out);
  if (fs.existsSync(path.join(repoRoot, APP, 'package.json'))) out.push(`${APP}/package.json`);
  return out.sort();
}

/** [{ relPath, line, name }]: every plugin name found in each line, case-insensitive substring, comments included. */
function findHits(relPath, text, names) {
  const hits = [];
  text.split(/\r?\n/).forEach((raw, i) => {
    const l = raw.toLowerCase();
    for (const name of names) {
      if (l.includes(name)) hits.push({ relPath, line: i + 1, name });
    }
  });
  return hits;
}

/** The identifiers of a plugin's newest committed listing; none for a plugin that has no presentation schema yet. */
function listedIds(repoRoot, plugin) {
  const dir = path.join(repoRoot, 'plugins', plugin);
  const dataDir = path.join(dir, 'tests', 'data');
  const revisions = (fs.existsSync(dataDir) ? fs.readdirSync(dataDir) : [])
    .map((name) => /^presentation-schema\.r(\d+)\.txt$/.exec(name))
    .filter(Boolean)
    .map((m) => Number(m[1]));
  if (revisions.length === 0) {
    if (fs.existsSync(path.join(dir, 'src', 'controller', 'presentation_schema.cpp'))) {
      throw new Error(`plugins/${plugin} has a presentation schema but no listing presentation-schema.r<N>.txt`);
    }
    return [];
  }
  const rel = `plugins/${plugin}/tests/data/presentation-schema.r${Math.max(...revisions)}.txt`;
  const ids = [...fs.readFileSync(path.join(repoRoot, rel), 'utf8').matchAll(/^\[([A-Za-z0-9_.]+)\]\r?$/gm)]
    .map((m) => m[1]);
  if (ids.length === 0) throw new Error(`${rel} holds no element identifier`);
  return ids;
}

/** The identifiers of the fixture's kElements, whose entries name string constants of the same file. */
function fixtureIds(repoRoot) {
  const code = fs.readFileSync(path.join(repoRoot, FIXTURE_PROVIDER), 'utf8')
    .replace(/"(?:[^"\\\n]|\\.)*"|\/\/.*|\/\*[\s\S]*?\*\//g, (m) => (m[0] === '"' ? m : ' '));
  const constants = new Map([...code.matchAll(/\bconstexpr\s+std::string_view\s+(\w+)\s*=\s*"([^"]*)"/g)]
    .map((m) => [m[1], m[2]]));
  const table = /\bkElements\s*\{([\s\S]*?)\n\};/.exec(code);
  if (!table) throw new Error(`${FIXTURE_PROVIDER} has no element table kElements`);
  const entries = (text) => [...text.matchAll(/\bElementSpec\s*\{\s*(?:\.id\s*=\s*)?([^,}]*)/g)].map((m) => m[1].trim());
  const always = entries(table[1].replace(/#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS[\s\S]*?#endif/g, ''));
  if (always.length < MIN_FIXTURE_ENTRIES) {
    throw new Error(`kElements of ${FIXTURE_PROVIDER} has ${always.length} entries outside the probe variant's block, ` +
      `expected at least ${MIN_FIXTURE_ENTRIES}`);
  }
  return entries(table[1]).map((name) => {
    if (!constants.get(name)) throw new Error(`${FIXTURE_PROVIDER}: the kElements entry '${name}' does not resolve`);
    return constants.get(name);
  });
}

/** Every presentation element identifier: the plugins' newest listings and the fixture's table. */
function elementIds(repoRoot) {
  return new Set([...pluginNames(repoRoot).flatMap((plugin) => listedIds(repoRoot, plugin)), ...fixtureIds(repoRoot)]);
}

/** An escape as the search needs it: a quote, backslash or line break is itself, any other one separates tokens. */
function unescape(text) {
  return text.replace(/\\(?:u\{[^}]*\}|u[0-9A-Fa-f]{4}|x[0-9A-Fa-f]{2}|\r\n|[\s\S])/g,
    (m) => (/[A-Za-z0-9]/.test(m[1]) ? ' ' : m.slice(1)));
}

/** The string literals of C++ (`cpp`) or of TypeScript / JavaScript code. */
function codeLiterals(text, cpp) {
  const out = [];
  const matchAt = (re, i) => {
    re.lastIndex = i;
    return re.exec(text);
  };
  const quoted = { '"': /"((?:[^"\\\n]|\\(?:\r\n|[\s\S]))*)"?/y, "'": /'((?:[^'\\\n]|\\(?:\r\n|[\s\S]))*)'?/y };
  const space = /\s+|\/\/.*|\/\*[\s\S]*?(?:\*\/|$)/y;
  const word = /\d[\w.]*(?:'[\w.]+)*|[\w$]+/y;   // a C++ digit separator (1'000) opens no character literal
  const raw = /(?:u8|[uUL])?R"([^()\\\s]{0,16})\(([\s\S]*?)\)\1"/y;
  const regex = /\/(?:[^\\/[\n]|\\.|\[(?:[^\]\\\n]|\\.)*\])+\/[a-z]*/y;
  const beforeRegex = /^(?:|[(,=:[!&|?{}<>;+\-*%~^]|return|typeof|case|in|of|void|delete|throw|else|do|yield|await)$/;

  // From just after a template's opening backtick to just after its closing one. A substitution leaves a NUL and its
  // line breaks in the literal's text.
  const template = (start) => {
    let body = '';
    let i = start;
    while (i < text.length && text[i] !== '`') {
      if (text.startsWith('${', i)) {
        const end = code(i + 2, true);
        body += '\0' + text.slice(i, end).replace(/[^\n]/g, '');
        i = end;
      } else {
        const length = text[i] === '\\' ? 2 : 1;
        body += text.slice(i, i + length);
        i += length;
      }
    }
    out.push({ start, text: unescape(body) });
    return i + 1;
  };

  // Scans code from `i` to the end of the text or, inside a substitution, to just after its closing brace.
  const code = (i, inSubstitution) => {
    let depth = 0;
    let prev = '';   // the last word or character: decides whether a slash opens a regular expression
    while (i < text.length) {
      const c = text[i];
      let m;
      if ((m = matchAt(space, i))) {
        i += m[0].length;
        continue;
      }
      if (cpp && (m = matchAt(raw, i))) {
        out.push({ start: i + m[0].indexOf('(') + 1, text: m[2] });
      } else if ((m = matchAt(word, i))) {
        prev = m[0];
        i += m[0].length;
        continue;
      } else if (quoted[c]) {
        m = matchAt(quoted[c], i);
        if (!cpp || c === '"') out.push({ start: i + 1, text: unescape(m[1]) });
      } else if (!cpp && c === '`') {
        i = template(i + 1);
        prev = '`';
        continue;
      } else if (cpp || c !== '/' || !beforeRegex.test(prev) || !(m = matchAt(regex, i))) {
        if (c === '{') ++depth;
        if (c === '}' && --depth < 0 && inSubstitution) return i + 1;
        prev = c;
        ++i;
        continue;
      }
      prev = '"';
      i += m[0].length;
    }
    return i;
  };
  code(0, false);
  return out;
}

/** [{ start, text }]: the string literals of a source or JSON file; null for a file that has none of its own (.md). */
function stringLiterals(relPath, text) {
  if (relPath.endsWith('.json')) {
    return [...text.matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((m) => ({ start: m.index + 1, text: unescape(m[1]) }));
  }
  if (/\.(?:ts|js|mjs)$/.test(relPath)) return codeLiterals(text, false);
  if (/\.(?:h|cpp)$/.test(relPath)) return codeLiterals(text, true);
  return null;
}

/**
 * [{ relPath, line, name, kind }]: an identifier with a dot as a whole token of a literal (of the whole text in a file
 * without literals), one without a dot only as a whole literal.
 */
function findIdHits(relPath, text, ids) {
  const hits = [];
  const literals = stringLiterals(relPath, text);
  for (const piece of literals || [{ start: 0, text }]) {
    const add = (name, index) => {
      const before = text.slice(0, piece.start) + piece.text.slice(0, index);
      hits.push({ relPath, line: before.split('\n').length, name, kind: 'element identifier ' });
    };
    if (literals && !piece.text.includes('.') && ids.has(piece.text)) add(piece.text, 0);
    for (const m of piece.text.matchAll(/[A-Za-z0-9_.]+/g)) {
      const token = m[0].replace(/\.$/, '');   // a sentence's final dot
      if (token.includes('.') && ids.has(token)) add(token, m.index);
    }
  }
  return hits;
}

function scan(repoRoot) {
  const names = pluginNames(repoRoot);
  const ids = elementIds(repoRoot);
  const files = targetFiles(repoRoot);
  const hits = [];
  for (const f of files) {
    const text = fs.readFileSync(path.join(repoRoot, f), 'utf8');
    hits.push(...findHits(f, text, names));
    if (f !== `${APP}/authoring/FORMAT.md`) hits.push(...findIdHits(f, text, ids));
  }
  return { names, ids, files, hits };
}

/** A small fixture_provider.cpp: `count` entries outside the probe variant's block, `extra`, and one inside the block. */
function providerSource(count, extra = '') {
  const ids = ['main.about_tab', ...Array.from({ length: count - 1 }, (_, i) => `main.item_${i}`)];
  return [
    ...ids.map((id, i) => `constexpr std::string_view kItem${i} = "${id}";`),
    '#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS',
    'constexpr std::string_view kProbePopup = "probe.popup";',
    '#endif',
    'constexpr std::array kElements{',
    ...ids.map((_, i) => `    ElementSpec{.id = kItem${i}, .label = "Label", .relatedParameter = "output.gain"},`),
    extra,
    '#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS',
    '    ElementSpec{kProbePopup, ElementType::Popup, "Probe", kItem0, kActions, 4, false, {}},',
    '#endif',
    '};',
    '',
  ].join('\n');
}

function selfTest() {
  const src = `${APP}/src`;
  const planted = 'plugins/profundum/';
  // What every tree holds unless a case replaces it: one plugin's listing and the fixture's element table.
  const listing = 'plugins/alpha/tests/data/presentation-schema.r1.txt';
  const defaults = {
    [listing]: 'schemaRevision 1\n[drawer]\ntype panel\n[page.main]\ntype tab\n',
    [FIXTURE_PROVIDER]: providerSource(9),
  };
  // [description, files, hits wanted or the pattern of the internal error wanted, name(s) of the hits wanted]
  const cases = [
    ['literal in src', { [planted]: '', [`${src}/x.ts`]: "export const p = 'profundum';\n" }, 1],
    ['literal in a *.test.ts', { [planted]: '', [`${src}/x.test.ts`]: "const p = 'profundum';\n" }, 0],
    ['literal in a fixtures file',
      { [planted]: '', [`${APP}/contracts/project/fixtures/a.json`]: '{ "p": "profundum" }\n' }, 0],
    ['literal in an authoring/examples file',
      { [planted]: '', [`${APP}/authoring/examples/a.json`]: '{ "p": "profundum" }\n' }, 0],
    ['a new plugins/ directory is a name', { 'plugins/newplug/': '', [`${src}/y.ts`]: '// newplug\n' }, 1],
    ['shared is not a plugin name', { [`${src}/z.ts`]: "import x from '../shared/x';\n" }, 0],
    ['literal in a *.schema.json',
      { [planted]: '', [`${APP}/contracts/project/a.schema.json`]: '{ "title": "profundum" }\n' }, 1],
    ['mixed case', { [planted]: '', [`${src}/m.ts`]: 'export interface ProfundumParams {}\n' }, 1],
    ['missing authoring/ root', { [planted]: '', [`${src}/ok.ts`]: 'export const ok = 1;\n' }, 0],
    ['literal in host/src', { [planted]: '', [`${APP}/host/src/x.cpp`]: '// profundum\n' }, 1, 'profundum'],
    ['literal in host/tests', { [planted]: '', [`${APP}/host/tests/x.cpp`]: '// profundum\n' }, 0],
    // The identifier rule: hits.
    ['identifiers in a .ts file', { [`${src}/i.ts`]: 'const a = "main.about_tab";\nconst b = "drawer";\n' }, 2,
      'main.about_tab,drawer'],
    ['identifier inside a raw string of a .cpp',
      { [`${APP}/host/src/i.cpp`]: 'const char* k = R"({"elementId":"page.main"})";\n' }, 1, 'page.main'],
    ['identifier in a *.schema.json',
      { [`${APP}/contracts/project/i.schema.json`]: '{ "const": "main.about_tab" }\n' }, 1, 'main.about_tab'],
    ['identifier in patterns/', { [`${APP}/patterns/i.json`]: '{ "target": "main.about_tab" }\n' }, 1,
      'main.about_tab'],
    ['identifier at the end of a sentence in a .md file',
      { [`${APP}/authoring/AUTHORING.md`]: 'Select page.main.\n' }, 1, 'page.main'],
    ['identifier of the probe variant', { [`${src}/i.ts`]: "const a = 'probe.popup';\n" }, 1, 'probe.popup'],
    ['identifiers after a regex, in template text and code, and after an escape',
      { [`${src}/i.ts`]: 'const q = /["\'`]/;\nconst a = `${f("page.main")} main.about_tab`;\n' +
        'const b = "\\npage.main";\n' }, 3, 'page.main,main.about_tab,page.main'],
    ['identifier after a quote character and a digit separator in a .cpp',
      { [`${APP}/host/src/i.cpp`]: "char q = '\"';\nint n = 1'000;\nauto s = \"page.main\";\n" }, 1, 'page.main'],
    // The identifier rule: clean.
    ['identifier in a *.test.ts', { [`${src}/i.test.ts`]: 'const a = "main.about_tab";\n' }, 0],
    ['longer identifiers', { [`${src}/i.ts`]: 'const a = "main.about_tab_extra x.page.main page.main.ts";\n' }, 0],
    ['an undotted identifier as a word of a longer literal', { [`${src}/i.ts`]: 'const a = "the drawer is open";\n' }, 0],
    ['an undotted identifier in a .md file', { [`${APP}/authoring/AUTHORING.md`]: 'drawer\n' }, 0],
    ['identifier in code and in a comment', { [`${src}/i.ts`]: '// "page.main"\nconst a = page.main;\n' }, 0],
    ['identifier in FORMAT.md', { [`${APP}/authoring/FORMAT.md`]: 'page.main\n' }, 0],
    ['only the listing with the highest number counts', {
      'plugins/alpha/tests/data/presentation-schema.r9.txt': '[page.old]\n',
      'plugins/alpha/tests/data/presentation-schema.r10.txt': '[page.new]\n',
      [`${src}/i.ts`]: 'const a = "page.old page.new";\n',
    }, 1, 'page.new'],
    // The identifier rule: internal errors (exit 2).
    ['a listing without an identifier', { [listing]: 'schemaRevision 1\n' }, /holds no element identifier/],
    ['a plugin with a presentation schema and no listing',
      { 'plugins/beta/src/controller/presentation_schema.cpp': '\n' }, /beta has a presentation schema but no listing/],
    ['an entry of kElements whose constant has no definition',
      { [FIXTURE_PROVIDER]: providerSource(9, '    ElementSpec{.id = kNowhere, .label = "X"},') }, /does not resolve/],
    ['eight entries in kElements', { [FIXTURE_PROVIDER]: providerSource(8) }, /has 8 entries/],
  ];
  let failed = 0;
  for (const [description, caseFiles, want, wantHitNames] of cases) {
    const files = { ...defaults, ...caseFiles };
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-demo-plugin-names-'));
    try {
      fs.mkdirSync(path.join(root, 'plugins', 'alpha'), { recursive: true });
      fs.mkdirSync(path.join(root, 'plugins', 'shared'), { recursive: true });
      for (const [rel, text] of Object.entries(files)) {
        const abs = path.join(root, rel);
        if (rel.endsWith('/')) {
          fs.mkdirSync(abs, { recursive: true });
        } else {
          fs.mkdirSync(path.dirname(abs), { recursive: true });
          fs.writeFileSync(abs, text);
        }
      }
      if (want instanceof RegExp) {
        let message = 'no error';
        try {
          scan(root);
        } catch (err) {
          message = err.message;
        }
        if (!want.test(message)) {
          ++failed;
          console.log(`self-test FAIL: ${description}: want the internal error ${want}, got: ${message}`);
        }
        continue;
      }
      const result = scan(root);
      const wantNames = [...new Set(Object.keys(files).filter((r) => r.startsWith('plugins/'))
        .map((r) => r.split('/')[1]))].sort().join(',');
      const hitNames = result.hits.map((h) => h.name).join(',');
      if (result.hits.length !== want || result.names.join(',') !== wantNames) {
        ++failed;
        console.log(`self-test FAIL: ${description}: want ${want} hits and names [${wantNames}], ` +
          `got ${result.hits.length} hits and names [${result.names.join(',')}]`);
      } else if (wantHitNames && hitNames !== wantHitNames) {
        ++failed;
        console.log(`self-test FAIL: ${description}: want hits [${wantHitNames}], got [${hitNames}]`);
      }
    } catch (err) {
      ++failed;
      console.log(`self-test FAIL: ${description}: threw ${err.stack || err}`);
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  }
  console.log(failed ? `lint-demo-plugin-names self-test: ${failed} FAILED`
    : `lint-demo-plugin-names self-test: ${cases.length} cases OK`);
  return failed ? 1 : 0;
}

function main() {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === '--self-test') return selfTest();
  if (args.length > 0) {
    console.error('Usage: node tools/lint-demo-plugin-names.js [--self-test]');
    return 2;
  }
  const { names, ids, files, hits } = scan(REPO_ROOT);
  if (ids.size <= 500) throw new Error(`only ${ids.size} element identifiers found, expected more than 500`);
  for (const h of hits) console.log(`${h.relPath}:${h.line}: ${h.kind || ''}${h.name}`);
  if (hits.length > 0) {
    console.log(`lint-demo-plugin-names: FAILED (${hits.length} hits)`);
    return 1;
  }
  console.log(`lint-demo-plugin-names: OK (${files.length} files, ${names.length} plugin names, ` +
    `${ids.size} element identifiers)`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`lint-demo-plugin-names: internal error: ${err.stack || err}`);
  process.exitCode = 2;
}
