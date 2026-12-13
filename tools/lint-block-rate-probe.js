#!/usr/bin/env node
//
// lint-block-rate-probe.js
// =============================================================================
// Every plugin renders the same at every host block size and sample rate, proven by the shared probe
// (tests/test_helpers/block_rate_probe.h, Krate::TestSupport::checkBlockRateInvariance). For every directory
// under plugins/ (plugins/shared excepted) this lint requires:
//   1. probe present: a .cpp under the plugin's tests/ calls checkBlockRateInvariance( in code (not in a comment
//      or a string) and a CMakeLists.txt of the plugin registers that file outside a # comment.
//   2. baseline only shrinks: plugins/<key>/tests/block_rate_baseline.txt exists, its key lines are sorted,
//      without duplicates, shaped <case>|<scenario>|<check>|<config>|<metric>[ @os]  # BR-nnn | unassigned, and
//      every line exists in the allowed set (the file at the merge base of HEAD and origin/main, else the
//      version of the commit that added it, else anything when the file is new and uncommitted; plus the HEAD
//      version while the working tree differs from HEAD). An unlisted failing row is fixed in code, never listed,
//      unless the user ruled it may be: its label then reads "# BR-nnn ruled YYYY-MM-DD" (the date of the ruling,
//      recorded in the commit that adds the row). Only such a line may be new.
//   3. no host-block read outside the shared layer: getPoint( getEvent( getEventCount( processContext in code
//      under plugins/<key>/src stay within tools/lint-block-rate-probe-baseline.json (a ratchet: more fails,
//      fewer fails as stale).
//   4. no migration switch left behind: AutomationPolicy::BlockStart, eventsAtCallStart, onCallStart in code
//      under plugins/<key>/src only while the plugin's baseline still has a |block-null| row.
//   5. slice cap from a constant: a maxSlice initialiser or assignment in plugins/<key>/src takes an integer
//      literal or a constexpr identifier, never maxSamplesPerBlock or something assigned from it.
//   6. stochastic scenarios name their source (T9.33): every isStochastic( call in code under plugins/<key>/tests
//      carries "// stochastic: <class>, <file>" on its line or the line above: the audio-rate noise source that
//      cannot match sample for sample, so its rate rows are judged on N-seed means (block_rate_probe.h).
//
// Usage: node tools/lint-block-rate-probe.js [--self-test] [--report]
//   --report prints every rule 3 site with its count (to fill and lower the ratchet file).
// Exit codes: 0 = clean, 1 = violations, 2 = internal error (also: git history the rule needs is missing).
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');

