#!/usr/bin/env node
//
// lint-demo-no-ai.js
// =============================================================================
// The "no AI inside" check of Krate Demo (specs/krate-demo-phase4/spec.md FR-071 to FR-079, plan §3.12). Fails when the
// application gains a model, speech or MCP dependency, or opens a network connection other than the recorder's local
// control connection:
//
//   deny-dependency:<category>  apps/krate-demo/package.json (the four dependency maps: the key and an `npm:` alias's
//                               target) or a lockfile (apps/krate-demo/package-lock.json,
//                               apps/krate-demo/contracts/package-lock.json; lockfileVersion 2 or 3; every package path,
//                               direct and transitive, and each entry's `name`) names a DENY package.
//   deny-import:<category>      a script imports, re-exports, import()s or require()s a DENY package.
//   network-module              ... or a network module (net, http, https, http2, tls, dgram, dns with or without
//                               `node:` and with subpaths, undici, ws).
//   network-global              a script uses fetch, WebSocket, EventSource or XMLHttpRequest (not as a property).
//   native-include              a demo-host source (apps/krate-demo/host/) includes a socket / HTTP header.
//   native-call                 ... or calls WSAStartup, WinHttpOpen, InternetOpen* or URLDownloadToFile*.
//   allowance-non-loopback      a file of RECORDER_ALLOWANCE (paths relative to apps/krate-demo/) names a host other
//                               than the loopback address literal; in such a file network-module and network-global are
//                               not reported.
//   mcp-server                  a file whose name has the word `mcp`, or that holds one of the two MCP method names
//                               (MCP_METHODS): a server written by hand needs no package (specs/krate-demo-phase12 FR-062).
//
// Scripts: .ts .mts .js .mjs .cjs under apps/krate-demo/, except its top-level node_modules, build, probes,
// fixture-plugin and host directories and any deeper node_modules (src/host/ IS read). Natives: .cpp .h .hpp under
// apps/krate-demo/host/. Every rule reads the source with comments removed; the identifier and call rules also blank
// every string, template and regex body, so prose in a string ("fetch the schema again") is not a hit. Only mcp-server
// differs: it reads the whole text, comments included, of every file under apps/krate-demo/ outside node_modules.
//
// --root <dir> (repeatable; resolved against the repository root, an existing directory) scans the scripts below <dir>
// as well, any node_modules skipped, with the same deny-import, network-module and network-global rules and no recorder
// allowance (specs/krate-demo-phase8/plan.md PD13, FR-055). Without --root the reach is the application alone.
//
// WHY. Krate Demo contains no AI: no model, no speech service, no MCP server, and no outbound network call other than
// the recorder's local control connection (roadmap S1, S2, cross-cutting constraints). The Phase 1 probe check
// (apps/krate-demo/probes/checks/no-ai-no-network.mjs) covers the probes, the fixture plugin and the Presentation API;
// this check covers the application itself (FR-078).
//
// Usage: node tools/lint-demo-no-ai.js [--self-test | --root <dir> ...]
// Exit codes: 0 = clean, 1 = a hit, 2 = usage or internal error.
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');

const REPO_ROOT = path.resolve(__dirname, '..');
const APP = 'apps/krate-demo';

// Deny table (FR-072): exact names, and scopes ending in '/'. Category model | speech | mcp.
const DENY = [
  { name: 'openai', category: 'model' }, { name: 'anthropic', category: 'model' },
  { name: '@anthropic-ai/', category: 'model' }, { name: 'langchain', category: 'model' },
  { name: '@langchain/', category: 'model' }, { name: '@google/generative-ai', category: 'model' },
  { name: '@google/genai', category: 'model' }, { name: 'ollama', category: 'model' },
  { name: 'cohere-ai', category: 'model' }, { name: '@mistralai/', category: 'model' },
  { name: 'elevenlabs', category: 'speech' }, { name: '@elevenlabs/', category: 'speech' },
  { name: 'microsoft-cognitiveservices-speech-sdk', category: 'speech' },
  { name: '@google-cloud/text-to-speech', category: 'speech' }, { name: '@aws-sdk/client-polly', category: 'speech' },
  { name: 'speech', category: 'speech' }, { name: 'tts', category: 'speech' },
  { name: 'text-to-speech', category: 'speech' }, { name: 'whisper', category: 'speech' },
  { name: '@modelcontextprotocol/', category: 'mcp' }, { name: 'modelcontextprotocol', category: 'mcp' },
  { name: 'mcp-server', category: 'mcp' },
];
// The package-shaped names of apps/krate-demo/probes/checks/no-ai-no-network.mjs:35-39 are all above.
const NETWORK_MODULES = ['net', 'http', 'https', 'http2', 'tls', 'dgram', 'dns', 'undici', 'ws'];  // also 'node:' and subpaths
const NETWORK_GLOBALS = ['fetch', 'WebSocket', 'EventSource', 'XMLHttpRequest'];
const NATIVE_INCLUDES = ['winsock2.h', 'winsock.h', 'ws2tcpip.h', 'winhttp.h', 'wininet.h', 'urlmon.h', 'sys/socket.h'];
const NATIVE_CALLS = ['WSAStartup', 'WinHttpOpen', 'InternetOpen', 'InternetOpenA', 'InternetOpenW',
                      'URLDownloadToFile', 'URLDownloadToFileA', 'URLDownloadToFileW'];