const PROBE_CALL = /\bcheckBlockRateInvariance\s*\(/;
const HOST_TOKENS = [
  ['getPoint', /\bgetPoint\s*\(/g],
  ['getEvent', /\bgetEvent\s*\(/g],
  ['getEventCount', /\bgetEventCount\s*\(/g],
  ['processContext', /\bprocessContext\b/g],
];
const SWITCH_TOKENS = [/\bAutomationPolicy\s*::\s*BlockStart\b/, /\beventsAtCallStart\b/, /\bonCallStart\b/];
const RATCHET_FILE = 'tools/lint-block-rate-probe-baseline.json';

class InternalError extends Error {}

function read(file) {
  return fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
}

function filesUnder(dir, exts) {
  if (!fs.existsSync(dir)) return [];
  const out = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...filesUnder(full, exts));
    else if (exts.includes(path.extname(entry.name))) out.push(full);
  }
  return out.sort();
}

/// The text with comments and string / char literal contents blanked (newlines kept).
function codeOnly(text) {
  const out = [];
  const n = text.length;
  const blank = (ch) => (ch === '\n' ? '\n' : ' ');
  let i = 0;
  while (i < n) {
    const c = text[i];
    const d = text[i + 1];
    if (c === '/' && d === '/') {
      while (i < n && text[i] !== '\n') out.push(' '), i++;
    } else if (c === '/' && d === '*') {
      out.push(' ', ' ');
      i += 2;
      while (i < n && !(text[i] === '*' && text[i + 1] === '/')) out.push(blank(text[i])), i++;
      if (i < n) out.push(' ', ' '), (i += 2);
    } else if (c === 'R' && d === '"' && !/\w/.test(text[i - 1] || '')) {
      const open = text.indexOf('(', i + 2);
      const delim = open === -1 ? '' : text.slice(i + 2, open);
      const end = open === -1 ? -1 : text.indexOf(`)${delim}"`, open);
      const stop = end === -1 ? n : end + delim.length + 2;
      out.push('R', '"');
      for (let k = i + 2; k < stop - 1; k++) out.push(blank(text[k]));
      if (stop - 1 > i + 1) out.push('"');
      i = stop;
    } else if (c === "'" && /[0-9A-Fa-f]/.test(text[i - 1] || '') && /[0-9A-Fa-f]/.test(d || '')) {
      out.push(c);  // a digit separator (1'000), not a char literal
      i++;
    } else if (c === '"' || c === "'") {
      out.push(c);
      i++;
      while (i < n && text[i] !== c && text[i] !== '\n') {
        if (text[i] === '\\' && i + 1 < n) out.push(' '), i++;
        out.push(blank(text[i]));
        i++;
      }
      if (i < n && text[i] === c) out.push(c), i++;
    } else {
      out.push(c);
      i++;
    }
  }
  return out.join('');
}

/// CMake text without its # comments (a commented-out source registers nothing).
function codeOnlyCmake(text) {
  return text.split('\n').map((line) => line.replace(/#.*$/, '')).join('\n');
}

function escapeRe(text) {
  return text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

function rel(root, file) {
  return path.relative(root, file).replace(/\\/g, '/');
}

function pluginsOf(root) {
  const dir = path.join(root, 'plugins');
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { withFileTypes: true })
    .filter((e) => e.isDirectory() && e.name !== 'shared')
    .map((e) => e.name)
    .sort();
}

// ---- git ----------------------------------------------------------------------------------------------------

function git(root, args, allowFail) {
  try {
    return execFileSync('git', args, { cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 1 << 28 });
  } catch (err) {
    if (allowFail) return null;
    throw new InternalError(`git ${args.join(' ')} failed in ${root}: ${String(err.stderr || err.message).trim()}`);
  }
}

/// The git context rule 2 needs, or throws InternalError when history is missing.
function gitContext(root) {
  if (git(root, ['rev-parse', '--is-shallow-repository'], true)?.trim() === 'true') {
    throw new InternalError('the clone is shallow: rule 2 (baseline only shrinks) needs the merge base with origin/main; ' +
      'fetch full history (actions/checkout fetch-depth: 0, or git fetch --unshallow)');
  }
  let baseRef = null;
  for (const ref of ['origin/main', 'main']) {
    if (git(root, ['rev-parse', '--verify', '--quiet', `${ref}^{commit}`], true) !== null) { baseRef = ref; break; }
  }
  if (!baseRef) throw new InternalError('neither origin/main nor main exists: rule 2 cannot find the merge base');
  const mergeBase = git(root, ['merge-base', 'HEAD', baseRef], true)?.trim();
  if (!mergeBase) throw new InternalError(`no merge base of HEAD and ${baseRef}: rule 2 cannot run (shallow or unrelated history)`);
  return { mergeBase };
}

function showAt(root, commit, file) {
  const text = git(root, ['show', `${commit}:${file}`], true);
  return text === null ? null : text.replace(/\r\n/g, '\n');
}

// ---- baseline files -----------------------------------------------------------------------------------------

/// Key lines of a baseline text (comment and blank lines dropped), annotation stripped from each.
function keyLines(text) {
  return text.split('\n').map((l) => l.trim()).filter((l) => l && !l.startsWith('#'))
    .map((l) => ({ raw: l, key: l.replace(/\s+#.*$/, '').trim(), ruled: RULED.test(l) }));
}

/// A row the user ruled may be listed: "# BR-nnn[, BR-nnn] ruled YYYY-MM-DD".
/// Also: "# unassigned ruled YYYY-MM-DD", an optional " (R-RATE phase 7)" suffix, and the user's hold of a regression
/// for task T7.5 ("# T7.5 regression under investigation, held YYYY-MM-DD (not accepted)", ruling 2026-12-10).
/// A listed row the user moved to task T9.59 keeps its key and reads "# T9.59 click layer (uncoupled kick/tom 2-3.6 kHz),
/// ruled YYYY-MM-DD" (ruling 2026-12-11). Line shape only: the label never lets a new row in.
/// A row the user heard as inaudible stays listed with ", inaudible, user listening YYYY-MM-DD" appended to its label
/// (ruling run23 T9.27 r1, 2026-12-11); the rate rows task T9.27 exposed read "# BR-nnn exposed by T9.27 (soft clip no
/// longer overdriven), inaudible, user listening YYYY-MM-DD" and count as ruled.
const RULED = /# ((BR-\d+(, ?BR-\d+)*|unassigned) ruled \d{4}-\d{2}-\d{2}( \(R-RATE phase 7\))?(, inaudible, user listening \d{4}-\d{2}-\d{2})?|BR-\d+(, ?BR-\d+)* exposed by T9\.27 \(soft clip no longer overdriven\), inaudible, user listening \d{4}-\d{2}-\d{2}|T7\.5 regression under investigation, held \d{4}-\d{2}-\d{2} \(not accepted\))$/;
const LINE_SHAPE = /^[^|#\s][^|#]*\|[^|]+\|[^|]+\|[^|]+\|[^|]+?( @(windows|linux|macos))?\s+# ((BR-\d+(, ?BR-\d+)*|unassigned)( ruled \d{4}-\d{2}-\d{2}( \(R-RATE phase 7\))?)?(, inaudible, user listening \d{4}-\d{2}-\d{2})?|BR-\d+(, ?BR-\d+)* exposed by T9\.27 \(soft clip no longer overdriven\), inaudible, user listening \d{4}-\d{2}-\d{2}|T7\.5 regression under investigation, held \d{4}-\d{2}-\d{2} \(not accepted\)|T9\.59 click layer \(uncoupled kick\/tom 2-3\.6 kHz\), ruled \d{4}-\d{2}-\d{2})$/;

function baselineProblems(root, plugin, ctx) {
  const relFile = `plugins/${plugin}/tests/block_rate_baseline.txt`;
  const file = path.join(root, relFile);
  if (!fs.existsSync(file)) {
    return [`plugins/${plugin}: ${relFile} is missing: the probe judges rows against it (a new plugin starts with an empty file)`];
  }
  const text = read(file);
  const lines = keyLines(text);
  const problems = [];
  const seen = new Set();
  let prev = null;
  for (const l of lines) {
    if (!LINE_SHAPE.test(l.raw)) {
      problems.push(`plugins/${plugin}: ${relFile}: "${l.raw}" is not <case>|<scenario>|<check>|<config>|<metric>[ @os]  # BR-nnn or # unassigned`);
    }
    if (seen.has(l.key)) problems.push(`plugins/${plugin}: ${relFile}: duplicate line "${l.key}"`);
    seen.add(l.key);
    if (prev !== null && l.key < prev) {
      problems.push(`plugins/${plugin}: ${relFile}: "${l.key}" is out of order (lines are sorted in byte order, as the probe writes them)`);
    }
    prev = l.key;
  }
  // The allowed set.
  const inHead = ctx.noHistory ? null : showAt(root, 'HEAD', relFile);
  let allowed = null;  // null = every line allowed
  if (inHead !== null) {
    const atBase = showAt(root, ctx.mergeBase, relFile);
    let reference = atBase;
    if (reference === null) {
      const added = git(root, ['log', '--diff-filter=A', '--format=%H', '-1', '--', relFile])?.trim();
      if (!added) throw new InternalError(`${relFile} is in HEAD but no commit that added it was found (shallow history?)`);
      reference = showAt(root, added, relFile);
    }
    allowed = new Set(keyLines(reference).map((l) => l.key));
    if (inHead.replace(/\r\n/g, '\n') !== text) for (const l of keyLines(inHead)) allowed.add(l.key);
  }
  if (allowed) {
    for (const l of lines) {
      // "<key> @os" for a key the reference lists on every OS narrows that line: a shrink, not a new row
      const narrowed = allowed.has(l.key.replace(/ @(windows|linux|macos)$/, ''));
      if (!allowed.has(l.key) && !narrowed && !l.ruled) {
        problems.push(`plugins/${plugin}: ${relFile}: "${l.key}" is a new failing row: fix the code, never list it (a baseline only shrinks; ` +
          'only a row the user ruled may be added, labelled "# BR-nnn ruled YYYY-MM-DD")');
      }
    }
  }
  return problems;
}

// ---- rules 1, 3, 4, 5 ---------------------------------------------------------------------------------------

function probeProblems(root, plugin) {
  const dir = path.join(root, 'plugins', plugin);
  const probeFiles = filesUnder(path.join(dir, 'tests'), ['.cpp']).filter((f) => PROBE_CALL.test(codeOnly(read(f))));
  if (probeFiles.length === 0) {
    return [`plugins/${plugin}: no test calls Krate::TestSupport::checkBlockRateInvariance ` +
      '(tests/test_helpers/block_rate_probe.h): its render is never checked across block sizes and sample rates'];
  }
  const cmakeFiles = [path.join(dir, 'CMakeLists.txt'),
    ...filesUnder(path.join(dir, 'tests'), ['.txt']).filter((f) => path.basename(f) === 'CMakeLists.txt')]
    .filter((f) => fs.existsSync(f));
  const cmakeText = cmakeFiles.map((f) => codeOnlyCmake(read(f))).join('\n');
  const registered = probeFiles.filter((f) =>
    new RegExp(`(^|[\\s/"(])${escapeRe(path.basename(f))}([\\s")]|$)`, 'm').test(cmakeText));
  if (registered.length === 0) {
    return [`plugins/${plugin}: ${probeFiles.map((f) => rel(root, f)).join(', ')} calls checkBlockRateInvariance ` +
      'but no CMakeLists.txt of the plugin registers it, so it never runs'];
  }
  return [];
}

/// { 'plugins/<p>/src/x.cpp': { token: count } } for the code under plugins/<plugin>/src.
function hostBlockSites(root, plugin) {
  const sites = {};
  for (const f of filesUnder(path.join(root, 'plugins', plugin, 'src'), ['.cpp', '.h', '.hpp', '.mm'])) {
    const code = codeOnly(read(f));
    for (const [token, re] of HOST_TOKENS) {
      const n = (code.match(re) || []).length;
      if (n > 0) (sites[rel(root, f)] ??= {})[token] = n;
    }
  }
  return sites;
}

function ratchetProblems(root, plugin, ratchet) {
  const problems = [];
  const sites = hostBlockSites(root, plugin);
  const prefix = `plugins/${plugin}/`;
  const files = new Set([...Object.keys(sites), ...Object.keys(ratchet).filter((f) => f.startsWith(prefix))]);
  for (const f of [...files].sort()) {
    for (const [token] of HOST_TOKENS) {
      const have = sites[f]?.[token] ?? 0;
      const listed = ratchet[f]?.[token] ?? 0;
      if (have > listed) {
        problems.push(`plugins/${plugin}: ${f} reads the host block with ${token} ${have} time(s), ${RATCHET_FILE} lists ${listed}: ` +
          'a host block is read only in plugins/shared/src/processor (the shared layer), not in a new plugin site');
      } else if (have < listed) {
        problems.push(`plugins/${plugin}: ${f} has ${have} ${token} site(s), ${RATCHET_FILE} lists ${listed}: stale entry, lower it in the same change`);
      }
    }
  }
  return problems;
}

function switchProblems(root, plugin) {
  const baseFile = path.join(root, 'plugins', plugin, 'tests', 'block_rate_baseline.txt');
  const hasNullRow = fs.existsSync(baseFile) && keyLines(read(baseFile)).some((l) => l.key.includes('|block-null|'));
  if (hasNullRow) return [];
  const problems = [];
  for (const f of filesUnder(path.join(root, 'plugins', plugin, 'src'), ['.cpp', '.h', '.hpp', '.mm'])) {
    const code = codeOnly(read(f));
    for (const re of SWITCH_TOKENS) {
      if (re.test(code)) {
        problems.push(`plugins/${plugin}: ${rel(root, f)} still uses the migration switch ${re.source.replace(/\\[sb]\*?/g, '')} ` +
          'although the baseline has no |block-null| row left: delete the switch');
      }
    }
  }
  return problems;
}

const SLICE_ASSIGN = /\bmaxSlice\w*\s*(?:=(?!=)|\{)\s*([^;{}]+?)\s*(?:;|\})/g;

function constexprNames(root, plugin) {
  const names = new Set();
  const dirs = [path.join(root, 'plugins', plugin, 'src'), path.join(root, 'plugins', 'shared', 'src', 'processor')];
  for (const d of dirs) {
    for (const f of filesUnder(d, ['.cpp', '.h', '.hpp'])) {
      const code = codeOnly(read(f));
      for (const m of code.matchAll(/\bconstexpr\b[^;=()]*?\b(\w+)\s*(?:=|\{)/g)) names.add(m[1]);
    }
  }
  return names;
}

function sliceProblems(root, plugin) {
  const problems = [];
  const constants = constexprNames(root, plugin);
  for (const f of filesUnder(path.join(root, 'plugins', plugin, 'src'), ['.cpp', '.h', '.hpp', '.mm'])) {
    const code = codeOnly(read(f));
    if (!/\bmaxSlice/.test(code)) continue;
    // identifiers assigned from maxSamplesPerBlock in this file
    const tainted = new Set(['maxSamplesPerBlock']);
    for (const m of code.matchAll(/\b(\w+)\s*(?:=(?!=)|\{)\s*[^;{}]*\bmaxSamplesPerBlock\b/g)) tainted.add(m[1]);
    for (const m of code.matchAll(SLICE_ASSIGN)) {
      const rhs = m[1].trim();
      const idents = rhs.match(/[A-Za-z_]\w*/g) || [];
      const bad = idents.find((id) => tainted.has(id));
      const literal = /^[0-9][0-9a-fA-FxXuUlL']*$/.test(rhs);
      const single = /^[A-Za-z_][\w:]*$/.test(rhs);
      const last = single ? rhs.split('::').pop() : null;
      if (bad || (!literal && !(single && constants.has(last)))) {
        problems.push(`plugins/${plugin}: ${rel(root, f)}: maxSlice = ${rhs}${bad ? ` takes ${bad}, the host's block size` : ' is neither an integer literal nor a constexpr'}: ` +
          'a slice cap comes from a constexpr constant, never from maxSamplesPerBlock');
      }
    }
  }
  return problems;
}

const STOCHASTIC_CALL = /\bisStochastic\s*\(/g;
const STOCHASTIC_SOURCE = /\/\/\s*stochastic:\s*[A-Za-z_][\w:<>]*\s*,\s*[\w./-]+\.(?:h|hpp|cpp)\b/;

function stochasticProblems(root, plugin) {
  const problems = [];
  for (const f of filesUnder(path.join(root, 'plugins', plugin, 'tests'), ['.cpp', '.h', '.hpp'])) {
    const text = read(f);
    const code = codeOnly(text);
    const lines = text.split('\n');
    for (const m of code.matchAll(STOCHASTIC_CALL)) {
      const line = code.slice(0, m.index).split('\n').length - 1;
      if (STOCHASTIC_SOURCE.test(lines[line]) || (line > 0 && STOCHASTIC_SOURCE.test(lines[line - 1]))) continue;
      problems.push(`plugins/${plugin}: ${rel(root, f)}:${line + 1}: isStochastic() without "// stochastic: <class>, <file>" ` +
        'on its line or the line above: name the audio-rate noise source that cannot match sample for sample');
    }
  }
  return problems;
}

// ---- driver -------------------------------------------------------------------------------------------------

function loadRatchet(root) {
  const file = path.join(root, RATCHET_FILE);
  if (!fs.existsSync(file)) return {};
  const data = JSON.parse(read(file));
  return data.sites ?? data;
}

function lint(root, ctxOverride) {
  const plugins = pluginsOf(root);
  const ratchet = loadRatchet(root);
  const ctx = ctxOverride ?? gitContext(root);
  const problems = [];
  for (const p of plugins) {
    problems.push(...probeProblems(root, p), ...baselineProblems(root, p, ctx), ...ratchetProblems(root, p, ratchet),
      ...switchProblems(root, p), ...sliceProblems(root, p), ...stochasticProblems(root, p));
  }
  return { plugins, problems };
}

function report(root) {
  const out = {};
  for (const p of pluginsOf(root)) Object.assign(out, hostBlockSites(root, p));
  const sorted = Object.fromEntries(Object.keys(out).sort().map((k) => [k, out[k]]));
  console.log(JSON.stringify({ sites: sorted }, null, 2));
}

// ---- self test ----------------------------------------------------------------------------------------------

function selfTest() {
  // The fixtures are their own repositories. An inherited GIT_DIR / GIT_WORK_TREE / GIT_INDEX_FILE (the commit gate,
  // tools/hooks/guard-ci-gates.js, sets the first two for lints) would point every git call below at the REAL repository:
  // `init` rewrote its core.worktree and `commit` moved its branch (2026-12-02). Drop them for the whole self-test.
  for (const key of Object.keys(process.env)) {
    if (/^GIT_(DIR|WORK_TREE|INDEX_FILE|COMMON_DIR|OBJECT_DIRECTORY|ALTERNATE_OBJECT_DIRECTORIES|NAMESPACE|PREFIX)$/i.test(key)) {
      delete process.env[key];
    }
  }
  const probeTest = '#include "test_helpers/block_rate_probe.h"\n' +
    'TEST_CASE("Zp_BlockRate", "[zp][block-rate]") {\n' +
    '    Krate::TestSupport::checkBlockRateInvariance(hooks, opts);\n}\n';
  const cmakeOk = 'add_executable(zp_tests\n    unit/block_rate_test.cpp   # the probe\n)\n';
  const row = (n) => `Zp_BlockRate_Null_a|a|block-null|44.1k/${n} vs 512|residual_peak_db  # BR-001\n`;
  const baseline2 = row(1) + row(2);
  let failed = 0;
  let total = 0;

  const expect = (name, got, wantProblems, wantText) => {
    total++;
    const ok = got.length === wantProblems && (!wantText || got.some((p) => p.includes(wantText)));
    if (!ok) {
      failed++;
      console.log(`self-test FAIL: ${name}: want ${wantProblems} problem(s)${wantText ? ` naming "${wantText}"` : ''}, ` +
        `got ${got.length}${got.length ? `:\n  ${got.join('\n  ')}` : ''}`);
    }
  };

  const fixture = (o) => {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-block-rate-'));
    const write = (relPath, text) => {
      const file = path.join(root, relPath);
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, text);
    };
    write('plugins/zp/tests/unit/block_rate_test.cpp', o.test ?? probeTest);
    if (o.cmake !== null) write('plugins/zp/tests/CMakeLists.txt', o.cmake ?? cmakeOk);
    if (o.baseline !== null) write('plugins/zp/tests/block_rate_baseline.txt', o.baseline ?? baseline2);
    if (o.src) for (const [f, t] of Object.entries(o.src)) write(`plugins/zp/src/${f}`, t);
    if (o.ratchet) write(RATCHET_FILE, JSON.stringify({ sites: o.ratchet }));
    if (o.sharedOnly) write('plugins/shared/tests/x.cpp', 'int x;\n');
    return { root, write };
  };
  const cleanup = (root) => fs.rmSync(root, { recursive: true, force: true });
  const fixed = { mergeBase: 'HEAD', noHistory: true };  // line checks only; the allowed set is covered by the git cases below

  // rules 1, 3, 4, 5 and the line checks of rule 2 (a file new in HEAD is not in a repository here: no git needed)
  const noGit = (root) => {
    const problems = [];
    problems.push(...probeProblems(root, 'zp'), ...ratchetProblems(root, 'zp', loadRatchet(root)),
      ...switchProblems(root, 'zp'), ...sliceProblems(root, 'zp'), ...stochasticProblems(root, 'zp'));
    problems.push(...baselineProblems(root, 'zp', fixed));
    return problems;
  };

  const cases = [
    ['a registered probe test with a baseline passes', {}, 0, null],
    ['no plugin test calls the probe', { test: 'TEST_CASE("x") { somethingElse(hooks); }\n' }, 1, 'no test calls'],
    ['a probe call in a comment does not count', { test: '// checkBlockRateInvariance(hooks);\nTEST_CASE("x") {}\n' }, 1, 'no test calls'],
    ['a probe call in a string does not count', { test: 'const char* s = "checkBlockRateInvariance(hooks)";\n' }, 1, 'no test calls'],
    ['the probe test is not registered', { cmake: 'add_executable(zp_tests\n    unit/other_test.cpp\n)\n' }, 1, 'never runs'],
    ['a commented-out registration does not count', { cmake: 'add_executable(zp_tests\n    # unit/block_rate_test.cpp\n)\n' }, 1, 'never runs'],
    ['a file name that only shares a suffix does not register it', { cmake: 'add_executable(zp_tests\n    unit/my_block_rate_test.cpp\n)\n' }, 1, 'never runs'],
    ['a missing baseline file', { baseline: null }, 1, 'is missing'],
    ['an empty baseline passes', { baseline: '# nothing fails\n' }, 0, null],
    ['an unsorted baseline', { baseline: row(2) + row(1) }, 1, 'out of order'],
    ['a duplicate line', { baseline: row(1) + row(1) }, 1, 'duplicate'],
    ['a line without a # annotation', { baseline: 'Zp_BlockRate_Null_a|a|block-null|44.1k/1 vs 512|residual_peak_db\n' }, 1, 'is not <case>'],
    ['a line with too few fields', { baseline: 'Zp_BlockRate_Null_a|a|block-null  # BR-001\n' }, 1, 'is not <case>'],
    ['an @os suffix and "unassigned" are fine', { baseline: 'Zp_BlockRate_Null_a|a|block-null|44.1k/1 vs 512|residual_peak_db @macos  # unassigned\n' }, 0, null],
    ['an "unassigned ruled" label is fine', { baseline: row(1).replace('# BR-001', '# unassigned ruled 2026-12-02') }, 0, null],
    ['an "(R-RATE phase 7)" suffix on a ruled label is fine',
      { baseline: row(1).replace('# BR-001', '# BR-113, BR-239 ruled 2026-12-10 (R-RATE phase 7)') }, 0, null],
    ['an "(R-RATE phase 7)" suffix on "unassigned ruled" is fine',
      { baseline: row(1).replace('# BR-001', '# unassigned ruled 2026-12-10 (R-RATE phase 7)') }, 0, null],
    ['an "(R-RATE phase 7)" suffix without "ruled" fails', { baseline: row(1).replace('# BR-001', '# BR-001 (R-RATE phase 7)') }, 1, 'is not <case>'],
    ['the T7.5 held label is fine',
      { baseline: row(1).replace('# BR-001', '# T7.5 regression under investigation, held 2026-12-10 (not accepted)') }, 0, null],
    ['a held label naming no task fails',
      { baseline: row(1).replace('# BR-001', '# regression under investigation, held 2026-12-10 (not accepted)') }, 1, 'is not <case>'],
    ['a held label naming a task that is not on the list fails',
      { baseline: row(1).replace('# BR-001', '# T7.6 regression under investigation, held 2026-12-10 (not accepted)') }, 1, 'is not <case>'],
    ['a held label without "(not accepted)" fails',
      { baseline: row(1).replace('# BR-001', '# T7.5 regression under investigation, held 2026-12-10') }, 1, 'is not <case>'],
    ['the T9.2 probe straddle label fails',
      { baseline: row(1).replace('# BR-001', '# T9.2 probe straddle, held 2026-12-11 (not accepted)') }, 1, 'is not <case>'],
    ['a T9.2 probe straddle label without "(not accepted)" fails',
      { baseline: row(1).replace('# BR-001', '# T9.2 probe straddle, held 2026-12-11') }, 1, 'is not <case>'],
    ['the T9.59 click layer label is fine',
      { baseline: row(1).replace('# BR-001', '# T9.59 click layer (uncoupled kick/tom 2-3.6 kHz), ruled 2026-12-11') }, 0, null],
    ['an inaudible suffix on a plain label is fine',
      { baseline: row(1).replace('# BR-001', '# BR-187, inaudible, user listening 2026-12-11') }, 0, null],
    ['an inaudible suffix on a ruled label is fine',
      { baseline: row(1).replace('# BR-001', '# BR-190 ruled 2026-12-02, inaudible, user listening 2026-12-11') }, 0, null],
    ['the T9.27 exposed label is fine',
      { baseline: row(1).replace('# BR-001', '# BR-187 exposed by T9.27 (soft clip no longer overdriven), inaudible, user listening 2026-12-11') }, 0, null],
    ['an inaudible suffix without a date fails',
      { baseline: row(1).replace('# BR-001', '# BR-187, inaudible, user listening') }, 1, 'is not <case>'],
    ['a probe straddle label naming another task fails',
      { baseline: row(1).replace('# BR-001', '# T9.3 probe straddle, held 2026-12-11 (not accepted)') }, 1, 'is not <case>'],
    ['an empty # label fails', { baseline: row(1).replace('# BR-001', '#') }, 1, 'is not <case>'],
    ['a host-block read in a new file', { src: { 'processor.cpp': 'void f(){ data.processContext->tempo; }\n' }, ratchet: {} }, 1, 'processContext'],
    ['a host-block read in a comment does not count', { src: { 'processor.cpp': '// getPoint( x )\nvoid f(){}\n' }, ratchet: {} }, 0, null],
    ['a listed host-block site passes',
      { src: { 'processor.cpp': 'void f(){ q->getPoint(0,a,b); }\n' }, ratchet: { 'plugins/zp/src/processor.cpp': { getPoint: 1 } } }, 0, null],
    ['an extra host-block site over the ratchet',
      { src: { 'processor.cpp': 'void f(){ q->getPoint(0,a,b); q->getPoint(1,a,b); }\n' }, ratchet: { 'plugins/zp/src/processor.cpp': { getPoint: 1 } } }, 1, 'lists 1'],
    ['a stale ratchet entry',
      { src: { 'processor.cpp': 'void f(){}\n' }, ratchet: { 'plugins/zp/src/processor.cpp': { getEvent: 2 } } }, 1, 'stale'],
    ['onCallStart while a block-null row is left', { src: { 'a.h': 'void onCallStart();\n' } }, 0, null],
    ['onCallStart with no block-null row left', { baseline: '', src: { 'a.h': 'void onCallStart();\n' } }, 1, 'migration switch'],
    ['AutomationPolicy::BlockStart with no block-null row left',
      { baseline: '', src: { 'a.h': 'auto p = AutomationPolicy::BlockStart;\n' } }, 1, 'migration switch'],
    ['maxSlice from a literal', { src: { 'a.h': 'int maxSlice_ = 64;\n' } }, 0, null],
    ['maxSlice from a constexpr', { src: { 'a.h': 'constexpr int kSlice = 64;\nvoid f(){ maxSlice_ = kSlice; }\n' } }, 0, null],
    ['maxSlice from maxSamplesPerBlock', { src: { 'a.h': 'void f(){ maxSlice_ = setup.maxSamplesPerBlock; }\n' } }, 1, 'maxSamplesPerBlock'],
    ['maxSlice from an identifier assigned from maxSamplesPerBlock',
      { src: { 'a.h': 'void f(){ block = setup.maxSamplesPerBlock; maxSlice_ = block; }\n' } }, 1, 'takes block'],
    ['maxSlice from a non-constexpr identifier', { src: { 'a.h': 'void f(){ maxSlice_ = n; }\n' } }, 1, 'neither an integer literal'],
    ['isStochastic() naming its source on the same line passes',
      { test: probeTest + 's.isStochastic();  // stochastic: NoiseOscillator, dsp/x/noise_oscillator.h\n' }, 0, null],
    ['isStochastic() naming its source on the line above passes',
      { test: probeTest + '// stochastic: ClapExciter, plugins/zp/src/clap.h\ns.isStochastic();\n' }, 0, null],
    ['isStochastic() without a source comment', { test: probeTest + 's.lasting(1.0).isStochastic();\n' }, 1, 'without "// stochastic'],
    ['isStochastic() with a comment naming no file', { test: probeTest + 's.isStochastic();  // stochastic: noise\n' }, 1, 'without "// stochastic'],
    ['isStochastic() with the source two lines above', { test: probeTest + '// stochastic: A, a.h\nint x;\ns.isStochastic();\n' }, 1, 'without "// stochastic'],
    ['isStochastic in a comment does not count', { test: probeTest + '// s.isStochastic();\n' }, 0, null],
    ['isStochasticState() is not a declaration', { test: probeTest + 'bool b = isStochasticState(cs);\n' }, 0, null],
    ['plugins/shared is not a plugin', { sharedOnly: true, baseline: null, cmake: null, skipPlugin: true }, 0, null],
  ];
  for (const [name, o, wantProblems, wantText] of cases) {
    const { root } = fixture(o);
    try {
      if (o.skipPlugin) {
        fs.rmSync(path.join(root, 'plugins/zp'), { recursive: true, force: true });
        expect(name, lint(root, fixed).problems, wantProblems, wantText);
      } else {
        expect(name, noGit(root), wantProblems, wantText);
      }
    } finally {
      cleanup(root);
    }
  }

  // rule 2 against real git history
  const gitCases = [];
  const run = (root, ...args) => execFileSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@t', ...args],
    { cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
  const baseRel = 'plugins/zp/tests/block_rate_baseline.txt';
  const withRepo = (name, setup, wantProblems, wantText) => {
    const { root, write } = fixture({ baseline: null });
    try {
      run(root, 'init', '-q', '-b', 'main');
      run(root, 'add', '-A');
      run(root, 'commit', '-q', '-m', 'base');
      const commit = (msg) => { run(root, 'add', '-A'); run(root, 'commit', '-q', '-m', msg); };
      setup({ root, write, run: (...a) => run(root, ...a), commit });
      let problems;
      try { problems = baselineProblems(root, 'zp', gitContext(root)); } catch (e) { problems = [`internal: ${e.message}`]; }
      expect(name, problems, wantProblems, wantText);
    } finally {
      cleanup(root);
    }
  };
  gitCases.push(
    ['a baseline recorded on the branch passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
    }, 0, null],
    ['a line added after the recording commit fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('44.1k/3', '44.1k/3')); commit('grow');
    }, 1, 'new failing row'],
    ['a line removed after the recording commit passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, row(1)); commit('shrink');
    }, 0, null],
    ['a line added to a file that exists at the merge base fails', ({ run: r, write, commit }) => {
      write(baseRel, row(1)); commit('baseline on main');
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('grow');
    }, 1, 'new failing row'],
    ['an uncommitted added line fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3));
    }, 1, 'new failing row'],
    ['a recorded but uncommitted baseline passes', ({ run: r, write }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2);
    }, 0, null],
    ['a line added with a user ruling passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# BR-189 ruled 2026-12-02')); commit('ruled');
    }, 0, null],
    ['a line added with "ruled" but no date fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# BR-189 ruled')); commit('half-ruled');
    }, 2, 'new failing row'],
    ['a line added as "unassigned ruled" passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# unassigned ruled 2026-12-02')); commit('ruled');
    }, 0, null],
    ['a line added with the "(R-RATE phase 7)" suffix passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# BR-189 ruled 2026-12-10 (R-RATE phase 7)')); commit('ruled');
    }, 0, null],
    ['a line added with the T9.27 exposed label passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# BR-187 exposed by T9.27 (soft clip no longer overdriven), inaudible, user listening 2026-12-11'));
      commit('ruled');
    }, 0, null],
    ['a line added with only the inaudible suffix fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# BR-189, inaudible, user listening 2026-12-11')); commit('unruled');
    }, 1, 'new failing row'],
    ['a line added with the T7.5 held label passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# T7.5 regression under investigation, held 2026-12-10 (not accepted)'));
      commit('held');
    }, 0, null],
    ['a line added with a held label naming no task fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# regression under investigation, held 2026-12-10 (not accepted)'));
      commit('held');
    }, 2, 'new failing row'],
    ['a line added with a held label naming a task not on the list fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# T7.6 regression under investigation, held 2026-12-10 (not accepted)'));
      commit('held');
    }, 2, 'new failing row'],
    ['a line added with the T9.2 probe straddle label fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# T9.2 probe straddle, held 2026-12-11 (not accepted)'));
      commit('held');
    }, 2, 'new failing row'],
    ['a line added with a probe straddle label naming another task fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('# BR-001', '# T9.3 probe straddle, held 2026-12-11 (not accepted)'));
      commit('held');
    }, 2, 'new failing row'],
    ['a line changed only in its annotation passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2.replace('BR-001', 'BR-002')); commit('reannotate');
    }, 0, null],
    ['a listed line narrowed to two OSes passes', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      const narrow = (os) => row(2).replace('residual_peak_db  #', `residual_peak_db ${os}  #`);
      write(baseRel, row(1) + narrow('@macos') + narrow('@windows')); commit('narrow');
    }, 0, null],
    ['an @os line for a key never listed fails', ({ run: r, write, commit }) => {
      r('checkout', '-q', '-b', 'feat'); write(baseRel, baseline2); commit('record');
      write(baseRel, baseline2 + row(3).replace('residual_peak_db  #', 'residual_peak_db @linux  #')); commit('grow');
    }, 1, 'new failing row'],
  );
  for (const [name, setup, wantProblems, wantText] of gitCases) withRepo(name, setup, wantProblems, wantText);

  // a shallow clone never passes vacuously
  {
    const { root } = fixture({ baseline: null });
    const clone = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-block-rate-clone-'));
    try {
      run(root, 'init', '-q', '-b', 'main');
      run(root, 'add', '-A');
      run(root, 'commit', '-q', '-m', 'one');
      fs.writeFileSync(path.join(root, 'x.txt'), 'x');
      run(root, 'add', '-A');
      run(root, 'commit', '-q', '-m', 'two');
      fs.rmSync(clone, { recursive: true, force: true });
      execFileSync('git', ['clone', '-q', '--depth', '1', `file://${root.replace(/\\/g, '/')}`, clone], { stdio: 'ignore' });
      let msg = '';
      try { gitContext(clone); } catch (e) { msg = e.message; }
      total++;
      if (!msg.includes('shallow')) { failed++; console.log('self-test FAIL: a shallow clone must raise an internal error'); }
    } finally {
      cleanup(root);
      cleanup(clone);
    }
  }

  console.log(failed ? `lint-block-rate-probe --self-test: ${failed} of ${total} FAILED`
    : `lint-block-rate-probe --self-test: OK - ${total} cases`);
  return failed ? 1 : 0;
}

function main() {
  if (process.argv.includes('--self-test')) return selfTest();
  const root = path.resolve(__dirname, '..');
  if (process.argv.includes('--report')) { report(root); return 0; }
  const { plugins, problems } = lint(root);
  if (problems.length > 0) {
    for (const p of problems) console.log(`::error::${p}`);
    console.log(`lint-block-rate-probe: FAILED - ${problems.length} problem(s) in ${plugins.length} plugins. Every plugin calls ` +
      'Krate::TestSupport::checkBlockRateInvariance from a registered test (tests/test_helpers/block_rate_probe.h), its ' +
      'block_rate_baseline.txt only shrinks, and host blocks are read only in the shared layer.');
    return 1;
  }
  console.log(`lint-block-rate-probe: OK - ${plugins.length} plugins`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`lint-block-rate-probe: internal error: ${err.message}`);
  process.exitCode = 2;
}