// The method names an MCP server answers (specs/krate-demo-phase12 FR-062), built from fragments.
const MCP_METHODS = ['tools/' + 'list', 'tools/' + 'call'];
// FR-074, DS8: the files that may open the recorder's local control connection. Empty until Phase 9 needs one.
const RECORDER_ALLOWANCE = [];

const LOOPBACK = '127.0.' + '0.1';  // built from fragments, the convention of no-ai-no-network.mjs:13
const SCRIPT_EXTS = new Set(['.ts', '.mts', '.js', '.mjs', '.cjs']);
const NATIVE_EXTS = new Set(['.cpp', '.h', '.hpp']);
const TOP_LEVEL_SKIP = new Set(['node_modules', 'build', 'probes', 'fixture-plugin', 'host']);
const LOCKFILES = [`${APP}/package-lock.json`, `${APP}/contracts/package-lock.json`];
const DEP_MAPS = ['dependencies', 'devDependencies', 'optionalDependencies', 'peerDependencies'];

// ---------------------------------------------------------------------------------------------------------------------
// Tokenizer: one pass builds `code` (comments removed, strings kept) and `bare` (the same, with every string, template
// and regex body blanked). Both keep every newline and have the same length, so an index means the same in both.
// The approach of apps/krate-demo/probes/checks/lib/scan.mjs:1-80, re-implemented (probe code is never imported); a
// js template's `${...}` is read as code here.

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

// The '...' or "..." opening at `start`: { bodyEnd, end, closed }. It ends at the closing quote or an unescaped newline.
function quoted(text, start) {
  const quote = text[start];
  let j = start + 1;
  while (j < text.length) {
    const ch = text[j];
    if (ch === '\\') j += 2;
    else if (ch === quote) return { bodyEnd: j, end: j + 1, closed: true };
    else if (ch === '\n') return { bodyEnd: j, end: j, closed: false };
    else j++;
  }
  return { bodyEnd: text.length, end: text.length, closed: false };
}

// The js regex literal opening at `start` (a `/` inside [...] does not close it): { bodyEnd, end, closed }.
function regexLiteral(text, start) {
  let inClass = false;
  let j = start + 1;
  while (j < text.length) {
    const ch = text[j];
    if (ch === '\\') j += 2;
    else if (ch === '\n') return { bodyEnd: j, end: j, closed: false };
    else if (inClass) { if (ch === ']') inClass = false; j++; }
    else if (ch === '[') { inClass = true; j++; }
    else if (ch === '/') return { bodyEnd: j, end: j + 1, closed: true };
    else j++;
  }
  return { bodyEnd: text.length, end: text.length, closed: false };
}

// What replaces a block comment: its newlines, or one space when it has none (so `a/* */b` does not become `ab`).
function blockReplacement(comment) {
  const newlines = comment.split('\n').length - 1;
  return newlines > 0 ? '\n'.repeat(newlines) : ' ';
}

/**
 * { code, bare, strings }: strings = [{ start, end, value }], start the index of the opening delimiter and end one past
 * the closing one (in code and bare alike); value the raw text between the delimiters, or null for a template with a
 * `${...}` or an unterminated literal.
 */
function tokenize(text, lang /* 'js' | 'cpp' */) {
  let code = '';
  let bare = '';
  const strings = [];
  const substitutions = [];  // js: the open `${` of templates, innermost last, each { depth, tok }
  const plain = (s) => { code += s; bare += s; };
  const blank = (s) => { code += s; bare += s.replace(/[^\n]/g, ' '); };

  // A template chunk from text[j] (after the opening '`' or a substitution's closing '}'); returns the next index.
  const templateChunk = (j, tok) => {
    let k = j;
    while (k < text.length) {
      const ch = text[k];
      if (ch === '\\') {
        k += 2;
      } else if (ch === '`') {
        blank(text.slice(j, k));
        plain('`');
        tok.end = code.length;
        if (!tok.dynamic) tok.value = code.slice(tok.start + 1, tok.end - 1);
        return k + 1;
      } else if (ch === '$' && text[k + 1] === '{') {
        blank(text.slice(j, k));
        plain('${');
        tok.dynamic = true;
        substitutions.push({ depth: 0, tok });
        return k + 2;
      } else {
        k++;
      }
    }
    blank(text.slice(j));
    tok.end = code.length;
    return text.length;
  };

  let i = 0;
  while (i < text.length) {
    const ch = text[i];
    const next = text[i + 1];
    if (ch === '\\') {
      plain(text.slice(i, i + 2));
      i += 2;
      continue;
    }
    if (ch === '/' && next === '/') {
      const nl = text.indexOf('\n', i);
      i = nl < 0 ? text.length : nl;
      continue;
    }
    if (ch === '/' && next === '*') {
      const close = text.indexOf('*/', i + 2);
      const end = close < 0 ? text.length : close + 2;
      plain(blockReplacement(text.slice(i, end)));
      i = end;
      continue;
    }
    if (lang === 'js' && ch === '`') {
      const tok = { start: code.length, end: -1, value: null, dynamic: false };
      strings.push(tok);
      plain('`');
      i = templateChunk(i + 1, tok);
      continue;
    }
    if (lang === 'js' && substitutions.length > 0 && (ch === '{' || ch === '}')) {
      const top = substitutions[substitutions.length - 1];
      if (ch === '{') {
        top.depth++;
      } else if (top.depth > 0) {
        top.depth--;
      } else {
        substitutions.pop();
        plain('}');
        i = templateChunk(i + 1, top.tok);
        continue;
      }
      plain(ch);
      i++;
      continue;
    }
    if (ch === '"' || (ch === "'" && !(lang === 'cpp' && isDigitSeparator(text, i)))) {
      const q = quoted(text, i);
      const start = code.length;
      plain(ch);
      blank(text.slice(i + 1, q.bodyEnd));
      if (q.closed) plain(ch);
      strings.push({ start, end: code.length, value: q.closed ? text.slice(i + 1, q.bodyEnd) : null });
      i = q.end;
      continue;
    }
    if (lang === 'js' && ch === '/' && regexMayStart(code)) {
      const r = regexLiteral(text, i);
      plain('/');
      blank(text.slice(i + 1, r.bodyEnd));
      if (r.closed) plain('/');
      i = r.end;
      continue;
    }
    plain(ch);
    i++;
  }
  for (const s of strings) delete s.dynamic;
  return { code, bare, strings };
}

// ---------------------------------------------------------------------------------------------------------------------
// Rules

function lineAt(view, index) {
  let n = 1;
  for (let k = 0; k < index; k++) if (view.charCodeAt(k) === 10) n++;
  return n;
}

function denyEntry(name) {
  return DENY.find((d) => (d.name.endsWith('/') ? name.startsWith(d.name) : name === d.name)) || null;
}

/** The package part of a module specifier: the first segment, or the first two for `@scope/x`. */
function packageOf(spec) {
  const parts = spec.split('/');
  return spec.startsWith('@') ? parts.slice(0, 2).join('/') : parts[0];
}

function isNetworkModule(spec) {
  const s = spec.startsWith('node:') ? spec.slice('node:'.length) : spec;
  return NETWORK_MODULES.includes(s.split('/')[0]);
}

// The five module forms, matched in `bare` (so the keywords inside a string do not count) up to the specifier's opening
// quote; the specifier itself is read from the string token that starts there.
const MODULE_FORMS = [
  /\b(?:import|export)\b[^;'"`()=]*?\bfrom\s*(?=['"])/g,  // import ... from '<s>', export ... from '<s>'
  /\bimport\s*(?=['"])/g,                                // import '<s>'
  /\bimport\s*\(\s*(?=['"`])/g,                           // import('<s>')
  /\brequire\s*\(\s*(?=['"`])/g,                          // require('<s>')
];
const alternation = (names) => [...names].sort((a, b) => b.length - a.length).join('|');
const GLOBAL_RE = new RegExp(`(?<![\\w$])(?<!\\.\\s*)(${alternation(NETWORK_GLOBALS)})(?![\\w$])`, 'g');
const GLOBALTHIS_RE = new RegExp(`(?<![\\w$.])globalThis\\s*\\.\\s*(${alternation(NETWORK_GLOBALS)})(?![\\w$])`, 'g');
const INCLUDE_RE = /^[ \t]*#[ \t]*include[ \t]*[<"]([^>"\n]+)[>"]/gm;
const CALL_RE = new RegExp(`(?<![\\w$])(${alternation(NATIVE_CALLS)})\\s*\\(`, 'g');
const URL_RE = /\b(?:wss?|https?):\/\/([^\s'"`/:?#]*)/g;
const IS_URL = /^(?:wss?|https?):\/\//;
const HOST_KEY_RE = /(?<![\w$])host\s*:\s*(?=['"`])/g;
const CONNECT_RE = /(?<![\w$])(?:new\s+WebSocket|createConnection|connect)\s*\(/g;

/** The hits of one script ('js') or demo-host ('cpp') source. `allowed`: the file is in the recorder allowance. */
function scanSource(relPath, text, lang, allowed) {
  const { code, bare, strings } = tokenize(text, lang);
  const byStart = new Map(strings.map((s) => [s.start, s]));
  const hits = [];
  const hit = (index, rule, match) => hits.push({ relPath, line: lineAt(code, index), rule, match });
  const each = (re, view, fn) => {
    re.lastIndex = 0;
    for (let m = re.exec(view); m; m = re.exec(view)) fn(m);
  };

  if (lang === 'cpp') {
    each(INCLUDE_RE, code, (m) => {
      const header = m[1].trim().toLowerCase().replace(/\\/g, '/');
      if (NATIVE_INCLUDES.some((h) => header === h || header.endsWith(`/${h}`))) hit(m.index, 'native-include', m[1]);
    });
    each(CALL_RE, bare, (m) => hit(m.index, 'native-call', m[1]));
  } else {
    for (const re of MODULE_FORMS) {
      each(re, bare, (m) => {
        const tok = byStart.get(m.index + m[0].length);
        if (!tok || tok.value === null) return;
        const spec = tok.value;
        const deny = denyEntry(packageOf(spec));
        if (deny) hit(m.index, `deny-import:${deny.category}`, spec);
        else if (isNetworkModule(spec) && !allowed) hit(m.index, 'network-module', spec);
      });
    }
    if (!allowed) {
      each(GLOBAL_RE, bare, (m) => hit(m.index, 'network-global', m[1]));
      each(GLOBALTHIS_RE, bare, (m) => hit(m.index, 'network-global', `globalThis.${m[1]}`));
    } else {
      each(URL_RE, code, (m) => { if (m[1] !== LOOPBACK) hit(m.index, 'allowance-non-loopback', m[0]); });
      each(HOST_KEY_RE, bare, (m) => {
        const tok = byStart.get(m.index + m[0].length);
        if (tok && tok.value !== LOOPBACK) hit(m.index, 'allowance-non-loopback', `host: ${tok.value}`);
      });
      each(CONNECT_RE, bare, (m) => {
        const open = m.index + m[0].length - 1;
        let close = open + 1;
        for (let depth = 1; close < bare.length; close++) {
          if (bare[close] === '(') depth++;
          else if (bare[close] === ')' && --depth === 0) break;
        }
        const args = strings.filter((s) => s.start > open && s.end <= close);
        const hosts = args.filter((s) => s.value === null || !IS_URL.test(s.value));  // URLs were judged by URL_RE
        const bad = hosts.length > 0 ? hosts.some((s) => s.value !== LOOPBACK) : args.length === 0;
        if (bad) hit(m.index, 'allowance-non-loopback', code.slice(m.index, Math.min(close + 1, code.length)));
      });
    }
  }
  return dedupe(hits);
}

/** One hit per (file, line, rule), in line order. */
function dedupe(hits) {
  const seen = new Set();
  return hits
    .sort((a, b) => a.line - b.line)
    .filter((h) => {
      const key = `${h.relPath}:${h.line}:${h.rule}`;
      if (seen.has(key)) return false;
      seen.add(key);
      return true;
    });
}

function lineOfText(text, needle) {
  const at = text.indexOf(needle);
  return at < 0 ? 1 : lineAt(text, at);
}

/** `npm:<name>@<version>` -> <name> (a scoped name keeps its leading '@'). */
function aliasTarget(spec) {
  const s = spec.slice('npm:'.length);
  const at = s.indexOf('@', 1);
  return at < 0 ? s : s.slice(0, at);
}

function packageJsonHits(relPath, text) {
  const pkg = JSON.parse(text);
  const hits = [];
  for (const map of DEP_MAPS) {
    for (const [key, spec] of Object.entries(pkg[map] || {})) {
      const names = [key];
      if (typeof spec === 'string' && spec.startsWith('npm:')) names.push(aliasTarget(spec));
      for (const name of names) {
        const deny = denyEntry(name);
        if (deny) hits.push({ relPath, line: lineOfText(text, JSON.stringify(key)), rule: `deny-dependency:${deny.category}`, match: name });
      }
    }
  }
  return dedupe(hits);
}

function lockfileHits(relPath, text) {
  const lock = JSON.parse(text);
  if (lock.lockfileVersion !== 2 && lock.lockfileVersion !== 3) {
    throw new Error(`${relPath}: unsupported lockfileVersion ${lock.lockfileVersion} (2 or 3 only)`);
  }
  const hits = [];
  for (const [key, entry] of Object.entries(lock.packages || {})) {
    const names = [];
    const at = key.lastIndexOf('node_modules/');
    if (at >= 0) names.push(key.slice(at + 'node_modules/'.length));
    if (entry && typeof entry.name === 'string') names.push(entry.name);
    for (const name of names) {
      const deny = denyEntry(name);
      if (deny) hits.push({ relPath, line: lineOfText(text, JSON.stringify(key)), rule: `deny-dependency:${deny.category}`, match: name });
    }
  }
  return dedupe(hits);
}

/** The words of a file name: split at every other character, at a digit and at a camelCase border; in lower case. */
function nameWords(name) {
  return (name.match(/[A-Z]+(?![a-z])|[A-Z]?[a-z]+/g) || []).map((w) => w.toLowerCase());
}

/** The mcp-server hits of one file of the application, whatever its kind. */
function mcpHits(relPath, text) {
  const hits = [];
  const name = path.posix.basename(relPath);
  if (nameWords(name).includes('m' + 'cp')) hits.push({ relPath, line: 1, rule: 'mcp-server', match: name });
  text.split('\n').forEach((line, i) => {
    const method = MCP_METHODS.find((m) => line.includes(m));
    if (method) hits.push({ relPath, line: i + 1, rule: 'mcp-server', match: method });
  });
  return dedupe(hits);
}

/**
 * Files below `rel` with one of `exts` (null = every file), skipping any node_modules and the top-level `skipTop`;
 * sorted, '/'-relative.
 */
function listFiles(repoRoot, rel, exts, skipTop) {
  const out = [];
  const visit = (dir, top) => {
    let entries;
    try {
      entries = fs.readdirSync(path.join(repoRoot, dir), { withFileTypes: true });
    } catch (err) {
      if (err.code === 'ENOENT') return;
      throw err;
    }
    for (const e of entries) {
      const child = `${dir}/${e.name}`;
      if (e.isDirectory()) {
        if (e.name !== 'node_modules' && !(top && skipTop.has(e.name))) visit(child, false);
      } else if (e.isFile() && (exts === null || exts.has(path.extname(e.name).toLowerCase()))) {
        out.push(child);
      }
    }
  };
  visit(rel, true);
  return out.sort();
}

/**
 * { files, hits } over the application. `allowance`: paths relative to apps/krate-demo/ (FR-074). `roots`: extra
 * directories (repository-relative, '/'-separated) whose scripts are read with the script rules and no allowance (PD13).
 */
function scan(repoRoot, { allowance = RECORDER_ALLOWANCE, roots = [] } = {}) {
  const allowed = new Set(allowance.map((p) => `${APP}/${p}`));
  const filesRead = new Set();
  const read = (rel) => {
    filesRead.add(rel);
    return fs.readFileSync(path.join(repoRoot, rel), 'utf8');
  };
  const exists = (rel) => fs.existsSync(path.join(repoRoot, rel));
  const hits = [];
  const pkg = `${APP}/package.json`;
  if (exists(pkg)) hits.push(...packageJsonHits(pkg, read(pkg)));
  for (const lock of LOCKFILES) {
    if (exists(lock)) hits.push(...lockfileHits(lock, read(lock)));
  }
  const scripts = new Set(listFiles(repoRoot, APP, SCRIPT_EXTS, TOP_LEVEL_SKIP));
  for (const f of scripts) {
    hits.push(...scanSource(f, read(f), 'js', allowed.has(f)));
  }
  for (const f of listFiles(repoRoot, `${APP}/host`, NATIVE_EXTS, new Set())) {
    hits.push(...scanSource(f, read(f), 'cpp', false));
  }
  for (const f of listFiles(repoRoot, APP, null, new Set())) hits.push(...mcpHits(f, read(f)));
  for (const root of roots) {
    for (const f of listFiles(repoRoot, root, SCRIPT_EXTS, new Set())) {
      if (scripts.has(f)) continue;  // already read above (a root inside the application): report it once
      scripts.add(f);
      hits.push(...scanSource(f, read(f), 'js', false));
    }
  }
  return { files: filesRead.size, hits };
}

// ---------------------------------------------------------------------------------------------------------------------
// Self-test (FR-075)

function selfTest() {
  // URLs and host names are built from fragments, so no other scanner reading tools/ counts them.
  const HTTPS = 'ht' + 'tps://';
  const WS = 'w' + 's://';
  const EXAMPLE = 'example' + '.org';
  const LOCALHOST = 'local' + 'host';
  const SRC = `${APP}/src/a.ts`;
  const HOST_CPP = `${APP}/host/x.cpp`;
  const PKG = `${APP}/package.json`;
  const LOCK = `${APP}/package-lock.json`;
  const js = (text, relPath = SRC, allowed = false) => scanSource(relPath, text, 'js', allowed);
  const cpp = (text) => scanSource(HOST_CPP, text, 'cpp', false);
  const json = (o) => `${JSON.stringify(o, null, 2)}\n`;
  const lock = (packages, lockfileVersion = 3) => json({ name: 'krate-demo', lockfileVersion, packages });

  const cases = [];  // { description, run(root) -> hits | names, want (hit count), rule, throws }
  const add = (description, run, want, rule = null) => cases.push({ description, run, want, rule });
  const addThrows = (description, run, throws) => cases.push({ description, run, throws });
  const addSame = (description, got, want) => cases.push({ description, run: () => got, same: want });

  // Per DENY entry: a direct dependency, a transitive lockfile package, an import.
  for (const d of DENY) {
    const name = d.name.endsWith('/') ? `${d.name}x` : d.name;
    add(`${name} in package.json devDependencies`,
      () => packageJsonHits(PKG, json({ devDependencies: { [name]: '1.0.0' } })), 1, `deny-dependency:${d.category}`);
    add(`${name} transitive in a lockfile`,
      () => lockfileHits(LOCK, lock({ '': { name: 'krate-demo' }, 'node_modules/a': { version: '1.0.0' },
        [`node_modules/a/node_modules/${name}`]: { version: '1.0.0' } })), 1, `deny-dependency:${d.category}`);
    const spec = d.name.endsWith('/') ? name : `${name}/sub`;  // a subpath of an exact name is the same package
    add(`import of ${spec}`, () => js(`import x from '${spec}';\n`), 1, `deny-import:${d.category}`);
  }
  add('npm alias of openai', () => packageJsonHits(PKG, json({ dependencies: { x: 'npm:openai@1.0.0' } })), 1,
    'deny-dependency:model');
  add('npm alias of a denied scope', () => packageJsonHits(PKG, json({ peerDependencies: { y: 'npm:@anthropic-ai/sdk@1.0.0' } })),
    1, 'deny-dependency:model');
  add('optionalDependencies are read', () => packageJsonHits(PKG, json({ optionalDependencies: { whisper: '1.0.0' } })), 1,
    'deny-dependency:speech');
  add('a lockfile entry name (an alias) is read',
    () => lockfileHits(LOCK, lock({ 'node_modules/x': { name: 'openai', version: '1.0.0' } })), 1, 'deny-dependency:model');
  add('lockfileVersion 2 is read', () => lockfileHits(LOCK, lock({ 'node_modules/tts': {} }, 2)), 1, 'deny-dependency:speech');
  addThrows('lockfileVersion 1 is refused', () => lockfileHits(LOCK, json({ lockfileVersion: 1, dependencies: {} })),
    'unsupported lockfileVersion');
  add('clean dependencies', () => packageJsonHits(PKG, json({ dependencies: { ajv: '8.20.0' },
    devDependencies: { speechless: '1.0.0', openaix: '1.0.0', '@langchainx/a': '1.0.0' } })), 0);
  add('require of a denied package', () => js("const m = require('@modelcontextprotocol/sdk/server');\n"), 1, 'deny-import:mcp');

  // Per network rule (script).
  add('require of https', () => js("const h = require('https');\n"), 1, 'network-module');
  add('dynamic import of undici', () => js("const u = await import('undici');\n"), 1, 'network-module');
  add('re-export from ws', () => js("export * from 'ws';\n"), 1, 'network-module');
  add('multi-line import from node:http', () => js("import {\n  request,\n  Agent,\n} from 'node:http';\n"), 1, 'network-module');
  add('bare import of tls', () => js("import 'tls';\n"), 1, 'network-module');
  add('globalThis.fetch(', () => js('const r = globalThis.fetch(u);\n'), 1, 'network-global');
  add('new WebSocket(', () => js('const s = new WebSocket(u);\n'), 1, 'network-global');
  add('node:dns/promises', () => js("import dns from 'node:dns/promises';\n"), 1, 'network-module');
  add('fetch inside a template substitution', () => js('const t = `${fetch(u)}`;\n'), 1, 'network-global');

  // Per table entry, generated from the tables.
  for (const m of NETWORK_MODULES) {
    add(`import of '${m}'`, () => js(`import x from '${m}';\n`), 1, 'network-module');
    add(`import of 'node:${m}'`, () => js(`import x from 'node:${m}';\n`), 1, 'network-module');
  }
  for (const g of NETWORK_GLOBALS) add(`${g}(`, () => js(`const r = ${g}(u);\n`), 1, 'network-global');
  for (const h of NATIVE_INCLUDES) add(`#include <${h}>`, () => cpp(`#include <${h}>\n`), 1, 'native-include');
  for (const c of NATIVE_CALLS) add(`${c}(`, () => cpp(`  auto r = ${c}(nullptr);\n`), 1, 'native-call');
  // FR-073's names, written by hand: dropping a name from a table and from its generated case still fails here.
  addSame('the tables hold exactly the FR-073 names',
    [...NETWORK_MODULES, ...NETWORK_GLOBALS, ...NATIVE_INCLUDES, ...NATIVE_CALLS].sort().join(','),
    ['net', 'http', 'https', 'http2', 'tls', 'dgram', 'dns', 'undici', 'ws',
      'fetch', 'WebSocket', 'EventSource', 'XMLHttpRequest',
      'winsock2.h', 'winsock.h', 'ws2tcpip.h', 'winhttp.h', 'wininet.h', 'urlmon.h', 'sys/socket.h',
      'WSAStartup', 'WinHttpOpen', 'InternetOpen', 'InternetOpenA', 'InternetOpenW',
      'URLDownloadToFile', 'URLDownloadToFileA', 'URLDownloadToFileW'].sort().join(','));
  // FR-072's names and the package-shaped names of no-ai-no-network.mjs:35-39, written by hand.
  const fr072 = ['openai', '@anthropic-ai/', '@modelcontextprotocol/', 'langchain', '@langchain/', '@google/generative-ai',
    '@google/genai', 'ollama', 'cohere-ai', '@mistralai/', 'elevenlabs', '@elevenlabs/',
    'microsoft-cognitiveservices-speech-sdk', '@google-cloud/text-to-speech', '@aws-sdk/client-polly',
    'anthropic', 'modelcontextprotocol', 'mcp-server', 'speech', 'tts', 'text-to-speech', 'whisper'];
  addSame('DENY holds every FR-072 name', fr072.filter((n) => !DENY.some((d) => d.name === n)).join(','), '');

  // Clean.
  add('fetch( in a // comment', () => js('// fetch(u)\nconst a = 1;\n'), 0);
  add('fetch( in a /* */ comment', () => js('/* fetch(u)\n */ const a = 1;\n'), 0);
  add('prose in a string', () => js("const s = 'fetch the schema again';\n"), 0);
  add('prose in a template', () => js('const s = `fetch the ${x} again`;\n'), 0);
  add('res.fetch( (property)', () => js('const r = res.fetch(u);\nconst q = res\n  .fetch(u);\nconst o = a?.fetch;\n'), 0);
  add('node:fs', () => js("import fs from 'node:fs';\n"), 0);
  add('node:child_process', () => js("import { spawn } from 'node:child_process';\n"), 0);
  add('an import written inside a string', () => js("const s = \"import net from 'node:net'\";\n"), 0);
  add('a division next to a regex literal', () => js('const re = /fetch\\(/g;\nconst q = a / b / c;\n'), 0);
  add('a division is not a regex', () => js('const q = a / fetch(1) / c;\n'), 1, 'network-global');
  add('a call name in a C++ string or comment', () => cpp('const char* s = "WSAStartup(x)"; // WinHttpOpen(x)\n'), 0);
  add('a C++ char literal', () => cpp("char q = '\"'; WSAStartup(x);\n"), 1, 'native-call');
  add('a C++ digit separator', () => cpp("int n = 1'000; WSAStartup(x);\n"), 1, 'native-call');
  add('a commented-out #include', () => cpp('// #include <winsock2.h>\n#include <windows.h>\n'), 0);

  // Allowance (FR-074): the in-memory view.
  add('allowed: loopback WebSocket', () => js(`const s = new WebSocket('${WS}${LOOPBACK}:4455');\n`, SRC, true), 0);
  add('allowed: a non-loopback URL', () => js(`const s = new WebSocket('${WS}${EXAMPLE}');\n`, SRC, true), 1,
    'allowance-non-loopback');
  add('not allowed: the loopback WebSocket', () => js(`const s = new WebSocket('${WS}${LOOPBACK}:4455');\n`), 1,
    'network-global');
  add('allowed: net.connect to the loopback literal',
    () => js(`import net from 'node:net';\nnet.connect(4455, '${LOOPBACK}');\n`, SRC, true), 0);
  add('allowed: net.connect to the loopback host name', () => js(`net.connect(4455, '${LOCALHOST}');\n`, SRC, true), 1,
    'allowance-non-loopback');
  add('allowed: a host: key naming the loopback host name', () => js(`net.connect({ host: '${LOCALHOST}', port: 4455 });\n`, SRC, true),
    1, 'allowance-non-loopback');
  add('allowed: net.connect to a variable host', () => js('net.connect(4455, hostVar);\n', SRC, true), 1,
    'allowance-non-loopback');
  add('allowed: a denied import still fails', () => js("import OpenAI from 'openai';\n", SRC, true), 1, 'deny-import:model');

  // The temporary repository: what is read and what is not.
  const inRepo = (files, allowance = []) => (root) => {
    fs.rmSync(path.join(root, 'apps'), { recursive: true, force: true });
    for (const [rel, text] of Object.entries(files)) {
      const abs = path.join(root, APP, rel);
      fs.mkdirSync(path.dirname(abs), { recursive: true });
      fs.writeFileSync(abs, text);
    }
    return scan(root, { allowance }).hits;
  };
  const planted = `const r = fetch('${HTTPS}${EXAMPLE}');\n`;
  const plantedNet = "import net from 'node:net';\n";
  add('repo: fetch in src/a.ts', inRepo({ 'src/a.ts': planted }), 1, 'network-global');
  add('repo: node:net in src/a.ts', inRepo({ 'src/a.ts': plantedNet }), 1, 'network-module');
  add('repo: fetch in tests/unit/a.test.ts', inRepo({ 'tests/unit/a.test.ts': planted }), 1, 'network-global');
  add('repo: node:net in tests/unit/a.test.ts', inRepo({ 'tests/unit/a.test.ts': plantedNet }), 1, 'network-module');
  add('repo: fetch in src/host/adapter.ts (read)', inRepo({ 'src/host/adapter.ts': planted }), 1, 'network-global');
  add('repo: fetch in a config .mjs and a .cjs', inRepo({ 'vitest.config.mjs': planted, 'contracts/a.cjs': planted }), 2,
    'network-global');
  add('repo: #include <winsock2.h> in host/x.cpp', inRepo({ 'host/x.cpp': '#include <winsock2.h>\n' }), 1, 'native-include');
  add('repo: #include "WinHTTP.h" in host/x.h', inRepo({ 'host/x.h': '#include "WinHTTP.h"\n' }), 1, 'native-include');
  add('repo: WinHttpOpen( in host/src/x.cpp', inRepo({ 'host/src/x.cpp': 'auto s = WinHttpOpen(L"a", 0, 0, 0, 0);\n' }), 1,
    'native-call');
  for (const dir of ['probes', 'fixture-plugin', 'node_modules/a', 'contracts/node_modules/a', 'build', 'host']) {
    add(`repo: a script under ${dir}/ is not read`, inRepo({ [`${dir}/a.mjs`]: planted }), 0);
  }
  add('repo: a denied package.json dependency', inRepo({ 'package.json': json({ dependencies: { openai: '1.0.0' } }) }), 1,
    'deny-dependency:model');
  add('repo: a transitive package in contracts/package-lock.json',
    inRepo({ 'contracts/package-lock.json': lock({ 'node_modules/ajv/node_modules/@elevenlabs/x': {} }) }), 1,
    'deny-dependency:speech');
  addThrows('repo: an unsupported lockfileVersion stops the scan',
    inRepo({ 'package-lock.json': json({ lockfileVersion: 1, dependencies: {} }) }), 'unsupported lockfileVersion');
  const loopbackSocket = `const s = new WebSocket('${WS}${LOOPBACK}:4455');\n`;
  add('repo: the loopback socket in an allowed file', inRepo({ 'src/capture/rec.ts': loopbackSocket }, ['src/capture/rec.ts']), 0);
  add('repo: the loopback socket outside the allowance',
    inRepo({ 'src/capture/rec.ts': loopbackSocket, 'src/capture/other.ts': loopbackSocket }, ['src/capture/rec.ts']), 1,
    'network-global');
  add('repo: an empty tree', inRepo({}), 0);

  // The MCP rule (specs/krate-demo-phase12 FR-062): every file of the application outside node_modules, whatever its kind.
  const MCP = 'm' + 'cp';
  const METHODS = ['tools/' + 'list', 'tools/' + 'call'];
  addSame('the MCP method names are the two of FR-062', MCP_METHODS.join(','), METHODS.join(','));
  for (const dir of ['src', 'fixture-plugin', 'host', 'probes']) {
    add(`repo: a file name with the MCP word in ${dir}/`, inRepo({ [`${dir}/${MCP}-bridge.txt`]: 'a\n' }), 1, 'mcp-server');
    for (const method of METHODS) {
      add(`repo: a file in ${dir}/ that holds ${method}`, inRepo({ [`${dir}/a.json`]: `{\n  "method": "${method}"\n}\n` }), 1,
        'mcp-server');
    }
    add(`repo: ${dir}/node_modules/ is not read by the MCP rule`,
      inRepo({ [`${dir}/node_modules/a/${MCP}.js`]: `'${METHODS[0]}' '${METHODS[1]}'\n` }), 0);
  }
  add('repo: an MCP method name in a comment', inRepo({ 'host/src/a.cpp': `// ${METHODS[0]}\nint a;\n` }), 1, 'mcp-server');
  add('repo: both MCP method names, on two lines', inRepo({ 'README.md': `${METHODS[0]}\n${METHODS[1]}\n` }), 2, 'mcp-server');
  for (const name of [`${MCP}.ts`, `run_${MCP}.cpp`, `a.${MCP}.json`, `${MCP}2.mjs`, `${MCP.toUpperCase()}Server.h`,
    'M' + 'cpServer.ts', 'runM' + 'cp.ts']) {
    add(`repo: the MCP word in the file name ${name}`, inRepo({ [`src/${name}`]: 'a\n' }), 1, 'mcp-server');
  }
  for (const name of [`${MCP}herson.ts`, `d${MCP}.ts`, 'dhc' + 'pMac.ts']) {
    add(`repo: only the letters in the file name ${name}`, inRepo({ [`src/${name}`]: 'a\n' }), 0);
  }

  // --root (PD13, FR-055): an extra root is read with the application's rules and no recorder allowance.
  cases.push({
    description: 'root: a fixture root gives a network-module and a deny-import:model hit',
    run: (root) => {
      fs.rmSync(path.join(root, 'apps'), { recursive: true, force: true });
      fs.rmSync(path.join(root, 'fixture-root'), { recursive: true, force: true });
      fs.mkdirSync(path.join(root, 'fixture-root'), { recursive: true });
      fs.writeFileSync(path.join(root, 'fixture-root', 'a.mjs'), "import net from 'node:net';\n");
      fs.writeFileSync(path.join(root, 'fixture-root', 'b.mjs'), "import OpenAI from 'openai';\n");
      return scan(root, { roots: ['fixture-root'] }).hits.map((h) => `${h.relPath}:${h.rule}`).sort().join(',');
    },
    same: 'fixture-root/a.mjs:network-module,fixture-root/b.mjs:deny-import:model',
  });
  cases.push({
    description: 'root: a missing root exits 2 with the usage line',
    run: (root) => {
      const lines = [];
      const code = main(['--root', 'no-such-root'], root, (line) => lines.push(line));
      return `${code}|${lines.join('|')}`;
    },
    same: '2|Usage: node tools/lint-demo-no-ai.js [--self-test | --root <dir> ...]',
  });

  let failed = 0;
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-demo-no-ai-'));
  try {
    for (const c of cases) {
      let got;
      try {
        got = c.run(root);
      } catch (err) {
        if (c.throws && String(err.message).includes(c.throws)) continue;
        ++failed;
        console.log(`self-test FAIL: ${c.description}: threw ${err.stack || err}`);
        continue;
      }
      let why = null;
      if (c.throws) why = `want an error containing '${c.throws}', got none`;
      else if ('same' in c) { if (got !== c.same) why = `want '${c.same}', got '${got}'`; }
      else if (got.length !== c.want) why = `want ${c.want} hits, got ${got.length}`;
      else if (c.rule && got.some((h) => h.rule !== c.rule)) why = `want rule ${c.rule}`;
      if (why) {
        ++failed;
        const detail = Array.isArray(got) ? got.map((h) => `\n    ${h.relPath}:${h.line}: ${h.rule} (${h.match})`).join('') : '';
        console.log(`self-test FAIL: ${c.description}: ${why}${detail}`);
      }
    }
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
  console.log(failed ? `lint-demo-no-ai self-test: ${failed} of ${cases.length} FAILED`
    : `lint-demo-no-ai self-test: ${cases.length} cases OK`);
  return failed ? 1 : 0;
}

const USAGE = 'Usage: node tools/lint-demo-no-ai.js [--self-test | --root <dir> ...]';

/** `--self-test` alone, or zero or more `--root <dir>` pairs (each an existing directory, resolved against repoRoot). */
function main(args = process.argv.slice(2), repoRoot = REPO_ROOT, errOut = console.error) {
  if (args.length === 1 && args[0] === '--self-test') return selfTest();
  const roots = [];
  for (let i = 0; i < args.length; i += 2) {
    const dir = args[i + 1];
    const abs = args[i] === '--root' && dir !== undefined ? path.resolve(repoRoot, dir) : null;
    if (!abs || !fs.existsSync(abs) || !fs.statSync(abs).isDirectory()) {
      errOut(USAGE);
      return 2;
    }
    roots.push(path.relative(repoRoot, abs).split(path.sep).join('/'));
  }
  const { files, hits } = scan(repoRoot, { roots });
  for (const h of hits) console.log(`${h.relPath}:${h.line}: ${h.rule} (${h.match})`);
  if (hits.length > 0) {
    console.log(`lint-demo-no-ai: FAILED (${hits.length} hits)`);
    return 1;
  }
  console.log(`lint-demo-no-ai: OK (${files} files)`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`lint-demo-no-ai: internal error: ${err.stack || err}`);
  process.exitCode = 2;
}
